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
#include <vector>

#include "data/sprite_utils.h"
#include "gtest/gtest.h"
#include "util/memory_compat.h"

using namespace AGS::Common;
using namespace AGS::DataUtil;

//-----------------------------------------------------------------------------
// HELPER FUNCTIONS
//-----------------------------------------------------------------------------

GameColorSettings GetDefColorSet32()
{
    GameColorSettings set;
    set.ColorDepth = kGameColorDepth_TrueColor;
    return set;
}

GameColorSettings GetDefColorSet16()
{
    GameColorSettings set;
    set.ColorDepth = kGameColorDepth_HighColor;
    return set;
}

GameColorSettings GetDefColorSet8()
{
    GameColorSettings set;
    set.ColorDepth = kGameColorDepth_Palette;
    return set;
}

SpriteData GetDefImport(int width, int height, int color_depth)
{
    SpriteData data;
    data.AlphaChannel = color_depth == 32;
    data.ColorDepth = color_depth;
    data.Height = height;
    data.ImportAlphaChannel = color_depth == 32;
    data.ImportHeight = height;
    data.ImportWidth = width;
    return data;
}

PixelBuffer GetDefPixels8(Palette &pal)
{
    // WARNING: remember that Allegro 4's palette operations
    // have 64-color-range precision, so all colors must be multiple of 4
    std::fill(pal.begin(), pal.end(), RGB{0, 0, 0, 0});
    // palette 0 is a default transparent slot
    pal[0] = {0, 0, 0};
    pal[1] = {255, 0, 0};
    pal[2] = {0, 255, 0};
    pal[3] = {0, 0, 255};
    pal[4] = {255, 255, 0};
    pal[5] = {255, 0, 255};
    pal[6] = {0, 255, 255};
    pal[7] = {255, 255, 255};
    pal[8] = {128, 0, 0};
    pal[9] = {0, 128, 0};
    pal[10] = {0, 0, 128};
    pal[11] = {128, 128, 0};
    pal[12] = {128, 0, 128};
    pal[13] = {0, 128, 128};
    pal[14] = {128, 128, 128};
    pal[15] = {64, 64, 64};
    pal[16] = {32, 32, 32};

    PixelBuffer image(4, 4, kPxFmt_Indexed8);
    uint8_t *pixels = reinterpret_cast<uint8_t *>(image.GetData());
    pixels[0] = 1; // top-left
    pixels[1] = 2;
    pixels[2] = 3;
    pixels[3] = 4; // top-right
    pixels[4] = 5;
    pixels[5] = 0;
    pixels[6] = 7;
    pixels[7] = 8;
    pixels[8] = 9;
    pixels[9] = 0;
    pixels[10] = 11;
    pixels[11] = 12;
    pixels[12] = 13; // bottom-left
    pixels[13] = 14;
    pixels[14] = 15;
    pixels[15] = 16; // bottom-right
    return image;
}

PixelBuffer GetDefPixels16()
{
    PixelBuffer image(4, 4, kPxFmt_R5G6B5);
    uint16_t *pixels = reinterpret_cast<uint16_t *>(image.GetData());
    pixels[0] = 0xFFFF; // top-left
    pixels[1] = 0x5555;
    pixels[2] = MASK_COLOR_16;
    pixels[3] = 0xEEEE; // top-right
    pixels[4] = 0xFFFF;
    pixels[5] = 0xEEEE;
    pixels[6] = 0xDDDD;
    pixels[7] = MASK_COLOR_16;
    pixels[8] = 0xDDDD;
    pixels[9] = 0xEEEE;
    pixels[10] = 0x7777;
    pixels[11] = 0xFFFF;
    pixels[12] = 0xDDDD; // bottom-left
    pixels[13] = 0xAAAA;
    pixels[14] = MASK_COLOR_16;
    pixels[15] = 0xCCCC; // bottom-right
    return image;
}

PixelBuffer GetDefPixels32()
{
    PixelBuffer image(4, 4, kPxFmt_A8R8G8B8);
    uint32_t *pixels = reinterpret_cast<uint32_t *>(image.GetData());
    pixels[0] = 0xFFFFFFFF; // top-left
    pixels[1] = 0x00555555;
    pixels[2] = MASK_COLOR_32;
    pixels[3] = 0xFFEEEEEE; // top-right
    pixels[4] = 0xFFFFFFFF;
    pixels[5] = 0xFFEEEEEE;
    pixels[6] = 0xFFDDDDDD;
    pixels[7] = MASK_COLOR_32;
    pixels[8] = 0xFFDDDDDD;
    pixels[9] = 0xFFEEEEEE;
    pixels[10] = 0x00777777;
    pixels[11] = 0xFFFFFFFF;
    pixels[12] = 0xFFDDDDDD; // bottom-left
    pixels[13] = 0x00AAAAAA;
    pixels[14] = MASK_COLOR_32;
    pixels[15] = 0xFFCCCCCC; // bottom-right
    return image;
}

template <typename PxType>
void TestPixelData4x4(const BitmapData &bm_expect, const BitmapData &bm_result)
{
    const PxType *expect_p = reinterpret_cast<const PxType *>(bm_expect.GetData());
    const PxType *result_p = reinterpret_cast<const PxType *>(bm_result.GetData());
    for (size_t i = 0; i < 16; ++i)
        EXPECT_EQ(expect_p[i], result_p[i])
            << "[" << i << "]: expect " << expect_p[i] << " (0x" << std::hex << expect_p[i] << ") got " << std::dec
            << result_p[i] << std::hex << " (0x" << result_p[i] << ")";
}

