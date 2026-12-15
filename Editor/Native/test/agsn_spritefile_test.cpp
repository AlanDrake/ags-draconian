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
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "agsn_test_util.h"
#include "gtest/gtest.h"

using AgsnTest::ArgbOf;
using AgsnTest::Image;
using AgsnTest::PixelsOf;
using AgsnTest::ReadBytes;
using AgsnTest::SpriteFile;
using AgsnTest::SpriteWriter;
using AgsnTest::TempFile;
using AgsnTest::WriteBytes;

namespace
{

// The slots of the test file: 0 an 8-bit sprite, 1 empty, 2 a 16-bit and 3 a 32-bit one
const uint8_t kSprite8[6] = {0, 1, 2, 3, 4, 5};
const uint16_t kSprite16[4] = {0xF81F, 0x07E0, 0x001F, 0xFFFF};
const uint32_t kSprite32[2] = {0x80FF0000u, 0xFF00FF00u};
// The bytes of the files that the writer fills with its time: the sprite file's ID, and the index's copy of it
const size_t kSpriteFileIdAt = 16;
const size_t kIndexFileIdAt = 12;

void WriteTestSprites(agsn_sprite_writer *writer)
{
    ASSERT_EQ(agsn_spritewriter_write_image(writer, 3, 2, AGSN_PXFMT_INDEXED8, kSprite8, 3), AGSN_OK)
        << agsn_last_error();
    ASSERT_EQ(agsn_spritewriter_write_empty(writer), AGSN_OK);
    ASSERT_EQ(
        agsn_spritewriter_write_image(writer, 2, 2, AGSN_PXFMT_R5G6B5, reinterpret_cast<const uint8_t *>(kSprite16), 4),
        AGSN_OK);
    ASSERT_EQ(agsn_spritewriter_write_image(writer, 2, 1, AGSN_PXFMT_A8R8G8B8,
                                            reinterpret_cast<const uint8_t *>(kSprite32), 8),
              AGSN_OK);
}

void ExpectTestSprites(agsn_sprite_file *file, int store_flags, int compression)
{
    EXPECT_EQ(agsn_spritefile_get_topmost(file), 3);
    EXPECT_EQ(agsn_spritefile_get_count(file), 3);
    EXPECT_EQ(agsn_spritefile_get_store_flags(file), store_flags);
    EXPECT_EQ(agsn_spritefile_get_compression(file), compression);

    const int sizes[5][4] = {{1, 3, 2, 1}, {0, 0, 0, 0}, {1, 2, 2, 2}, {1, 2, 1, 4}, {0, 0, 0, 0}};
    for (int slot = 0; slot < 5; ++slot)
    {
        agsn_sprite_info info{-1, -1, -1, -1};
        ASSERT_EQ(agsn_spritefile_get_info(file, slot, &info), AGSN_OK);
        EXPECT_EQ(info.exists, sizes[slot][0]) << slot;
        EXPECT_EQ(info.width, sizes[slot][1]) << slot;
        EXPECT_EQ(info.height, sizes[slot][2]) << slot;
        EXPECT_EQ(info.bytes_per_pixel, sizes[slot][3]) << slot;
    }

    Image sprite8(agsn_spritefile_load(file, 0));
    ASSERT_TRUE(sprite8) << agsn_last_error();
    EXPECT_EQ(PixelsOf(sprite8.get(), 3), std::vector<uint8_t>(kSprite8, kSprite8 + 6));
    // An empty slot, and one past the topmost, are no image and no error
    EXPECT_EQ(agsn_spritefile_load(file, 1), nullptr);
    EXPECT_STREQ(agsn_last_error(), "");
    EXPECT_EQ(agsn_spritefile_load(file, 4), nullptr);
    EXPECT_STREQ(agsn_last_error(), "");
    Image sprite16(agsn_spritefile_load(file, 2));
    ASSERT_TRUE(sprite16) << agsn_last_error();
    const auto *bytes16 = reinterpret_cast<const uint8_t *>(kSprite16);
    EXPECT_EQ(PixelsOf(sprite16.get(), 4), std::vector<uint8_t>(bytes16, bytes16 + 8));
    Image sprite32(agsn_spritefile_load(file, 3));
    ASSERT_TRUE(sprite32) << agsn_last_error();
    EXPECT_EQ(ArgbOf(sprite32.get()), std::vector<uint32_t>(kSprite32, kSprite32 + 2));
    agsn_image_info info{};
    ASSERT_EQ(agsn_image_get_info(sprite32.get(), &info), AGSN_OK);
    EXPECT_EQ(info.format, AGSN_PXFMT_A8R8G8B8);
}

std::vector<uint8_t> BytesWithoutId(const char *path, size_t id_at)
{
    std::vector<uint8_t> bytes = ReadBytes(path);
    if (bytes.size() >= id_at + 4)
        std::memset(bytes.data() + id_at, 0, 4);
    return bytes;
}

} // namespace

