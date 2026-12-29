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

#include "framework/Graphics/Print/OImagePrinter.hpp"
#include "framework/Graphics/Print/PageFitting.hpp"
#include "support/ObjectContract.hpp"
#include "support/Pixels.hpp"
#include "support/win32/FakePrinter.hpp"

using namespace anka::Graphics::Print;
using namespace ayzit::Tests;

// ---------------------------------------------------------------------------------------
// Page fitting
// ---------------------------------------------------------------------------------------

namespace
{
   struct FitCase
   {
      std::uint32_t width;
      std::uint32_t height;
      PageMetrics   page;
      PageFrame     frame;
   };
}

class PageFittingTest : public testing::TestWithParam<FitCase> {};

TEST_P(PageFittingTest, FillsOneAxisAndCentresTheOther)
{
   const auto [width, height, page, expected] = GetParam();
   const PageFrame frame {fitCentered(width, height, page)};

   EXPECT_NEAR(expected.x, frame.x, 1);
   EXPECT_NEAR(expected.y, frame.y, 1);
   EXPECT_NEAR(expected.width, frame.width, 1);
   EXPECT_NEAR(expected.height, frame.height, 1);
}

// Same shape, wide, tall, enlarged, reduced, and a printer with unequal resolutions.
INSTANTIATE_TEST_CASE_P(Pages, PageFittingTest, testing::Values(
   FitCase {100, 50, {200, 100, 96, 96}, {0, 0, 200, 100}}, FitCase {400, 100, {200, 100, 96, 96}, {0, 25, 200, 50}},
   FitCase {100, 400, {200, 100, 96, 96}, {87, 0, 25, 100}}, FitCase {1, 1, {200, 100, 96, 96}, {50, 0, 100, 100}},
   FitCase {8000, 8000, {200, 100, 96, 96}, {50, 0, 100, 100}}, FitCase {10, 10, {1200, 600, 600, 300}, {0, 0, 1200, 600}}), );

TEST(PageFittingTest, ImpossiblePagesGiveAnEmptyFrame)
{
   for (const PageFrame& frame : {fitCentered(0, 5, {200, 100, 96, 96}), fitCentered(5, 0, {200, 100, 96, 96}), fitCentered(5, 5, {200, 100, 0, 96}),
                                  fitCentered(5, 5, {200, 100, 96, -1}), fitCentered(5, 5, {0, 0, 96, 96})}) {
      EXPECT_EQ(0, frame.width);
      EXPECT_EQ(0, frame.height);
   }
}

// ---------------------------------------------------------------------------------------
// Printer
// ---------------------------------------------------------------------------------------

namespace
{
   constexpr COLORREF k_white {RGB(255, 255, 255)};
   constexpr COLORREF k_redInk {RGB(255, 0, 0)};

   class ImagePrinterTest : public testing::Test
   {
      protected:
         void SetUp() override { FakePrinter::reset(); }

         PrintOutcome print(Pixel color = k_redPixel, std::uint32_t padding = 0) const
         {
            return OImagePrinter::getInstance().print({solidImage(10, 10, color, padding), L"photo.png", nullptr});
         }

         FakePrinter& m_printer {FakePrinter::instance()};
         using Log = std::vector<std::string>;
   };
}

TEST_F(ImagePrinterTest, HonoursTheObjectContract)
{
   expectObjectContract(OImagePrinter::getInstance());
}

TEST_F(ImagePrinterTest, PrintsOneCentredPage)
{
   EXPECT_EQ(PrintOutcome::Printed, print());

   EXPECT_EQ((Log {"StartDoc", "StartPage", "EndPage", "EndDoc"}), m_printer.log);
   EXPECT_EQ(L"photo.png", m_printer.documentName);
   EXPECT_EQ(k_redInk, m_printer.at(100, 50));
   EXPECT_EQ(k_redInk, m_printer.at(52, 2));
   EXPECT_EQ(k_white, m_printer.at(45, 50));
   EXPECT_EQ(k_white, m_printer.at(155, 50));
}

TEST_F(ImagePrinterTest, TransparentAreasStayPaperWhite)
{
   print(k_clearPixel);
   EXPECT_EQ(k_white, m_printer.at(100, 50));

   FakePrinter::reset();
   print({0, 0, 128, 128});   // half transparent red, premultiplied
   EXPECT_NEAR(255, GetRValue(m_printer.at(100, 50)), 1);
   EXPECT_NEAR(127, GetGValue(m_printer.at(100, 50)), 1);
}

TEST_F(ImagePrinterTest, RowPaddingIsSkipped)
{
   EXPECT_EQ(PrintOutcome::Printed, print(k_redPixel, 12));
   for (const int y : {5, 50, 95})
      EXPECT_EQ(k_redInk, m_printer.at(100, y));
}

TEST_F(ImagePrinterTest, AnEmptyImageDoesNotEvenAsk)
{
   EXPECT_EQ(PrintOutcome::Failed, OImagePrinter::getInstance().print({}));
   EXPECT_TRUE(m_printer.log.empty());
}

TEST_F(ImagePrinterTest, CancellingPrintsNothing)
{
   for (const DWORD action : {DWORD {PD_RESULT_CANCEL}, DWORD {PD_RESULT_APPLY}}) {
      m_printer.dialogAction = action;
      EXPECT_EQ(PrintOutcome::Cancelled, print());
   }
   m_printer.dialogAction = PD_RESULT_PRINT;
   m_printer.offersDevice = false;
   EXPECT_EQ(PrintOutcome::Cancelled, print());

   EXPECT_TRUE(m_printer.log.empty());
}

TEST_F(ImagePrinterTest, ABrokenDialogIsAFailure)
{
   m_printer.dialogResult = E_FAIL;

   EXPECT_EQ(PrintOutcome::Failed, print());
}

TEST_F(ImagePrinterTest, ADocumentThatNeverStartedIsNotClosed)
{
   m_printer.startDocResult = 0;

   EXPECT_EQ(PrintOutcome::Failed, print());
   EXPECT_EQ((Log {"StartDoc"}), m_printer.log);
}

// A failed job is aborted, so no half-printed sheet comes out.
TEST_F(ImagePrinterTest, FailuresAbortTheDocument)
{
   m_printer.startPageResult = 0;
   EXPECT_EQ(PrintOutcome::Failed, print());
   EXPECT_EQ((Log {"StartDoc", "StartPage", "AbortDoc"}), m_printer.log);

   FakePrinter::reset();
   m_printer.endPageResult = 0;
   EXPECT_EQ(PrintOutcome::Failed, print());
   EXPECT_EQ("AbortDoc", m_printer.log.back());
}

TEST_F(ImagePrinterTest, TheDialogBelongsToTheWindow)
{
   const HWND owner {reinterpret_cast<HWND>(static_cast<std::uintptr_t>(0x1234))};
   OImagePrinter::getInstance().print({solidImage(1, 1, k_redPixel), L"", owner});

   EXPECT_EQ(owner, m_printer.owner);
}
