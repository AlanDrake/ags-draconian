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
// The conversion is DataUtil::ConvertSpriteForGame's, whose own tests are Tools/test/spriteimport_test.cpp: these
// check what the library adds (the arguments, the target depth, the room's palette, the result's palette) and a
// case of each source depth.
//
//=============================================================================
#include <string>
#include <vector>

#include "agsn_test_util.h"
#include "gtest/gtest.h"

using namespace AgsnTest;

namespace
{

agsn_sprite_import Options(int game_depth, int transparency)
{
    agsn_sprite_import options{};
    options.game_color_depth = game_depth;
    options.transparency = transparency;
    return options;
}

Image Convert(const agsn_image *source, const agsn_sprite_import &options, const agsn_rgba *game_palette = nullptr,
              const uint8_t *palette_uses = nullptr, const agsn_rgba *room_palette = nullptr)
{
    Image image(agsn_sprite_convert(source, &options, game_palette, palette_uses, room_palette));
    EXPECT_TRUE(image) << agsn_last_error();
    return image;
}

agsn_image_info InfoOf(const agsn_image *image)
{
    agsn_image_info info{};
    agsn_image_get_info(image, &info);
    return info;
}

std::vector<uint16_t> Pixels16Of(const agsn_image *image)
{
    const agsn_image_info info = InfoOf(image);
    std::vector<uint16_t> pixels(static_cast<size_t>(info.width) * info.height);
    agsn_image_copy_pixels(image, reinterpret_cast<uint8_t *>(pixels.data()), pixels.size() * 2,
                           static_cast<size_t>(info.width) * 2);
    return pixels;
}

} // namespace

TEST(EditorNativeSpriteConvert, IndexedToHiColorWithTheCornersColor)
{
    // A palette of 4 entries: the import makes entry 4 its transparent one and swaps it with entry 0
    const uint8_t pixels[4] = {1, 2, 1, 3};
    const agsn_rgba palette[4] = {{0, 0, 0, 255}, {0, 0, 248, 255}, {248, 0, 0, 255}, {0, 248, 0, 255}};
    Image source(agsn_image_create(2, 2, AGSN_PXFMT_INDEXED8, pixels, 2, palette, 4));
    ASSERT_TRUE(source);
    Image image = Convert(source.get(), Options(16, AGSN_TRANSPARENCY_TOP_LEFT));
    ASSERT_TRUE(image);
    EXPECT_EQ(InfoOf(image.get()).format, AGSN_PXFMT_R5G6B5);
    EXPECT_EQ(Pixels16Of(image.get()), (std::vector<uint16_t>{0xF81F, 0xF800, 0xF81F, 0x07C0}));
}

TEST(EditorNativeSpriteConvert, PaletteIndexInAHiColorGame)
{
    const uint8_t pixels[3] = {1, 2, 0};
    const agsn_rgba palette[3] = {{8, 8, 8, 255}, {80, 80, 80, 255}, {160, 160, 160, 255}};
    Image source(agsn_image_create(3, 1, AGSN_PXFMT_INDEXED8, pixels, 3, palette, 3));
    ASSERT_TRUE(source);
    agsn_sprite_import options = Options(16, AGSN_TRANSPARENCY_PALETTE_INDEX);
    options.transparent_index = 2;
    Image image = Convert(source.get(), options);
    ASSERT_TRUE(image);
    // Index 2 is transparent; index 0, which was the mask, becomes the color of the palette's entry 0
    EXPECT_EQ(Pixels16Of(image.get()), (std::vector<uint16_t>{0x528A, 0xF81F, 0x0841}));
}

TEST(EditorNativeSpriteConvert, HiColorSources)
{
    // 24-bit into a 16-bit game: magenta stays transparent
    const uint8_t pixels24[6] = {0xFF, 0x00, 0xFF, 0x30, 0x20, 0x10};
    Image source24(agsn_image_create(2, 1, AGSN_PXFMT_R8G8B8, pixels24, 6, nullptr, 0));
    ASSERT_TRUE(source24);
    Image image16 = Convert(source24.get(), Options(16, AGSN_TRANSPARENCY_LEAVE_AS_IS));
    ASSERT_TRUE(image16);
    EXPECT_EQ(Pixels16Of(image16.get()), (std::vector<uint16_t>{0xF81F, 0x1106}));

    // 16-bit into a 32-bit game: the mask becomes the 32-bit one, the others opaque
    Image image32 = Convert(image16.get(), Options(32, AGSN_TRANSPARENCY_LEAVE_AS_IS));
    ASSERT_TRUE(image32);
    EXPECT_EQ(InfoOf(image32.get()).format, AGSN_PXFMT_A8R8G8B8);
    EXPECT_EQ(ArgbOf(image32.get()), (std::vector<uint32_t>{0x00FF00FFu, 0xFF102031u}));
}

