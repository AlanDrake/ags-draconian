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
#include <algorithm>
#include <cstring>
#include <memory>
#include <random>

#include "gfx/bitmap.h"
#include "gfx/bitmapdata.h"
#include "gfx/blender.h"
#include "gfx/gfx_def.h"
#include "gtest/gtest.h"

using namespace AGS::Common;

// Fills the buffer with a value unique to each pixel: (y * width + x + 1)
static void FillIndexed8(PixelBuffer &buf)
{
    for (int y = 0; y < buf.GetHeight(); ++y)
        for (int x = 0; x < buf.GetWidth(); ++x)
            buf.GetData()[y * buf.GetStride() + x] = static_cast<uint8_t>(y * buf.GetWidth() + x + 1);
}

static void Fill32(PixelBuffer &buf)
{
    for (int y = 0; y < buf.GetHeight(); ++y)
        for (int x = 0; x < buf.GetWidth(); ++x)
            reinterpret_cast<uint32_t *>(buf.GetData() + y * buf.GetStride())[x] = 0xFF000000u | (y << 8) | x;
}

// Compares the buffer with the expected pixels, reports the position of a mismatch
template <typename PxType, size_t W, size_t H>
static void ExpectPixels(const BitmapData &buf, const PxType (&expect)[H][W])
{
    ASSERT_EQ(buf.GetWidth(), static_cast<int>(W));
    ASSERT_EQ(buf.GetHeight(), static_cast<int>(H));
    for (size_t y = 0; y < H; ++y)
    {
        const PxType *row = reinterpret_cast<const PxType *>(buf.GetData() + y * buf.GetStride());
        for (size_t x = 0; x < W; ++x)
            EXPECT_EQ(row[x], expect[y][x]) << "at " << x << "," << y;
    }
}

TEST(PixelOp, CopyPixelsRegionWithSourceOffset)
{
    PixelBuffer src(5, 4, kPxFmt_Indexed8);
    FillIndexed8(src); // 1..5 / 6..10 / 11..15 / 16..20

    // region below the first row
    PixelBuffer out = PixelOp::CopyPixelsRegion(src, 1, 2, 3, 2);
    const uint8_t expect[2][3] = {{12, 13, 14}, {17, 18, 19}};
    ExpectPixels(out, expect);
}

TEST(PixelOp, CopyPixelsRegionWithSourceOffset32)
{
    PixelBuffer src(4, 3, kPxFmt_A8R8G8B8);
    Fill32(src);

    PixelBuffer out = PixelOp::CopyPixelsRegion(src, 2, 1, 2, 2);
    const uint32_t expect[2][2] = {{0xFF000102, 0xFF000103}, {0xFF000202, 0xFF000203}};
    ExpectPixels(out, expect);
}

TEST(PixelOp, CopyPixelsRegionWithDestOffset)
{
    PixelBuffer src(2, 2, kPxFmt_Indexed8);
    FillIndexed8(src); // 1 2 / 3 4
    PixelBuffer dst(4, 4, kPxFmt_Indexed8);
    memset(dst.GetData(), 0, dst.GetDataSize());

    PixelOp::CopyPixelsRegion(src.GetData(), 1, src.GetStride(), 0, 0, 2, 2, dst.GetData(), dst.GetStride(), 1, 2);
    const uint8_t expect[4][4] = {{0, 0, 0, 0}, {0, 0, 0, 0}, {0, 1, 2, 0}, {0, 3, 4, 0}};
    ExpectPixels(dst, expect);
}

TEST(PixelOp, CopyPixelsRegionFullRowsWithOffset)
{
    // full width: the source and dest scan lines match the copied width
    PixelBuffer src(4, 4, kPxFmt_Indexed8);
    FillIndexed8(src); // 1..4 / 5..8 / 9..12 / 13..16

    PixelBuffer out = PixelOp::CopyPixelsRegion(src, 0, 1, 4, 3);
    const uint8_t expect[3][4] = {{5, 6, 7, 8}, {9, 10, 11, 12}, {13, 14, 15, 16}};
    ExpectPixels(out, expect);
}

