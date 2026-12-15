//=============================================================================
//
// Adventure Game Studio (AGS)
//
// Copyright (C) 1999-2011 Chris Jones and 2011-2026 various contributors
// The full list of copyright holders can be found in the Copyright.txt
// file, which is part of this source code distribution.
//
// The AGS source code is provided under the Artistic License 2.0.
// A copy of this license can be found in the file License.txt and at
// https://opensource.org/license/artistic-2-0/
//
//=============================================================================
#include <cstring>
#include <memory>

#include "agsn_internal.h"
#include "gfx/image_file.h"
#include "util/file.h"
#include "util/path.h"
#include "util/string.h"

namespace File = AGS::Common::File;
namespace ImageFile = AGS::Common::ImageFile;
namespace Path = AGS::Common::Path;
using AGS::Common::Error;
using AGS::Common::GetDefaultMaskColor;
using AGS::Common::Palette;
using AGS::Common::PixelBuffer;
using AGS::Common::PixelFormat;
using AGS::Common::PixelFormatIndexed;
using AGS::Common::PixelFormatName;
using AGS::Common::PixelFormatToPixelBits;
using AGS::Common::String;
using AGS::Common::kPxFmt_A8R8G8B8;
using AGS::Common::kPxFmt_Indexed8;
using AGS::Common::kPxFmt_R5G5B5;
using AGS::Common::kPxFmt_R5G6B5;
using AGS::Common::kPxFmt_R8G8B8;
using AGS::Common::kPxFmt_Undefined;
using AgsNative::GuardHandle;
using AgsNative::GuardResult;
using AgsNative::GuardVoid;
using AgsNative::PaletteFromApi;
using AgsNative::PaletteToApi;
using AgsNative::PixelFormatFromApi;
using AgsNative::PixelFormatToApi;
using AgsNative::PixelsFromApi;
using AgsNative::Require;

namespace
{

// The extension of a path is one that Common's image files know; they match the extension by a part of it, and
// write a file before they look at it
void RequireImageExtension(const String &path)
{
    const String ext = Path::GetFileExtension(path).Lower();
    for (const String &known : ImageFile::GetSupportedImageExts())
    {
        if (ext == known)
            return;
    }
    throw Error(AGSN_E_UNSUPPORTED, "Unknown image file extension: '%s' (bmp, pcx and png are known).", path.GetCStr());
}

// The buffer holds height rows of row bytes, dst_stride bytes apart: dst_stride * (height - 1) + row bytes, which
// is compared by a division, since the product of a huge stride wraps
void RequireDestination(const uint8_t *dst, size_t dst_size, size_t dst_stride, size_t row, int height)
{
    Require(dst != nullptr, "No destination buffer.");
    Require(dst_stride >= row, "The destination stride is less than a row's bytes.");
    const size_t gaps = static_cast<size_t>(height - 1);
    if (dst_size < row || (gaps > 0 && (dst_size - row) / gaps < dst_stride))
        throw Error(AGSN_E_BUFFER_TOO_SMALL,
                    "The destination buffer has %zu bytes, too few for %d rows of %zu bytes, %zu bytes apart.",
                    dst_size, height, row, dst_stride);
}

// Writes a pixel of a format that is not A8R8G8B8 as the bytes B, G, R, A: the format's mask color with alpha 0, the
// other colors with 255; an indexed pixel through the palette
void PutArgb(uint8_t *px, PixelFormat format, uint32_t pixel, const Palette &palette)
{
    int r, g, b;
    switch (format)
    {
    case kPxFmt_R5G5B5: r = getr15(pixel), g = getg15(pixel), b = getb15(pixel); break;
    case kPxFmt_R5G6B5: r = getr16(pixel), g = getg16(pixel), b = getb16(pixel); break;
    case kPxFmt_R8G8B8: r = getr24(pixel), g = getg24(pixel), b = getb24(pixel); break;
    default: r = palette[pixel].r, g = palette[pixel].g, b = palette[pixel].b; break; // indexed
    }
    px[0] = static_cast<uint8_t>(b);
    px[1] = static_cast<uint8_t>(g);
    px[2] = static_cast<uint8_t>(r);
    px[3] = (pixel == static_cast<uint32_t>(GetDefaultMaskColor(format))) ? 0 : 255;
}

} // namespace

