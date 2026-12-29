/*

MIT License

Copyright (c) 2026 AnkA Interactive

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.

*/

#include "pch.h"
#include "LaunchRequest.hpp"
#include "support/LaunchProbe.hpp"

using namespace ayzit::Launch;
using ayzit::Tests::LaunchProbe;

namespace
{
   using Files = std::vector<std::wstring>;

   LaunchRequest roundTrip(const LaunchRequest& request)
   {
      return decodePayload(encodePayload(request));
   }
}

// ---------------------------------------------------------------------------------------
// Defaults and constants
// ---------------------------------------------------------------------------------------

TEST(LaunchRequestTest, DefaultsToNormalWithoutFiles)
{
   const LaunchRequest request;

   EXPECT_EQ(LaunchMode::Normal, request.mode);
   EXPECT_TRUE(request.files.empty());
}

// The channel name and the argument are a contract between DIFFERENT versions of the app.
TEST(LaunchRequestTest, InterProcessConstantsAreStable)
{
   EXPECT_EQ(std::wstring_view {L"Ayzit.Instance"}, k_instanceChannel);
   EXPECT_EQ(std::wstring_view {L"--relaunch"}, k_relaunchArg);
}

// ---------------------------------------------------------------------------------------
// encodePayload: the wire format between instances
// ---------------------------------------------------------------------------------------

TEST(EncodePayloadTest, OpenWithoutFilesIsJustTheVerb)
{
   EXPECT_EQ(L"open", encodePayload({LaunchMode::OpenFile, {}}));
}

TEST(EncodePayloadTest, FilesFollowOnePerLineWithoutTrailingNewline)
{
   EXPECT_EQ(L"convert\nC:\\a.fbx\nC:\\b.obj", encodePayload({LaunchMode::Convert, {L"C:\\a.fbx", L"C:\\b.obj"}}));
}

// Every mode except Convert is written as "open": the wire knows only two verbs.
class NonConvertModeTest : public testing::TestWithParam<LaunchMode> {};

TEST_P(NonConvertModeTest, IsEncodedAsOpen)
{
   EXPECT_EQ(L"open\nx", encodePayload({GetParam(), {L"x"}}));
}

INSTANTIATE_TEST_CASE_P(AllModes, NonConvertModeTest,
   testing::Values(LaunchMode::Normal, LaunchMode::OpenFile, LaunchMode::RegisterShell, LaunchMode::UnregisterShell, LaunchMode::Relaunch), );

// ---------------------------------------------------------------------------------------
// decodePayload
// ---------------------------------------------------------------------------------------

TEST(DecodePayloadTest, EmptyPayloadIsANormalLaunch)
{
   const LaunchRequest request {decodePayload(L"")};

   EXPECT_EQ(LaunchMode::Normal, request.mode);
   EXPECT_TRUE(request.files.empty());
}

TEST(DecodePayloadTest, OnlyNewlinesIsStillANormalLaunch)
{
   EXPECT_EQ(LaunchMode::Normal, decodePayload(L"\n\n\n").mode);
}

TEST(DecodePayloadTest, ConvertVerbWithoutFilesKeepsTheMode)
{
   const LaunchRequest request {decodePayload(L"convert")};

   EXPECT_EQ(LaunchMode::Convert, request.mode);
   EXPECT_TRUE(request.files.empty());
}

TEST(DecodePayloadTest, BlankLinesBetweenFilesAreSkipped)
{
   EXPECT_EQ((Files {L"a", L"b"}), decodePayload(L"open\n\na\n\n\nb\n\n").files);
}

TEST(DecodePayloadTest, LeadingBlankLinesDoNotHideTheVerb)
{
   const LaunchRequest request {decodePayload(L"\n\nconvert\na")};

   EXPECT_EQ(LaunchMode::Convert, request.mode);
   EXPECT_EQ(Files {L"a"}, request.files);
}

// The verb must match exactly: other casing, spaces or a prefix do not count as "convert".
class NotTheConvertVerbTest : public testing::TestWithParam<const wchar_t*> {};

TEST_P(NotTheConvertVerbTest, FallsBackToOpen)
{
   const LaunchRequest request {decodePayload(std::wstring {GetParam()} + L"\nfile")};

   EXPECT_EQ(LaunchMode::OpenFile, request.mode);
   EXPECT_EQ(Files {L"file"}, request.files);
}

INSTANTIATE_TEST_CASE_P(LookAlikes, NotTheConvertVerbTest,
   testing::Values(L"open", L"CONVERT", L"Convert", L" convert", L"convert ", L"convert\r", L"converter", L"conver", L"bilinmeyen"), );

// A file line that looks like a verb is still a file; only the first line is the verb.
TEST(DecodePayloadTest, AFileNamedLikeAVerbStaysAFile)
{
   const LaunchRequest request {decodePayload(L"open\nconvert\nopen")};

   EXPECT_EQ(LaunchMode::OpenFile, request.mode);
   EXPECT_EQ((Files {L"convert", L"open"}), request.files);
}

// ---------------------------------------------------------------------------------------
// Round trip
// ---------------------------------------------------------------------------------------