TEST(BitmapData, GetSetPixel4Bit)
{
    // 4-bit pixels: the even x is the high nibble, the odd x is the low one
    PixelBuffer buf(3, 1, kPxFmt_Indexed4);
    memset(buf.GetData(), 0, buf.GetDataSize());
    buf.SetPixel(0, 0, 0xA);
    buf.SetPixel(1, 0, 0x5);
    buf.SetPixel(2, 0, 0xF);
    EXPECT_EQ(buf.GetData()[0], 0xA5);
    EXPECT_EQ(buf.GetData()[1], 0xF0);
    EXPECT_EQ(buf.GetPixel(0, 0), 0xAu);
    EXPECT_EQ(buf.GetPixel(1, 0), 0x5u);
    EXPECT_EQ(buf.GetPixel(2, 0), 0xFu);

    // overwriting one nibble keeps the other
    buf.SetPixel(0, 0, 0x3);
    buf.SetPixel(1, 0, 0xC);
    EXPECT_EQ(buf.GetData()[0], 0x3C);
    buf.SetPixel(1, 0, 0x0);
    EXPECT_EQ(buf.GetData()[0], 0x30);
    EXPECT_EQ(buf.GetPixel(0, 0), 0x3u);
    EXPECT_EQ(buf.GetPixel(1, 0), 0x0u);
}

TEST(Bitmap, RewrapPixelsPointsAWrapperAtOtherPixels)
{
    uint32_t first[2 * 2] = {};
    BitmapData first_data(reinterpret_cast<uint8_t *>(first), sizeof(first), 2 * 4, 2, 2, kPxFmt_A8R8G8B8);
    Bitmap wrapper(Bitmap::PixelObjectPtr(nullptr, nullptr), first_data, true);
    ASSERT_FALSE(wrapper.IsNull());

    // the second buffer has a longer line than the bitmap's width
    uint32_t second[3 * 2] = {};
    BitmapData second_data(reinterpret_cast<uint8_t *>(second), sizeof(second), 3 * 4, 2, 2, kPxFmt_A8R8G8B8);
    ASSERT_TRUE(wrapper.RewrapPixels(second_data));
    EXPECT_EQ(wrapper.GetData(), reinterpret_cast<uint8_t *>(second));
    EXPECT_EQ(wrapper.GetPitch(), 3 * 4);

    Bitmap src(2, 2, 32);
    src.Fill(0x11223344);
    wrapper.Blit(&src, 0, 0, 0, 0, 2, 2);
    const uint32_t expect_second[3 * 2] = {0x11223344, 0x11223344, 0, 0x11223344, 0x11223344, 0};
    for (size_t i = 0; i < 3 * 2; ++i)
        EXPECT_EQ(second[i], expect_second[i]) << "at " << i;
    for (size_t i = 0; i < 2 * 2; ++i)
        EXPECT_EQ(first[i], 0u) << "at " << i;

    // another size is refused, the wrapper keeps its pixels
    uint32_t larger[3 * 3] = {};
    BitmapData larger_data(reinterpret_cast<uint8_t *>(larger), sizeof(larger), 3 * 4, 3, 3, kPxFmt_A8R8G8B8);
    EXPECT_FALSE(wrapper.RewrapPixels(larger_data));
    EXPECT_EQ(wrapper.GetData(), reinterpret_cast<uint8_t *>(second));

    // a bitmap that owns its pixels is refused
    Bitmap owner(2, 2, 32);
    const uint8_t *owner_pixels = owner.GetData();
    EXPECT_FALSE(owner.RewrapPixels(first_data));
    EXPECT_EQ(owner.GetData(), owner_pixels);
}

TEST(BitmapHelper, CreateConvertedCopyKeepsOrConvertsTheMask)
{
    // 32-bit: the mask color, a color that converts to the 16-bit mask color, another color
    Bitmap src(3, 1, 32);
    src.PutPixel(0, 0, 0x00FF00FF);
    src.PutPixel(1, 0, 0xFFFF02FF);
    src.PutPixel(2, 0, 0xFF102030);

    std::unique_ptr<Bitmap> kept(BitmapHelper::CreateConvertedCopy(&src, 16, true));
    ASSERT_TRUE(kept);
    ASSERT_EQ(kept->GetColorDepth(), 16);
    EXPECT_EQ(kept->GetPixel(0, 0), 0xF81F);
    EXPECT_NE(kept->GetPixel(1, 0), 0xF81F);
    EXPECT_EQ(kept->GetPixel(2, 0), 0x1106);

    std::unique_ptr<Bitmap> converted(BitmapHelper::CreateConvertedCopy(&src, 16, false));
    ASSERT_TRUE(converted);
    ASSERT_EQ(converted->GetColorDepth(), 16);
    EXPECT_EQ(converted->GetPixel(0, 0), 0xF81F);
    EXPECT_EQ(converted->GetPixel(1, 0), 0xF81F);
    EXPECT_EQ(converted->GetPixel(2, 0), 0x1106);
}

