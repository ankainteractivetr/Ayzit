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
#include "support/LaunchProbe.hpp"

#include <objbase.h>

namespace
{
   // The WIC decoders need COM. The app runs its UI thread as an STA, so the tests use the
   // same apartment kind and therefore live under the same COM rules as production.
   class ComEnvironment final : public testing::Environment
   {
      public:
         void SetUp() override { ASSERT_TRUE(SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))); }
         void TearDown() override { CoUninitialize(); }
   };
}

// Custom entry point: this one exe is both the test runner and the command-line probe child.
int wmain(int argc, wchar_t** argv)
{
   if (const std::optional<int> exitCode {ayzit::Tests::LaunchProbe::runIfRequested()})
      return *exitCode;

   testing::InitGoogleTest(&argc, argv);
   testing::AddGlobalTestEnvironment(new ComEnvironment);   // GTest takes ownership

   return RUN_ALL_TESTS();
}
