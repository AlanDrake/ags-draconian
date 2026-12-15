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
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "agsn_test_util.h"
#include "gtest/gtest.h"

#if defined(_WIN32)
#include <stdio.h> // _wremove
#endif

using AgsnTest::ArgbOf;
using AgsnTest::Image;
using AgsnTest::PixelsOf;
using AgsnTest::ReadBytes;
using AgsnTest::TempFile;
using AgsnTest::WriteBytes;

TEST(EditorNativeImage, CreateGetInfoCopyPixels)
{
    // Rows 5 bytes apart, of which 3 are pixels
    const uint8_t pixels[] = {1, 2, 3, 99, 99, 4, 5, 6, 99, 99};
    agsn_rgba palette[3] = {{0, 0, 0, 255}, {255, 0, 0, 255}, {0, 255, 0, 128}};
    Image image(agsn_image_create(3, 2, AGSN_PXFMT_INDEXED8, pixels, 5, palette, 3));
    ASSERT_TRUE(image) << agsn_last_error();

    agsn_image_info info{};
    ASSERT_EQ(agsn_image_get_info(image.get(), &info), AGSN_OK);
    EXPECT_EQ(info.width, 3);
    EXPECT_EQ(info.height, 2);
    EXPECT_EQ(info.format, AGSN_PXFMT_INDEXED8);
    EXPECT_EQ(info.source_format, AGSN_PXFMT_INDEXED8);
    EXPECT_EQ(info.source_bits, 8);

    // Into rows 4 bytes apart: the gap is not written
    uint8_t copy[8];
    std::memset(copy, 0xEE, sizeof(copy));
    ASSERT_EQ(agsn_image_copy_pixels(image.get(), copy, sizeof(copy) - 1, 4), AGSN_OK);
    const uint8_t expected[] = {1, 2, 3, 0xEE, 4, 5, 6, 0xEE};
    EXPECT_EQ(std::memcmp(copy, expected, sizeof(copy)), 0);

    // The palette's other entries are transparent black
    agsn_rgba copied[256];
    ASSERT_EQ(agsn_image_copy_palette(image.get(), copied), AGSN_OK);
    EXPECT_EQ(copied[1].r, 255);
    EXPECT_EQ(copied[2].a, 128);
    for (int i = 3; i < 256; ++i)
    {
        EXPECT_EQ(copied[i].r | copied[i].g | copied[i].b | copied[i].a, 0) << i;
    }
}

TEST(EditorNativeImage, CopyPixelsChecksTheBuffer)
{
    const uint8_t pixels[8] = {};
    Image image(agsn_image_create(2, 2, AGSN_PXFMT_R5G6B5, pixels, 4, nullptr, 0));
    ASSERT_TRUE(image);
    uint8_t copy[16];
    EXPECT_EQ(agsn_image_copy_pixels(image.get(), nullptr, sizeof(copy), 4), AGSN_E_INVALID_ARG);
    EXPECT_EQ(agsn_image_copy_pixels(image.get(), copy, sizeof(copy), 3), AGSN_E_INVALID_ARG);
    EXPECT_EQ(agsn_image_copy_pixels(image.get(), copy, 7, 4), AGSN_E_BUFFER_TOO_SMALL);
    EXPECT_STRNE(agsn_last_error(), "");
    EXPECT_EQ(agsn_image_copy_pixels(image.get(), copy, 8, 4), AGSN_OK);
    EXPECT_EQ(agsn_image_copy_argb(image.get(), nullptr, copy, 15, 8), AGSN_E_BUFFER_TOO_SMALL);
    EXPECT_EQ(agsn_image_copy_argb(image.get(), nullptr, copy, 16, 7), AGSN_E_INVALID_ARG);
    EXPECT_EQ(agsn_image_copy_argb(image.get(), nullptr, copy, 16, 8), AGSN_OK);
    EXPECT_EQ(agsn_image_copy_palette(image.get(), nullptr), AGSN_E_INVALID_ARG);
}