TEST(BitmapHelper, SetArgbPixelFormatsPutsRedInTheHighBits)
{
    const int shifts[] = {_rgb_r_shift_15, _rgb_g_shift_15, _rgb_b_shift_15, _rgb_r_shift_16, _rgb_g_shift_16,
                          _rgb_b_shift_16, _rgb_r_shift_24, _rgb_g_shift_24, _rgb_b_shift_24, _rgb_r_shift_32,
                          _rgb_g_shift_32, _rgb_b_shift_32, _rgb_a_shift_32};
    BitmapHelper::SetArgbPixelFormats();
    EXPECT_EQ(makecol15(0xFF, 0x80, 0x08), 0x7E01);
    EXPECT_EQ(makecol16(0xFF, 0x80, 0x08), 0xFC01);
    EXPECT_EQ(makecol24(0x10, 0x20, 0x30), 0x102030);
    EXPECT_EQ(static_cast<uint32_t>(makeacol32(0x10, 0x20, 0x30, 0x40)), 0x40102030u);
    // Other tests of this program read the library's default formats
    set_rgb_shifts(shifts[0], shifts[1], shifts[2], shifts[3], shifts[4], shifts[5], shifts[6], shifts[7], shifts[8],
                   shifts[9], shifts[10], shifts[11], shifts[12]);
}

//-----------------------------------------------------------------------------
// The blenders of the software renderer's blend modes, against their definitions.
// The definitions below divide; the blenders may compute the quotients another way
// and must give the same pixels.
//-----------------------------------------------------------------------------

// kBlend_Add: the destination plus the source scaled by n, then mixed by the source's alpha into a
// pixel that has both alphas combined
static uint32_t BlendAddByDefinition(uint32_t x, uint32_t y, uint32_t n)
{
    const int add_r = std::min<int>(getr24(y) + getr24(x) * n / 256, 255);
    const int add_g = std::min<int>(getg24(y) + getg24(x) * n / 256, 255);
    const int add_b = std::min<int>(getb24(y) + getb24(x) * n / 256, 255);
    const uint32_t added = makecol24(add_r, add_g, add_b);
    const uint32_t src_alpha = geta32(x);
    const uint32_t dst_alpha = geta32(y);
    const uint32_t inv_src_a = 255 - src_alpha;
    const uint32_t fin_a = 255 - (255 - src_alpha) * (255 - dst_alpha) / 255;
    const uint32_t r = getr24(added) * src_alpha / fin_a + inv_src_a * getr24(y) / fin_a;
    const uint32_t g = getg24(added) * src_alpha / fin_a + inv_src_a * getg24(y) / fin_a;
    const uint32_t b = getb24(added) * src_alpha / fin_a + inv_src_a * getb24(y) / fin_a;
    return makeacol32(r, g, b, fin_a);
}

// kBlend_Normal: the source over the destination by the source's alpha (scaled by n when n is not 0),
// the destination's color weighted by its own alpha, and both alphas combined
static uint32_t BlendAlphaByDefinition(uint32_t src_col, uint32_t dst_col, uint32_t src_alpha)
{
    if (src_alpha > 0)
        src_alpha = geta32(src_col) * ((src_alpha & 0xFF) + 1) / 256;
    else
        src_alpha = geta32(src_col);
    if (src_alpha == 0)
        return dst_col;
    src_alpha++;
    uint32_t dst_alpha = geta32(dst_col);
    if (dst_alpha)
        dst_alpha++;
    uint32_t dst_g = (dst_col & 0x00FF00) * dst_alpha / 256;
    dst_col = (dst_col & 0xFF00FF) * dst_alpha / 256;
    dst_g = (((src_col & 0x00FF00) - (dst_g & 0x00FF00)) * src_alpha / 256 + dst_g) & 0x00FF00;
    dst_col = (((src_col & 0xFF00FF) - (dst_col & 0xFF00FF)) * src_alpha / 256 + dst_col) & 0xFF00FF;
    dst_alpha = 256 - (256 - src_alpha) * (256 - dst_alpha) / 256;
    src_alpha = 0x10000 / dst_alpha;
    dst_g = (dst_g * src_alpha / 256) & 0x00FF00;
    dst_col = (dst_col * src_alpha / 256) & 0xFF00FF;
    return dst_col | dst_g | (--dst_alpha << 24);
}

