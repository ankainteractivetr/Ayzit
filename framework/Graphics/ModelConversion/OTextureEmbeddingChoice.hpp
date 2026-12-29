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

#ifndef ANKA_GRAPHICS_MODELCONVERSION_OTEXTUREEMBEDDINGCHOICE_HPP
#define ANKA_GRAPHICS_MODELCONVERSION_OTEXTUREEMBEDDINGCHOICE_HPP

#include "ModelConversionRequest.hpp"

namespace anka::Graphics::ModelConversion
{
   // The state behind an "embed textures" switch (a Presentation Model: the view shows it and
   // reports clicks, every rule lives here, free of any UI type).
   //
   // Two things decide what the switch shows: what the user WANTS and what the selected format
   // ALLOWS. They are kept apart, so passing through a format that forces the answer neither
   // changes the user's wish nor lets a forced value be saved as one.
   class OTextureEmbeddingChoice final
   {
      public:

         explicit OTextureEmbeddingChoice(bool preferred = true);

         // The selected format's rule. Until the first call nothing can be chosen.
         void setFormat(TextureEmbedding embedding);

         // The user flipped the switch. Ignored while the format leaves no choice.
         void choose(bool embed);

         // Whether the switch reacts to the user.
         bool isEditable(void) const;

         // What the switch shows, which is also what the conversion will do.
         bool isEmbedding(void) const;

         // The user's own wish, the value worth remembering.
         bool preferred(void) const;

      private:

         TextureEmbedding m_format {TextureEmbedding::Never};
         bool             m_preferred;
   };
}

#endif // ANKA_GRAPHICS_MODELCONVERSION_OTEXTUREEMBEDDINGCHOICE_HPP
