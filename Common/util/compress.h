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
// Various compression utilities for pixel data.
//
//=============================================================================
#pragma once

#include <memory>
#include <vector>

#include "gfx/bitmapdata.h"
#include "util/stream.h"

struct RGB;

namespace AGS
{
namespace Common
{

// RLE compression
bool rle_compress(const uint8_t *data, size_t data_sz, int image_bpp, Stream *out);
bool rle_decompress(uint8_t *data, size_t data_sz, int image_bpp, Stream *in);
// Packs a 8-bit bitmap using RLE compression, and writes into stream along with the palette;
// the palette is always written, as zeroes if pal is null
void save_rle_bitmap8(Stream *out, const BitmapData &bmdata, const RGB (*pal)[256] = nullptr);
// The palette is skipped if pal is null; returns an empty buffer if the size is not positive
PixelBuffer load_rle_bitmap8(Stream *in, RGB (*pal)[256] = nullptr);

// LZW compression
bool lzw_compress(const uint8_t *data, size_t data_sz, int image_bpp, Stream *out);
// data_sz is the size after decompression, in_sz the compressed size in the stream
bool lzw_decompress(uint8_t *data, size_t data_sz, int image_bpp, Stream *in, size_t in_sz);
// dst_bpp is in bytes; a palette is stored as full 4-byte RGB entries, unlike the RLE format's;
// pal may be null to skip it
PixelBuffer load_lzw(Stream *in, int dst_bpp, RGB (*pal)[256] = nullptr);

// Deflate compression
bool deflate_compress(const uint8_t *data, size_t data_sz, int image_bpp, Stream *out);
bool inflate_decompress(uint8_t *data, size_t data_sz, int image_bpp, Stream *in, size_t in_sz);

} // namespace Common
} // namespace AGS