PixelBuffer ImportDefault8Sprite(const GameColorSettings *use_color_set, const RoomPaletteCache *room_pal_cache,
                                 int room_to_use, GameColorDepth convert_to_depth = kGameColorDepth_Palette,
                                 SpriteImportTransparency trans = kSpriteImport_LeaveAsIs)
{
    Palette pal;
    PixelBuffer image = GetDefPixels8(pal);
    // If we are going to "import" this 8-bit sprite into 8-bit destination
    // then we must convert its palette to Allegro 4's 16-bit RGB palette,
    // otherwise some color algorithms will break (e.g. bestfit_color).
    if (convert_to_depth == kGameColorDepth_Palette)
    {
        for (auto &p : pal)
        {
            p.r /= 4;
            p.g /= 4;
            p.b /= 4;
            p.a /= 4;
        }
    }

    PixelBuffer dest;
    GameColorSettings set;
    if (use_color_set)
        set = *use_color_set;
    else
        set = GetDefColorSet8();
    set.ColorDepth = convert_to_depth;
    SpriteData sprite = GetDefImport(4, 4, 8);
    if (use_color_set)
        sprite.RemapToGamePalette = true;
    if (room_pal_cache)
    {
        sprite.RemapToRoomPalette = true;
        sprite.ColorsLockedToRoom = room_to_use;
    }
    sprite.TransparentColor = trans;
    const auto *src_data = image.GetData();
    HError err = ConvertSpriteForGame(image, &pal, dest, set, room_pal_cache, sprite);
    EXPECT_TRUE(err);
    EXPECT_TRUE(dest.GetData() != nullptr);
    if (convert_to_depth == kGameColorDepth_Palette)
        EXPECT_EQ(src_data, dest.GetData()); // no format conversion, moved original buffer
    else
        EXPECT_NE(src_data, dest.GetData()); // format conversion, created new buffer
    return dest;
}

PixelBuffer ImportDefault8Sprite(GameColorDepth convert_to_depth = kGameColorDepth_Palette,
                                 SpriteImportTransparency trans = kSpriteImport_LeaveAsIs)
{
    return ImportDefault8Sprite(nullptr, nullptr, -1, convert_to_depth, trans);
}

PixelBuffer ImportDefault16Sprite(GameColorDepth convert_to_depth = kGameColorDepth_HighColor,
                                  SpriteImportTransparency trans = kSpriteImport_LeaveAsIs)
{
    auto image = GetDefPixels16();
    PixelBuffer dest;
    auto set = GetDefColorSet16();
    set.ColorDepth = convert_to_depth;
    SpriteData sprite = GetDefImport(4, 4, 16);
    sprite.TransparentColor = trans;
    const auto *src_data = image.GetData();
    HError err = ConvertSpriteForGame(image, nullptr, dest, set, nullptr, sprite);
    EXPECT_TRUE(err);
    EXPECT_TRUE(dest.GetData() != nullptr);
    if (convert_to_depth == kGameColorDepth_HighColor)
        EXPECT_EQ(src_data, dest.GetData()); // no format conversion, moved original buffer
    else
        EXPECT_NE(src_data, dest.GetData()); // format conversion, created new buffer
    return dest;
}

PixelBuffer ImportDefault32Sprite(GameColorDepth convert_to_depth = kGameColorDepth_TrueColor,
                                  SpriteImportTransparency trans = kSpriteImport_LeaveAsIs)
{
    auto image = GetDefPixels32();
    PixelBuffer dest;
    auto set = GetDefColorSet32();
    set.ColorDepth = convert_to_depth;
    SpriteData sprite = GetDefImport(4, 4, 32);
    sprite.TransparentColor = trans;
    const auto *src_data = image.GetData();
    HError err = ConvertSpriteForGame(image, nullptr, dest, set, nullptr, sprite);
    EXPECT_TRUE(err);
    EXPECT_TRUE(dest.GetData() != nullptr);
    if (convert_to_depth == kGameColorDepth_TrueColor)
        EXPECT_EQ(src_data, dest.GetData()); // no format conversion, moved original buffer
    else
        EXPECT_NE(src_data, dest.GetData()); // format conversion, created new buffer
    return dest;
}

//-----------------------------------------------------------------------------
// TESTS
//-----------------------------------------------------------------------------

TEST(SpriteImport, DirectImportNoConversion8)
{
    auto dest = ImportDefault8Sprite();
    EXPECT_EQ(4 * 4, dest.GetDataSize());
}

TEST(SpriteImport, DirectImportNoConversion16)
{
    auto dest = ImportDefault16Sprite();
    EXPECT_EQ(4 * 4 * 2, dest.GetDataSize());
}

TEST(SpriteImport, DirectImportNoConversion32)
{
    auto dest = ImportDefault32Sprite();
    EXPECT_EQ(4 * 4 * 4, dest.GetDataSize());
}

TEST(SpriteImport, DirectImportConvert8To16)
{
    auto dest = ImportDefault8Sprite(kGameColorDepth_HighColor);
    EXPECT_EQ(kPxFmt_R5G6B5, dest.GetFormat());
    EXPECT_EQ(4 * 4 * 2, dest.GetDataSize());

    auto image2 = PixelBuffer(4, 4, kPxFmt_R5G6B5);
    uint16_t *pixels = reinterpret_cast<uint16_t *>(image2.GetData());
    pixels[0] = makecol16(255, 0, 0);
    pixels[1] = makecol16(0, 255, 0);
    pixels[2] = makecol16(0, 0, 255);
    pixels[3] = makecol16(255, 255, 0);
    pixels[4] = 0xF83F; //(255, 0, 255) => (255, 4, 255) prevent becoming MASK_COLOR_16 (see Convert8BitToHiColor)
    pixels[5] = MASK_COLOR_16;
    pixels[6] = makecol16(255, 255, 255);
    pixels[7] = makecol16(128, 0, 0);
    pixels[8] = makecol16(0, 128, 0);
    pixels[9] = MASK_COLOR_16;
    pixels[10] = makecol16(128, 128, 0);
    pixels[11] = makecol16(128, 0, 128);
    pixels[12] = makecol16(0, 128, 128);
    pixels[13] = makecol16(128, 128, 128);
    pixels[14] = makecol16(64, 64, 64);
    pixels[15] = makecol16(32, 32, 32);

    TestPixelData4x4<uint16_t>(image2, dest);
}

