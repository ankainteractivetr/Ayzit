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

#ifndef ANKA_GRAPHICS_MODELCONVERSION_OMODELCONVERTER_HPP
#define ANKA_GRAPHICS_MODELCONVERSION_OMODELCONVERTER_HPP

#include "IModelConverter.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace anka::Graphics::ModelConversion
{
   /*
   *
   * Concrete Model Converter Class
   *
   */
   class OModelConverter final : public IModelConverter
   {
      public:

         // Singleton — one stateless service per process, matching the framework's
         // other graphics services (OModelFileReader, OImageConverter, ...).
         static OModelConverter& getInstance();

         OModelConverter(const OModelConverter& converter) = delete;
         OModelConverter(OModelConverter&& converter) noexcept = delete;

         ~OModelConverter() noexcept override;

         OModelConverter& operator=(const OModelConverter& converter) = delete;
         OModelConverter& operator=(OModelConverter&& converter) noexcept = delete;

         //
         // IObject overrides
         //

         const std::wstring& getName(void) const override;
         void                setName(const std::wstring& name) override;

         std::uint64_t getId(void) const override;

         //
         // IModelConverter overrides
         //

         ModelConversionResult convert(const ModelConversionRequest& request) const override;

         std::vector<WritableModelFormat> writableFormats(void) const override;

      private:

         // Singleton COTOR
         OModelConverter();

         struct Impl;
         std::unique_ptr<Impl> m_pImpl;
   };
}

#endif // ANKA_GRAPHICS_MODELCONVERSION_OMODELCONVERTER_HPP