// A stride whose product with the rows wraps is a buffer too small, never a write past the buffer
TEST(EditorNativeImage, HugeStridesAreBuffersTooSmall)
{
    const uint8_t pixels[6] = {1, 2, 3, 4, 5, 6};
    Image image(agsn_image_create(2, 3, AGSN_PXFMT_INDEXED8, pixels, 2, nullptr, 0));
    ASSERT_TRUE(image);
    uint8_t buffer[64] = {};
    // SIZE_MAX / 2 + 1 times the 2 gaps between 3 rows is SIZE_MAX + 1, which wraps to 0
    for (size_t stride : {SIZE_MAX, SIZE_MAX / 2 + 1, SIZE_MAX / 2, SIZE_MAX / 3 + 1, static_cast<size_t>(65)})
    {
        EXPECT_EQ(agsn_image_copy_pixels(image.get(), buffer, sizeof(buffer), stride), AGSN_E_BUFFER_TOO_SMALL)
            << stride;
        EXPECT_EQ(agsn_image_copy_argb(image.get(), nullptr, buffer, sizeof(buffer), stride), AGSN_E_BUFFER_TOO_SMALL)
            << stride;
    }
    // The bytes that the rows need, exactly
    EXPECT_EQ(agsn_image_copy_pixels(image.get(), buffer, 31 * 2 + 2, 31), AGSN_OK);
    EXPECT_EQ(agsn_image_copy_pixels(image.get(), buffer, 31 * 2 + 1, 31), AGSN_E_BUFFER_TOO_SMALL);
    EXPECT_EQ(agsn_image_copy_argb(image.get(), nullptr, buffer, 28 * 2 + 8, 28), AGSN_OK);
    EXPECT_EQ(agsn_image_copy_argb(image.get(), nullptr, buffer, 28 * 2 + 7, 28), AGSN_E_BUFFER_TOO_SMALL);
    EXPECT_EQ(agsn_image_copy_pixels(image.get(), buffer, 1, 2), AGSN_E_BUFFER_TOO_SMALL);
}

TEST(EditorNativeImage, NotIndexedHasAPaletteOfZeros)
{
    const uint8_t pixels[3] = {1, 2, 3};
    agsn_rgba palette[1] = {{1, 2, 3, 4}};
    Image image(agsn_image_create(1, 1, AGSN_PXFMT_R8G8B8, pixels, 3, palette, 1));
    ASSERT_TRUE(image);
    agsn_rgba copied[256];
    ASSERT_EQ(agsn_image_copy_palette(image.get(), copied), AGSN_OK);
    EXPECT_EQ(copied[0].r | copied[0].g | copied[0].b | copied[0].a, 0);
}