TEST(SpriteImport, DirectImportConvert8To32)
{
    auto dest = ImportDefault8Sprite(kGameColorDepth_TrueColor);
    EXPECT_EQ(kPxFmt_A8R8G8B8, dest.GetFormat());
    EXPECT_EQ(4 * 4 * 4, dest.GetDataSize());

    auto image2 = PixelBuffer(4, 4, kPxFmt_A8R8G8B8);
    uint32_t *pixels = reinterpret_cast<uint32_t *>(image2.GetData());
    pixels[0] = 0xFFFF0000;
    pixels[1] = 0xFF00FF00;
    pixels[2] = 0xFF0000FF;
    pixels[3] = 0xFFFFFF00;
    pixels[4] = 0xFFFF01FF; // (255, 0, 255) => (255, 1, 255): an opaque magenta would be the mask in a 16-bit copy
    pixels[5] = MASK_COLOR_32;
    pixels[6] = 0xFFFFFFFF;
    pixels[7] = 0xFF800000;
    pixels[8] = 0xFF008000;
    pixels[9] = MASK_COLOR_32;
    pixels[10] = 0xFF808000;
    pixels[11] = 0xFF800080;
    pixels[12] = 0xFF008080;
    pixels[13] = 0xFF808080;
    pixels[14] = 0xFF404040;
    pixels[15] = 0xFF202020;

    TestPixelData4x4<uint32_t>(image2, dest);
}

// An 8-bit image whose palette has alpha, imported with its alpha channel into a 32-bit game: every
// pixel takes the ARGB of its palette entry, row by row. A write past the last row shows as a heap
// corruption (the CRT's check, ASan), not as a failed expectation.
TEST(SpriteImport, DirectImportConvert8WithAlphaTo32)
{
    Palette pal;
    std::fill(pal.begin(), pal.end(), RGB{0, 0, 0, 0});
    pal[1] = {255, 0, 0, 255};
    pal[2] = {0, 255, 0, 128};
    pal[3] = {0, 0, 255, 64};
    pal[4] = {255, 255, 255, 255};
    pal[5] = {128, 128, 0, 200};
    pal[6] = {16, 32, 48, 32};
    constexpr int kWidth = 3;
    constexpr int kHeight = 4;
    const uint8_t indices[kHeight][kWidth] = {{1, 2, 3}, {4, 5, 6}, {0, 6, 1}, {3, 0, 5}};
    PixelBuffer image(kWidth, kHeight, kPxFmt_Indexed8);
    for (int y = 0; y < kHeight; ++y)
    {
        for (int x = 0; x < kWidth; ++x)
        {
            image.GetLine(y)[x] = indices[y][x];
        }
    }

    SpriteData sprite = GetDefImport(kWidth, kHeight, 8);
    sprite.ImportAlphaChannel = true;
    PixelBuffer dest;
    HError err = ConvertSpriteForGame(image, &pal, dest, GetDefColorSet32(), nullptr, sprite);
    ASSERT_TRUE(err);
    ASSERT_EQ(kPxFmt_A8R8G8B8, dest.GetFormat());
    ASSERT_EQ(kWidth * 4u, dest.GetStride());
    ASSERT_EQ(kWidth * kHeight * 4u, dest.GetDataSize());

    // 0xAARRGGBB by the shifts SpriteImportEnv sets; the entry with zero alpha becomes the mask color
    const uint32_t argb[] = {MASK_COLOR_32, 0xFFFF0000, 0x8000FF00, 0x400000FF, 0xFFFFFFFF, 0xC8808000, 0x20102030};
    for (int y = 0; y < kHeight; ++y)
    {
        const uint32_t *line = reinterpret_cast<const uint32_t *>(dest.GetLine(y));
        for (int x = 0; x < kWidth; ++x)
        {
            EXPECT_EQ(argb[indices[y][x]], line[x]) << "pixel (" << x << ", " << y << ")";
        }
    }
}

// A 15-bit image (GDI+ gives a 16-bit BMP so) is widened as the editor's blit widens it, straight to 32 bits;
// it was refused ("Failed to convert an input image")
TEST(SpriteImport, Convert15To16And32)
{
    const uint16_t src[4] = {MASK_COLOR_15, 0x01E0, 0x7FFF, 0x0421};
    for (const GameColorDepth depth : {kGameColorDepth_HighColor, kGameColorDepth_TrueColor})
    {
        PixelBuffer image(4, 1, kPxFmt_R5G5B5);
        std::memcpy(image.GetData(), src, sizeof(src));
        GameColorSettings set = GetDefColorSet32();
        set.ColorDepth = depth;
        SpriteData sprite = GetDefImport(4, 1, 15);
        sprite.TransparentColor = kSpriteImport_LeaveAsIs;
        PixelBuffer dest;
        HError err = ConvertSpriteForGame(image, nullptr, dest, set, nullptr, sprite);
        ASSERT_TRUE(err) << err->FullMessage().GetCStr();
        if (depth == kGameColorDepth_HighColor)
        {
            ASSERT_EQ(kPxFmt_R5G6B5, dest.GetFormat());
            const uint16_t *px = reinterpret_cast<const uint16_t *>(dest.GetData());
            EXPECT_EQ(MASK_COLOR_16, px[0]);
            EXPECT_EQ(0x03C0, px[1]); // green 15 of 31: 123, 30 of 63
            EXPECT_EQ(0xFFFF, px[2]);
            EXPECT_EQ(0x0841, px[3]);
        }
        else
        {
            ASSERT_EQ(kPxFmt_A8R8G8B8, dest.GetFormat());
            const uint32_t *px = reinterpret_cast<const uint32_t *>(dest.GetData());
            EXPECT_EQ(static_cast<uint32_t>(MASK_COLOR_32), px[0]);
            EXPECT_EQ(0xFF007B00u, px[1]); // 123 straight, not 121 through 16 bits
            EXPECT_EQ(0xFFFFFFFFu, px[2]);
            EXPECT_EQ(0xFF080808u, px[3]);
        }
    }
}

