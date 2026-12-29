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

#ifndef AYZIT_TESTS_XAML_INPUT_HPP
#define AYZIT_TESTS_XAML_INPUT_HPP

// Fake pointer and drag-and-drop event arguments, filled in by the tests.

#include "XamlObject.hpp"

#include <winrt/Windows.ApplicationModel.DataTransfer.h>
#include <winrt/Windows.Storage.h>

namespace winrt::Microsoft::UI::Input
{
   class PointerPointProperties : public Xaml::DependencyObject
   {
      public:
         AYZIT_FAKE_CLASS(PointerPointProperties, Xaml::DependencyObject)
         AYZIT_FAKE_PROPERTY(bool, IsLeftButtonPressed)
         AYZIT_FAKE_PROPERTY(std::int32_t, MouseWheelDelta)
   };

   class PointerPoint : public Xaml::DependencyObject
   {
      public:
         AYZIT_FAKE_CLASS(PointerPoint, Xaml::DependencyObject)
         AYZIT_FAKE_PROPERTY(Windows::Foundation::Point, Position)
         AYZIT_FAKE_PROPERTY(PointerPointProperties, Properties)
   };
}

namespace winrt::Microsoft::UI::Xaml::Input
{
   class Pointer : public DependencyObject { public: AYZIT_FAKE_CLASS(Pointer, DependencyObject) };

   class PointerRoutedEventArgs : public DependencyObject
   {
      public:
         AYZIT_FAKE_CLASS(PointerRoutedEventArgs, DependencyObject)

         explicit PointerRoutedEventArgs(Windows::Foundation::Point position, bool leftPressed = true, std::int32_t wheel = 0) :
            PointerRoutedEventArgs {}
         {
            const UI::Input::PointerPointProperties properties;
            properties.IsLeftButtonPressed(leftPressed);
            properties.MouseWheelDelta(wheel);
            const UI::Input::PointerPoint point;
            point.Position(position);
            point.Properties(properties);
            set("Point", point);
         }

         UI::Input::PointerPoint GetCurrentPoint(const DependencyObject&) const { return get<UI::Input::PointerPoint>("Point"); }

         AYZIT_FAKE_PROPERTY(DependencyObject, OriginalSource)
         AYZIT_FAKE_PROPERTY(Input::Pointer, Pointer)
         AYZIT_FAKE_PROPERTY(bool, Handled)
   };
}

namespace winrt::Microsoft::UI::Xaml
{
   // DataView is the REAL data-transfer type: a test fills a real DataPackage.
   class DragEventArgs : public DependencyObject
   {
      public:
         AYZIT_FAKE_CLASS(DragEventArgs, DependencyObject)
         AYZIT_FAKE_PROPERTY(Windows::ApplicationModel::DataTransfer::DataPackageView, DataView)
         AYZIT_FAKE_PROPERTY(Windows::ApplicationModel::DataTransfer::DataPackageOperation, AcceptedOperation)
         AYZIT_FAKE_PROPERTY(bool, Handled)
   };
}

#endif // !AYZIT_TESTS_XAML_INPUT_HPP
