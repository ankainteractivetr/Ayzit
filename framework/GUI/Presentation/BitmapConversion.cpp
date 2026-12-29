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
#include "BitmapConversion.hpp"

#include <robuffer.h>
#include <winrt/Windows.Storage.Streams.h>

#include <algorithm>
#include <cstdint>
#include <cstring>

using anka::Graphics::Image::DecodedImage;
using winrt::Microsoft::UI::Xaml::Media::Imaging::WriteableBitmap;


namespace
{
	// The caller keeps 'buffer' alive for as long as it uses the pointer.
	std::uint8_t* bytesOf(const auto& buffer)
	{
		const auto access = buffer.template as<::Windows::Storage::Streams::IBufferByteAccess>();
		std::uint8_t* bytes {nullptr};
		winrt::check_hresult(access->Buffer(&bytes));

		return bytes;
	}

	// Row by row: a WriteableBitmap is tightly packed (4 bytes per pixel), while the
	// decoded image may pad its rows up to its stride.
	void copyDecodedPixels(const DecodedImage& image, const WriteableBitmap& bitmap)
	{
		const std::size_t rowBytes = static_cast<std::size_t>(image.width()) * 4;
		const std::size_t copied   = (std::min)(rowBytes, static_cast<std::size_t>(image.stride()));
		const auto*       source   = static_cast<const std::uint8_t*>(image.pixels());
		const auto        buffer   = bitmap.PixelBuffer();
		std::uint8_t*     target   = bytesOf(buffer);

		for (std::size_t y = 0; y < image.height(); ++y) {
			std::memcpy(target + y * rowBytes, source + y * image.stride(), copied);
		}
		bitmap.Invalidate();
	}
}


// -----------------------------------------------------------------------------
// BitmapConversion Implementation
// -----------------------------------------------------------------------------
WriteableBitmap anka::GUI::Presentation::BitmapConversion::toWriteableBitmap(const DecodedImage& image)
{
	if (image.empty()) {
		return nullptr;
	}

	WriteableBitmap bitmap(static_cast<std::int32_t>(image.width()),
	                       static_cast<std::int32_t>(image.height()));
	copyDecodedPixels(image, bitmap);
	return bitmap;
}
// -----------------------------------------------------------------------------
