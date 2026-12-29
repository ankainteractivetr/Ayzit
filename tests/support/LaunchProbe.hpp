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

#ifndef AYZIT_TESTS_LAUNCH_PROBE_HPP
#define AYZIT_TESTS_LAUNCH_PROBE_HPP

#include <optional>
#include <string>

#include "LaunchRequest.hpp"

namespace ayzit::Tests
{
   // parseCommandLine() takes no argument, it reads the PROCESS's own command line. The only
   // honest way to test it is to start the test exe again with the wanted command line: the
   // child merely parses, writes the outcome to a file and exits.
   class LaunchProbe final
   {
      public:
         // Child side: when this process is a probe, does the job and returns the exit code;
         // returns nullopt in a normal test run.
         static std::optional<int> runIfRequested(void);

         // Parent side: runs the child with the raw arguments that FOLLOW the exe path.
         // Returns nullopt when the child cannot be started or does not finish in time.
         static std::optional<Launch::LaunchRequest> parse(const std::wstring& rawArguments);
   };
}

#endif // !AYZIT_TESTS_LAUNCH_PROBE_HPP