// Magenta of a 24-bit image is the mask color in a 32-bit game, as it is from 15 and 16 bits and in a 16-bit game;
// it was opaque magenta. Without transparency it stays opaque magenta.
TEST(SpriteImport, Convert24MagentaTo32)
{
    const uint8_t src[6] = {0xFF, 0x00, 0xFF, 0x30, 0x20, 0x10}; // B, G, R
    for (const SpriteImportTransparency trans : {kSpriteImport_LeaveAsIs, kSpriteImport_NoTransparency})
    {
        PixelBuffer image(2, 1, kPxFmt_R8G8B8);
        std::memcpy(image.GetData(), src, sizeof(src));
        SpriteData sprite = GetDefImport(2, 1, 24);
        sprite.TransparentColor = trans;
        PixelBuffer dest;
        HError err = ConvertSpriteForGame(image, nullptr, dest, GetDefColorSet32(), nullptr, sprite);
        ASSERT_TRUE(err);
        const uint32_t *px = reinterpret_cast<const uint32_t *>(dest.GetData());
        EXPECT_EQ(trans == kSpriteImport_LeaveAsIs ? static_cast<uint32_t>(MASK_COLOR_32) : 0xFFFF00FFu, px[0]);
        EXPECT_EQ(0xFF102030u, px[1]);
    }
}

// The palette index chosen as transparent in a 32-bit game: its color is looked for opaque, as the converted
// pixels are; it was looked for without alpha and found nowhere. The pixels of index 0, the mask color until then,
// are visible ones: entry 0's color, opaque.
TEST(SpriteImport, PaletteIndexTransparencyIn32)
{
    Palette pal;
    std::fill(pal.begin(), pal.end(), RGB{0, 0, 0, 0});
    pal[0] = {8, 8, 8, 255};
    pal[1] = {80, 80, 80, 255};
    pal[2] = {160, 160, 160, 255};
    PixelBuffer image(3, 1, kPxFmt_Indexed8);
    const uint8_t indices[3] = {1, 2, 0};
    std::memcpy(image.GetData(), indices, 3);
    SpriteData sprite = GetDefImport(3, 1, 8);
    sprite.ImportAlphaChannel = false;
    sprite.TransparentColor = kSpriteImport_PaletteIndex;
    sprite.TransparentColorIndex = 2;
    PixelBuffer dest;
    HError err = ConvertSpriteForGame(image, &pal, dest, GetDefColorSet32(), nullptr, sprite);
    ASSERT_TRUE(err);
    const uint32_t *px = reinterpret_cast<const uint32_t *>(dest.GetData());
    EXPECT_EQ(0xFF505050u, px[0]);
    EXPECT_EQ(static_cast<uint32_t>(MASK_COLOR_32), px[1]);
    EXPECT_EQ(0xFF080808u, px[2]);
}

// A 1- or 4-bit image is indexed as an 8-bit one: its chosen palette index is transparent, and its index 0 takes
// entry 0's color; it was treated as an image of more bits (the mask color transparent, index 0 black)
TEST(SpriteImport, PaletteIndexTransparencyOf4Bit)
{
    Palette pal;
    std::fill(pal.begin(), pal.end(), RGB{0, 0, 0, 0});
    pal[0] = {8, 8, 8, 255};
    pal[1] = {80, 80, 80, 255};
    pal[2] = {160, 160, 160, 255};
    PixelBuffer image(3, 1, kPxFmt_Indexed4);
    const uint8_t packed[2] = {0x12, 0x00}; // 1, 2, 0
    std::memcpy(image.GetData(), packed, 2);
    SpriteData sprite = GetDefImport(3, 1, 4);
    sprite.TransparentColor = kSpriteImport_PaletteIndex;
    sprite.TransparentColorIndex = 2;
    PixelBuffer dest;
    HError err = ConvertSpriteForGame(image, &pal, dest, GetDefColorSet16(), nullptr, sprite);
    ASSERT_TRUE(err);
    ASSERT_EQ(kPxFmt_R5G6B5, dest.GetFormat());
    const uint16_t *px = reinterpret_cast<const uint16_t *>(dest.GetData());
    EXPECT_EQ(makecol16(80, 80, 80), px[0]);
    EXPECT_EQ(MASK_COLOR_16, px[1]);
    EXPECT_EQ(makecol16(8, 8, 8), px[2]);
}

// An indexed image whose palette has an entry of alpha 0 (1) and a half-transparent one (2), in a 32-bit game:
// indices 3 (the top left corner's color), 1, 2, 0
static PixelBuffer IndexedWithPaletteAlpha(Palette &pal)
{
    std::fill(pal.begin(), pal.end(), RGB{0, 0, 0, 0});
    pal[0] = {8, 8, 8, 255};
    pal[1] = {80, 80, 80, 0};
    pal[2] = {160, 160, 160, 128};
    pal[3] = {200, 10, 10, 255};
    PixelBuffer image(4, 1, kPxFmt_Indexed8);
    const uint8_t indices[4] = {3, 1, 2, 0};
    std::memcpy(image.GetData(), indices, 4);
    return image;
}

static std::vector<uint32_t> ConvertWithPaletteAlpha(SpriteImportTransparency transparency, bool alpha)
{
    Palette pal;
    PixelBuffer image = IndexedWithPaletteAlpha(pal);
    SpriteData sprite = GetDefImport(4, 1, 8);
    sprite.ImportAlphaChannel = alpha;
    sprite.TransparentColor = transparency;
    sprite.TransparentColorIndex = 2;
    PixelBuffer dest;
    HError err = ConvertSpriteForGame(image, &pal, dest, GetDefColorSet32(), nullptr, sprite);
    EXPECT_TRUE(err);
    if (!err || dest.GetColorDepth() != 32)
        return {};
    const uint32_t *px = reinterpret_cast<const uint32_t *>(dest.GetData());
    return std::vector<uint32_t>(px, px + 4);
}

