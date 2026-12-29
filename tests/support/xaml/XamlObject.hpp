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

#ifndef AYZIT_TESTS_XAML_OBJECT_HPP
#define AYZIT_TESTS_XAML_OBJECT_HPP

// The core of a tiny fake XAML: just enough of WinUI for the production GUI sources to compile
// unchanged and run without a window, a UI thread or the Windows App SDK runtime.
//
// Like the real projection, every type is a HANDLE: copies refer to the same object, nullptr
// is an empty handle, and try_as() asks for the object's real type.

#include <any>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <typeindex>
#include <type_traits>
#include <vector>

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>

namespace ayzit::Tests::Xaml
{
   using Inspectable = winrt::Windows::Foundation::IInspectable;

   // ---------------------------------------------------------------------------------------
   // Events
   // ---------------------------------------------------------------------------------------

   // A delegate. Accepts both spellings production uses: {object, &Class::method} and a lambda.
   template <typename Sender, typename Args>
   class Handler
   {
      public:
         template <typename Object, typename Method>
         Handler(Object* object, Method method) :
            m_call {[object, method](const Sender& sender, const Args& args) { (object->*method)(sender, args); }}
         {}

         template <typename Callable>
         Handler(Callable callable) :
            m_call {[callable](const Sender& sender, const Args& args) mutable { callable(sender, args); }}
         {}

         void operator()(const Sender& sender, const Args& args) const { m_call(sender, args); }

      private:
         std::function<void(const Sender&, const Args&)> m_call;
   };

   // RAII unsubscription, the counterpart of the projection's *_revoker types.
   class Revoker final
   {
      public:
         Revoker() = default;
         explicit Revoker(std::function<void()> revoke) : m_revoke {std::move(revoke)} {}
         ~Revoker() noexcept { revoke(); }

         Revoker(Revoker&& other) noexcept : m_revoke {std::exchange(other.m_revoke, nullptr)} {}

         Revoker& operator=(Revoker&& other) noexcept
         {
            if (this != &other) {
               revoke();
               m_revoke = std::exchange(other.m_revoke, nullptr);
            }
            return *this;
         }

      private:
         void revoke() noexcept
         {
            if (m_revoke)
               std::exchange(m_revoke, nullptr)();
         }

         std::function<void()> m_revoke;
   };

   template <typename Sender, typename Args>
   class Event
   {
      public:
         // The revoker holds the slots weakly, so it may outlive the element.
         Revoker subscribe(const Handler<Sender, Args>& handler)
         {
            const int token {++m_lastToken};
            m_slots->emplace(token, handler);

            return Revoker {[slots = std::weak_ptr {m_slots}, token] {
               if (const auto alive = slots.lock())
                  alive->erase(token);
            }};
         }

         void subscribeForever(const Handler<Sender, Args>& handler) { m_slots->emplace(++m_lastToken, handler); }

         // Iterates a copy: a handler may unsubscribe while it runs.
         void raise(const Sender& sender, const Args& args) const
         {
            const Slots slots {*m_slots};
            for (const auto& [token, handler] : slots)
               handler(sender, args);
         }

         std::size_t handlerCount() const { return m_slots->size(); }

      private:
         using Slots = std::map<int, Handler<Sender, Args>>;

         std::shared_ptr<Slots> m_slots {std::make_shared<Slots>()};
         int                    m_lastToken {0};
   };

   // ---------------------------------------------------------------------------------------
   // Collections
   // ---------------------------------------------------------------------------------------

   // The IVector subset production uses. Copies share the items, as the projection's do.
   template <typename Item>
   class List
   {
      public:
         void Append(const Item& item) const { m_items->push_back(item); }
         void Clear() const { m_items->clear(); }
         void RemoveAtEnd() const { m_items->pop_back(); }

         std::uint32_t Size() const { return static_cast<std::uint32_t>(m_items->size()); }
         Item          GetAt(std::uint32_t index) const { return m_items->at(index); }

         auto begin() const { return m_items->cbegin(); }
         auto end() const { return m_items->cend(); }

      private:
         std::shared_ptr<std::vector<Item>> m_items {std::make_shared<std::vector<Item>>()};
   };
}