TEST(EditorNativeSpriteConvert, AlphaChannel)
{
    const uint32_t pixels[4] = {0x00000000u, 0x80102030u, 0xFF405060u, 0x00FFFFFFu};
    Image source(agsn_image_create(4, 1, AGSN_PXFMT_A8R8G8B8, reinterpret_cast<const uint8_t *>(pixels), 16,
                                   nullptr, 0));
    ASSERT_TRUE(source);
    agsn_sprite_import options = Options(32, AGSN_TRANSPARENCY_LEAVE_AS_IS);
    options.import_alpha = 1;
    Image with_alpha = Convert(source.get(), options);
    ASSERT_TRUE(with_alpha);
    EXPECT_EQ(ArgbOf(with_alpha.get()), (std::vector<uint32_t>{0x00FF00FFu, 0x80102030u, 0xFF405060u, 0x00FF00FFu}));
    options.import_alpha = 0;
    Image opaque = Convert(source.get(), options);
    ASSERT_TRUE(opaque);
    EXPECT_EQ(ArgbOf(opaque.get()), (std::vector<uint32_t>{0xFF000000u, 0xFF102030u, 0xFF405060u, 0xFFFFFFFFu}));
    // The source is not changed
    EXPECT_EQ(ArgbOf(source.get()), std::vector<uint32_t>(pixels, pixels + 4));
}

TEST(EditorNativeSpriteConvert, RemapToTheGamesPalette)
{
    agsn_rgba game[256];
    for (auto &entry : game)
        entry = {128, 128, 128, 255};
    game[0] = {0, 0, 0, 255};
    game[1] = {255, 0, 0, 255};
    game[2] = {0, 0, 255, 255};
    const uint8_t pixels[4] = {0, 1, 2, 1};
    const agsn_rgba palette[3] = {{0, 0, 0, 255}, {5, 5, 250, 255}, {250, 5, 5, 255}};
    Image source(agsn_image_create(4, 1, AGSN_PXFMT_INDEXED8, pixels, 4, palette, 3));
    ASSERT_TRUE(source);

    // Without the remap the indices stay
    Image kept = Convert(source.get(), Options(8, AGSN_TRANSPARENCY_PALETTE_INDEX0), game);
    ASSERT_TRUE(kept);
    EXPECT_EQ(PixelsOf(kept.get(), 4), (std::vector<uint8_t>{0, 1, 2, 1}));

    agsn_sprite_import options = Options(8, AGSN_TRANSPARENCY_PALETTE_INDEX0);
    options.remap_to_game_palette = 1;
    Image remapped = Convert(source.get(), options, game);
    ASSERT_TRUE(remapped);
    EXPECT_EQ(InfoOf(remapped.get()).format, AGSN_PXFMT_INDEXED8);
    EXPECT_EQ(PixelsOf(remapped.get(), 4), (std::vector<uint8_t>{0, 2, 1, 2}));
    // It carries the palette it indexes
    agsn_rgba carried[256];
    ASSERT_EQ(agsn_image_copy_palette(remapped.get(), carried), AGSN_OK);
    EXPECT_EQ(carried[1].r, 255);
    EXPECT_EQ(carried[2].b, 255);
    EXPECT_EQ(carried[7].g, 128);
}

TEST(EditorNativeSpriteConvert, RemapToTheRoomsPalette)
{
    agsn_rgba game[256];
    for (auto &entry : game)
        entry = {128, 128, 128, 255};
    game[0] = {0, 0, 0, 255};
    uint8_t uses[256] = {};
    uses[3] = 2; // a background slot, which the room fills
    agsn_rgba room[256] = {};
    room[3] = {0, 255, 0, 255};
    const uint8_t pixels[2] = {1, 1};
    const agsn_rgba palette[2] = {{0, 0, 0, 255}, {0, 250, 0, 255}};
    Image source(agsn_image_create(2, 1, AGSN_PXFMT_INDEXED8, pixels, 2, palette, 2));
    ASSERT_TRUE(source);

    agsn_sprite_import options = Options(8, AGSN_TRANSPARENCY_PALETTE_INDEX0);
    options.remap_to_room_palette = 1;
    Image image = Convert(source.get(), options, game, uses, room);
    ASSERT_TRUE(image);
    EXPECT_EQ(PixelsOf(image.get(), 2), (std::vector<uint8_t>{3, 3}));
    agsn_rgba carried[256];
    ASSERT_EQ(agsn_image_copy_palette(image.get(), carried), AGSN_OK);
    EXPECT_EQ(carried[3].g, 255);
    EXPECT_EQ(carried[4].g, 128);

    // The game's palette alone leaves the background slots out
    options.remap_to_room_palette = 0;
    options.remap_to_game_palette = 1;
    Image game_only = Convert(source.get(), options, game, uses, room);
    ASSERT_TRUE(game_only);
    const std::vector<uint8_t> indices = PixelsOf(game_only.get(), 2);
    EXPECT_NE(indices[0], 3);
}

