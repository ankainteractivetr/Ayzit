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

#ifndef AYZIT_TESTS_XAML_DIALOG_HPP
#define AYZIT_TESTS_XAML_DIALOG_HPP

// Fake ContentDialog, Application resources and dispatcher queue. A test plays the user: it
// fetches the dialog on screen and closes it with the button of its choice.

#include "XamlElements.hpp"

#include <coroutine>
#include <deque>

namespace winrt::Microsoft::UI::Xaml::Controls
{
   enum class ContentDialogResult : std::int32_t { None, Primary, Secondary };
   enum class ContentDialogButton { None, Primary, Secondary, Close };
}

// What the projection generates for a WinRT enum, so IAsyncOperation can carry the fake one.
namespace winrt::impl
{
   template <> struct category<Microsoft::UI::Xaml::Controls::ContentDialogResult> { using type = enum_category; };
   template <> inline constexpr auto& name_v<Microsoft::UI::Xaml::Controls::ContentDialogResult> = L"Microsoft.UI.Xaml.Controls.ContentDialogResult";
}

namespace winrt::Microsoft::UI::Dispatching
{
   // Work posted to the UI thread waits here until the test lets the "message loop" turn.
   class DispatcherQueue
   {
      public:
         static void post(std::coroutine_handle<> work) { pending().push_back(work); }

         static std::size_t pendingCount() { return pending().size(); }

         static void runPending()
         {
            while (!pending().empty()) {
               const std::coroutine_handle<> work {pending().front()};
               pending().pop_front();
               work.resume();
            }
         }

      private:
         static std::deque<std::coroutine_handle<>>& pending()
         {
            static std::deque<std::coroutine_handle<>> s_pending;
            return s_pending;
         }
   };
}

namespace winrt::Microsoft::UI::Xaml
{
   class ResourceDictionary : public DependencyObject
   {
      public:
         AYZIT_FAKE_CLASS(ResourceDictionary, DependencyObject)

         void             Insert(const Inspectable& key, const DependencyObject& value) const { entries()[nameOf(key)] = value; }
         bool             HasKey(const Inspectable& key) const { return entries().contains(nameOf(key)); }
         DependencyObject Lookup(const Inspectable& key) const { return entries().at(nameOf(key)); }

         std::map<std::wstring, DependencyObject>& entries() const { return obtain<std::map<std::wstring, DependencyObject>>("Entries"); }

      private:
         static std::wstring nameOf(const Inspectable& key) { return std::wstring {winrt::unbox_value<winrt::hstring>(key)}; }
   };

   class Application : public DependencyObject
   {
      public:
         AYZIT_FAKE_CLASS(Application, DependencyObject)
         AYZIT_FAKE_PROPERTY(ResourceDictionary, Resources)

         static Application Current()
         {
            static const Application s_current {makeCurrent()};
            return s_current;
         }

      private:
         static Application makeCurrent()
         {
            Application application;
            application.Resources(ResourceDictionary {});
            return application;
         }
   };
}

namespace winrt::Microsoft::UI::Xaml::Controls
{
   class ContentDialogButtonClickEventArgs : public DependencyObject
   {
      public:
         AYZIT_FAKE_CLASS(ContentDialogButtonClickEventArgs, DependencyObject)
         AYZIT_FAKE_PROPERTY(bool, Cancel)
   };

   class ContentDialog : public Control
   {
      public:
         ContentDialog() { addType<ContentDialog>(); Resources(ResourceDictionary {}); }
         ContentDialog(std::nullptr_t) noexcept : Control {nullptr} {}

         AYZIT_FAKE_PROPERTY(DependencyObject, Title)
         AYZIT_FAKE_PROPERTY(DependencyObject, Content)
         AYZIT_FAKE_PROPERTY(winrt::hstring, PrimaryButtonText)
         AYZIT_FAKE_PROPERTY(winrt::hstring, SecondaryButtonText)
         AYZIT_FAKE_PROPERTY(winrt::hstring, CloseButtonText)
         AYZIT_FAKE_PROPERTY(ContentDialogButton, DefaultButton)
         AYZIT_FAKE_PROPERTY(ResourceDictionary, Resources)
         AYZIT_FAKE_EVENT(SecondaryButtonClick, ContentDialog, ContentDialogButtonClickEventArgs)

         UI::Dispatching::DispatcherQueue DispatcherQueue() const { return {}; }

         // Like WinUI, refuses a second dialog while one is open.
         Windows::Foundation::IAsyncOperation<ContentDialogResult> ShowAsync() const
         {
            if (current())
               throw winrt::hresult_error {E_FAIL, L"Only a single ContentDialog can be open at any time."};

            current() = *this;
            return wait(std::make_shared<Session>(), *this);
         }

         void Hide() const { close(ContentDialogResult::None); }

         //
         // The test's side
         //

         // The dialog on screen; an empty handle when there is none.
         static ContentDialog& current()
         {
            static ContentDialog s_current {nullptr};
            return s_current;
         }

         void close(ContentDialogResult result) const
         {
            const auto session = get<std::shared_ptr<Session>>("Session");
            if (!session || session->closed)
               return;

            current()       = nullptr;
            session->closed = true;
            session->result = result;
            session->waiting.resume();
         }

      private:
         // One stay on screen, awaited by ShowAsync until close() ends it.
         struct Session
         {
            bool                    closed {false};
            ContentDialogResult     result {ContentDialogResult::None};
            std::coroutine_handle<> waiting;

            bool await_ready() const noexcept { return closed; }
            void await_suspend(std::coroutine_handle<> handle) noexcept { waiting = handle; }
            void await_resume() const noexcept {}
         };

         static Windows::Foundation::IAsyncOperation<ContentDialogResult> wait(std::shared_ptr<Session> session, ContentDialog dialog)
         {
            dialog.set("Session", session);
            co_await *session;
            co_return session->result;
         }
   };
}

#endif // !AYZIT_TESTS_XAML_DIALOG_HPP