class EditorNativeSpriteFile : public ::testing::TestWithParam<std::pair<int, int>>
{
};

// Written, opened with and without the index, and copied raw into a second file that has the same bytes
TEST_P(EditorNativeSpriteFile, WriteOpenCopy)
{
    const int store_flags = GetParam().first;
    const int compression = GetParam().second;
    const std::string name = "spr_" + std::to_string(store_flags) + "_" + std::to_string(compression);
    TempFile sprites(name + ".spr");
    TempFile index(name + ".dat");
    {
        SpriteWriter writer(agsn_spritewriter_create(sprites.Path(), store_flags, compression));
        ASSERT_TRUE(writer) << agsn_last_error();
        WriteTestSprites(writer.get());
        ASSERT_EQ(agsn_spritewriter_finish(writer.get(), index.Path()), AGSN_OK) << agsn_last_error();
        // Nothing is written after the end
        EXPECT_EQ(agsn_spritewriter_write_empty(writer.get()), AGSN_E_INVALID_ARG);
        EXPECT_EQ(agsn_spritewriter_finish(writer.get(), nullptr), AGSN_E_INVALID_ARG);
    }

    {
        SpriteFile file(agsn_spritefile_open(sprites.Path(), index.Path()));
        ASSERT_TRUE(file) << agsn_last_error();
        ExpectTestSprites(file.get(), store_flags, compression);
    }
    SpriteFile file(agsn_spritefile_open(sprites.Path(), nullptr));
    ASSERT_TRUE(file) << agsn_last_error();
    ExpectTestSprites(file.get(), store_flags, compression);

    TempFile copy(name + "_copy.spr");
    TempFile copy_index(name + "_copy.dat");
    SpriteWriter writer(agsn_spritewriter_create(copy.Path(), store_flags, compression));
    ASSERT_TRUE(writer) << agsn_last_error();
    for (int slot = 0; slot <= 3; ++slot)
        ASSERT_EQ(agsn_spritewriter_copy_from(writer.get(), file.get(), slot), AGSN_OK) << agsn_last_error();
    ASSERT_EQ(agsn_spritewriter_finish(writer.get(), copy_index.Path()), AGSN_OK);
    const std::vector<uint8_t> original = BytesWithoutId(sprites.Path(), kSpriteFileIdAt);
    ASSERT_GT(original.size(), 20u);
    EXPECT_EQ(original, BytesWithoutId(copy.Path(), kSpriteFileIdAt));
    EXPECT_EQ(BytesWithoutId(index.Path(), kIndexFileIdAt), BytesWithoutId(copy_index.Path(), kIndexFileIdAt));
}

INSTANTIATE_TEST_SUITE_P(StorageAndCompression, EditorNativeSpriteFile,
                         ::testing::Values(std::make_pair(0, 0), std::make_pair(0, 1), std::make_pair(0, 2),
                                           std::make_pair(0, 3), std::make_pair(1, 0), std::make_pair(1, 1),
                                           std::make_pair(1, 2), std::make_pair(1, 3)));

