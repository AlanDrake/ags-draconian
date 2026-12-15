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

using namespace AGS::Common;
using namespace AgsNative;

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

void RequireDestination(const uint8_t *dst, size_t dst_size, size_t dst_stride, size_t row, int height)
{
    Require(dst != nullptr, "No destination buffer.");
    Require(dst_stride >= row, "The destination stride is less than a row's bytes.");
    if (dst_size < dst_stride * (height - 1) + row)
        throw Error(AGSN_E_BUFFER_TOO_SMALL, "The destination buffer has %zu bytes, %zu are needed.", dst_size,
             dst_stride * (height - 1) + row);
}

void PutArgb(uint8_t *px, int r, int g, int b, int a)
{
    px[0] = static_cast<uint8_t>(b);
    px[1] = static_cast<uint8_t>(g);
    px[2] = static_cast<uint8_t>(r);
    px[3] = static_cast<uint8_t>(a);
}

} // namespace

extern "C"
{

AGSN_API agsn_image *agsn_image_load(const char *path)
{
    return GuardHandle([path]() -> agsn_image * {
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
            throw Error(AGSN_E_UNSUPPORTED, "The image file '%s' has pixels of a format the library does not give (%s).",
                 path, PixelFormatName(image->Pixels.GetFormat()).GetCStr());
        if (!PixelFormatIndexed(image->Pixels.GetFormat()))
            image->Palette = {};
        image->SourceFormat = source_format;
        return image.release();
    });
}

AGSN_API agsn_image *agsn_image_create(int32_t width, int32_t height, int32_t format, const uint8_t *pixels,
                                       size_t stride, const agsn_rgba *palette, int32_t palette_count)
{
    return GuardHandle([=]() -> agsn_image * {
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
    return GuardResult([=] {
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
    return GuardResult([=] {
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
    return GuardResult([=] {
        Require(image != nullptr, "No image.");
        Require(palette256 != nullptr, "No palette buffer.");
        PaletteToApi(image->Palette, palette256);
        return AGSN_OK;
    });
}

AGSN_API int agsn_image_copy_argb(const agsn_image *image, const agsn_rgba *palette256, uint8_t *dst,
                                  size_t dst_size, size_t dst_stride)
{
    return GuardResult([=] {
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
        const uint32_t mask = static_cast<uint32_t>(GetDefaultMaskColor(format));
        for (int y = 0; y < height; ++y)
        {
            uint8_t *line = dst + dst_stride * y;
            for (int x = 0; x < width; ++x)
            {
                const uint32_t c = pixels.GetPixel(x, y);
                const int alpha = (c == mask) ? 0 : 255;
                uint8_t *px = line + x * 4;
                switch (format)
                {
                case kPxFmt_R5G5B5: PutArgb(px, getr15(c), getg15(c), getb15(c), alpha); break;
                case kPxFmt_R5G6B5: PutArgb(px, getr16(c), getg16(c), getb16(c), alpha); break;
                case kPxFmt_R8G8B8: PutArgb(px, getr24(c), getg24(c), getb24(c), alpha); break;
                default: PutArgb(px, palette[c].r, palette[c].g, palette[c].b, alpha); break; // indexed
                }
            }
        }
        return AGSN_OK;
    });
}

AGSN_API int agsn_image_save(const char *path, int32_t width, int32_t height, int32_t format, const uint8_t *pixels,
                             size_t src_stride, const agsn_rgba *palette256, int32_t skip_alpha)
{
    return GuardResult([=] {
        Require(path != nullptr, "No path.");
        const PixelFormat pixel_format = PixelFormatFromApi(format);
        Require(pixel_format != kPxFmt_Undefined, "Unknown pixel format.");
        // Common's PNG writer cannot convert 15-bit pixels, and its writers take no 1- or 4-bit ones
        if (pixel_format != kPxFmt_Indexed8 && pixel_format != kPxFmt_R5G6B5 && pixel_format != kPxFmt_R8G8B8 &&
            pixel_format != kPxFmt_A8R8G8B8)
            throw Error(AGSN_E_UNSUPPORTED, "An image is saved from INDEXED8, R5G6B5, R8G8B8 or A8R8G8B8 pixels.");
        Require(pixel_format != kPxFmt_Indexed8 || palette256 != nullptr, "An indexed image needs its palette.");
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
