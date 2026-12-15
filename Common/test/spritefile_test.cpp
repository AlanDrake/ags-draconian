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
#include <utility>
#include <vector>

#include "game/game_struct_defines.h"
#include "gfx/sprite_data_fmt.h"
#include "gfx/sprite_file.h"
#include "gtest/gtest.h"
#include "platform/platform.h"
#include "util/file.h"
#include "util/memory_compat.h"
#include "util/memorystream.h"

using namespace AGS::Common;

const size_t SPRITE_FILE_HEADER_SZ = 28;
const size_t EMPTY_DAT_SZ = 2;
const size_t SPRITE_DAT_HEADER_SZ = 12;

static void WriteSpriteFile(SpriteFileWriter *sfw)
{
    sfw->Begin(0, kSprCompress_None);
    sfw->WriteEmptySlot();
    sfw->WriteBitmap(PixelBuffer(1, 1, kPxFmt_A8R8G8B8));
    sfw->WriteBitmap(PixelBuffer(2, 2, kPxFmt_A8R8G8B8));
    sfw->WriteEmptySlot(); //3
    sfw->WriteEmptySlot(); //4
    sfw->WriteEmptySlot(); //5
    sfw->WriteEmptySlot(); //6
    sfw->WriteEmptySlot(); //7
    sfw->WriteEmptySlot(); //8
    sfw->WriteEmptySlot(); //9
    sfw->WriteBitmap(PixelBuffer(10, 10, kPxFmt_A8R8G8B8));
    EXPECT_TRUE(sfw->Finalize());
}

#if (AGS_PLATFORM_TEST_FILE_IO) && AGS_PLATFORM_OS_LINUX
// A write that the disk refuses, the last flush's too, makes Finalize fail
TEST(SpriteFileWriter, FinalizeReportsAFullDisk)
{
    auto sfw = std::make_unique<SpriteFileWriter>(File::CreateFile("/dev/full"));
    sfw->Begin(0, kSprCompress_None);
    sfw->WriteBitmap(PixelBuffer(4, 4, kPxFmt_A8R8G8B8));
    EXPECT_FALSE(sfw->Finalize());
    // and a writer without an output
    SpriteFileWriter none(nullptr);
    EXPECT_FALSE(none.Finalize());
}
#endif

TEST(SpriteFileWriter, WriteAndIndex)
{
    SpriteFileIndex index;
    {
        std::vector<uint8_t> storage;
        auto sfw = std::make_unique<SpriteFileWriter>(
            std::make_unique<Stream>(std::make_unique<VectorStream>(storage, kStream_Write)));
        WriteSpriteFile(sfw.get());
        index = sfw->GetIndex();
    }

    ASSERT_EQ(index.GetCount(), 11);
    ASSERT_EQ(index.GetLastSlot(), 10);
    // TODO: SpriteFileIndex's lists are public; getters would need factory methods to fill them
    ASSERT_EQ(index.Widths.size(), 11);
    ASSERT_EQ(index.Heights.size(), 11);
    ASSERT_EQ(index.Offsets.size(), 11);
    ASSERT_EQ(index.Widths[0], 0);
    ASSERT_EQ(index.Widths[1], 1);
    ASSERT_EQ(index.Widths[2], 2);
    ASSERT_EQ(index.Widths[3], 0);
    ASSERT_EQ(index.Widths[4], 0);
    ASSERT_EQ(index.Widths[10], 10);
    ASSERT_EQ(index.Heights[0], 0);
    ASSERT_EQ(index.Heights[1], 1);
    ASSERT_EQ(index.Heights[2], 2);
    ASSERT_EQ(index.Heights[3], 0);
    ASSERT_EQ(index.Heights[4], 0);
    ASSERT_EQ(index.Heights[10], 10);
    soff_t off = SPRITE_FILE_HEADER_SZ;
    ASSERT_EQ(index.Offsets[0], off);
    off += EMPTY_DAT_SZ;
    ASSERT_EQ(index.Offsets[1], off);
    off += SPRITE_DAT_HEADER_SZ + (1 * 1 * 4);
    ASSERT_EQ(index.Offsets[2], off);
    off += SPRITE_DAT_HEADER_SZ + (2 * 2 * 4);
    ASSERT_EQ(index.Offsets[3], off);
    off += EMPTY_DAT_SZ;
    ASSERT_EQ(index.Offsets[4], off);
    off += EMPTY_DAT_SZ;
    for (size_t i = 5; i < 10; ++i)
        off += EMPTY_DAT_SZ;
    ASSERT_EQ(index.Offsets[10], off);
    off += SPRITE_DAT_HEADER_SZ + (10 * 10 * 4);
}