// Every pair of a source and a destination alpha, and with each every value of a color channel: with
// an n of 0 the mix divides (channel * source alpha) and (channel * (255 - source alpha)) by the
// combined alpha, which is every quotient the masked blend modes compute. The pair (0, 0) has a combined
// alpha of 0 and is left out.
TEST(Blender, AddDrawsWhatItsDefinitionGives)
{
    Bitmap src(256, 1, 32);
    Bitmap dst(256, 1, 32);
    size_t wrong = 0, compared = 0;
    for (const uint32_t n : {0u, 255u})
    {
        // the whole range for the mix; every seventh pair of alphas for the sum
        const uint32_t step = (n == 0) ? 1 : 7;
        for (uint32_t sa = 0; sa < 256; sa += step)
        {
            for (uint32_t da = (sa == 0) ? 1 : 0; da < 256; da += step)
            {
                uint32_t expected[256];
                uint32_t *src_line = reinterpret_cast<uint32_t *>(src.GetScanLineForWriting(0));
                uint32_t *dst_line = reinterpret_cast<uint32_t *>(dst.GetScanLineForWriting(0));
                for (uint32_t c = 0; c < 256; ++c)
                {
                    // a gray is never the mask color, which the blit skips
                    src_line[c] = makeacol32(c, c, c, sa);
                    dst_line[c] = makeacol32(c, 255 - c, c ^ 0xAA, da);
                    expected[c] = BlendAddByDefinition(src_line[c], dst_line[c], n);
                }
                ASSERT_TRUE(SetBlender(kBlend_Add, n));
                dst.TransBlendBlt(&src, 0, 0);
                for (uint32_t c = 0; c < 256; ++c)
                    wrong += dst_line[c] != expected[c];
                compared += 256;
            }
        }
    }
    EXPECT_EQ(wrong, 0u) << "of " << compared;
}

// The definition divides by the combined alpha, which is 0 here
TEST(Blender, AddOfTwoPixelsWithoutAlphaIsTransparentBlack)
{
    Bitmap src(1, 1, 32);
    Bitmap dst(1, 1, 32);
    src.PutPixel(0, 0, makeacol32(10, 20, 30, 0));
    dst.PutPixel(0, 0, makeacol32(40, 50, 60, 0));
    ASSERT_TRUE(SetBlender(kBlend_Add, 255));
    dst.TransBlendBlt(&src, 0, 0);
    EXPECT_EQ(static_cast<uint32_t>(dst.GetPixel(0, 0)), static_cast<uint32_t>(makeacol32(0, 0, 0, 0)));
}

TEST(Blender, AlphaGivesWhatItsDefinitionGives)
{
    std::mt19937 rng(5505);
    size_t wrong = 0, compared = 0;
    for (const uint32_t n : {0u, 1u, 2u, 64u, 127u, 128u, 200u, 254u, 255u})
    {
        for (uint32_t sa = 0; sa < 256; ++sa)
        {
            for (uint32_t da = 0; da < 256; ++da)
            {
                for (int i = 0; i < 6; ++i)
                {
                    const uint32_t x = (rng() & 0x00FFFFFFu) | (sa << 24);
                    const uint32_t y = (rng() & 0x00FFFFFFu) | (da << 24);
                    wrong += _argb2argb_blender(x, y, n) != BlendAlphaByDefinition(x, y, n);
                    ++compared;
                }
            }
        }
    }
    EXPECT_EQ(wrong, 0u) << "of " << compared;
}