// A corner's color made transparent: with the alpha channel imported, the pixels of the entry of alpha 0 stay
// invisible (0); without it, alpha is ignored and they show palette entry 0's color, opaque, which the
// normalization made the entry of alpha 0
TEST(SpriteImport, CornerTransparencyWithPaletteAlpha)
{
    const uint32_t mask = static_cast<uint32_t>(MASK_COLOR_32);
    EXPECT_EQ(ConvertWithPaletteAlpha(kSpriteImport_TopLeft, true),
              (std::vector<uint32_t>{mask, 0u, 0x80A0A0A0u, 0xFF080808u}));
    EXPECT_EQ(ConvertWithPaletteAlpha(kSpriteImport_TopLeft, false),
              (std::vector<uint32_t>{mask, 0xFF505050u, 0xFFA0A0A0u, 0xFF080808u}));
}

// The chosen palette index of a half-transparent entry: with the alpha channel imported, its pixels have the
// entry's alpha and become transparent, and those of the entry of alpha 0 stay invisible; without it, alpha is
// ignored
TEST(SpriteImport, PaletteIndexTransparencyWithPaletteAlpha)
{
    const uint32_t mask = static_cast<uint32_t>(MASK_COLOR_32);
    EXPECT_EQ(ConvertWithPaletteAlpha(kSpriteImport_PaletteIndex, true),
              (std::vector<uint32_t>{0xFFC80A0Au, 0u, mask, 0xFF080808u}));
    EXPECT_EQ(ConvertWithPaletteAlpha(kSpriteImport_PaletteIndex, false),
              (std::vector<uint32_t>{0xFFC80A0Au, 0xFF505050u, mask, 0xFF080808u}));
}

// SpriteImportColorDepth.Indexed8Bit in a true color game: the indices are kept, not remapped; a deeper image is
// refused. It was converted to the game's depth.
TEST(SpriteImport, ImportColorDepth8InATrueColorGame)
{
    Palette pal;
    std::fill(pal.begin(), pal.end(), RGB{0, 0, 0, 0});
    pal[1] = {80, 80, 80, 255};
    pal[3] = {160, 160, 160, 255};
    PixelBuffer image(4, 1, kPxFmt_Indexed8);
    const uint8_t indices[4] = {1, 3, 0, 1};
    std::memcpy(image.GetData(), indices, 4);
    SpriteData sprite = GetDefImport(4, 1, 8);
    sprite.ImportColorDepth = 8;
    sprite.RemapToGamePalette = true;
    sprite.TransparentColor = kSpriteImport_LeaveAsIs;
    PixelBuffer dest;
    HError err = ConvertSpriteForGame(image, &pal, dest, GetDefColorSet32(), nullptr, sprite);
    ASSERT_TRUE(err);
    ASSERT_EQ(kPxFmt_Indexed8, dest.GetFormat());
    EXPECT_EQ(0, std::memcmp(dest.GetData(), indices, 4));

    PixelBuffer deep = GetDefPixels32();
    PixelBuffer not_converted;
    err = ConvertSpriteForGame(deep, nullptr, not_converted, GetDefColorSet32(), nullptr, sprite);
    EXPECT_FALSE(err);
}

TEST(SpriteImport, DirectImportConvert16To32)
{
    auto dest = ImportDefault16Sprite(kGameColorDepth_TrueColor);
    EXPECT_EQ(kPxFmt_A8R8G8B8, dest.GetFormat());
    EXPECT_EQ(4 * 4 * 4, dest.GetDataSize());
}

TEST(SpriteImport, DirectImportConvert32To16)
{
    auto dest = ImportDefault32Sprite(kGameColorDepth_HighColor);
    EXPECT_EQ(kPxFmt_R5G6B5, dest.GetFormat());
    EXPECT_EQ(4 * 4 * 2, dest.GetDataSize());
}

TEST(SpriteImport, Transparency8LeaveAsIs)
{
    auto dest = ImportDefault8Sprite(kGameColorDepth_Palette, kSpriteImport_LeaveAsIs);

    Palette pal2;
    auto image2 = GetDefPixels8(pal2);
    uint16_t *pixels = reinterpret_cast<uint16_t *>(image2.GetData());

    TestPixelData4x4<uint8_t>(image2, dest);
}

TEST(SpriteImport, Transparency16LeaveAsIs)
{
    auto dest = ImportDefault16Sprite(kGameColorDepth_HighColor, kSpriteImport_LeaveAsIs);

    auto image2 = GetDefPixels16();
    uint16_t *pixels = reinterpret_cast<uint16_t *>(image2.GetData());

    TestPixelData4x4<uint16_t>(image2, dest);
}

TEST(SpriteImport, Transparency32LeaveAsIs)
{
    auto dest = ImportDefault32Sprite(kGameColorDepth_TrueColor, kSpriteImport_LeaveAsIs);

    auto image2 = GetDefPixels32();
    // Even though the import spec is LeaveAsIs, the conversion replaces
    // any zero-alpha pixels with the mask color (0x00FF00FF)
    uint32_t *pixels = reinterpret_cast<uint32_t *>(image2.GetData());
    pixels[1] = MASK_COLOR_32;  // 0x00555555 -> MASK_COLOR_32
    pixels[10] = MASK_COLOR_32; // 0x00777777 -> MASK_COLOR_32
    pixels[13] = MASK_COLOR_32; // 0x00AAAAAA -> MASK_COLOR_32

    TestPixelData4x4<uint32_t>(image2, dest);
}