// SpriteImportColorDepth.Indexed8Bit: the indices are kept, not remapped, and index the game's palette
TEST(EditorNativeSpriteConvert, IndexedSpriteInATrueColorGame)
{
    agsn_rgba game[256] = {};
    game[5] = {1, 2, 3, 255};
    const uint8_t pixels[4] = {1, 2, 1, 3};
    const agsn_rgba palette[4] = {{0, 0, 0, 255}, {10, 10, 10, 255}, {20, 20, 20, 255}, {30, 30, 30, 255}};
    Image source(agsn_image_create(4, 1, AGSN_PXFMT_INDEXED8, pixels, 4, palette, 4));
    ASSERT_TRUE(source);
    agsn_sprite_import options = Options(32, AGSN_TRANSPARENCY_TOP_LEFT);
    options.target_color_depth = 8;
    options.remap_to_game_palette = 1;
    options.import_alpha = 1;
    Image image = Convert(source.get(), options, game);
    ASSERT_TRUE(image);
    EXPECT_EQ(InfoOf(image.get()).format, AGSN_PXFMT_INDEXED8);
    // The corner's index 1 becomes the transparent 0
    EXPECT_EQ(PixelsOf(image.get(), 4), (std::vector<uint8_t>{0, 2, 0, 3}));
    agsn_rgba carried[256];
    ASSERT_EQ(agsn_image_copy_palette(image.get(), carried), AGSN_OK);
    EXPECT_EQ(carried[5].b, 3);

    // The game's depth, named
    options.target_color_depth = 32;
    Image deep = Convert(source.get(), options, game);
    ASSERT_TRUE(deep);
    EXPECT_EQ(InfoOf(deep.get()).format, AGSN_PXFMT_A8R8G8B8);
}

TEST(EditorNativeSpriteConvert, Errors)
{
    const uint32_t pixels32[1] = {0xFF000000u};
    Image deep(agsn_image_create(1, 1, AGSN_PXFMT_A8R8G8B8, reinterpret_cast<const uint8_t *>(pixels32), 4, nullptr,
                                 0));
    const uint8_t pixels8[1] = {1};
    Image indexed(agsn_image_create(1, 1, AGSN_PXFMT_INDEXED8, pixels8, 1, nullptr, 0));
    ASSERT_TRUE(deep && indexed);

    // A deeper image in an 8-bit game, or as an 8-bit sprite
    agsn_sprite_import options = Options(8, AGSN_TRANSPARENCY_LEAVE_AS_IS);
    EXPECT_EQ(agsn_sprite_convert(deep.get(), &options, nullptr, nullptr, nullptr), nullptr);
    EXPECT_NE(std::string(agsn_last_error()).find("256-color"), std::string::npos) << agsn_last_error();
    options = Options(32, AGSN_TRANSPARENCY_LEAVE_AS_IS);
    options.target_color_depth = 8;
    EXPECT_EQ(agsn_sprite_convert(deep.get(), &options, nullptr, nullptr, nullptr), nullptr);
    EXPECT_NE(std::string(agsn_last_error()).find("8-bit sprite"), std::string::npos) << agsn_last_error();

    const int bad_depths[] = {0, 15, 24, -8, 64};
    for (int depth : bad_depths)
    {
        options = Options(depth, AGSN_TRANSPARENCY_LEAVE_AS_IS);
        EXPECT_EQ(agsn_sprite_convert(indexed.get(), &options, nullptr, nullptr, nullptr), nullptr) << depth;
    }
    options = Options(32, AGSN_TRANSPARENCY_LEAVE_AS_IS);
    options.target_color_depth = 16;
    EXPECT_EQ(agsn_sprite_convert(indexed.get(), &options, nullptr, nullptr, nullptr), nullptr);
    for (int transparency : {-1, 8, 100})
    {
        options = Options(32, transparency);
        EXPECT_EQ(agsn_sprite_convert(indexed.get(), &options, nullptr, nullptr, nullptr), nullptr) << transparency;
    }
    for (int index : {-1, 256})
    {
        options = Options(32, AGSN_TRANSPARENCY_PALETTE_INDEX);
        options.transparent_index = index;
        EXPECT_EQ(agsn_sprite_convert(indexed.get(), &options, nullptr, nullptr, nullptr), nullptr) << index;
    }
    uint8_t uses[256] = {};
    uses[200] = 3;
    options = Options(8, AGSN_TRANSPARENCY_LEAVE_AS_IS);
    EXPECT_EQ(agsn_sprite_convert(indexed.get(), &options, nullptr, uses, nullptr), nullptr);
    EXPECT_STREQ(agsn_last_error(), "Unknown palette use.");
}