extern "C"
{
    AGSN_API agsn_image *agsn_image_load(const char *path)
    {
        return GuardHandle(
            [path]() -> agsn_image *
            {
                Require(path != nullptr, "No path.");
                const String file = path;
                RequireImageExtension(file);
                if (!File::IsFile(file))
                    throw Error(AGSN_E_IO, "The image file '%s' does not exist.", path);
                auto image = std::make_unique<agsn_image>();
                PixelFormat source_format = kPxFmt_Undefined;
                image->Pixels = ImageFile::LoadImage(file, &source_format, image->Palette.data());
                if (!image->Pixels)
                    throw Error(AGSN_E_FORMAT, "The image file '%s' cannot be read.", path);
                if (PixelFormatToApi(image->Pixels.GetFormat()) == AGSN_PXFMT_UNDEFINED)
                    throw Error(AGSN_E_UNSUPPORTED,
                                "The image file '%s' has pixels of a format the library does not give (%s).", path,
                                PixelFormatName(image->Pixels.GetFormat()).GetCStr());
                if (!PixelFormatIndexed(image->Pixels.GetFormat()))
                    image->Palette = {};
                image->SourceFormat = source_format;
                return image.release();
            });
    }

    AGSN_API agsn_image *agsn_image_create(int32_t width, int32_t height, int32_t format, const uint8_t *pixels,
                                           size_t stride, const agsn_rgba *palette, int32_t palette_count)
    {
        return GuardHandle(
            [=]() -> agsn_image *
            {
                const PixelFormat pixel_format = PixelFormatFromApi(format);
                Require(pixel_format != kPxFmt_Undefined, "Unknown pixel format.");
                Require(palette_count >= 0 && palette_count <= 256, "A palette has 0 to 256 entries.");
                Require(palette != nullptr || palette_count == 0, "No palette.");
                auto image = std::make_unique<agsn_image>();
                image->Pixels = PixelsFromApi(width, height, pixel_format, pixels, stride);
                image->SourceFormat = pixel_format;
                if (PixelFormatIndexed(pixel_format))
                {
                    // The entries that the caller does not give are transparent black, as the editor's import fills a
                    // short palette of a BMP
                    for (int32_t i = 0; i < palette_count; ++i)
                        image->Palette[i] = {palette[i].r, palette[i].g, palette[i].b, palette[i].a};
                }
                return image.release();
            });
    }

    AGSN_API void agsn_image_free(agsn_image *image)
    {
        GuardVoid([image] { delete image; });
    }

    AGSN_API int agsn_image_get_info(const agsn_image *image, agsn_image_info *info)
    {
        return GuardResult(
            [=]
            {
                Require(image != nullptr, "No image.");
                Require(info != nullptr, "No info.");
                info->width = image->Pixels.GetWidth();
                info->height = image->Pixels.GetHeight();
                info->format = PixelFormatToApi(image->Pixels.GetFormat());
                info->source_format = PixelFormatToApi(image->SourceFormat);
                info->source_bits = PixelFormatToPixelBits(image->SourceFormat);
                return AGSN_OK;
            });
    }

    AGSN_API int agsn_image_copy_pixels(const agsn_image *image, uint8_t *dst, size_t dst_size, size_t dst_stride)
    {
        return GuardResult(
            [=]
            {
                Require(image != nullptr, "No image.");
                const PixelBuffer &pixels = image->Pixels;
                const size_t row = pixels.GetStride();
                RequireDestination(dst, dst_size, dst_stride, row, pixels.GetHeight());
                for (int y = 0; y < pixels.GetHeight(); ++y)
                    std::memcpy(dst + dst_stride * y, pixels.GetLine(y), row);
                return AGSN_OK;
            });
    }

    AGSN_API int agsn_image_copy_palette(const agsn_image *image, agsn_rgba *palette256)
    {
        return GuardResult(
            [=]
            {
                Require(image != nullptr, "No image.");
                Require(palette256 != nullptr, "No palette buffer.");
                PaletteToApi(image->Palette, palette256);
                return AGSN_OK;
            });
    }

    AGSN_API int agsn_image_copy_argb(const agsn_image *image, const agsn_rgba *palette256, uint8_t *dst,
                                      size_t dst_size, size_t dst_stride)
    {
        return GuardResult(
            [=]
            {
                Require(image != nullptr, "No image.");
                const PixelBuffer &pixels = image->Pixels;
                const int width = pixels.GetWidth();
                const int height = pixels.GetHeight();
                RequireDestination(dst, dst_size, dst_stride, static_cast<size_t>(width) * 4, height);
                const PixelFormat format = pixels.GetFormat();
                if (format == kPxFmt_A8R8G8B8)
                {
                    for (int y = 0; y < height; ++y)
                        std::memcpy(dst + dst_stride * y, pixels.GetLine(y), static_cast<size_t>(width) * 4);
                    return AGSN_OK;
                }

                Palette palette = image->Palette;
                if (palette256)
                    PaletteFromApi(palette256, palette);
                for (int y = 0; y < height; ++y)
                {
                    for (int x = 0; x < width; ++x)
                        PutArgb(dst + dst_stride * y + x * 4, format, pixels.GetPixel(x, y), palette);
                }
                return AGSN_OK;
            });
    }

    // NOLINTNEXTLINE(readability-function-size): ags-for-mac's signature, of eight parameters
    AGSN_API int agsn_image_save(const char *path, int32_t width, int32_t height, int32_t format, const uint8_t *pixels,
                                 size_t src_stride, const agsn_rgba *palette256, int32_t skip_alpha)
    {
        return GuardResult(
            [=]
            {
                Require(path != nullptr, "No path.");
                const PixelFormat pixel_format = PixelFormatFromApi(format);
                Require(pixel_format != kPxFmt_Undefined, "Unknown pixel format.");
                // Common's PNG writer cannot convert 15-bit pixels, and its writers take no 1- or 4-bit ones
                if (pixel_format != kPxFmt_Indexed8 && pixel_format != kPxFmt_R5G6B5 && pixel_format != kPxFmt_R8G8B8 &&
                    pixel_format != kPxFmt_A8R8G8B8)
                    throw Error(AGSN_E_UNSUPPORTED,
                                "An image is saved from INDEXED8, R5G6B5, R8G8B8 or A8R8G8B8 pixels.");
                Require(pixel_format != kPxFmt_Indexed8 || palette256 != nullptr,
                        "An indexed image needs its palette.");
                const String file = path;
                RequireImageExtension(file);
                const PixelBuffer buffer = PixelsFromApi(width, height, pixel_format, pixels, src_stride);
                Palette palette{};
                if (palette256)
                    PaletteFromApi(palette256, palette);
                if (!ImageFile::SaveImage(buffer, skip_alpha != 0, palette.data(), file))
                    throw Error(AGSN_E_IO, "The image could not be saved to '%s'.", path);
                return AGSN_OK;
            });
    }

} // extern "C"