TEST(SpriteImport, Transparency32To16LeaveAsIs)
{
    // When a 32-bit image is converted to 16-bit, pixels with zero alpha
    // and opaque magenta become the 16-bit mask color, while a semi-transparent
    // magenta is kept as a visible near-magenta color.
    PixelBuffer image(4, 4, kPxFmt_A8R8G8B8);
    uint32_t *src_px = reinterpret_cast<uint32_t *>(image.GetData());
    for (size_t i = 0; i < 16; ++i)
        src_px[i] = 0xFF000000;
    src_px[0] = 0xFFFFFFFF;
    src_px[1] = 0x00555555;    // zero alpha
    src_px[2] = MASK_COLOR_32; // zero alpha magenta
    src_px[3] = 0xFFFF00FF;    // opaque magenta
    src_px[4] = 0x80FF00FF;    // semi-transparent magenta
    src_px[5] = 0xFF4080C0;

    PixelBuffer dest;
    auto set = GetDefColorSet32();
    set.ColorDepth = kGameColorDepth_HighColor;
    SpriteData sprite = GetDefImport(4, 4, 32);
    sprite.TransparentColor = kSpriteImport_LeaveAsIs;
    HError err = ConvertSpriteForGame(image, nullptr, dest, set, nullptr, sprite);
    ASSERT_TRUE(err);
    ASSERT_EQ(kPxFmt_R5G6B5, dest.GetFormat());

    PixelBuffer image2(4, 4, kPxFmt_R5G6B5);
    uint16_t *pixels = reinterpret_cast<uint16_t *>(image2.GetData());
    for (size_t i = 0; i < 16; ++i)
        pixels[i] = 0;
    pixels[0] = makecol16(255, 255, 255);
    pixels[1] = MASK_COLOR_16;
    pixels[2] = MASK_COLOR_16;
    pixels[3] = MASK_COLOR_16;
    pixels[4] = 0xF83F; // (255, 0, 255) => (255, 4, 255) prevent becoming MASK_COLOR_16
    pixels[5] = makecol16(0x40, 0x80, 0xC0);

    TestPixelData4x4<uint16_t>(image2, dest);
}

TEST(SpriteImport, Transparency8NoTransparency)
{
    auto dest = ImportDefault8Sprite(kGameColorDepth_Palette, kSpriteImport_NoTransparency);

    Palette pal2;
    auto image2 = GetDefPixels8(pal2);
    // Replace color 0 with 16 (alternate black)
    uint8_t *pixels = reinterpret_cast<uint8_t *>(image2.GetData());
    pixels[5] = 16;
    pixels[9] = 16;

    TestPixelData4x4<uint8_t>(image2, dest);
}

TEST(SpriteImport, Transparency16NoTransparency)
{
    auto dest = ImportDefault16Sprite(kGameColorDepth_HighColor, kSpriteImport_NoTransparency);

    auto image2 = GetDefPixels16();
    // No transparency import replaces mask color pixels with the nearest color
    uint16_t *pixels = reinterpret_cast<uint16_t *>(image2.GetData());
    pixels[2] = MASK_COLOR_16 - 1;
    pixels[7] = MASK_COLOR_16 - 1;
    pixels[14] = MASK_COLOR_16 - 1;

    TestPixelData4x4<uint16_t>(image2, dest);
}

TEST(SpriteImport, Transparency32NoTransparency)
{
    auto dest = ImportDefault32Sprite(kGameColorDepth_TrueColor, kSpriteImport_NoTransparency);

    auto image2 = GetDefPixels32();
    // Zero alpha pixels are first replaced with the mask color
    // No transparency import replaces any mask color pixels with the nearest color
    uint32_t *pixels = reinterpret_cast<uint32_t *>(image2.GetData());
    pixels[1] = MASK_COLOR_32 - 1;  // 0x00555555 -> MASK_COLOR_32 -> NO TRANS
    pixels[2] = MASK_COLOR_32 - 1;  // MASK_COLOR_32 -> NO TRANS
    pixels[7] = MASK_COLOR_32 - 1;  // MASK_COLOR_32 -> NO TRANS
    pixels[10] = MASK_COLOR_32 - 1; // 0x00777777 -> MASK_COLOR_32 -> NO TRANS
    pixels[13] = MASK_COLOR_32 - 1; // 0x00AAAAAA -> MASK_COLOR_32 -> NO TRANS
    pixels[14] = MASK_COLOR_32 - 1; // MASK_COLOR_32 -> NO TRANS

    TestPixelData4x4<uint32_t>(image2, dest);
}

TEST(SpriteImport, Transparency8TopLeft)
{
    auto dest = ImportDefault8Sprite(kGameColorDepth_Palette, kSpriteImport_TopLeft);

    Palette pal2;
    auto image2 = GetDefPixels8(pal2);
    // Replace top-left pixel values with 0
    // Replace color 0 with 16 (alternate black)
    uint8_t *pixels = reinterpret_cast<uint8_t *>(image2.GetData());
    pixels[0] = 0;
    pixels[5] = 16;
    pixels[9] = 16;

    TestPixelData4x4<uint8_t>(image2, dest);
}

TEST(SpriteImport, Transparency16TopLeft)
{
    auto dest = ImportDefault16Sprite(kGameColorDepth_HighColor, kSpriteImport_TopLeft);

    auto image2 = GetDefPixels16();
    // Pick top-left pixel's value and replace all pixels with this value to the mask color
    // Existing mask color pixels are replaced with zero-alpha black
    uint16_t *pixels = reinterpret_cast<uint16_t *>(image2.GetData());
    pixels[0] = MASK_COLOR_16;
    pixels[2] = 0;
    pixels[4] = MASK_COLOR_16;
    pixels[7] = 0;
    pixels[11] = MASK_COLOR_16;
    pixels[14] = 0;

    TestPixelData4x4<uint16_t>(image2, dest);
}

TEST(SpriteImport, Transparency32TopLeft)
{
    auto dest = ImportDefault32Sprite(kGameColorDepth_TrueColor, kSpriteImport_TopLeft);

    auto image2 = GetDefPixels32();
    // Pick top-left pixel's value and replace all pixels with this value to the mask color;
    // Existing mask color pixels (and zero-alpha pixels) are replaced with zero-alpha black
    uint32_t *pixels = reinterpret_cast<uint32_t *>(image2.GetData());
    pixels[0] = MASK_COLOR_32;
    pixels[1] = 0;
    pixels[2] = 0;
    pixels[4] = MASK_COLOR_32;
    pixels[7] = 0;
    pixels[10] = 0;
    pixels[11] = MASK_COLOR_32;
    pixels[13] = 0;
    pixels[14] = 0;

    TestPixelData4x4<uint32_t>(image2, dest);
}