TEST(EditorNativeImage, CopyArgbOfEachFormat)
{
    agsn_rgba palette[256] = {};
    palette[0] = {9, 9, 9, 255};
    palette[1] = {255, 128, 0, 255};
    palette[3] = {1, 2, 3, 0}; // the palette's alpha is not the pixel's
    palette[15] = {4, 5, 6, 255};

    // 8-bit: index 0 is transparent, with the color of the palette's entry 0
    const uint8_t indexed8[3] = {0, 1, 3};
    Image image8(agsn_image_create(3, 1, AGSN_PXFMT_INDEXED8, indexed8, 3, palette, 256));
    ASSERT_TRUE(image8);
    EXPECT_EQ(ArgbOf(image8.get()), (std::vector<uint32_t>{0x00090909u, 0xFFFF8000u, 0xFF010203u}));
    // through another palette
    agsn_rgba other[256] = {};
    other[1] = {0, 0, 255, 255};
    EXPECT_EQ(ArgbOf(image8.get(), other), (std::vector<uint32_t>{0x00000000u, 0xFF0000FFu, 0xFF000000u}));

    // 4-bit and 1-bit: the first pixel in the high bits
    const uint8_t indexed4[2] = {0x1F, 0x30};
    Image image4(agsn_image_create(3, 1, AGSN_PXFMT_INDEXED4, indexed4, 2, palette, 256));
    ASSERT_TRUE(image4);
    EXPECT_EQ(ArgbOf(image4.get()), (std::vector<uint32_t>{0xFFFF8000u, 0xFF040506u, 0xFF010203u}));
    const uint8_t indexed1[1] = {0x40};
    Image image1(agsn_image_create(3, 1, AGSN_PXFMT_INDEXED1, indexed1, 1, palette, 256));
    ASSERT_TRUE(image1);
    EXPECT_EQ(ArgbOf(image1.get()), (std::vector<uint32_t>{0x00090909u, 0xFFFF8000u, 0x00090909u}));

    // 16-bit: magenta is transparent; the channels are widened as Allegro does (5 bits of 31 to 255)
    const uint16_t pixels16[3] = {0xF81F, 0xFFFF, 0x0841};
    Image image16(
        agsn_image_create(3, 1, AGSN_PXFMT_R5G6B5, reinterpret_cast<const uint8_t *>(pixels16), 6, nullptr, 0));
    ASSERT_TRUE(image16);
    EXPECT_EQ(ArgbOf(image16.get()), (std::vector<uint32_t>{0x00FF00FFu, 0xFFFFFFFFu, 0xFF080808u}));

    // 15-bit
    const uint16_t pixels15[2] = {0x7C1F, 0x7FFF};
    Image image15(
        agsn_image_create(2, 1, AGSN_PXFMT_R5G5B5, reinterpret_cast<const uint8_t *>(pixels15), 4, nullptr, 0));
    ASSERT_TRUE(image15);
    EXPECT_EQ(ArgbOf(image15.get()), (std::vector<uint32_t>{0x00FF00FFu, 0xFFFFFFFFu}));

    // 24-bit, the bytes B, G, R
    const uint8_t pixels24[6] = {0xFF, 0x00, 0xFF, 0x30, 0x20, 0x10};
    Image image24(agsn_image_create(2, 1, AGSN_PXFMT_R8G8B8, pixels24, 6, nullptr, 0));
    ASSERT_TRUE(image24);
    EXPECT_EQ(ArgbOf(image24.get()), (std::vector<uint32_t>{0x00FF00FFu, 0xFF102030u}));

    // 32-bit as it is
    const uint32_t pixels32[3] = {0x00FF00FFu, 0x80102030u, 0xFFFF00FFu};
    Image image32(
        agsn_image_create(3, 1, AGSN_PXFMT_A8R8G8B8, reinterpret_cast<const uint8_t *>(pixels32), 12, nullptr, 0));
    ASSERT_TRUE(image32);
    EXPECT_EQ(ArgbOf(image32.get()), (std::vector<uint32_t>{0x00FF00FFu, 0x80102030u, 0xFFFF00FFu}));
}

TEST(EditorNativeImage, SaveAndLoad)
{
    agsn_rgba palette[256] = {};
    palette[1] = {200, 100, 50, 255};
    palette[2] = {10, 20, 30, 255};
    const uint8_t indexed[6] = {0, 1, 2, 2, 1, 0};
    const uint32_t argb[4] = {0xFF102030u, 0x80405060u, 0x00000000u, 0xFFFFFFFFu};
    for (const char *ext : {"bmp", "png", "pcx"})
    {
        SCOPED_TRACE(ext);
        TempFile file8(std::string("save8.") + ext);
        ASSERT_EQ(agsn_image_save(file8.Path(), 3, 2, AGSN_PXFMT_INDEXED8, indexed, 3, palette, 0), AGSN_OK)
            << agsn_last_error();
        Image loaded8(agsn_image_load(file8.Path()));
        ASSERT_TRUE(loaded8) << agsn_last_error();
        agsn_image_info info{};
        ASSERT_EQ(agsn_image_get_info(loaded8.get(), &info), AGSN_OK);
        EXPECT_EQ(info.width, 3);
        EXPECT_EQ(info.height, 2);
        EXPECT_EQ(info.format, AGSN_PXFMT_INDEXED8);
        EXPECT_EQ(info.source_bits, 8);
        EXPECT_EQ(PixelsOf(loaded8.get(), 3), std::vector<uint8_t>(indexed, indexed + 6));
        agsn_rgba loaded_palette[256];
        ASSERT_EQ(agsn_image_copy_palette(loaded8.get(), loaded_palette), AGSN_OK);
        EXPECT_EQ(loaded_palette[1].r, 200);
        EXPECT_EQ(loaded_palette[1].g, 100);
        EXPECT_EQ(loaded_palette[2].b, 30);
    }
    for (const char *ext : {"bmp", "png"})
    {
        SCOPED_TRACE(ext);
        TempFile file32(std::string("save32.") + ext);
        ASSERT_EQ(agsn_image_save(file32.Path(), 2, 2, AGSN_PXFMT_A8R8G8B8, reinterpret_cast<const uint8_t *>(argb), 8,
                                  nullptr, 0),
                  AGSN_OK)
            << agsn_last_error();
        Image loaded32(agsn_image_load(file32.Path()));
        ASSERT_TRUE(loaded32) << agsn_last_error();
        EXPECT_EQ(ArgbOf(loaded32.get()), std::vector<uint32_t>(argb, argb + 4));

        // Without the alpha: 24-bit in the file
        TempFile file24(std::string("save24.") + ext);
        ASSERT_EQ(agsn_image_save(file24.Path(), 2, 2, AGSN_PXFMT_A8R8G8B8, reinterpret_cast<const uint8_t *>(argb), 8,
                                  nullptr, 1),
                  AGSN_OK);
        Image loaded24(agsn_image_load(file24.Path()));
        ASSERT_TRUE(loaded24);
        agsn_image_info info{};
        ASSERT_EQ(agsn_image_get_info(loaded24.get(), &info), AGSN_OK);
        EXPECT_EQ(info.source_bits, 24);
    }
}

