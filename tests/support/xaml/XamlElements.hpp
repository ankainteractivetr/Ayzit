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

#ifndef AYZIT_TESTS_XAML_ELEMENTS_HPP
#define AYZIT_TESTS_XAML_ELEMENTS_HPP

// Fake elements, panels, controls and flyouts.

#include "XamlInput.hpp"
#include "XamlMedia.hpp"

#include <limits>

namespace winrt::Microsoft::UI::Xaml::Controls { class MenuFlyout; }

namespace winrt::Microsoft::UI::Xaml
{
   using ayzit::Tests::Xaml::Inspectable;

   enum class Visibility { Visible, Collapsed };
   enum class HorizontalAlignment { Left, Center, Right, Stretch };
   enum class VerticalAlignment { Top, Center, Bottom, Stretch };
   enum class TextWrapping { NoWrap = 1, Wrap, WrapWholeWords };
   enum class TextAlignment { Center, Left, Right, Justify };
   enum class ElementTheme { Default, Light, Dark };
   enum class GridUnitType { Auto, Pixel, Star };

   struct CornerRadius { double TopLeft, TopRight, BottomRight, BottomLeft; };
   struct Thickness { double Left, Top, Right, Bottom; };
   struct GridLength { double Value; Xaml::GridUnitType GridUnitType; };

   struct GridLengthHelper
   {
      static GridLength Auto() { return {1.0, GridUnitType::Auto}; }
      static GridLength FromValueAndType(double value, GridUnitType type) { return {value, type}; }
   };

   class Style : public DependencyObject { public: AYZIT_FAKE_CLASS(Style, DependencyObject) };
   class SizeChangedEventArgs : public DependencyObject { public: AYZIT_FAKE_CLASS(SizeChangedEventArgs, DependencyObject) };
   class RoutedEventArgs : public DependencyObject { public: AYZIT_FAKE_CLASS(RoutedEventArgs, DependencyObject) };

   class XamlRoot : public DependencyObject
   {
      public:
         AYZIT_FAKE_CLASS(XamlRoot, DependencyObject)
         AYZIT_FAKE_PROPERTY_OR(double, RasterizationScale, 1.0)
   };

   class UIElement : public DependencyObject
   {
      public:
         AYZIT_FAKE_CLASS(UIElement, DependencyObject)
         AYZIT_FAKE_PROPERTY(Xaml::XamlRoot, XamlRoot)
         AYZIT_FAKE_PROPERTY(Xaml::Visibility, Visibility)
         AYZIT_FAKE_PROPERTY(bool, AllowDrop)
         AYZIT_FAKE_PROPERTY(Media::Transform, RenderTransform)
         AYZIT_FAKE_PROPERTY(Windows::Foundation::Point, RenderTransformOrigin)

         AYZIT_FAKE_EVENT(PointerPressed, Inspectable, Input::PointerRoutedEventArgs)
         AYZIT_FAKE_EVENT(PointerMoved, Inspectable, Input::PointerRoutedEventArgs)
         AYZIT_FAKE_EVENT(PointerReleased, Inspectable, Input::PointerRoutedEventArgs)
         AYZIT_FAKE_EVENT(PointerCaptureLost, Inspectable, Input::PointerRoutedEventArgs)
         AYZIT_FAKE_EVENT(PointerCanceled, Inspectable, Input::PointerRoutedEventArgs)
         AYZIT_FAKE_EVENT(PointerWheelChanged, Inspectable, Input::PointerRoutedEventArgs)
         AYZIT_FAKE_EVENT(PointerExited, Inspectable, Input::PointerRoutedEventArgs)
         AYZIT_FAKE_EVENT(DragOver, Inspectable, Xaml::DragEventArgs)
         AYZIT_FAKE_EVENT(Drop, Inspectable, Xaml::DragEventArgs)

         // Capture bookkeeping; a test may refuse the capture.
         AYZIT_FAKE_PROPERTY_OR(bool, captureGranted, true)
         AYZIT_FAKE_PROPERTY(bool, hasCapture)
         bool CapturePointer(const Input::Pointer&) const { hasCapture(captureGranted()); return captureGranted(); }
         void ReleasePointerCapture(const Input::Pointer&) const { hasCapture(false); }

         // Defined below, once MenuFlyout is complete.
         void               ContextFlyout(const Controls::MenuFlyout& flyout) const;
         Controls::MenuFlyout ContextFlyout() const;
   };