TEST(PayloadRoundTripTest, PreservesSpacesUnicodeAndOrder)
{
   const Files files {L"C:\\Bo\u015Fluklu Klas\u00F6r\\\u0130\u011Fne.fbx", L"\\\\sunucu\\pay\\a b.obj", L"C:\\\U0001F600.glb", L"  bas ve son  "};
   const LaunchRequest decoded {roundTrip({LaunchMode::Convert, files})};

   EXPECT_EQ(LaunchMode::Convert, decoded.mode);
   EXPECT_EQ(files, decoded.files);
}

TEST(PayloadRoundTripTest, KeepsDuplicates)
{
   EXPECT_EQ((Files {L"a", L"a"}), roundTrip({LaunchMode::OpenFile, {L"a", L"a"}}).files);
}

TEST(PayloadRoundTripTest, DropsEmptyFileNames)
{
   EXPECT_EQ(Files {L"a"}, roundTrip({LaunchMode::Convert, {L"", L"a", L""}}).files);
}

// The payload produced by selecting many files in Explorer and picking "Convert with Ayzit".
TEST(PayloadRoundTripTest, CarriesThousandsOfFiles)
{
   Files files;
   for (int i {0}; i < 5'000; ++i)
      files.push_back(L"C:\\modeller\\" + std::to_wstring(i) + L".fbx");

   EXPECT_EQ(files, roundTrip({LaunchMode::Convert, files}).files);
}

// ---------------------------------------------------------------------------------------
// parseCommandLine: every case runs in a real child process
// ---------------------------------------------------------------------------------------

struct CommandLineCase
{
   const wchar_t* arguments;
   LaunchMode     mode;
   Files          files;
};

class ParseCommandLineTest : public testing::TestWithParam<CommandLineCase> {};

TEST_P(ParseCommandLineTest, ReadsTheProcessArguments)
{
   const std::optional<LaunchRequest> request {LaunchProbe::parse(GetParam().arguments)};

   ASSERT_TRUE(request.has_value()) << "the probe process did not run";
   EXPECT_EQ(GetParam().mode, request->mode);
   EXPECT_EQ(GetParam().files, request->files);
}

INSTANTIATE_TEST_CASE_P(Modes, ParseCommandLineTest, testing::Values(
   CommandLineCase {L"", LaunchMode::Normal, {}},
   CommandLineCase {L"    ", LaunchMode::Normal, {}},
   CommandLineCase {L"--register-shell", LaunchMode::RegisterShell, {}},
   CommandLineCase {L"--unregister-shell", LaunchMode::UnregisterShell, {}},
   CommandLineCase {L"--relaunch", LaunchMode::Relaunch, {}},
   CommandLineCase {L"--convert", LaunchMode::Convert, {}}), );

// Ignored arguments: the UI-less modes carry no files and OpenFile opens a single one.
INSTANTIATE_TEST_CASE_P(ExtraArguments, ParseCommandLineTest, testing::Values(
   CommandLineCase {L"--register-shell a.fbx", LaunchMode::RegisterShell, {}},
   CommandLineCase {L"--relaunch a.fbx", LaunchMode::Relaunch, {}},
   CommandLineCase {L"a.fbx b.fbx", LaunchMode::OpenFile, {L"a.fbx"}},
   CommandLineCase {L"a.fbx --convert", LaunchMode::OpenFile, {L"a.fbx"}},
   CommandLineCase {L"--convert a.fbx b.obj c.glb", LaunchMode::Convert, {L"a.fbx", L"b.obj", L"c.glb"}},
   CommandLineCase {L"--convert --relaunch", LaunchMode::Convert, {L"--relaunch"}}), );

// Quotes, backslashes and Turkish characters: the real paths Explorer passes through "%1".
INSTANTIATE_TEST_CASE_P(Quoting, ParseCommandLineTest, testing::Values(
   CommandLineCase {L"\"C:\\Program Files\\bir model.fbx\"", LaunchMode::OpenFile, {L"C:\\Program Files\\bir model.fbx"}},
   CommandLineCase {L"--convert \"C:\\a b\\\\\" c", LaunchMode::Convert, {L"C:\\a b\\", L"c"}},
   CommandLineCase {L"\"C:\\\u015Eehir \u0130\u011F\u00FC\u0131.glb\"", LaunchMode::OpenFile, {L"C:\\\u015Eehir \u0130\u011F\u00FC\u0131.glb"}},
   CommandLineCase {L"\"--convert\" x", LaunchMode::Convert, {L"x"}},
   CommandLineCase {L"\"\"", LaunchMode::OpenFile, {L""}}), );

// Flags are case sensitive; an unknown flag is taken for a file name.
INSTANTIATE_TEST_CASE_P(UnknownFlags, ParseCommandLineTest, testing::Values(
   CommandLineCase {L"--CONVERT a", LaunchMode::OpenFile, {L"--CONVERT"}},
   CommandLineCase {L"-convert a", LaunchMode::OpenFile, {L"-convert"}},
   CommandLineCase {L"/convert", LaunchMode::OpenFile, {L"/convert"}},
   CommandLineCase {L"--converted", LaunchMode::OpenFile, {L"--converted"}}), );
