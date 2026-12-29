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

#ifndef AYZIT_TESTS_XAML_MEDIA_HPP
#define AYZIT_TESTS_XAML_MEDIA_HPP

// Fake brushes, transforms and bitmaps.

#include "XamlObject.hpp"

#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.UI.h>

namespace winrt::Microsoft::UI
{
   struct Colors
   {
      static Windows::UI::Color Transparent() { return {0, 255, 255, 255}; }
   };
}

namespace winrt::Microsoft::UI::Xaml::Media
{
   enum class Stretch { None, Fill, Uniform, UniformToFill };

   class Brush : public DependencyObject { public: AYZIT_FAKE_CLASS(Brush, DependencyObject) };

   class SolidColorBrush : public Brush
   {
      public:
         AYZIT_FAKE_CLASS(SolidColorBrush, Brush)
         SolidColorBrush(const Windows::UI::Color& color) : SolidColorBrush {} { Color(color); }
         AYZIT_FAKE_PROPERTY(Windows::UI::Color, Color)
   };

   class FontFamily : public DependencyObject
   {
      public:
         AYZIT_FAKE_CLASS(FontFamily, DependencyObject)
         FontFamily(const wchar_t* source) : FontFamily {} { Source(winrt::hstring {source}); }
         AYZIT_FAKE_PROPERTY(winrt::hstring, Source)
   };

   class Transform : public DependencyObject { public: AYZIT_FAKE_CLASS(Transform, DependencyObject) };

   class CompositeTransform : public Transform
   {
      public:
         AYZIT_FAKE_CLASS(CompositeTransform, Transform)
         AYZIT_FAKE_PROPERTY_OR(double, ScaleX, 1.0)
         AYZIT_FAKE_PROPERTY_OR(double, ScaleY, 1.0)
         AYZIT_FAKE_PROPERTY(double, Rotation)
         AYZIT_FAKE_PROPERTY(double, TranslateX)
         AYZIT_FAKE_PROPERTY(double, TranslateY)
   };

   class ImageSource : public DependencyObject { public: AYZIT_FAKE_CLASS(ImageSource, DependencyObject) };

   // Parent links are set by hand: a test builds the visual tree it needs.
   struct VisualTreeHelper
   {
      static DependencyObject GetParent(const DependencyObject& node) { return node.get<DependencyObject>("Parent"); }
      static void             setParent(const DependencyObject& node, const DependencyObject& parent) { node.set<DependencyObject>("Parent", parent); }
   };
}

namespace winrt::Microsoft::UI::Xaml::Media::Imaging
{
   class BitmapImage : public ImageSource
   {
      public:
         AYZIT_FAKE_CLASS(BitmapImage, ImageSource)
         AYZIT_FAKE_PROPERTY(Windows::Foundation::Uri, UriSource)
   };

   // Backed by a real WinRT buffer, so production's IBufferByteAccess path runs for real.
   class WriteableBitmap : public ImageSource
   {
      public:
         WriteableBitmap(std::nullptr_t) noexcept : ImageSource {nullptr} {}

         WriteableBitmap(std::int32_t width, std::int32_t height)
         {
            addType<WriteableBitmap>();
            PixelWidth(width);
            PixelHeight(height);
            PixelBuffer(Windows::Storage::Streams::Buffer {static_cast<std::uint32_t>(width) * height * 4});
         }

         AYZIT_FAKE_PROPERTY(std::int32_t, PixelWidth)
         AYZIT_FAKE_PROPERTY(std::int32_t, PixelHeight)
         AYZIT_FAKE_PROPERTY(Windows::Storage::Streams::IBuffer, PixelBuffer)

         void Invalidate() const { ++obtain<int>("Invalidations"); }
         int  invalidations() const { return get<int>("Invalidations"); }
   };
}

#endif // !AYZIT_TESTS_XAML_MEDIA_HPP