TEST(SpriteImport, Transparency8TopRight)
{
    auto dest = ImportDefault8Sprite(kGameColorDepth_Palette, kSpriteImport_TopRight);

    Palette pal2;
    auto image2 = GetDefPixels8(pal2);
    // Replace top-right pixel values with 0
    // Replace color 0 with 16 (alternate black)
    uint8_t *pixels = reinterpret_cast<uint8_t *>(image2.GetData());
    pixels[3] = 0;
    pixels[5] = 16;
    pixels[9] = 16;

    TestPixelData4x4<uint8_t>(image2, dest);
}

TEST(SpriteImport, Transparency16TopRight)
{
    auto dest = ImportDefault16Sprite(kGameColorDepth_HighColor, kSpriteImport_TopRight);

    auto image2 = GetDefPixels16();
    // Pick top-right pixel's value and replace all pixels with this value to the mask color
    // Existing mask color pixels are replaced with zero-alpha black
    uint16_t *pixels = reinterpret_cast<uint16_t *>(image2.GetData());
    pixels[2] = 0;
    pixels[3] = MASK_COLOR_16; // top-right
    pixels[5] = MASK_COLOR_16;
    pixels[7] = 0;
    pixels[9] = MASK_COLOR_16;
    pixels[14] = 0;

    TestPixelData4x4<uint16_t>(image2, dest);
}

TEST(SpriteImport, Transparency32TopRight)
{
    auto dest = ImportDefault32Sprite(kGameColorDepth_TrueColor, kSpriteImport_TopRight);

    auto image2 = GetDefPixels32();
    // Pick top-right pixel's value and replace all pixels with this value to the mask color;
    // Existing mask color pixels (and zero-alpha pixels) are replaced with zero-alpha black
    uint32_t *pixels = reinterpret_cast<uint32_t *>(image2.GetData());
    pixels[1] = 0;
    pixels[2] = 0;
    pixels[3] = MASK_COLOR_32; // top-right
    pixels[5] = MASK_COLOR_32;
    pixels[7] = 0;
    pixels[9] = MASK_COLOR_32;
    pixels[10] = 0;
    pixels[13] = 0;
    pixels[14] = 0;

    TestPixelData4x4<uint32_t>(image2, dest);
}

TEST(SpriteImport, Transparency8BottomLeft)
{
    auto dest = ImportDefault8Sprite(kGameColorDepth_Palette, kSpriteImport_BottomLeft);

    Palette pal2;
    auto image2 = GetDefPixels8(pal2);
    // Replace bottom-left pixel values with 0
    // Replace color 0 with 16 (alternate black)
    uint8_t *pixels = reinterpret_cast<uint8_t *>(image2.GetData());
    pixels[5] = 16;
    pixels[9] = 16;
    pixels[12] = 0;

    TestPixelData4x4<uint8_t>(image2, dest);
}

TEST(SpriteImport, Transparency16BottomLeft)
{
    auto dest = ImportDefault16Sprite(kGameColorDepth_HighColor, kSpriteImport_BottomLeft);

    auto image2 = GetDefPixels16();
    // Pick top-right pixel's value and replace all pixels with this value to the mask color
    // Existing mask color pixels are replaced with zero-alpha black
    uint16_t *pixels = reinterpret_cast<uint16_t *>(image2.GetData());
    pixels[2] = 0;
    pixels[6] = MASK_COLOR_16;
    pixels[7] = 0;
    pixels[8] = MASK_COLOR_16;
    pixels[12] = MASK_COLOR_16; // bottom-left
    pixels[14] = 0;

    TestPixelData4x4<uint16_t>(image2, dest);
}

TEST(SpriteImport, Transparency32BottomLeft)
{
    auto dest = ImportDefault32Sprite(kGameColorDepth_TrueColor, kSpriteImport_BottomLeft);

    auto image2 = GetDefPixels32();
    // Pick top-right pixel's value and replace all pixels with this value to the mask color;
    // Existing mask color pixels (and zero-alpha pixels) are replaced with zero-alpha black
    uint32_t *pixels = reinterpret_cast<uint32_t *>(image2.GetData());
    pixels[1] = 0;
    pixels[2] = 0;
    pixels[6] = MASK_COLOR_32;
    pixels[7] = 0;
    pixels[8] = MASK_COLOR_32;
    pixels[10] = 0;
    pixels[12] = MASK_COLOR_32;
    pixels[13] = 0;
    pixels[14] = 0;

    TestPixelData4x4<uint32_t>(image2, dest);
}

TEST(SpriteImport, Transparency8BottomRight)
{
    auto dest = ImportDefault8Sprite(kGameColorDepth_Palette, kSpriteImport_BottomRight);

    Palette pal2;
    auto image2 = GetDefPixels8(pal2);
    // Replace bottom-left pixel values with 0
    // Replace color 0 with 16 (alternate black)
    uint8_t *pixels = reinterpret_cast<uint8_t *>(image2.GetData());
    pixels[5] = 16;
    pixels[9] = 16;
    pixels[15] = 0;

    TestPixelData4x4<uint8_t>(image2, dest);
}

TEST(SpriteImport, Transparency16BottomRight)
{
    auto dest = ImportDefault16Sprite(kGameColorDepth_HighColor, kSpriteImport_BottomRight);

    auto image2 = GetDefPixels16();
    // Pick top-right pixel's value and replace all pixels with this value to the mask color
    // Existing mask color pixels are replaced with zero-alpha black
    uint16_t *pixels = reinterpret_cast<uint16_t *>(image2.GetData());
    pixels[2] = 0;
    pixels[7] = 0;
    pixels[14] = 0;
    pixels[15] = MASK_COLOR_16;

    TestPixelData4x4<uint16_t>(image2, dest);
}