TEST(EditorNativeSpriteFileCopy, SlotPastTheTopmostIsWrittenEmpty)
{
    TempFile sprites("past.spr");
    {
        SpriteWriter writer(agsn_spritewriter_create(sprites.Path(), 0, 0));
        WriteTestSprites(writer.get());
        ASSERT_EQ(agsn_spritewriter_finish(writer.get(), nullptr), AGSN_OK);
    }
    SpriteFile file(agsn_spritefile_open(sprites.Path(), nullptr));
    ASSERT_TRUE(file);
    TempFile copy("past_copy.spr");
    {
        SpriteWriter writer(agsn_spritewriter_create(copy.Path(), 0, 0));
        ASSERT_EQ(agsn_spritewriter_copy_from(writer.get(), file.get(), 1), AGSN_OK);
        ASSERT_EQ(agsn_spritewriter_copy_from(writer.get(), file.get(), 3), AGSN_OK);
        ASSERT_EQ(agsn_spritewriter_copy_from(writer.get(), file.get(), 100), AGSN_OK);
        EXPECT_EQ(agsn_spritewriter_copy_from(writer.get(), file.get(), -1), AGSN_E_INVALID_ARG);
        EXPECT_EQ(agsn_spritewriter_copy_from(writer.get(), nullptr, 0), AGSN_E_INVALID_ARG);
        ASSERT_EQ(agsn_spritewriter_finish(writer.get(), nullptr), AGSN_OK);
    }
    SpriteFile copied(agsn_spritefile_open(copy.Path(), nullptr));
    ASSERT_TRUE(copied) << agsn_last_error();
    EXPECT_EQ(agsn_spritefile_get_topmost(copied.get()), 2);
    EXPECT_EQ(agsn_spritefile_get_count(copied.get()), 1);
    Image sprite(agsn_spritefile_load(copied.get(), 1));
    ASSERT_TRUE(sprite);
    EXPECT_EQ(ArgbOf(sprite.get()), std::vector<uint32_t>(kSprite32, kSprite32 + 2));
}

// A slot whose data the file does not hold is an error of the copy, which writes nothing
TEST(EditorNativeSpriteFileCopy, UnreadableSlotIsAnError)
{
    TempFile sprites("cut.spr");
    TempFile index("cut.dat");
    {
        std::vector<uint32_t> pixels(64 * 64, 0xFF123456u);
        for (size_t i = 0; i < pixels.size(); ++i)
            pixels[i] += static_cast<uint32_t>(i * 7919);
        SpriteWriter writer(agsn_spritewriter_create(sprites.Path(), 0, 0));
        ASSERT_EQ(agsn_spritewriter_write_image(writer.get(), 64, 64, AGSN_PXFMT_A8R8G8B8,
                                                reinterpret_cast<const uint8_t *>(pixels.data()), 64 * 4),
                  AGSN_OK);
        ASSERT_EQ(agsn_spritewriter_finish(writer.get(), index.Path()), AGSN_OK);
    }
    std::vector<uint8_t> bytes = ReadBytes(sprites.Path());
    bytes.resize(bytes.size() / 2);
    WriteBytes(sprites.Path(), bytes);

    // The index tells the slot's size: the file opens without reading the slot
    SpriteFile file(agsn_spritefile_open(sprites.Path(), index.Path()));
    ASSERT_TRUE(file) << agsn_last_error();
    TempFile copy("cut_copy.spr");
    SpriteWriter writer(agsn_spritewriter_create(copy.Path(), 0, 0));
    EXPECT_EQ(agsn_spritewriter_copy_from(writer.get(), file.get(), 0), AGSN_E_FORMAT);
    EXPECT_NE(std::string(agsn_last_error()).find("Sprite 0"), std::string::npos) << agsn_last_error();
    ASSERT_EQ(agsn_spritewriter_write_empty(writer.get()), AGSN_OK);
    ASSERT_EQ(agsn_spritewriter_finish(writer.get(), nullptr), AGSN_OK);
    SpriteFile copied(agsn_spritefile_open(copy.Path(), nullptr));
    ASSERT_TRUE(copied);
    EXPECT_EQ(agsn_spritefile_get_topmost(copied.get()), 0);
    EXPECT_EQ(agsn_spritefile_get_count(copied.get()), 0);
}