namespace winrt::Microsoft::UI::Xaml
{
   // Base of every fake. Property values live in a name -> value bag, which keeps each derived
   // class down to a list of its properties.
   class DependencyObject
   {
      public:
         DependencyObject() : m_node {std::make_shared<Node>()} {}
         DependencyObject(std::nullptr_t) noexcept {}

         explicit operator bool() const noexcept { return m_node != nullptr; }
         friend bool operator==(const DependencyObject& a, const DependencyObject& b) { return a.m_node == b.m_node; }

         template <typename Type>
         Type try_as() const
         {
            Type typed {nullptr};
            if (std::is_same_v<Type, DependencyObject> || (m_node && m_node->types.contains(typeid(Type))))
               typed.m_node = m_node;
            return typed;
         }

         template <typename Type>
         Type as() const
         {
            const Type typed {try_as<Type>()};
            return typed ? typed : throw winrt::hresult_no_interface {};
         }

         // The value of a property; its type's empty value while it was never set.
         template <typename Value>
         Value get(const std::string& name) const
         {
            const auto found = m_node->values.find(name);
            return found == m_node->values.end() ? empty<Value>() : std::any_cast<Value>(found->second);
         }

         template <typename Value>
         void set(const std::string& name, const Value& value) const { m_node->values[name] = value; }

         bool isSet(const std::string& name) const { return m_node->values.contains(name); }

         // The value of a property, created on first use (collections, events).
         template <typename Value>
         Value& obtain(const std::string& name) const
         {
            std::any& slot {m_node->values[name]};
            if (!slot.has_value())
               slot = Value {};
            return *std::any_cast<Value>(&slot);
         }

      protected:
         template <typename Type>
         void addType() const { m_node->types.insert(typeid(Type)); }

      private:
         struct Node
         {
            std::set<std::type_index>       types;
            std::map<std::string, std::any> values;
         };

         template <typename Value>
         static Value empty()
         {
            if constexpr (std::is_constructible_v<Value, std::nullptr_t>)
               return Value(nullptr);
            else
               return Value {};
         }

         std::shared_ptr<Node> m_node;
   };
}

// Generators for the repetitive members. Macros because a property's NAME is part of its
// signature, which no template can produce.

#define AYZIT_FAKE_CLASS(Class, Base)                                                         \
   Class() { this->template addType<Class>(); }                                               \
   Class(std::nullptr_t) noexcept : Base {nullptr} {}

#define AYZIT_FAKE_PROPERTY_OR(Type, Name, fallback)                                          \
   Type Name() const { return this->isSet(#Name) ? this->template get<Type>(#Name) : Type(fallback); } \
   void Name(const Type& value) const { this->template set<Type>(#Name, value); }

#define AYZIT_FAKE_PROPERTY(Type, Name)                                                       \
   Type Name() const { return this->template get<Type>(#Name); }                              \
   void Name(const Type& value) const { this->template set<Type>(#Name, value); }

#define AYZIT_FAKE_LIST(Item, Name)                                                           \
   ayzit::Tests::Xaml::List<Item> Name() const { return this->template obtain<ayzit::Tests::Xaml::List<Item>>(#Name); }

#define AYZIT_FAKE_EVENT(Name, Sender, Args)                                                  \
   using Name##_revoker = ayzit::Tests::Xaml::Revoker;                                        \
   using Name##_event   = ayzit::Tests::Xaml::Event<Sender, Args>;                            \
   Name##_revoker Name(winrt::auto_revoke_t, const ayzit::Tests::Xaml::Handler<Sender, Args>& handler) const \
   {                                                                                          \
      return this->template obtain<Name##_event>(#Name).subscribe(handler);                   \
   }                                                                                          \
   void Name(const ayzit::Tests::Xaml::Handler<Sender, Args>& handler) const                  \
   {                                                                                          \
      this->template obtain<Name##_event>(#Name).subscribeForever(handler);                   \
   }                                                                                          \
   void raise##Name(const Sender& sender, const Args& args) const                             \
   {                                                                                          \
      this->template obtain<Name##_event>(#Name).raise(sender, args);                         \
   }                                                                                          \
   std::size_t Name##Handlers() const { return this->template obtain<Name##_event>(#Name).handlerCount(); }

#endif // !AYZIT_TESTS_XAML_OBJECT_HPP