#if (AGS_PLATFORM_TEST_FILE_IO)
// A file opened with its index counts its sprites as one opened without it
TEST(SpriteFile, CountsTheSpritesOfItsIndex)
{
    std::vector<uint8_t> storage;
    SpriteFileIndex index;
    {
        auto sfw = std::make_unique<SpriteFileWriter>(
            std::make_unique<Stream>(std::make_unique<VectorStream>(storage, kStream_Write)));
        WriteSpriteFile(sfw.get());
        index = sfw->GetIndex();
    }
    const String index_file = "SpriteFile_CountsTheSpritesOfItsIndex.dat";
    ASSERT_TRUE(SaveSpriteIndex(index_file, index));

    std::vector<GraphicResolution> metrics;
    SpriteFile sf;
    HError err = sf.OpenFile(std::make_unique<Stream>(std::make_unique<VectorStream>(storage)),
                             File::OpenFileRead(index_file), metrics);
    File::DeleteFile(index_file);
    ASSERT_TRUE(err);
    EXPECT_EQ(3u, sf.GetSpriteCount());
    EXPECT_EQ(10, sf.GetTopmostSprite());
    EXPECT_EQ(10, metrics[10].Width);
    sf.Close();
    EXPECT_EQ(0u, sf.GetSpriteCount());
}
#endif // AGS_PLATFORM_TEST_FILE_IO

TEST(SpriteFileWriter, WriteAndReadMetrics)
{
    std::vector<uint8_t> storage;
    {
        auto sfw = std::make_unique<SpriteFileWriter>(
            std::make_unique<Stream>(std::make_unique<VectorStream>(storage, kStream_Write)));
        WriteSpriteFile(sfw.get());
    }

    std::vector<GraphicResolution> metrics;
    auto sf = std::make_unique<SpriteFile>();
    HError err = sf->OpenFile(std::make_unique<Stream>(std::make_unique<VectorStream>(storage)), nullptr, metrics);

    ASSERT_TRUE(err);
    ASSERT_EQ(sf->GetSpriteCount(), 3); // valid count
    ASSERT_EQ(sf->GetTopmostSprite(), 10);
    ASSERT_EQ(metrics.size(), 11);
    ASSERT_EQ(metrics[0].Width, 0);
    ASSERT_EQ(metrics[1].Width, 1);
    ASSERT_EQ(metrics[2].Width, 2);
    ASSERT_EQ(metrics[3].Width, 0);
    ASSERT_EQ(metrics[4].Width, 0);
    ASSERT_EQ(metrics[10].Width, 10);
    ASSERT_EQ(metrics[0].Height, 0);
    ASSERT_EQ(metrics[1].Height, 1);
    ASSERT_EQ(metrics[2].Height, 2);
    ASSERT_EQ(metrics[3].Height, 0);
    ASSERT_EQ(metrics[4].Height, 0);
    ASSERT_EQ(metrics[10].Height, 10);
}

