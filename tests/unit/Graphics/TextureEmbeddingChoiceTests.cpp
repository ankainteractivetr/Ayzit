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

#include "framework/Graphics/ModelConversion/OTextureEmbeddingChoice.hpp"

using anka::Graphics::ModelConversion::OTextureEmbeddingChoice;
using anka::Graphics::ModelConversion::TextureEmbedding;

namespace
{
   OTextureEmbeddingChoice choiceFor(TextureEmbedding format, bool preferred)
   {
      OTextureEmbeddingChoice choice {preferred};
      choice.setFormat(format);
      return choice;
   }
}

TEST(TextureEmbeddingChoiceTest, NothingCanBeChosenBeforeAFormatIsSet)
{
   OTextureEmbeddingChoice choice;
   choice.choose(false);

   EXPECT_FALSE(choice.isEditable());
   EXPECT_FALSE(choice.isEmbedding());
   EXPECT_TRUE(choice.preferred());
}

TEST(TextureEmbeddingChoiceTest, AFormatThatMustEmbedShowsALockedOn)
{
   for (const bool preferred : {true, false}) {
      const OTextureEmbeddingChoice choice {choiceFor(TextureEmbedding::Always, preferred)};
      EXPECT_FALSE(choice.isEditable());
      EXPECT_TRUE(choice.isEmbedding());
   }
}

TEST(TextureEmbeddingChoiceTest, AFormatThatCannotEmbedShowsALockedOff)
{
   for (const bool preferred : {true, false}) {
      const OTextureEmbeddingChoice choice {choiceFor(TextureEmbedding::Never, preferred)};
      EXPECT_FALSE(choice.isEditable());
      EXPECT_FALSE(choice.isEmbedding());
   }
}

TEST(TextureEmbeddingChoiceTest, AnOptionalFormatFollowsTheUser)
{
   OTextureEmbeddingChoice choice {choiceFor(TextureEmbedding::Optional, true)};
   EXPECT_TRUE(choice.isEditable());
   EXPECT_TRUE(choice.isEmbedding());
   choice.choose(false);

   EXPECT_FALSE(choice.isEmbedding());
   EXPECT_FALSE(choice.preferred());
}

// FBX off -> GLB (forced on) -> OBJ (forced off) -> FBX: still off, and off is what gets saved.
TEST(TextureEmbeddingChoiceTest, ForcedFormatsLeaveTheWishAlone)
{
   for (const bool wish : {true, false}) {
      OTextureEmbeddingChoice choice {choiceFor(TextureEmbedding::Optional, !wish)};
      choice.choose(wish);
      for (const TextureEmbedding forced : {TextureEmbedding::Always, TextureEmbedding::Never}) {
         choice.setFormat(forced);
         choice.choose(choice.isEmbedding());   // the window reads its switch back
         EXPECT_EQ(wish, choice.preferred());
      }
      choice.setFormat(TextureEmbedding::Optional);
      EXPECT_EQ(wish, choice.isEmbedding());
   }
}
