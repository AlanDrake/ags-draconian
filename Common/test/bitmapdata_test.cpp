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
#include "platform/windows/windows.h"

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

// 15-bit pixels are widened as Allegro's blit widens them: each channel to 8 bits, then to the target; straight to
// 32 bits a green of 15 is 123, through 16 bits it would be 121
TEST(PixelOp, CopyConvertFrom15Bit)
{
    const int shifts[] = {_rgb_r_shift_15, _rgb_g_shift_15, _rgb_b_shift_15, _rgb_r_shift_16, _rgb_g_shift_16,
                          _rgb_b_shift_16, _rgb_r_shift_24, _rgb_g_shift_24, _rgb_b_shift_24, _rgb_r_shift_32,
                          _rgb_g_shift_32, _rgb_b_shift_32, _rgb_a_shift_32};
    BitmapHelper::SetArgbPixelFormats();
    const uint16_t src[4] = {0x7C1F, 0x01E0, 0x7FFF, 0x0421};
    PixelBuffer to16(4, 1, kPxFmt_R5G6B5);
    ASSERT_TRUE(PixelOp::CopyConvert(reinterpret_cast<const uint8_t *>(src), kPxFmt_R5G5B5, 8, 4, 1, to16.GetData(),
                                     kPxFmt_R5G6B5, to16.GetStride()));
    const uint16_t *px16 = reinterpret_cast<const uint16_t *>(to16.GetData());
    EXPECT_EQ(MASK_COLOR_16, px16[0]); // the mask color stays the mask color
    EXPECT_EQ(0x03C0, px16[1]);        // green 15 -> 123 -> 30 of 63
    EXPECT_EQ(0xFFFF, px16[2]);
    EXPECT_EQ(0x0841, px16[3]); // 1 -> 8 -> 2 of 63
    PixelBuffer to32(4, 1, kPxFmt_A8R8G8B8);
    ASSERT_TRUE(PixelOp::CopyConvert(reinterpret_cast<const uint8_t *>(src), kPxFmt_R5G5B5, 8, 4, 1, to32.GetData(),
                                     kPxFmt_A8R8G8B8, to32.GetStride()));
    const uint32_t *px32 = reinterpret_cast<const uint32_t *>(to32.GetData());
    EXPECT_EQ(0xFFFF00FFu, px32[0]);
    EXPECT_EQ(0xFF007B00u, px32[1]);
    EXPECT_EQ(0xFFFFFFFFu, px32[2]);
    EXPECT_EQ(0xFF080808u, px32[3]);
    set_rgb_shifts(shifts[0], shifts[1], shifts[2], shifts[3], shifts[4], shifts[5], shifts[6], shifts[7], shifts[8],
                   shifts[9], shifts[10], shifts[11], shifts[12]);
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

#if AGS_PLATFORM_OS_WINDOWS
//-----------------------------------------------------------------------------
// Drawing to a GDI device context, as the Editor's previews do. These tests pin the argument order and
// the color order.
//-----------------------------------------------------------------------------

// A memory device context with a top-down 32-bit DIB section selected into it, every pixel kBackground
struct GdiSurface
{
    static constexpr uint32_t kBackground = 0x00ABCDEF;

    GdiSurface(int width, int height) : Width(width), Height(height)
    {
        BITMAPINFO info = {};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = width;
        info.bmiHeader.biHeight = -height;
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        void *bits = nullptr;
        Section = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
        Bits = static_cast<uint32_t *>(bits);
        Dc = CreateCompatibleDC(nullptr);
        if (Section && Dc)
        {
            OldBitmap = SelectObject(Dc, Section);
            std::fill(Bits, Bits + width * height, kBackground);
        }
    }

    ~GdiSurface()
    {
        if (Dc)
        {
            if (OldBitmap)
                SelectObject(Dc, OldBitmap);
            SelectPalette(Dc, static_cast<HPALETTE>(GetStockObject(DEFAULT_PALETTE)), FALSE);
            DeleteDC(Dc);
        }
        if (Section)
            DeleteObject(Section);
    }

    bool IsValid() const { return Section && Dc && OldBitmap; }

    // The pixel as 0xRRGGBB; the fourth byte of a 32-bit DIB is not a color
    uint32_t Pixel(int x, int y) const
    {
        GdiFlush();
        return Bits[y * Width + x] & 0x00FFFFFFu;
    }

    const int Width;
    const int Height;
    HDC Dc = nullptr;
    HBITMAP Section = nullptr;
    HGDIOBJ OldBitmap = nullptr;
    uint32_t *Bits = nullptr;
};

// The Editor's pixel formats (A8R8G8B8) for the test's time; other tests read the library's defaults
struct EditorPixelFormats
{
    EditorPixelFormats() { BitmapHelper::SetArgbPixelFormats(); }
    ~EditorPixelFormats()
    {
        set_rgb_shifts(Shifts[0], Shifts[1], Shifts[2], Shifts[3], Shifts[4], Shifts[5], Shifts[6], Shifts[7],
                       Shifts[8], Shifts[9], Shifts[10], Shifts[11], Shifts[12]);
    }

    const int Shifts[13] = {_rgb_r_shift_15, _rgb_g_shift_15, _rgb_b_shift_15, _rgb_r_shift_16, _rgb_g_shift_16,
                            _rgb_b_shift_16, _rgb_r_shift_24, _rgb_g_shift_24, _rgb_b_shift_24, _rgb_r_shift_32,
                            _rgb_g_shift_32, _rgb_b_shift_32, _rgb_a_shift_32};
};

// A 3x2 32-bit bitmap whose red, green and blue differ from each other and from every other pixel's
static uint32_t GdiTestColor(int x, int y)
{
    return 0xFF000000u | ((0x11u + 0x40u * x) << 16) | ((0x22u + 0x60u * y) << 8) | (0x33u + 0x10u * x + 0x30u * y);
}

static void FillGdiTestBitmap(Bitmap &bmp)
{
    for (int y = 0; y < bmp.GetHeight(); ++y)
        for (int x = 0; x < bmp.GetWidth(); ++x)
            bmp.PutPixel(x, y, GdiTestColor(x, y));
}

TEST(BitmapHelper, DrawToGdiCopiesEachPixelAtTheOffset)
{
    EditorPixelFormats formats;
    Bitmap src(3, 2, 32);
    FillGdiTestBitmap(src);
    GdiSurface surface(7, 5);
    ASSERT_TRUE(surface.IsValid());

    BitmapHelper::DrawToGdi(surface.Dc, &src, 2, 1);
    for (int y = 0; y < surface.Height; ++y)
    {
        for (int x = 0; x < surface.Width; ++x)
        {
            const bool inside = x >= 2 && x < 2 + 3 && y >= 1 && y < 1 + 2;
            const uint32_t expect = inside ? GdiTestColor(x - 2, y - 1) & 0x00FFFFFFu : GdiSurface::kBackground;
            EXPECT_EQ(surface.Pixel(x, y), expect) << "at " << x << "," << y;
        }
    }
}

TEST(BitmapHelper, StretchToGdiRepeatsEachPixel)
{
    EditorPixelFormats formats;
    Bitmap src(3, 2, 32);
    FillGdiTestBitmap(src);
    GdiSurface surface(9, 6);
    ASSERT_TRUE(surface.IsValid());

    // twice the size: each pixel becomes a 2x2 block
    BitmapHelper::StretchToGdi(surface.Dc, &src, 1, 1, 6, 4);
    for (int y = 0; y < surface.Height; ++y)
    {
        for (int x = 0; x < surface.Width; ++x)
        {
            const bool inside = x >= 1 && x < 1 + 6 && y >= 1 && y < 1 + 4;
            const uint32_t expect =
                inside ? GdiTestColor((x - 1) / 2, (y - 1) / 2) & 0x00FFFFFFu : GdiSurface::kBackground;
            EXPECT_EQ(surface.Pixel(x, y), expect) << "at " << x << "," << y;
        }
    }
}

// Channels across the whole byte range: a GDI palette gets each channel unchanged, so a palette of
// 6-bit channels (0-63) gives a GDI palette of 0-63 as well, not one scaled to 0-255
static void FillGdiTestPalette(PALETTE pal)
{
    for (int i = 0; i < PAL_SIZE; ++i)
    {
        pal[i].r = static_cast<unsigned char>(i);
        pal[i].g = static_cast<unsigned char>(255 - i);
        pal[i].b = static_cast<unsigned char>(i * 7);
        pal[i].a = 0;
    }
}

static void ExpectGdiPaletteEntries(HPALETTE hpal, const PALETTE pal)
{
    PALETTEENTRY entries[PAL_SIZE] = {};
    ASSERT_EQ(GetPaletteEntries(hpal, 0, PAL_SIZE, entries), static_cast<UINT>(PAL_SIZE));
    for (int i = 0; i < PAL_SIZE; ++i)
    {
        EXPECT_EQ(entries[i].peRed, pal[i].r) << "at " << i;
        EXPECT_EQ(entries[i].peGreen, pal[i].g) << "at " << i;
        EXPECT_EQ(entries[i].peBlue, pal[i].b) << "at " << i;
        EXPECT_EQ(entries[i].peFlags, 0) << "at " << i;
    }
}

TEST(BitmapHelper, CreateGdiPaletteCopiesTheChannels)
{
    PALETTE pal;
    FillGdiTestPalette(pal);
    HPALETTE hpal = static_cast<HPALETTE>(BitmapHelper::CreateGdiPalette(pal));
    ASSERT_NE(hpal, nullptr);
    ExpectGdiPaletteEntries(hpal, pal);
    DeleteObject(hpal);
}

TEST(BitmapHelper, SelectPaletteIntoGdiSelectsTheColorsAndMakesThemCurrent)
{
    PALETTE pal;
    FillGdiTestPalette(pal);
    GdiSurface surface(1, 1);
    ASSERT_TRUE(surface.IsValid());

    BitmapHelper::SelectPaletteIntoGdi(surface.Dc, pal);
    PALETTE current;
    memcpy(current, _current_palette, sizeof(PALETTE));
    // the current palette before the call; other tests read it
    unselect_palette();

    HPALETTE selected = static_cast<HPALETTE>(GetCurrentObject(surface.Dc, OBJ_PAL));
    ASSERT_NE(selected, nullptr);
    EXPECT_NE(selected, static_cast<HPALETTE>(GetStockObject(DEFAULT_PALETTE)));
    ExpectGdiPaletteEntries(selected, pal);
    for (int i = 0; i < PAL_SIZE; ++i)
    {
        EXPECT_EQ(current[i].r, pal[i].r) << "at " << i;
        EXPECT_EQ(current[i].g, pal[i].g) << "at " << i;
        EXPECT_EQ(current[i].b, pal[i].b) << "at " << i;
    }
}
#endif // AGS_PLATFORM_OS_WINDOWS