namespace
{

// WriteSpriteFile's file, made in memory, and its index
std::vector<uint8_t> MakeSpriteFile(SpriteFileIndex *index = nullptr)
{
    std::vector<uint8_t> storage;
    SpriteFileWriter sfw(std::make_unique<Stream>(std::make_unique<VectorStream>(storage, kStream_Write)));
    WriteSpriteFile(&sfw);
    if (index)
        *index = sfw.GetIndex();
    return storage;
}

// Opens a file in memory, which must stay alive as long as the reader; rebuilds the index if none is given
void OpenSpriteFile(SpriteFile &file, const std::vector<uint8_t> &storage, std::unique_ptr<Stream> index = nullptr)
{
    HError err = file.OpenFile(std::make_unique<Stream>(std::make_unique<VectorStream>(storage)), std::move(index));
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
}

// The list that spritepak passes, as the sprite cache does for sprites not in memory
std::vector<std::pair<bool, BitmapData>> SpritesOf(SpriteFile &source)
{
    std::vector<std::pair<bool, BitmapData>> sprites(source.GetTopmostSprite() + 1);
    for (sprkey_t i = 0; i <= source.GetTopmostSprite(); ++i)
        sprites[i].first = source.DoesSpriteExist(i);
    return sprites;
}

HError SaveCopy(SpriteFile &source, const std::vector<std::pair<bool, BitmapData>> &sprites, std::vector<uint8_t> &copy,
                int store_flags = 0)
{
    SpriteFileIndex index;
    return SaveSpriteFile(std::make_unique<Stream>(std::make_unique<VectorStream>(copy, kStream_Write)), sprites,
                          &source, store_flags, kSprCompress_None, index);
}

// The file ID of the header (after the version, the signature and the compression) is the time of the write
void ClearFileId(std::vector<uint8_t> &storage)
{
    std::fill(storage.begin() + 16, storage.begin() + 20, uint8_t(0));
}

} // namespace

TEST(SaveSpriteFile, RawCopyHoldsTheSourcesBytes)
{
    std::vector<uint8_t> storage = MakeSpriteFile();
    SpriteFile source;
    OpenSpriteFile(source, storage);
    std::vector<uint8_t> copy;

    HError err = SaveCopy(source, SpritesOf(source), copy);

    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    ClearFileId(storage);
    ClearFileId(copy);
    EXPECT_EQ(storage, copy);
}

// The editor keeps a sprite of the project that its file lacks as an asset without an image: the list says it
// exists, the source has an empty slot there or no slot at all, and the copy has an empty slot
TEST(SaveSpriteFile, ASpriteTheSourceLacksIsAnEmptySlot)
{
    std::vector<uint8_t> storage = MakeSpriteFile();
    SpriteFile source;
    OpenSpriteFile(source, storage);
    std::vector<std::pair<bool, BitmapData>> sprites = SpritesOf(source);
    sprites[3].first = true;
    sprites.resize(13);
    sprites[12].first = true;
    std::vector<uint8_t> copy;

    HError err = SaveCopy(source, sprites, copy);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    std::vector<GraphicResolution> metrics;
    SpriteFile saved;
    err = saved.OpenFile(std::make_unique<Stream>(std::make_unique<VectorStream>(copy)), nullptr, metrics);

    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    ASSERT_EQ(13u, metrics.size());
    EXPECT_EQ(3u, saved.GetSpriteCount());
    EXPECT_EQ(10, metrics[10].Width);
    EXPECT_TRUE(metrics[3].IsNull());
    EXPECT_TRUE(metrics[11].IsNull());
    EXPECT_TRUE(metrics[12].IsNull());
}

// A file cut in the middle of the last sprite's data: its header is whole, so the sprite is in the index
TEST(SaveSpriteFile, ACutSourceIsAnError)
{
    std::vector<uint8_t> storage = MakeSpriteFile();
    storage.resize(storage.size() - 50);
    SpriteFile source;
    OpenSpriteFile(source, storage);
    ASSERT_TRUE(source.DoesSpriteExist(10));

    SpriteDatHeader hdr;
    std::vector<uint8_t> data;
    HError err = source.LoadRawData(10, hdr, data);
    EXPECT_FALSE(err);
    EXPECT_TRUE(data.empty());
    EXPECT_EQ(0, hdr.BPP);

    std::vector<uint8_t> copy;
    err = SaveCopy(source, SpritesOf(source), copy);
    ASSERT_FALSE(err);
    EXPECT_TRUE(err->FullMessage().FindString("sprite 10") != String::NoIndex) << err->FullMessage().GetCStr();
}

