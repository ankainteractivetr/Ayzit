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
#include "OModelConverter.hpp"
#include "OAssimpModelExporter.hpp"
#include "framework/Core/Object/ObjectIdentity.hpp"

#include <algorithm>
#include <cstdint>
#include <cwctype>
#include <filesystem>
#include <memory>
#include <string>
#include <system_error>
#include <unordered_set>
#include <vector>

using namespace anka::Graphics::ModelConversion;
using namespace anka::Core::Object;


// -----------------------------------------------------------------------------
// Local helpers — pure request -> path arithmetic, no I/O.
// -----------------------------------------------------------------------------
namespace
{
   std::wstring stripLeadingDot(const std::wstring& extension)
   {
      return (!extension.empty() && extension.front() == L'.') ? extension.substr(1) : extension;
   }

   // Compose outputDirectory / (outputName + "." + extension) with std::filesystem,
   // so separators and edge cases are handled by the standard library, not by hand.
   std::wstring composeOutputPath(const std::wstring& directory,
                                  const std::wstring& name,
                                  const std::wstring& extension)
   {
      std::filesystem::path path {directory};
      path /= name + L"." + stripLeadingDot(extension);
      return path.wstring();
   }

   bool requestIsComplete(const ModelConversionRequest& request)
   {
      return !request.sourcePath.empty()
          && !request.outputDirectory.empty()
          && !request.outputName.empty()
          && !request.formatId.empty();
   }

   std::wstring lowered(std::wstring text)
   {
      std::transform(text.begin(), text.end(), text.begin(),
                     [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
      return text;
   }

   // A normalized, lower-cased path key for identity comparison. weakly_canonical
   // resolves '.'/'..' without requiring the target to exist; if it errors we fall
   // back to a lexical normalize. Windows paths are case-insensitive, hence lowered.
   std::wstring canonicalKey(const std::wstring& path)
   {
      std::error_code ec;
      const std::filesystem::path resolved {std::filesystem::weakly_canonical(path, ec)};
      return lowered((ec ? std::filesystem::path {path}.lexically_normal() : resolved).wstring());
   }

   bool sameFile(const std::wstring& a, const std::wstring& b)
   {
      return !a.empty() && !b.empty() && canonicalKey(a) == canonicalKey(b);
   }
}


// -----------------------------------------------------------------------------
// OModelConverter::Impl Definition
// -----------------------------------------------------------------------------
struct OModelConverter::Impl
{
   ObjectIdentity m_identity {L"ModelConverterObject"};

   // The export chain, in priority order. Assimp covers every format the UI
   // offers today; a faster special-case writer would slot in here as an extra
   // strategy — convert() below never changes (Open/Closed).
   std::vector<std::unique_ptr<IModelExporter>> m_exporters;

   Impl()
   {
      m_exporters.push_back(std::make_unique<OAssimpModelExporter>());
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
   // IModelConverter implementation
   //

   // The dot-less extension the chain would give 'formatId', or empty when no
   // backend in the chain writes that format.
   std::wstring extensionFor(const std::wstring& formatId) const
   {
      for (const auto& exporter : m_exporters)
         for (const auto& format : exporter->exportableFormats())
            if (format.formatId == formatId)
               return format.extension;

      return {};
   }

   // Try each backend in turn; succeed at the first that writes the file.
   bool runExport(const ModelExportJob& job) const
   {
      for (const auto& exporter : m_exporters) {
         if (exporter->exportModel(job))
            return true;
      }
      return false;
   }

   // Never overwrite the source asset: if the requested output would resolve to the
   // source file itself (convert-in-place to the same format/name/folder), append a
   // suffix so a new file is written instead of destroying the original.
   std::wstring safeOutputPath(const ModelConversionRequest& request, const std::wstring& extension) const
   {
      const std::wstring path {composeOutputPath(request.outputDirectory, request.outputName, extension)};
      if (!sameFile(path, request.sourcePath))
         return path;

      return composeOutputPath(request.outputDirectory, request.outputName + L"_converted", extension);
   }

   // Resolve the request's target extension, compose a non-destructive output path,
   // then hand a job to the chain; an unknown/empty format or incomplete request
   // fails fast.
   ModelConversionResult convert(const ModelConversionRequest& request) const
   {
      const std::wstring extension = requestIsComplete(request) ? extensionFor(request.formatId)
                                                                : std::wstring{};
      if (extension.empty())
         return {};

      const std::wstring outputPath = safeOutputPath(request, extension);
      const bool written = runExport({request.sourcePath, outputPath, request.formatId, request.embedTextures});

      return {written, written ? outputPath : std::wstring{}};
   }

   // Every writable format across the chain, with each Assimp id kept once
   // (extensions are not unique — fbx/fbxa both write .fbx, gltf2/gltf both .gltf).
   std::vector<WritableModelFormat> writableFormats(void) const
   {
      std::unordered_set<std::wstring> seen;
      std::vector<WritableModelFormat> formats;

      for (const auto& exporter : m_exporters)
         for (const auto& format : exporter->exportableFormats())
            if (seen.insert(format.formatId).second)
               formats.push_back(format);

      return formats;
   }
};

// -----------------------------------------------------------------------------
// OModelConverter Implementation
// -----------------------------------------------------------------------------
OModelConverter::OModelConverter() :
   m_pImpl {std::make_unique<Impl>()}
{}
// -----------------------------------------------------------------------------
OModelConverter::~OModelConverter() noexcept = default;
// -----------------------------------------------------------------------------
OModelConverter& OModelConverter::getInstance()
{
   static OModelConverter s_instance;
   return s_instance;
}
// -----------------------------------------------------------------------------
const std::wstring& OModelConverter::getName(void) const
{
   return m_pImpl->getObjectName();
}
// -----------------------------------------------------------------------------
void OModelConverter::setName(const std::wstring& name)
{
   m_pImpl->setObjectName(name);
}
// -----------------------------------------------------------------------------
std::uint64_t OModelConverter::getId(void) const
{
   return m_pImpl->getObjectId();
}
// -----------------------------------------------------------------------------
ModelConversionResult OModelConverter::convert(const ModelConversionRequest& request) const
{
   return m_pImpl->convert(request);
}
// -----------------------------------------------------------------------------
std::vector<WritableModelFormat> OModelConverter::writableFormats(void) const
{
   return m_pImpl->writableFormats();
}
// -----------------------------------------------------------------------------
