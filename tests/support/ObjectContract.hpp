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

#ifndef AYZIT_TESTS_OBJECT_CONTRACT_HPP
#define AYZIT_TESTS_OBJECT_CONTRACT_HPP

#include <gtest/gtest.h>

#include "framework/Core/Object/IObject.hpp"

namespace ayzit::Tests
{
   // The contract EVERY class derived from IObject has to honour: the name can change, may be
   // empty and carries Unicode, while the id stays constant for the whole lifetime.
   // Singletons are checked as well, so the original name is restored at the end.
   inline void expectObjectContract(anka::Core::Object::IObject& object)
   {
      const std::wstring  oldName {object.getName()};
      const std::uint64_t id {object.getId()};
      EXPECT_NE(0u, id);

      for (const std::wstring& name : {std::wstring {L"Yeni Ad"}, std::wstring {}, std::wstring {L"\u015E\u0130\u011F \U0001F600"}}) {
         object.setName(name);
         EXPECT_EQ(name, object.getName());
         EXPECT_EQ(id, object.getId());
      }

      object.setName(oldName);
   }
}

#endif // !AYZIT_TESTS_OBJECT_CONTRACT_HPP
