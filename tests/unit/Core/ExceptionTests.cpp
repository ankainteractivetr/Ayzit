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

#include "framework/Core/Error/Exception/OException.hpp"
#include "framework/Core/Error/ExceptionHandler/OExceptionHandler.hpp"
#include "support/ObjectContract.hpp"

#include <type_traits>

using anka::Core::Error::Exception::IException;
using anka::Core::Error::Exception::OException;
using anka::Core::Error::ExceptionHandler::OExceptionHandler;

TEST(OExceptionTest, DefaultIsEmpty)
{
   const OException exception;

   EXPECT_TRUE(exception.getName().empty());
   EXPECT_TRUE(exception.getErrorMessage().empty());
   EXPECT_FALSE(static_cast<bool>(exception.getRecoveryFunction()));
}

TEST(OExceptionTest, KeepsConstructorArguments)
{
   int              calls {0};
   const OException exception {L"dosya", L"acilamadi", [&calls] { ++calls; }};

   EXPECT_EQ(L"dosya", exception.getName());
   EXPECT_EQ(L"acilamadi", exception.getErrorMessage());

   exception.getRecoveryFunction()();
   EXPECT_EQ(1, calls);
}

// The recovery function is only STORED; construction or assignment must not run it.
TEST(OExceptionTest, NeverRunsTheRecoveryByItself)
{
   int calls {0};
   {
      OException exception {L"a", L"b", [&calls] { ++calls; }};
      exception.setRecoveryFunction([&calls] { ++calls; });
   }

   EXPECT_EQ(0, calls);
}

TEST(OExceptionTest, MessageCanBeReplacedAndCleared)
{
   OException exception {L"a", L"ilk", {}};

   exception.setErrorMessage(L"ikinci \u015F");
   EXPECT_EQ(L"ikinci \u015F", exception.getErrorMessage());

   exception.setErrorMessage(L"");
   EXPECT_TRUE(exception.getErrorMessage().empty());
}

TEST(OExceptionTest, RecoveryCanBeReplacedAndDetached)
{
   int        first {0};
   int        second {0};
   OException exception {L"a", L"b", [&first] { ++first; }};

   exception.setRecoveryFunction([&second] { ++second; });
   exception.getRecoveryFunction()();
   EXPECT_EQ(0, first);
   EXPECT_EQ(1, second);

   exception.setRecoveryFunction({});
   EXPECT_FALSE(static_cast<bool>(exception.getRecoveryFunction()));
}

// Resources captured by the function must be released with the exception (no leak).
TEST(OExceptionTest, ReleasesCapturedStateOnDestruction)
{
   const auto resource = std::make_shared<int>(7);
   {
      const OException exception {L"a", L"b", [resource] {}};
      EXPECT_GT(resource.use_count(), 1);
   }

   EXPECT_EQ(1, resource.use_count());
}

TEST(OExceptionTest, RecoveryMayThrowThroughToTheCaller)
{
   const OException exception {L"a", L"b", [] { throw std::runtime_error {"kurtarilamadi"}; }};

   EXPECT_THROW(exception.getRecoveryFunction()(), std::runtime_error);
}

TEST(OExceptionTest, HonoursTheObjectContract)
{
   static_assert(!std::is_copy_constructible_v<OException>);
   static_assert(!std::is_move_constructible_v<OException>);

   OException exception;
   ayzit::Tests::expectObjectContract(exception);
}

// ---------------------------------------------------------------------------------------

TEST(OExceptionHandlerTest, IsASingleton)
{
   static_assert(!std::is_default_constructible_v<OExceptionHandler>);
   static_assert(!std::is_copy_constructible_v<OExceptionHandler>);

   EXPECT_EQ(&OExceptionHandler::getInstance(), &OExceptionHandler::getInstance());
}

TEST(OExceptionHandlerTest, HonoursTheObjectContract)
{
   EXPECT_EQ(L"ExceptionHandlerObject", OExceptionHandler::getInstance().getName());
   ayzit::Tests::expectObjectContract(OExceptionHandler::getInstance());
}

// The handler is still a stub (everything counts as handled); it must at least never crash.
TEST(OExceptionHandlerTest, AcceptsEveryKindOfException)
{
   const OExceptionHandler& handler {OExceptionHandler::getInstance()};

   EXPECT_TRUE(handler.handleException(std::runtime_error {"x"}));
   EXPECT_TRUE(handler.handleException(std::exception {}));
   EXPECT_TRUE(handler.handleException(std::make_shared<OException>()));
   EXPECT_TRUE(handler.handleException(std::shared_ptr<IException> {}));
}