   class FrameworkElement : public UIElement
   {
      public:
         AYZIT_FAKE_CLASS(FrameworkElement, UIElement)
         AYZIT_FAKE_PROPERTY_OR(double, Width, std::numeric_limits<double>::quiet_NaN())
         AYZIT_FAKE_PROPERTY_OR(double, Height, std::numeric_limits<double>::quiet_NaN())
         AYZIT_FAKE_PROPERTY(double, MinWidth)
         AYZIT_FAKE_PROPERTY(double, MaxWidth)
         AYZIT_FAKE_PROPERTY(double, ActualWidth)
         AYZIT_FAKE_PROPERTY(double, ActualHeight)
         AYZIT_FAKE_PROPERTY(Xaml::HorizontalAlignment, HorizontalAlignment)
         AYZIT_FAKE_PROPERTY(Xaml::VerticalAlignment, VerticalAlignment)
         AYZIT_FAKE_PROPERTY(Xaml::Style, Style)
         AYZIT_FAKE_PROPERTY(ElementTheme, RequestedTheme)
         AYZIT_FAKE_EVENT(SizeChanged, Inspectable, SizeChangedEventArgs)

         // What a layout pass does: new actual size, then the event.
         void layout(double width, double height) const
         {
            ActualWidth(width);
            ActualHeight(height);
            raiseSizeChanged(nullptr, SizeChangedEventArgs {});
         }
   };
}

namespace winrt::Microsoft::UI::Xaml::Shapes
{
   class Rectangle : public FrameworkElement
   {
      public:
         AYZIT_FAKE_CLASS(Rectangle, FrameworkElement)
         AYZIT_FAKE_PROPERTY(double, RadiusX)
         AYZIT_FAKE_PROPERTY(double, RadiusY)
         AYZIT_FAKE_PROPERTY(double, StrokeThickness)
         AYZIT_FAKE_PROPERTY(Media::Brush, Stroke)
         AYZIT_FAKE_PROPERTY(Media::Brush, Fill)
   };
}

namespace winrt::Microsoft::UI::Xaml::Controls
{
   enum class Orientation { Vertical, Horizontal };

   class Panel : public FrameworkElement
   {
      public:
         AYZIT_FAKE_CLASS(Panel, FrameworkElement)
         AYZIT_FAKE_PROPERTY(Media::Brush, Background)
         AYZIT_FAKE_LIST(UIElement, Children)
   };

   class StackPanel : public Panel
   {
      public:
         AYZIT_FAKE_CLASS(StackPanel, Panel)
         AYZIT_FAKE_PROPERTY(Controls::Orientation, Orientation)
         AYZIT_FAKE_PROPERTY(double, Spacing)
   };

   class Canvas : public Panel
   {
      public:
         AYZIT_FAKE_CLASS(Canvas, Panel)
         static void   SetLeft(const UIElement& element, double value) { element.set("Canvas.Left", value); }
         static void   SetTop(const UIElement& element, double value) { element.set("Canvas.Top", value); }
         static double GetLeft(const UIElement& element) { return element.get<double>("Canvas.Left"); }
         static double GetTop(const UIElement& element) { return element.get<double>("Canvas.Top"); }
   };

   class ColumnDefinition : public DependencyObject
   {
      public:
         AYZIT_FAKE_CLASS(ColumnDefinition, DependencyObject)
         AYZIT_FAKE_PROPERTY(GridLength, Width)
   };

   class Grid : public Panel
   {
      public:
         AYZIT_FAKE_CLASS(Grid, Panel)
         AYZIT_FAKE_LIST(ColumnDefinition, ColumnDefinitions)
         static void SetColumn(const FrameworkElement& element, std::int32_t column) { element.set("Grid.Column", column); }
   };

   class Border : public FrameworkElement
   {
      public:
         AYZIT_FAKE_CLASS(Border, FrameworkElement)
         AYZIT_FAKE_PROPERTY(Xaml::CornerRadius, CornerRadius)
         AYZIT_FAKE_PROPERTY(Thickness, BorderThickness)
         AYZIT_FAKE_PROPERTY(Media::Brush, Background)
         AYZIT_FAKE_PROPERTY(Media::Brush, BorderBrush)
         AYZIT_FAKE_PROPERTY(UIElement, Child)
   };

   class TextBlock : public FrameworkElement
   {
      public:
         AYZIT_FAKE_CLASS(TextBlock, FrameworkElement)
         AYZIT_FAKE_PROPERTY(winrt::hstring, Text)
         AYZIT_FAKE_PROPERTY(double, FontSize)
         AYZIT_FAKE_PROPERTY(std::int32_t, CharacterSpacing)
         AYZIT_FAKE_PROPERTY(Media::FontFamily, FontFamily)
         AYZIT_FAKE_PROPERTY(Media::Brush, Foreground)
         AYZIT_FAKE_PROPERTY(Xaml::TextWrapping, TextWrapping)
         AYZIT_FAKE_PROPERTY(Xaml::TextAlignment, TextAlignment)
   };