TEST(EditorNativeSpriteFileOpen, NoSlots)
{
    TempFile sprites("empty.spr");
    TempFile index("empty.dat");
    {
        SpriteWriter writer(agsn_spritewriter_create(sprites.Path(), 0, 3));
        ASSERT_TRUE(writer);
        ASSERT_EQ(agsn_spritewriter_finish(writer.get(), index.Path()), AGSN_OK) << agsn_last_error();
    }
    SpriteFile file(agsn_spritefile_open(sprites.Path(), index.Path()));
    ASSERT_TRUE(file) << agsn_last_error();
    EXPECT_EQ(agsn_spritefile_get_topmost(file.get()), -1);
    EXPECT_STREQ(agsn_last_error(), "");
    EXPECT_EQ(agsn_spritefile_get_count(file.get()), 0);
    agsn_sprite_info info{};
    EXPECT_EQ(agsn_spritefile_get_info(file.get(), 0, &info), AGSN_OK);
    EXPECT_EQ(info.exists, 0);
    EXPECT_EQ(agsn_spritefile_get_info(file.get(), -1, &info), AGSN_E_INVALID_ARG);
    EXPECT_EQ(agsn_spritefile_get_info(file.get(), 0, nullptr), AGSN_E_INVALID_ARG);
    EXPECT_EQ(agsn_spritefile_load(file.get(), -1), nullptr);
    EXPECT_STRNE(agsn_last_error(), "");
}

TEST(EditorNativeSpriteFileOpen, Errors)
{
    EXPECT_EQ(agsn_spritefile_open("agsn_test_missing.spr", nullptr), nullptr);
    EXPECT_NE(std::string(agsn_last_error()).find("cannot be opened"), std::string::npos) << agsn_last_error();
    TempFile rubbish("rubbish.spr");
    WriteBytes(rubbish.Path(), std::vector<uint8_t>(64, 0x5A));
    EXPECT_EQ(agsn_spritefile_open(rubbish.Path(), nullptr), nullptr);
    EXPECT_NE(std::string(agsn_last_error()).find("cannot be read"), std::string::npos) << agsn_last_error();
    // An index that is no index: the slots' headers are read instead
    TempFile sprites("badindex.spr");
    {
        SpriteWriter writer(agsn_spritewriter_create(sprites.Path(), 0, 0));
        WriteTestSprites(writer.get());
        ASSERT_EQ(agsn_spritewriter_finish(writer.get(), nullptr), AGSN_OK);
    }
    SpriteFile file(agsn_spritefile_open(sprites.Path(), rubbish.Path()));
    ASSERT_TRUE(file) << agsn_last_error();
    ExpectTestSprites(file.get(), 0, 0);
}

