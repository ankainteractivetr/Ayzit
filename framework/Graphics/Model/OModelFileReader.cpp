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
#include "OModelFileReader.hpp"
#include "OAssimpModelDecoder.hpp"
#include "framework/Core/Object/ObjectIdentity.hpp"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <vector>

using namespace anka::Graphics::Model;
using namespace anka::Core::Object;


namespace
{
   // Add 'extension' only if the result does not already carry it, so the union
   // across backends stays free of duplicates while preserving discovery order.
   void addUnique(std::vector<std::wstring>& result, const std::wstring& extension)
   {
      if (std::find(result.begin(), result.end(), extension) == result.end())
         result.push_back(extension);
   }
}


// -----------------------------------------------------------------------------
// OModelFileReader::Impl Definition
// -----------------------------------------------------------------------------
struct OModelFileReader::Impl
{
   ObjectIdentity m_identity {L"ModelFileReaderObject"};

   // The decode chain. Assimp alone covers every mainstream format, so there is
   // one link today; a faster special-case backend would slot in here and read()
   // below would never change (Open/Closed).
   std::vector<std::unique_ptr<IModelDecoder>> m_decoders;

   Impl()
   {
      m_decoders.push_back(std::make_unique<OAssimpModelDecoder>());
   }

   //
   // IObject delegation
   //

   const std::wstring& getObjectName(void) const
   {
      return m_identity.name();
   }

   void setObjectName(const std::wstring& name)
   {
      m_identity.setName(name);
   }

   std::uint64_t getObjectId(void) const
   {
      return m_identity.id();
   }

   //
   // IModelFileReader implementation
   //

   // Walk the chain and stop at the first backend that decodes the file.
   Model read(const std::wstring& path) const
   {
      Model model;

      for (const auto& decoder : m_decoders) {
         if (decoder->decode(path, model))
            break;
      }

      return model;
   }

   std::vector<std::wstring> supportedExtensions(void) const
   {
      std::vector<std::wstring> result;

      for (const auto& decoder : m_decoders)
         for (const auto& extension : decoder->extensions())
            addUnique(result, extension);

      return result;
   }
};

// -----------------------------------------------------------------------------
// OModelFileReader Implementation
// -----------------------------------------------------------------------------
OModelFileReader::OModelFileReader() :
   m_pImpl {std::make_unique<Impl>()}
{}
// -----------------------------------------------------------------------------
OModelFileReader::~OModelFileReader() noexcept = default;
// -----------------------------------------------------------------------------
OModelFileReader& OModelFileReader::getInstance()
{
   static OModelFileReader s_instance;
   return s_instance;
}
// -----------------------------------------------------------------------------
const std::wstring& OModelFileReader::getName(void) const
{
   return m_pImpl->getObjectName();
}
// -----------------------------------------------------------------------------
void OModelFileReader::setName(const std::wstring& name)
{
   m_pImpl->setObjectName(name);
}
// -----------------------------------------------------------------------------
std::uint64_t OModelFileReader::getId(void) const
{
   return m_pImpl->getObjectId();
}
// -----------------------------------------------------------------------------
Model OModelFileReader::read(const std::wstring& path) const
{
   return m_pImpl->read(path);
}
// -----------------------------------------------------------------------------
std::vector<std::wstring> OModelFileReader::supportedExtensions(void) const
{
   return m_pImpl->supportedExtensions();
}
// -----------------------------------------------------------------------------
