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
#include "util/compress.h"

#include <cstdio>
#include <cstdlib>
#include <vector>

#include <miniz.h>
#if AGS_PLATFORM_ENDIAN_BIG
#include "util/bbop.h"
#endif
#include "util/lzw.h"
#include "util/memory_compat.h"
#include "util/memorystream.h"

// Temporary solution for not adding Allegro dependency
#ifndef ALLEGRO_PALETTE_H
struct RGB
{
    unsigned char r, g, b, a;
};
#endif

namespace AGS
{
namespace Common
{

//-----------------------------------------------------------------------------
// RLE
//-----------------------------------------------------------------------------

static void cpackbitl(const uint8_t *line, size_t size, Stream *out)
{
    size_t cnt = 0; // elements encoded

    while (cnt < size)
    {
        // IMPORTANT: the algorithm below requires signed operations
        int i = static_cast<int32_t>(cnt);
        int j = i + 1;
        int j_max = i + 126;
        if (static_cast<uint32_t>(j_max) >= size)
            j_max = size - 1;

        if (static_cast<uint32_t>(i) == size - 1)
        { //......last byte alone
            out->WriteInt8(0);
            out->WriteInt8(line[i]);
            cnt++;
        }
        else if (line[i] == line[j])
        { //....run
            while ((j < j_max) && (line[j] == line[j + 1]))
                j++;

            out->WriteInt8(i - j);
            out->WriteInt8(line[i]);
            cnt += j - i + 1;
        }
        else
        { //.............................sequence
            while ((j < j_max) && (line[j] != line[j + 1]))
                j++;

            out->WriteInt8(j - i);
            out->Write(line + i, j - i + 1);
            cnt += j - i + 1;
        }
    }
}

static void cpackbitl16(const uint16_t *line, size_t size, Stream *out)
{
    size_t cnt = 0; // elements encoded

    while (cnt < size)
    {
        // IMPORTANT: the algorithm below requires signed operations
        int i = cnt;
        int j = i + 1;
        int j_max = i + 126;
        if (static_cast<uint32_t>(j_max) >= size)
            j_max = size - 1;

        if (static_cast<uint32_t>(i) == size - 1)
        { //......last element alone
            out->WriteInt8(0);
            out->WriteInt16(line[i]);
            cnt++;
        }
        else if (line[i] == line[j])
        { //....run
            while ((j < j_max) && (line[j] == line[j + 1]))
                j++;

            out->WriteInt8(i - j);
            out->WriteInt16(line[i]);
            cnt += j - i + 1;
        }
        else
        { //.............................sequence
            while ((j < j_max) && (line[j] != line[j + 1]))
                j++;

            out->WriteInt8(j - i);
            out->WriteArray(line + i, j - i + 1, 2);
            cnt += j - i + 1;
        }
    }
}

static void cpackbitl32(const uint32_t *line, size_t size, Stream *out)
{
    size_t cnt = 0; // elements encoded

    while (cnt < size)
    {
        // IMPORTANT: the algorithm below requires signed operations
        int i = cnt;
        int j = i + 1;
        int j_max = i + 126;
        if (static_cast<uint32_t>(j_max) >= size)
            j_max = size - 1;

        if (static_cast<uint32_t>(i) == size - 1)
        { //......last element alone
            out->WriteInt8(0);
            out->WriteInt32(line[i]);
            cnt++;
        }
        else if (line[i] == line[j])
        { //....run
            while ((j < j_max) && (line[j] == line[j + 1]))
                j++;

            out->WriteInt8(i - j);
            out->WriteInt32(line[i]);
            cnt += j - i + 1;
        }
        else
        { //.............................sequence
            while ((j < j_max) && (line[j] != line[j + 1]))
                j++;

            out->WriteInt8(j - i);
            out->WriteArray(line + i, j - i + 1, 4);
            cnt += j - i + 1;
        }
    }
}

static int cunpackbitl(uint8_t *line, size_t size, Stream *in)
{
    size_t n = 0; // number of bytes decoded

    while (n < size)
    {
        int header_byte = in->ReadByte(); // get index byte

        signed char header = header_byte;
        if (header == -128)
            header = 0;

        if (header < 0)
        { //.............run
            int i = 1 - header;
            char c = in->ReadInt8();
            while (i--)
            {
                // test for buffer overflow
                if (n >= size)
                    return -1;

                line[n++] = c;
            }
        }
        else
        { //.....................seq
            int i = header + 1;
            while (i--)
            {
                // test for buffer overflow
                if (n >= size)
                    return -1;

                line[n++] = in->ReadByte();
            }
        }
    }

    return 0;
}

static int cunpackbitl16(uint16_t *line, size_t size, Stream *in)
{
    size_t n = 0; // number of elements decoded

    while (n < size)
    {
        int header_byte = in->ReadByte(); // get index byte

        signed char header = header_byte;
        if (header == -128)
            header = 0;

        if (header < 0)
        { //.............run
            int i = 1 - header;
            unsigned short c = in->ReadInt16();
            while (i--)
            {
                // test for buffer overflow
                if (n >= size)
                    return -1;

                line[n++] = c;
            }
        }
        else
        { //.....................seq
            int i = header + 1;
            while (i--)
            {
                // test for buffer overflow
                if (n >= size)
                    return -1;

                line[n++] = in->ReadInt16();
            }
        }
    }

    return 0;
}

static int cunpackbitl32(uint32_t *line, size_t size, Stream *in)
{
    size_t n = 0; // number of elements decoded

    while (n < size)
    {
        int header_byte = in->ReadByte(); // get index byte

        signed char header = header_byte;
        if (header == -128)
            header = 0;

        if (header < 0)
        { //.............run
            int i = 1 - header;
            unsigned int c = in->ReadInt32();
            while (i--)
            {
                // test for buffer overflow
                if (n >= size)
                    return -1;

                line[n++] = c;
            }
        }
        else
        { //.....................seq
            int i = header + 1;
            while (i--)
            {
                // test for buffer overflow
                if (n >= size)
                    return -1;

                line[n++] = (unsigned int)in->ReadInt32();
            }
        }
    }

    return 0;
}

bool rle_compress(const uint8_t *data, size_t data_sz, int image_bpp, Stream *out)
{
    switch (image_bpp)
    {
    case 1: cpackbitl(data, data_sz, out); break;
    case 2: cpackbitl16(reinterpret_cast<const uint16_t *>(data), data_sz / sizeof(uint16_t), out); break;
    case 4: cpackbitl32(reinterpret_cast<const uint32_t *>(data), data_sz / sizeof(uint32_t), out); break;
    default: assert(0); break;
    }
    return true;
}

// FIXME: always returns true, also when the data does not fit the buffer (the -1 of cunpackbitl is dropped)
bool rle_decompress(uint8_t *data, size_t data_sz, int image_bpp, Stream *in)
{
    switch (image_bpp)
    {
    case 1: cunpackbitl(data, data_sz, in); break;
    case 2: cunpackbitl16(reinterpret_cast<uint16_t *>(data), data_sz / sizeof(uint16_t), in); break;
    case 4: cunpackbitl32(reinterpret_cast<uint32_t *>(data), data_sz / sizeof(uint32_t), in); break;
    default: assert(0); break;
    }
    return true;
}

void save_rle_bitmap8(Stream *out, const BitmapData &bmdata, const RGB (*pal)[256])
{
    assert(bmdata.GetColorDepth() == 8);
    out->WriteInt16(static_cast<uint16_t>(bmdata.GetWidth()));
    out->WriteInt16(static_cast<uint16_t>(bmdata.GetHeight()));
    // Pack the pixels
    cpackbitl(bmdata.GetData(), bmdata.GetWidth() * bmdata.GetHeight(), out);
    // Save palette
    if (!pal)
    { // if no pal, write dummy palette, because we have to
        out->WriteByteCount(0, 256 * 3);
        return;
    }
    const RGB *pal_entries = *pal;
    for (int i = 0; i < 256; ++i)
    {
        out->WriteInt8(pal_entries[i].r);
        out->WriteInt8(pal_entries[i].g);
        out->WriteInt8(pal_entries[i].b);
    }
}

PixelBuffer load_rle_bitmap8(Stream *in, RGB (*pal)[256])
{
    const int w = in->ReadInt16();
    const int h = in->ReadInt16();
    if (w <= 0 || h <= 0)
        return {};

    PixelBuffer pxbuf(w, h, kPxFmt_Indexed8);
    if (!pxbuf)
        return {}; // failed to allocate buffer
    // Unpack the pixels
    cunpackbitl(pxbuf.GetData(), w * h, in);
    // Load or skip the palette; it's saved as 3 bytes per entry in this format
    if (!pal)
    {
        in->Seek(3 * 256);
        return pxbuf;
    }
    RGB *pal_entries = *pal;
    for (int i = 0; i < 256; ++i)
    {
        pal_entries[i].r = in->ReadInt8();
        pal_entries[i].g = in->ReadInt8();
        pal_entries[i].b = in->ReadInt8();
    }
    return pxbuf;
}


//-----------------------------------------------------------------------------
// LZW
//-----------------------------------------------------------------------------

bool lzw_compress(const uint8_t *data, size_t data_sz, int /*image_bpp*/, Stream *out)
{
    // LZW algorithm that we use fails on sequence less than 16 bytes.
    if (data_sz < 16)
    {
        out->Write(data, data_sz);
        return true;
    }
    Stream mem_in(std::make_unique<MemoryStream>(data, data_sz));
    return lzwcompress(&mem_in, out);
}

bool lzw_decompress(uint8_t *data, size_t data_sz, int /*image_bpp*/, Stream *in, size_t in_sz)
{
    // LZW algorithm that we use fails on sequence less than 16 bytes.
    if (data_sz < 16)
    {
        in->Read(data, data_sz);
        return true;
    }
    std::vector<uint8_t> in_buf(in_sz);
    in->Read(in_buf.data(), in_sz);
    return lzwexpand(in_buf.data(), in_sz, data, data_sz);
}

PixelBuffer load_lzw(Stream *in, int dst_bpp, RGB (*pal)[256])
{
    if (dst_bpp <= 0)
        return {};

    // NOTE: this format saves full RGB struct here (4 bytes, including the filler)
    if (pal)
        in->Read(*pal, sizeof(RGB) * 256);
    else
        in->Seek(sizeof(RGB) * 256);
    const size_t uncomp_sz = in->ReadInt32();
    const size_t comp_sz = in->ReadInt32();
    const soff_t end_pos = in->GetPosition() + comp_sz;

    // First decompress data into the memory buffer
    std::vector<uint8_t> in_buf(comp_sz);
    std::vector<uint8_t> mem_buf(uncomp_sz);
    in->Read(in_buf.data(), comp_sz);
    lzwexpand(in_buf.data(), comp_sz, mem_buf.data(), uncomp_sz);

    // Open same buffer for reading and get params and pixels
    Stream mem_in(std::make_unique<VectorStream>(mem_buf));
    const int src_stride = mem_in.ReadInt32();
    const int height = mem_in.ReadInt32();
    if (src_stride <= 0 || height <= 0)
        return {};

    PixelBuffer pxbuf(src_stride / dst_bpp, height, ColorDepthToPixelFormat(dst_bpp * 8));
    if (!pxbuf)
        return {}; // failed to allocate buffer
    PixelOp::ReadPixelData(pxbuf, &mem_in);

    if (in->GetPosition() != end_pos)
        in->Seek(end_pos, kSeekBegin);

    return pxbuf;
}

//-----------------------------------------------------------------------------
// Deflate
//-----------------------------------------------------------------------------

bool z_deflate(Stream *input, Stream *output)
{
    z_stream stream;
    memset(&stream, 0, sizeof(stream));

    int ret = deflateInit(&stream, Z_DEFAULT_COMPRESSION);
    if (ret != Z_OK)
    {
        return false;
    }

    uint8_t in_buf[1024];
    uint8_t outbuf[1024];

    stream.avail_in = input->Read(in_buf, sizeof(in_buf));
    while (stream.avail_in > 0)
    {
        stream.next_in = (Bytef *)in_buf;
        int flush = input->EOS() ? Z_FINISH : Z_NO_FLUSH;

        do
        {
            stream.next_out = (Bytef *)outbuf;
            stream.avail_out = sizeof(outbuf);
            ret = deflate(&stream, flush);
            assert(ret != Z_STREAM_ERROR);
            int have = sizeof(outbuf) - stream.avail_out;
            output->Write(outbuf, have);
        } while (stream.avail_out == 0);

        stream.avail_in = input->Read(in_buf, sizeof(in_buf));
    }

    (void)deflateEnd(&stream);
    return true;
}

bool z_inflate(const uint8_t *src, size_t src_sz, uint8_t *dst, size_t dst_sz)
{
    z_stream stream;
    memset(&stream, 0, sizeof(stream));

    int ret = inflateInit(&stream);
    if (ret != Z_OK)
    {
        return false;
    }

    stream.next_in = (Bytef *)src;
    stream.avail_in = src_sz;
    stream.next_out = dst;
    stream.avail_out = dst_sz;

    do
    {
        ret = inflate(&stream, Z_FINISH);
        switch (ret)
        {
        case Z_NEED_DICT:
        case Z_DATA_ERROR:
        case Z_MEM_ERROR:
        case Z_BUF_ERROR: (void)inflateEnd(&stream); return false;
        default: stream.next_out = dst + (dst_sz - stream.avail_out); break;
        }
    } while (stream.avail_out > 0);

    (void)inflateEnd(&stream);
    return true;
}

bool deflate_compress(const uint8_t *data, size_t data_sz, int /*image_bpp*/, Stream *out)
{
    Stream mem_in(std::make_unique<MemoryStream>(data, data_sz));
    return z_deflate(&mem_in, out);
}

bool inflate_decompress(uint8_t *data, size_t data_sz, int /*image_bpp*/, Stream *in, size_t in_sz)
{
    std::vector<uint8_t> in_buf(in_sz);
    in->Read(in_buf.data(), in_sz);
    return z_inflate(in_buf.data(), in_sz, data, data_sz);
}

} // namespace Common
} // namespace AGS