TEST(EditorNativeSpriteFileWriter, Errors)
{
    const uint8_t pixels[16] = {};
    EXPECT_EQ(agsn_spritewriter_create("agsn_test_no_such_folder/a.spr", 0, 0), nullptr);
    EXPECT_NE(std::string(agsn_last_error()).find("cannot be created"), std::string::npos) << agsn_last_error();
    TempFile sprites("writer_errors.spr");
    EXPECT_EQ(agsn_spritewriter_create(sprites.Path(), 2, 0), nullptr);
    EXPECT_EQ(agsn_spritewriter_create(sprites.Path(), -1, 0), nullptr);
    EXPECT_EQ(agsn_spritewriter_create(sprites.Path(), 0, 4), nullptr);
    EXPECT_EQ(agsn_spritewriter_create(sprites.Path(), 0, -1), nullptr);
    SpriteWriter writer(agsn_spritewriter_create(sprites.Path(), 0, 0));
    ASSERT_TRUE(writer);
    EXPECT_EQ(agsn_spritewriter_write_image(writer.get(), 1, 1, AGSN_PXFMT_R8G8B8, pixels, 3), AGSN_E_INVALID_ARG);
    EXPECT_EQ(agsn_spritewriter_write_image(writer.get(), 1, 1, AGSN_PXFMT_R5G5B5, pixels, 2), AGSN_E_INVALID_ARG);
    EXPECT_EQ(agsn_spritewriter_write_image(writer.get(), 1, 1, 77, pixels, 2), AGSN_E_INVALID_ARG);
    EXPECT_EQ(agsn_spritewriter_write_image(writer.get(), 0x8000, 1, AGSN_PXFMT_INDEXED8, pixels, 0x8000),
              AGSN_E_INVALID_ARG);
    EXPECT_EQ(agsn_spritewriter_write_image(writer.get(), 0, 1, AGSN_PXFMT_INDEXED8, pixels, 1), AGSN_E_INVALID_ARG);
    EXPECT_EQ(agsn_spritewriter_write_image(writer.get(), 2, 2, AGSN_PXFMT_INDEXED8, nullptr, 2), AGSN_E_INVALID_ARG);
    EXPECT_EQ(agsn_spritewriter_write_image(writer.get(), 4, 1, AGSN_PXFMT_A8R8G8B8, pixels, 15), AGSN_E_INVALID_ARG);
    EXPECT_EQ(agsn_spritewriter_finish(writer.get(), "agsn_test_no_such_folder/a.dat"), AGSN_E_IO);
}

#if defined(__linux__)
// A file that the disk cannot hold is an error of the finish, which flushes the last bytes: the writes before it
// only fill the buffers
TEST(EditorNativeSpriteFileWriter, FullDiskIsAnError)
{
    SpriteWriter writer(agsn_spritewriter_create("/dev/full", 0, 0));
    ASSERT_TRUE(writer) << agsn_last_error();
    ASSERT_EQ(agsn_spritewriter_write_image(writer.get(), 3, 2, AGSN_PXFMT_INDEXED8, kSprite8, 3), AGSN_OK);
    EXPECT_EQ(agsn_spritewriter_finish(writer.get(), nullptr), AGSN_E_IO);
    EXPECT_NE(std::string(agsn_last_error()).find("disk full"), std::string::npos) << agsn_last_error();
}
#endif

#if defined(_WIN32)
// An open sprite file is held: no other program, and no writer of the library, can write into it
TEST(EditorNativeSpriteFileOpen, HeldWithoutWriteSharing)
{
    TempFile sprites("held.spr");
    {
        SpriteWriter writer(agsn_spritewriter_create(sprites.Path(), 0, 0));
        WriteTestSprites(writer.get());
        ASSERT_EQ(agsn_spritewriter_finish(writer.get(), nullptr), AGSN_OK);
    }
    {
        SpriteFile file(agsn_spritefile_open(sprites.Path(), nullptr));
        ASSERT_TRUE(file);
        EXPECT_EQ(agsn_spritewriter_create(sprites.Path(), 0, 0), nullptr);
        EXPECT_EQ(std::fopen(sprites.Path(), "r+b"), nullptr);
        // Reading is shared
        FILE *reader = std::fopen(sprites.Path(), "rb");
        EXPECT_NE(reader, nullptr);
        if (reader)
            std::fclose(reader);
        ExpectTestSprites(file.get(), 0, 0);
    }
    SpriteWriter writer(agsn_spritewriter_create(sprites.Path(), 0, 0));
    EXPECT_TRUE(writer) << agsn_last_error();
}
#endif