TEST(SpriteImport, Transparency32BottomRight)
{
    auto dest = ImportDefault32Sprite(kGameColorDepth_TrueColor, kSpriteImport_BottomRight);

    auto image2 = GetDefPixels32();
    // Pick top-right pixel's value and replace all pixels with this value to the mask color;
    // Existing mask color pixels (and zero-alpha pixels) are replaced with zero-alpha black
    uint32_t *pixels = reinterpret_cast<uint32_t *>(image2.GetData());
    pixels[1] = 0;
    pixels[2] = 0;
    pixels[7] = 0;
    pixels[10] = 0;
    pixels[13] = 0;
    pixels[14] = 0;
    pixels[15] = MASK_COLOR_32;

    TestPixelData4x4<uint32_t>(image2, dest);
}

TEST(SpriteImport, Import8RemapToGamePalette)
{
    // WARNING: remember that Allegro 4's palette operations
    // have 64-color-range precision, so all colors must be multiple of 4
    GameColorSettings color_set;
    color_set.Palette[0] = {32, 32, 32};
    color_set.Palette[1] = {64, 64, 64};
    color_set.Palette[2] = {128, 128, 128};
    color_set.Palette[3] = {0, 128, 128};
    color_set.Palette[4] = {128, 0, 128};
    color_set.Palette[5] = {128, 128, 0};
    color_set.Palette[6] = {0, 0, 128};
    color_set.Palette[7] = {0, 128, 0};
    color_set.Palette[8] = {128, 0, 0};
    color_set.Palette[9] = {255, 255, 255};
    color_set.Palette[10] = {0, 255, 255};
    color_set.Palette[11] = {255, 0, 255};
    color_set.Palette[12] = {255, 255, 0};
    color_set.Palette[13] = {0, 0, 255};
    color_set.Palette[14] = {0, 255, 0};
    color_set.Palette[15] = {255, 0, 0};
    color_set.Palette[16] = {0, 0, 0};

    // Convert to Allegro 4's 16-bit RGB palette
    for (auto &p : color_set.Palette)
    {
        p.r /= 4;
        p.g /= 4;
        p.b /= 4;
        p.a /= 4;
    }

    auto dest = ImportDefault8Sprite(&color_set, nullptr, -1, kGameColorDepth_Palette, kSpriteImport_LeaveAsIs);

    Palette pal2;
    auto image2 = GetDefPixels8(pal2);
    uint8_t *pixels = reinterpret_cast<uint8_t *>(image2.GetData());
    pixels[0] = 15;
    pixels[1] = 14;
    pixels[2] = 13;
    pixels[3] = 12;
    pixels[4] = 11;
    pixels[5] = 0; // transparency is always at 0
    pixels[6] = 9;
    pixels[7] = 8;
    pixels[8] = 7;
    pixels[9] = 0; // transparency is always at 0
    pixels[10] = 5;
    pixels[11] = 4;
    pixels[12] = 3;
    pixels[13] = 2;
    pixels[14] = 1;
    pixels[15] = 1;

    TestPixelData4x4<uint8_t>(image2, dest);
}

TEST(SpriteImport, Import8RemapToRoomPalette)
{
    // WARNING: remember that Allegro 4's palette operations
    // have 64-color-range precision, so all colors must be multiple of 4
    GameColorSettings color_set;
    color_set.Palette[0] = {32, 32, 32};
    color_set.Palette[1] = {64, 64, 64};
    color_set.Palette[2] = {128, 128, 128};
    color_set.Palette[3] = {0, 128, 128};
    color_set.Palette[4] = {128, 0, 128};
    color_set.Palette[5] = {128, 128, 0};
    color_set.Palette[6] = {0, 0, 128};
    color_set.Palette[7] = {0, 128, 0};
    color_set.Palette[8] = {128, 0, 0};
    color_set.Palette[9] = {255, 255, 255};
    color_set.Palette[10] = {0, 255, 255};
    color_set.Palette[11] = {255, 0, 255};
    color_set.Palette[12] = {255, 255, 0};
    color_set.Palette[13] = {0, 0, 255};
    color_set.Palette[14] = {0, 255, 0};
    color_set.Palette[15] = {255, 0, 0};
    color_set.Palette[16] = {0, 0, 0};
    // Give some color slots to the room background
    for (int i = 10; i < PAL_SIZE; ++i)
        color_set.PalUses[i] = kPaletteColorType_Background;

    // Convert to Allegro 4's 16-bit RGB palette
    for (auto &p : color_set.Palette)
    {
        p.r /= 4;
        p.g /= 4;
        p.b /= 4;
        p.a /= 4;
    }

    Palette room_palette;
    std::fill(room_palette.begin(), room_palette.end(), RGB{0, 0, 0, 0});
    room_palette[10] = {0, 0, 0};
    room_palette[11] = {255, 0, 0};
    room_palette[12] = {0, 255, 0};
    room_palette[13] = {0, 0, 255};
    room_palette[14] = {255, 255, 0};
    room_palette[15] = {255, 0, 255};
    room_palette[16] = {0, 255, 255};

    // Convert to Allegro 4's 16-bit RGB palette
    for (auto &p : room_palette)
    {
        p.r /= 4;
        p.g /= 4;
        p.b /= 4;
        p.a /= 4;
    }

    RoomPaletteCache cache;
    cache[5] = std::make_unique<Palette>(std::move(room_palette));

    auto dest = ImportDefault8Sprite(&color_set, &cache, 5, kGameColorDepth_Palette, kSpriteImport_LeaveAsIs);

    Palette pal2;
    auto image2 = GetDefPixels8(pal2);
    uint8_t *pixels = reinterpret_cast<uint8_t *>(image2.GetData());
    pixels[0] = 11;
    pixels[1] = 12;
    pixels[2] = 13;
    pixels[3] = 14;
    pixels[4] = 15;
    pixels[5] = 0; // transparency is always at 0
    pixels[6] = 9;
    pixels[7] = 8;
    pixels[8] = 7;
    pixels[9] = 0; // transparency is always at 0
    pixels[10] = 5;
    pixels[11] = 4;
    pixels[12] = 3;
    pixels[13] = 2;
    pixels[14] = 1;
    pixels[15] = 1;

    TestPixelData4x4<uint8_t>(image2, dest);
}
