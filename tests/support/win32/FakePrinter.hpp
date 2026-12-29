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

#ifndef AYZIT_TESTS_FAKE_PRINTER_HPP
#define AYZIT_TESTS_FAKE_PRINTER_HPP

#include <windows.h>
#include <commdlg.h>

#include <cstdint>
#include <string>
#include <vector>

namespace ayzit::Tests
{
   // A printer made of memory: no dialog opens and nothing reaches a real print queue. The
   // page is a real bitmap, so GDI draws for real and a test can look at the "paper".
   struct FakePrinter
   {
      int     width {200};
      int     height {100};
      int     dpiX {100};
      int     dpiY {100};
      HRESULT dialogResult {S_OK};
      DWORD   dialogAction {PD_RESULT_PRINT};
      bool    offersDevice {true};
      int     startDocResult {1};
      int     startPageResult {1};
      int     endPageResult {1};

      HWND                     owner {nullptr};
      std::vector<std::string> log;
      std::wstring             documentName;
      std::vector<COLORREF>    paper;   // captured when the page ends

      static FakePrinter& instance(void);
      static void         reset(void) { instance() = {}; }

      // The color at a page position, read from the captured sheet.
      COLORREF at(int x, int y) const { return paper.at(static_cast<std::size_t>(y) * width + x); }

      static HRESULT printDialog(PRINTDLGEXW* dialog);
      static int     deviceCaps(HDC device, int index);
      static int     startDocument(HDC device, const DOCINFOW* info);
      static int     startPage(HDC device);
      static int     endPage(HDC device);
      static int     endDocument(HDC device);
      static int     abortDocument(HDC device);
   };
}

#endif // !AYZIT_TESTS_FAKE_PRINTER_HPP
