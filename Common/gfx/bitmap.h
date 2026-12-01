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
//
// Base bitmap header. Bitmap is a class that wraps pixel data and provides
// methods for blitting other bitmaps on it and drawing primitives.
//
//=============================================================================
#pragma once

#include "gfx/gfx_def.h"
#include "util/geometry.h"

namespace AGS
{
namespace Common
{

// Mask option for blitting one bitmap on another
enum BitmapMaskOption
{
    // Plain copies bitmap pixels
    kBitmap_Copy,
    // Consider mask color fully transparent and do not copy pixels having it
    kBitmap_Transparency
};

} // namespace Common
} // namespace AGS


// Declare the actual bitmap class
#include "gfx/allegrobitmap.h"
#include "gfx/bitmapdata.h"
#include "platform/platform.h"
#include "util/string.h"

namespace AGS
{
namespace Common
{

class Bitmap;

// TODO: revise this construction later
namespace BitmapHelper
{
// Helper functions, that delete faulty bitmaps automatically, and return
// NULL if bitmap could not be created.
// NOTE: color_depth is in BITS per pixel (i.e. 8, 16, 24, 32...).
// NOTE: in all of these color_depth may be passed as 0 in which case a default
// color depth will be used (as previously set for the system).
// Creates a new bitmap of the given format; the pixel contents are undefined.
Bitmap *CreateBitmap(int width, int height, int color_depth = 0);
// Creates a new bitmap and clears it with the transparent color
Bitmap *CreateTransparentBitmap(int width, int height, int color_depth = 0);
// Create Bitmap and attach prepared pixel buffer
Bitmap *CreateBitmap(PixelBuffer &&pxbuf);
// Creates a sub-bitmap of the given bitmap; the sub-bitmap is a reference to
// particular region inside a parent.
// WARNING: the parent bitmap MUST be kept in memory for as long as sub-bitmap exists!
Bitmap *CreateSubBitmap(Bitmap *src, const Rect &rc);
// Creates a plain copy of the given bitmap, optionally converting to a different color depth;
// pass color depth 0 to keep the original one.
Bitmap *CreateBitmapCopy(const Bitmap *src, int color_depth = 0);
// Creates a copy of the given bitmap converted to the given color depth, with every conversion
// between depths enabled and no dithering (CreateBitmapCopy converts by the program's global
// setting instead). With keep_mask, a pixel of the source's mask color becomes the copy's mask
// color, and another color that would convert to it gets a replacement; without, the mask color
// is converted as any other color.
Bitmap *CreateConvertedCopy(const Bitmap *src, int color_depth, bool keep_mask);

// Creates Bitmap of wanted color depth from a raw pixel array of a (possibly different)
// specified color depth.
// NOTE: color_depth is in BITS per pixel (i.e. 8, 16, 24, 32...).
// WARNING: the only conversion supported currently is 4-bit => 8-bit and 1-bit => 8-bit;
//          add more common conversions later!
Bitmap *CreateBitmapFromPixels(int width, int height, int dst_color_depth, const uint8_t *pixels,
                               const int src_col_depth, const int src_pitch);

// Write a bitmap into a file; supported formats currently are: BMP, PCX.
// FIXME: skip_alpha parameter is added as a hotfix, to be able to reduce
// image file size when writing 32-bit images which are known to be opaque (like screenshots).
// Normally this should be replaced with a "destination pixel format OR color depth" parameter.
bool SaveToFile(const Bitmap *bmp, const char *filename, bool skip_alpha, const RGB *pal = nullptr);
inline bool SaveToFile(const Bitmap *bmp, const char *filename, const RGB *pal = nullptr)
{
    return SaveToFile(bmp, filename, false, pal);
}
// Reads a bitmap from the stream, using file extension as a format hint;
// supported formats currently are : BMP, PCX.
// Optionally instructs to convert to the bitmap of certain color depth.
// Optionally assigns a source pixel format, for informational purposes.
// Optionally fills in a palette, if one was found in the file.
Bitmap *LoadBitmap(Stream *in, const String &ext, int dst_color_depth, PixelFormat *src_fmt = nullptr,
                   RGB *pal = nullptr);
inline Bitmap *LoadBitmap(Stream *in, const String &ext, PixelFormat *src_fmt = nullptr, RGB *pal = nullptr)
{
    return LoadBitmap(in, ext, 0, src_fmt, pal);
}
// Write a bitmap to the stream, optionally along with the palette.
// Usese file extension as a format hint. Supported formats currently are: BMP, PCX.
bool SaveBitmap(const Bitmap *bmp, bool skip_alpha, const RGB *pal, Stream *out, const String &ext);
inline bool SaveBitmap(const Bitmap *bmp, Stream *out, const String &ext)
{
    return SaveBitmap(bmp, false, nullptr, out, ext);
}

// Makes sure that the parent bitmap is large enough, and initializes sub-bitmap of the
// requested size. The parent bitmap is only recreated when grown, but is never shrunk.
// This function does not make an effort to retain the original image.
void AllocateBitmapAndSubBitmap(Bitmap *parent, Bitmap *child, int sub_width, int sub_height, int color_depth);

// TODO: all the following functions may be actually reimplemented in PixelOp
// namespace, where they will work with raw pixel buffers instead of Bitmaps.
// Then these Bitmap helpers will simply delegate the work to them.
//
// Makes the given bitmap opaque (full alpha), while keeping pixel RGB unchanged.
void MakeOpaque(Bitmap *bmp);
// Makes the given bitmap opaque (full alpha), while keeping pixel RGB unchanged.
// Skips mask color (leaves it with zero alpha).
void MakeOpaqueSkipMask(Bitmap *bmp);
// Runs over a bitmap and replaces all instances of one color value with another
void ReplaceColor(Bitmap *bmp, int color1, int color2);
// Replaces pixels with alpha <= threshold with standard mask color.
void ReplaceAlphaWithRGBMask(Bitmap *bmp, int alpha_threshold);
// Replaces fully transparent (alpha = 0) pixels with standard mask color.
inline void ReplaceZeroAlphaWithRGBMask(Bitmap *bmp)
{
    ReplaceAlphaWithRGBMask(bmp, 0);
}
// Replaces less than 50% transparent (alpha < 128) pixels with standard mask color.
inline void ReplaceHalfAlphaWithRGBMask(Bitmap *bmp)
{
    ReplaceAlphaWithRGBMask(bmp, 127);
}
// Copy transparency mask and/or alpha channel from one bitmap into another.
// Destination and mask bitmaps must be of the same pixel format.
// Transparency is merged, meaning that fully transparent pixels on
// destination should remain such regardless of mask pixel values.
void CopyTransparency(Bitmap *dst, const Bitmap *mask, bool dst_has_alpha, bool mask_has_alpha);
// Copy pixel data into bitmap from memory buffer. It is required that the
// source matches bitmap format and has enough data.
// Pitch is given in bytes and defines the length of the source scan line.
// FIXME: a safer version that requires to assert buffer size
void ReadPixelsFromMemory(Bitmap *dst, const uint8_t *src_buffer, const size_t src_pitch);
// Draws a raw Allegro bitmap, which the caller keeps owning, on a bitmap at the given position;
// if "transparent" is set, the pixels of the mask color are skipped, otherwise they are copied.
void BlitAllegroBitmap(Bitmap *dst, int x, int y, BITMAP *src, bool transparent);

// Starts the bitmap library under Bitmap: its errors go to the calling thread's errno, and
// ShutdownBitmapLibrary is registered to run at the program's exit. Returns false on failure.
bool StartBitmapLibrary();
// Releases what the bitmap library holds. A bitmap destroyed after it crashes the program.
void ShutdownBitmapLibrary();
// Sets the layout of the 15, 16, 24 and 32-bit pixels which every program of this repository reads and
// writes: 0xAARRGGBB, 0xRRGGBB, RGB 5:6:5 and RGB 5:5:5, red in the high bits. The image readers and
// writers, the conversions between color depths and the color functions use it. Inline: the tools link
// the pixel functions of the library without the Bitmap class.
// Each shift is assigned as a constant, not passed through set_rgb_shifts: where a shift only ever gets
// the value it starts with (green and alpha), a build with whole-program optimization puts that constant
// into the blenders that run per pixel, which a store of a parameter's value prevents.
inline void SetArgbPixelFormats()
{
    _rgb_r_shift_15 = 10;
    _rgb_g_shift_15 = 5;
    _rgb_b_shift_15 = 0;
    _rgb_r_shift_16 = 11;
    _rgb_g_shift_16 = 5;
    _rgb_b_shift_16 = 0;
    _rgb_r_shift_24 = 16;
    _rgb_g_shift_24 = 8;
    _rgb_b_shift_24 = 0;
    _rgb_r_shift_32 = 16;
    _rgb_g_shift_32 = 8;
    _rgb_b_shift_32 = 0;
    _rgb_a_shift_32 = 24;
}
// Allows every conversion between color depths except those to 8-bit and those of a 32-bit bitmap with
// alpha to a lower depth: LoadBitmap without a wanted depth converts an image to the default color depth
// only where its conversion is allowed (the library allows all of them by default).
void SetColorConversionWithoutPaletteOrAlphaLoss();

#if AGS_PLATFORM_OS_WINDOWS
// Drawing to a GDI device context, for the Editor's previews. A device context (HDC) and a GDI palette
// (HPALETTE) are void * here, so that this header does not need windows.h. A palette is 256 entries whose
// channels go to GDI unchanged (no scaling).

// A new GDI palette (HPALETTE) of the 256 colors, null if it could not be made; the caller deletes it
// (DeleteObject).
void *CreateGdiPalette(RGB *palette);
// Puts the 256 colors into one GDI palette kept for the process (made at the first call, deleted when the
// bitmap library shuts down), selects it into the device context (HDC) as a foreground palette and realizes
// it. The colors also become the current palette: the one that DrawToGdi and StretchToGdi give an 8-bit
// bitmap's colors from, and that the library's color conversions read.
void SelectPaletteIntoGdi(void *hdc, RGB *palette);
// Copies the whole bitmap, unscaled, to x, y of the device context (HDC); an 8-bit bitmap takes its colors
// from the current palette. Each call converts the bitmap to a device-independent bitmap of its own.
void DrawToGdi(void *hdc, Bitmap *src, int x, int y);
// Draws the whole bitmap stretched to the rectangle x, y, width, height of the device context (HDC), with
// the device context's stretch mode; as DrawToGdi otherwise.
void StretchToGdi(void *hdc, Bitmap *src, int x, int y, int width, int height);
#endif // AGS_PLATFORM_OS_WINDOWS

} // namespace BitmapHelper

} // namespace Common
} // namespace AGS