// A header that gives a data size of about 4 GB: nothing of that size is allocated
TEST(SaveSpriteFile, AHugeDataSizeIsAnError)
{
    SpriteFileIndex index;
    std::vector<uint8_t> storage = MakeSpriteFile(&index);
    const size_t size_at = static_cast<size_t>(index.Offsets[10]) + 8; // after the sprite's 8-byte header
    for (size_t i = 0; i < 4; ++i)
        storage[size_at + i] = 0xFF;
    SpriteFile source;
    OpenSpriteFile(source, storage);
    ASSERT_TRUE(source.DoesSpriteExist(10));

    SpriteDatHeader hdr;
    std::vector<uint8_t> data;
    HError err = source.LoadRawData(10, hdr, data);
    EXPECT_FALSE(err);
    EXPECT_TRUE(data.empty());
    EXPECT_LT(data.capacity(), 1024u);

    std::vector<uint8_t> copy;
    err = SaveCopy(source, SpritesOf(source), copy);
    ASSERT_FALSE(err);
    EXPECT_TRUE(err->FullMessage().FindString("sprite 10") != String::NoIndex) << err->FullMessage().GetCStr();
}

namespace
{

// Opens a file in memory with the index of the whole file, as the editor loads the project's sprindex.dat
void OpenWithIndex(SpriteFile &file, const std::vector<uint8_t> &storage, const SpriteFileIndex &index)
{
    const String index_file =
        String::FromFormat("spritefile_test_%s.dat", testing::UnitTest::GetInstance()->current_test_info()->name());
    ASSERT_TRUE(SaveSpriteIndex(index_file, index));
    OpenSpriteFile(file, storage, File::OpenFileRead(index_file));
    File::DeleteFile(index_file);
}

// Both the raw copy and the load for other storage options stop at sprite 10
void ExpectSaveStopsAtSprite10(SpriteFile &source)
{
    for (int store_flags : {0, static_cast<int>(kSprStore_OptimizeForSize)})
    {
        SCOPED_TRACE(store_flags);
        std::vector<uint8_t> copy;
        HError err = SaveCopy(source, SpritesOf(source), copy, store_flags);
        ASSERT_FALSE(err);
        EXPECT_TRUE(err->FullMessage().FindString("sprite 10") != String::NoIndex) << err->FullMessage().GetCStr();
    }
}

} // namespace

// A file cut after sprite 2, as a file truncated while the editor was closed: the index's offsets of later
// sprites are past the end
TEST(SaveSpriteFile, OffsetsPastTheEndAreAnError)
{
    SpriteFileIndex index;
    std::vector<uint8_t> storage = MakeSpriteFile(&index);
    storage.resize(static_cast<size_t>(index.Offsets[3]));
    SpriteFile source;
    OpenWithIndex(source, storage, index);
    ASSERT_TRUE(source.DoesSpriteExist(10));

    SpriteDatHeader hdr;
    std::vector<uint8_t> data;
    HError err = source.LoadRawData(10, hdr, data);
    EXPECT_FALSE(err);
    EXPECT_TRUE(data.empty());
    ExpectSaveStopsAtSprite10(source);
}

// The file has an empty slot where its index has a sprite
TEST(SaveSpriteFile, AnEmptySlotWhereTheIndexHasASpriteIsAnError)
{
    SpriteFileIndex index;
    std::vector<uint8_t> storage = MakeSpriteFile(&index);
    storage[static_cast<size_t>(index.Offsets[10])] = 0; // the color depth, 0 for an empty slot
    SpriteFile source;
    OpenWithIndex(source, storage, index);
    ASSERT_TRUE(source.DoesSpriteExist(10));

    ExpectSaveStopsAtSprite10(source);
}
