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

#include "framework/Core/Object/OObject.hpp"
#include "framework/Core/Object/ObjectIdentity.hpp"

#include <set>
#include <thread>
#include <type_traits>

using namespace anka::Core::Object;

// The identity rules live in ObjectIdentity; OObject merely exposes them. Both types carry
// the same contract, hence the type-parameterised tests (TYPED_TEST).

namespace
{
   const std::wstring& nameOf(const ObjectIdentity& identity) { return identity.name(); }
   const std::wstring& nameOf(const OObject& object)          { return object.getName(); }

   std::uint64_t idOf(const ObjectIdentity& identity) { return identity.id(); }
   std::uint64_t idOf(const OObject& object)          { return object.getId(); }

   template <typename T>
   class IdentityContract : public testing::Test
   {};

   using IdentityTypes = testing::Types<ObjectIdentity, OObject>;
   TYPED_TEST_CASE(IdentityContract, IdentityTypes);
}

// ---------------------------------------------------------------------------------------

TYPED_TEST(IdentityContract, DefaultConstructedHasEmptyNameAndNonZeroId)
{
   const TypeParam object;

   EXPECT_TRUE(nameOf(object).empty());
   EXPECT_NE(0u, idOf(object));
}

TYPED_TEST(IdentityContract, ConsecutiveObjectsGetIncreasingIds)
{
   const TypeParam first;
   const TypeParam second;

   EXPECT_LT(idOf(first), idOf(second));
}

// An equal name does not make two objects the same object: the id defines identity.
TYPED_TEST(IdentityContract, SameNameStillMeansDifferentIds)
{
   const TypeParam first {L"ayni"};
   const TypeParam second {L"ayni"};

   EXPECT_EQ(nameOf(first), nameOf(second));
   EXPECT_NE(idOf(first), idOf(second));
}

// A copy is a NEW object: it takes the name but not the id.
TYPED_TEST(IdentityContract, CopyConstructionKeepsNameButTakesFreshId)
{
   const TypeParam original {L"asil"};
   const TypeParam copy {original};

   EXPECT_EQ(L"asil", nameOf(copy));
   EXPECT_NE(idOf(original), idOf(copy));
}

// A move relocates the SAME object: both the name and the id travel.
TYPED_TEST(IdentityContract, MoveConstructionCarriesNameAndId)
{
   TypeParam           original {L"tasinan"};
   const std::uint64_t id {idOf(original)};

   const TypeParam moved {std::move(original)};

   EXPECT_EQ(L"tasinan", nameOf(moved));
   EXPECT_EQ(id, idOf(moved));
}

TYPED_TEST(IdentityContract, CopyAssignmentTakesFreshId)
{
   const TypeParam     source {L"kaynak"};
   TypeParam           target {L"hedef"};
   const std::uint64_t oldId {idOf(target)};

   target = source;

   EXPECT_EQ(L"kaynak", nameOf(target));
   EXPECT_NE(oldId, idOf(target));
   EXPECT_NE(idOf(source), idOf(target));
}

TYPED_TEST(IdentityContract, MoveAssignmentCarriesNameAndId)
{
   TypeParam           source {L"kaynak"};
   TypeParam           target {L"hedef"};
   const std::uint64_t sourceId {idOf(source)};

   target = std::move(source);

   EXPECT_EQ(L"kaynak", nameOf(target));
   EXPECT_EQ(sourceId, idOf(target));
}

// Self-assignment must not change anything visible. It goes through a reference so that the
// compiler does not warn about it.
TYPED_TEST(IdentityContract, SelfCopyAssignmentChangesNothing)
{
   TypeParam           object {L"kendi"};
   const std::uint64_t id {idOf(object)};
   const TypeParam&    alias {object};

   object = alias;

   EXPECT_EQ(L"kendi", nameOf(object));
   EXPECT_EQ(id, idOf(object));
}

TYPED_TEST(IdentityContract, SelfMoveAssignmentChangesNothing)
{
   TypeParam           object {L"kendi"};
   const std::uint64_t id {idOf(object)};
   TypeParam&          alias {object};

   object = std::move(alias);

   EXPECT_EQ(L"kendi", nameOf(object));
   EXPECT_EQ(id, idOf(object));
}

TYPED_TEST(IdentityContract, RenamingKeepsTheId)
{
   TypeParam           object {L"eski"};
   const std::uint64_t id {idOf(object)};

   object.setName(L"yeni");

   EXPECT_EQ(L"yeni", nameOf(object));
   EXPECT_EQ(id, idOf(object));
}

// Renaming with a reference to its own name (aliasing) must not corrupt the text.
TYPED_TEST(IdentityContract, RenamingWithOwnNameReferenceIsSafe)
{
   TypeParam object {L"takma ad"};

   object.setName(nameOf(object));

   EXPECT_EQ(L"takma ad", nameOf(object));
}

TYPED_TEST(IdentityContract, NamesMayBeEmptyUnicodeOrContainNulls)
{
   using namespace std::string_literals;
   TypeParam object {L"dolu"};

   for (const std::wstring& name : {L""s, L"Ay\u0131z\u0131t \U0001F600"s, L"a\0b"s, std::wstring(100'000, L'x')}) {
      object.setName(name);
      EXPECT_EQ(name, nameOf(object));
   }
}

// ---------------------------------------------------------------------------------------

// A growing std::vector moves its elements only when the move is noexcept; otherwise it
// copies them and the ids would change silently. So noexcept is part of the behaviour here.
TEST(ObjectIdentityTest, SurvivesVectorReallocationWithItsId)
{
   static_assert(std::is_nothrow_move_constructible_v<ObjectIdentity>);
   static_assert(std::is_nothrow_move_assignable_v<ObjectIdentity>);

   std::vector<ObjectIdentity> identities;
   const std::uint64_t         firstId {identities.emplace_back(L"ilk").id()};
   for (int i {0}; i < 100; ++i)
      identities.emplace_back();

   EXPECT_EQ(firstId, identities.front().id());
}

// All threads share the counter: a race would hand out the same id twice.
TEST(ObjectIdentityTest, IdsStayUniqueAcrossThreads)
{
   constexpr std::size_t k_threads {8};
   constexpr std::size_t k_perThread {2'000};

   std::array<std::vector<std::uint64_t>, k_threads> buckets;
   {
      std::vector<std::jthread> workers;
      for (std::vector<std::uint64_t>& bucket : buckets)
         workers.emplace_back([&bucket] { for (std::size_t i {0}; i < k_perThread; ++i) bucket.push_back(ObjectIdentity {}.id()); });
   }

   std::set<std::uint64_t> unique;
   for (const auto& bucket : buckets)
      unique.insert(bucket.begin(), bucket.end());

   EXPECT_EQ(k_threads * k_perThread, unique.size());
}

// Deleting through the interface must reach the derived destructor (Effective C++, Item 7).
TEST(OObjectTest, IsUsableAndDestructibleThroughItsInterface)
{
   static_assert(std::has_virtual_destructor_v<IObject>);
   static_assert(std::is_final_v<OObject>);

   const std::unique_ptr<IObject> object {std::make_unique<OObject>(L"arayuz")};
   object->setName(L"degisti");

   EXPECT_EQ(L"degisti", object->getName());
}