TEST(EditorNativeImage, PathsAreUtf8)
{
    const uint8_t pixels[4] = {1, 2, 3, 4};
    agsn_rgba palette[256] = {};
    // "e" with an acute accent and a CJK character, in UTF-8
    const char *path = "agsn_test_\xC3\xA9\xE6\xBC\xA2.png";
    ASSERT_EQ(agsn_image_save(path, 2, 2, AGSN_PXFMT_INDEXED8, pixels, 2, palette, 0), AGSN_OK) << agsn_last_error();
    Image loaded(agsn_image_load(path));
    EXPECT_TRUE(loaded) << agsn_last_error();
#if defined(_WIN32)
    _wremove(L"agsn_test_"
             L"\x00E9"
             L"\x6F22"
             L".png");
#else
    std::remove(path);
#endif
}

TEST(EditorNativeImage, LoadErrors)
{
    EXPECT_EQ(agsn_image_load("agsn_test_missing.png"), nullptr);
    EXPECT_NE(std::string(agsn_last_error()).find("does not exist"), std::string::npos) << agsn_last_error();
    EXPECT_EQ(agsn_image_load("agsn_test_missing.gif"), nullptr);
    EXPECT_NE(std::string(agsn_last_error()).find("extension"), std::string::npos) << agsn_last_error();
    EXPECT_EQ(agsn_image_load("agsn_test_no_extension"), nullptr);

    TempFile rubbish("rubbish.png");
    WriteBytes(rubbish.Path(), std::vector<uint8_t>(100, 0x5A));
    EXPECT_EQ(agsn_image_load(rubbish.Path()), nullptr);
    EXPECT_NE(std::string(agsn_last_error()).find("cannot be read"), std::string::npos) << agsn_last_error();
}

TEST(EditorNativeImage, SaveErrors)
{
    const uint8_t pixels[8] = {};
    agsn_rgba palette[256] = {};
    TempFile unknown("save.gif");
    EXPECT_EQ(agsn_image_save(unknown.Path(), 1, 1, AGSN_PXFMT_INDEXED8, pixels, 1, palette, 0), AGSN_E_UNSUPPORTED);
    // and no file was made
    EXPECT_TRUE(ReadBytes(unknown.Path()).empty());
    TempFile no_extension("save");
    EXPECT_EQ(agsn_image_save(no_extension.Path(), 1, 1, AGSN_PXFMT_INDEXED8, pixels, 1, palette, 0),
              AGSN_E_UNSUPPORTED);
    TempFile png("save15.png");
    EXPECT_EQ(agsn_image_save(png.Path(), 1, 1, AGSN_PXFMT_R5G5B5, pixels, 2, nullptr, 0), AGSN_E_UNSUPPORTED);
    EXPECT_EQ(agsn_image_save(png.Path(), 8, 1, AGSN_PXFMT_INDEXED1, pixels, 1, palette, 0), AGSN_E_UNSUPPORTED);
    EXPECT_EQ(agsn_image_save("agsn_test_no_such_folder/a.png", 1, 1, AGSN_PXFMT_INDEXED8, pixels, 1, palette, 0),
              AGSN_E_IO);
}