   class Image : public FrameworkElement
   {
      public:
         AYZIT_FAKE_CLASS(Image, FrameworkElement)
         AYZIT_FAKE_PROPERTY(Media::ImageSource, Source)
         AYZIT_FAKE_PROPERTY(Media::Stretch, Stretch)
   };

   class FontIcon : public FrameworkElement
   {
      public:
         AYZIT_FAKE_CLASS(FontIcon, FrameworkElement)
         AYZIT_FAKE_PROPERTY(winrt::hstring, Glyph)
         AYZIT_FAKE_PROPERTY(double, FontSize)
         AYZIT_FAKE_PROPERTY(Media::FontFamily, FontFamily)
         AYZIT_FAKE_PROPERTY(Media::Brush, Foreground)
   };

   class Control : public FrameworkElement
   {
      public:
         AYZIT_FAKE_CLASS(Control, FrameworkElement)
         AYZIT_FAKE_PROPERTY_OR(bool, IsEnabled, true)
   };

   class ToggleSwitch : public Control
   {
      public:
         AYZIT_FAKE_CLASS(ToggleSwitch, Control)
         AYZIT_FAKE_PROPERTY(bool, IsOn)
         AYZIT_FAKE_PROPERTY(Inspectable, OnContent)
         AYZIT_FAKE_PROPERTY(Inspectable, OffContent)
   };

   class ComboBoxItem : public Control
   {
      public:
         AYZIT_FAKE_CLASS(ComboBoxItem, Control)
         AYZIT_FAKE_PROPERTY(Inspectable, Content)
   };

   class ComboBox : public Control
   {
      public:
         AYZIT_FAKE_CLASS(ComboBox, Control)
         AYZIT_FAKE_LIST(ComboBoxItem, Items)
         AYZIT_FAKE_PROPERTY_OR(std::int32_t, SelectedIndex, -1)
   };

   // ---------------------------------------------------------------------------------------
   // Menus
   // ---------------------------------------------------------------------------------------

   class MenuFlyoutItemBase : public Control { public: AYZIT_FAKE_CLASS(MenuFlyoutItemBase, Control) };
   class MenuFlyoutSeparator : public MenuFlyoutItemBase { public: AYZIT_FAKE_CLASS(MenuFlyoutSeparator, MenuFlyoutItemBase) };

   class MenuFlyoutItem : public MenuFlyoutItemBase
   {
      public:
         AYZIT_FAKE_CLASS(MenuFlyoutItem, MenuFlyoutItemBase)
         AYZIT_FAKE_PROPERTY(winrt::hstring, Text)
         AYZIT_FAKE_PROPERTY(FontIcon, Icon)
         AYZIT_FAKE_EVENT(Click, Inspectable, RoutedEventArgs)
         void click() const { raiseClick(nullptr, RoutedEventArgs {}); }
   };

   class MenuFlyoutSubItem : public MenuFlyoutItemBase
   {
      public:
         AYZIT_FAKE_CLASS(MenuFlyoutSubItem, MenuFlyoutItemBase)
         AYZIT_FAKE_LIST(MenuFlyoutItemBase, Items)
   };

   class MenuFlyout : public DependencyObject
   {
      public:
         AYZIT_FAKE_CLASS(MenuFlyout, DependencyObject)
         AYZIT_FAKE_LIST(MenuFlyoutItemBase, Items)
   };

   struct ToolTipService
   {
      static void        SetToolTip(const DependencyObject& element, const Inspectable& tip) { element.set("ToolTip", tip); }
      static Inspectable GetToolTip(const DependencyObject& element) { return element.get<Inspectable>("ToolTip"); }
   };
}

namespace winrt::Microsoft::UI::Xaml::Controls::Primitives
{
   class ButtonBase : public Control { public: AYZIT_FAKE_CLASS(ButtonBase, Control) };
   class SelectorItem : public Control { public: AYZIT_FAKE_CLASS(SelectorItem, Control) };
}

namespace winrt::Microsoft::UI::Xaml
{
   inline void UIElement::ContextFlyout(const Controls::MenuFlyout& flyout) const { set("ContextFlyout", flyout); }
   inline Controls::MenuFlyout UIElement::ContextFlyout() const { return get<Controls::MenuFlyout>("ContextFlyout"); }
}

#endif // !AYZIT_TESTS_XAML_ELEMENTS_HPP
