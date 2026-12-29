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
#include "FakePrinter.hpp"

using ayzit::Tests::FakePrinter;

namespace
{
   // A white page as a memory device context. DeleteDC (production's job) releases the device;
   // the small bitmap is intentionally left to the end of the process.
   HDC createPage(int width, int height)
   {
      BITMAPINFO info {};
      info.bmiHeader = {sizeof(BITMAPINFOHEADER), width, -height, 1, 32, BI_RGB};
      void*         bits {nullptr};
      const HDC     device {CreateCompatibleDC(nullptr)};
      const HBITMAP sheet {CreateDIBSection(device, &info, DIB_RGB_COLORS, &bits, nullptr, 0)};
      SelectObject(device, sheet);
      PatBlt(device, 0, 0, width, height, WHITENESS);

      return device;
   }

   int logged(const char* call, int result)
   {
      FakePrinter::instance().log.emplace_back(call);
      return result;
   }
}

FakePrinter& FakePrinter::instance(void)
{
   static FakePrinter s_instance;
   return s_instance;
}

// ---------------------------------------------------------------------------------------

HRESULT FakePrinter::printDialog(PRINTDLGEXW* dialog)
{
   FakePrinter& printer {instance()};
   printer.owner          = dialog->hwndOwner;
   dialog->dwResultAction = printer.dialogAction;
   if (SUCCEEDED(printer.dialogResult) && printer.offersDevice)
      dialog->hDC = createPage(printer.width, printer.height);

   return printer.dialogResult;
}

int FakePrinter::deviceCaps(HDC, int index)
{
   const FakePrinter& printer {instance()};
   switch (index) {
      case HORZRES:    return printer.width;
      case VERTRES:    return printer.height;
      case LOGPIXELSX: return printer.dpiX;
      default:         return printer.dpiY;
   }
}

int FakePrinter::startDocument(HDC, const DOCINFOW* info)
{
   instance().documentName = info->lpszDocName;
   return logged("StartDoc", instance().startDocResult);
}

int FakePrinter::startPage(HDC) { return logged("StartPage", instance().startPageResult); }
int FakePrinter::endDocument(HDC) { return logged("EndDoc", 1); }
int FakePrinter::abortDocument(HDC) { return logged("AbortDoc", 1); }

int FakePrinter::endPage(HDC device)
{
   FakePrinter& printer {instance()};
   for (int y {0}; y < printer.height; ++y)
      for (int x {0}; x < printer.width; ++x)
         printer.paper.push_back(GetPixel(device, x, y));

   return logged("EndPage", printer.endPageResult);
}

// ---------------------------------------------------------------------------------------
// The seam
// ---------------------------------------------------------------------------------------

#undef StartDoc
#define PrintDlgExW   ayzit::Tests::FakePrinter::printDialog
#define GetDeviceCaps ayzit::Tests::FakePrinter::deviceCaps
#define StartDocW     ayzit::Tests::FakePrinter::startDocument
#define StartPage     ayzit::Tests::FakePrinter::startPage
#define EndPage       ayzit::Tests::FakePrinter::endPage
#define EndDoc        ayzit::Tests::FakePrinter::endDocument
#define AbortDoc      ayzit::Tests::FakePrinter::abortDocument

#include "framework/Graphics/Print/OImagePrinter.cpp"
