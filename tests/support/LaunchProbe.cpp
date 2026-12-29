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
#include "LaunchProbe.hpp"
#include "TemporaryDirectory.hpp"

using namespace ayzit::Tests;
using ayzit::Launch::LaunchMode;
using ayzit::Launch::LaunchRequest;

namespace
{
   constexpr wchar_t k_probeVariable[] {L"AYZIT_LAUNCH_PROBE"};
   constexpr DWORD   k_timeoutMs {20'000};

   std::wstring environmentValue(const wchar_t* name)
   {
      wchar_t buffer[MAX_PATH * 2] {};
      const DWORD length {GetEnvironmentVariableW(name, buffer, static_cast<DWORD>(std::size(buffer)))};

      return {buffer, length < std::size(buffer) ? length : 0};
   }

   // Defines the variable handed to the child only for the duration of the launch (RAII).
   class ScopedVariable final
   {
      public:
         explicit ScopedVariable(const std::wstring& value) { SetEnvironmentVariableW(k_probeVariable, value.c_str()); }
         ~ScopedVariable() noexcept { SetEnvironmentVariableW(k_probeVariable, nullptr); }

         ScopedVariable(const ScopedVariable&) = delete;
         ScopedVariable& operator=(const ScopedVariable&) = delete;
   };

   // The first line is the mode number, the rest are files. The text is stored as raw UTF-16
   // so that Turkish characters never pass through a code page.
   void writeRequest(const std::wstring& path, const LaunchRequest& request)
   {
      std::wstring text {std::to_wstring(static_cast<int>(request.mode)) + L'\n'};
      for (const std::wstring& file : request.files)
         text += file + L'\n';

      std::ofstream stream {std::filesystem::path {path}, std::ios::binary};
      stream.write(reinterpret_cast<const char*>(text.data()), static_cast<std::streamsize>(text.size() * sizeof(wchar_t)));
   }

   std::vector<std::wstring> splitLines(const std::wstring& text)
   {
      std::vector<std::wstring> lines;
      for (std::size_t start = 0, end = 0; (end = text.find(L'\n', start)) != std::wstring::npos; start = end + 1)
         lines.push_back(text.substr(start, end - start));

      return lines;
   }

   std::optional<LaunchRequest> readRequest(const std::wstring& path)
   {
      const std::string bytes {readBytes(path)};
      std::wstring text(bytes.size() / sizeof(wchar_t), L'\0');
      std::memcpy(text.data(), bytes.data(), text.size() * sizeof(wchar_t));

      const std::vector<std::wstring> lines {splitLines(text)};
      if (lines.empty())
         return std::nullopt;

      return LaunchRequest {static_cast<LaunchMode>(std::stoi(lines.front())), {lines.begin() + 1, lines.end()}};
   }

   std::wstring ownExecutable(void)
   {
      wchar_t buffer[MAX_PATH * 2] {};
      GetModuleFileNameW(nullptr, buffer, static_cast<DWORD>(std::size(buffer)));

      return buffer;
   }

   // True when the child ends in time; a hung child (which we started ourselves) is terminated.
   bool waitForExit(const PROCESS_INFORMATION& process)
   {
      const winrt::handle processHandle {process.hProcess};
      const winrt::handle threadHandle {process.hThread};

      if (WaitForSingleObject(processHandle.get(), k_timeoutMs) == WAIT_OBJECT_0)
         return true;

      TerminateProcess(processHandle.get(), 1);
      return false;
   }

   bool runChild(const std::wstring& rawArguments)
   {
      std::wstring commandLine {L"\"" + ownExecutable() + L"\" " + rawArguments};
      STARTUPINFOW startup {sizeof(startup)};
      PROCESS_INFORMATION process {};

      if (!CreateProcessW(nullptr, commandLine.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process))
         return false;

      return waitForExit(process);
   }
}

// ---------------------------------------------------------------------------------------

std::optional<int> LaunchProbe::runIfRequested(void)
{
   const std::wstring output {environmentValue(k_probeVariable)};
   if (output.empty())
      return std::nullopt;

   writeRequest(output, Launch::parseCommandLine());
   return 0;
}

// ---------------------------------------------------------------------------------------

std::optional<LaunchRequest> LaunchProbe::parse(const std::wstring& rawArguments)
{
   const TemporaryDirectory directory;
   const std::wstring       output {directory.file(L"request.bin")};
   const ScopedVariable     variable {output};

   return runChild(rawArguments) ? readRequest(output) : std::nullopt;
}
