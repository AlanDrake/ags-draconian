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
#include "game/game_struct_defines.h"
#include "gfx/dynamic_sprite_set.h"
#include "gfx/sprite_cache.h"
#include "gtest/gtest.h"
#include "util/memory_compat.h"
#include "util/memorystream.h"

using namespace AGS::Common;

const size_t SPRITE_FILE_HEADER_SZ = 28;
const size_t EMPTY_DAT_SZ = 2;
const size_t SPRITE_DAT_HEADER_SZ = 12;

static void FillSpriteCache(SpriteCache *sc)
{
    sc->SetSprite(1, std::make_unique<Bitmap>(1, 1, 32));
    sc->SetSprite(2, std::make_unique<Bitmap>(2, 2, 32));
    sc->SetEmptySprite(3, true);
    sc->SetEmptySprite(4, false);
    // skip few slots
    sc->SetSprite(10, std::make_unique<Bitmap>(10, 10, 32));
}

static void FillSpriteCache2(SpriteCache *sc)
{
    sc->SetSprite(3, std::make_unique<Bitmap>(3, 3, 32));
    sc->SetSprite(4, std::make_unique<Bitmap>(4, 4, 32));
    sc->SetSprite(8, std::make_unique<Bitmap>(8, 8, 32));
}

TEST(SpriteCache, SpriteCounts)
{
    std::vector<SpriteInfo> spr_infos;
    auto sc = std::make_unique<SpriteCache>(spr_infos, SpriteCache::Callbacks());
    FillSpriteCache(sc.get());
    ASSERT_EQ(sc->GetSpriteSlotCount(), 11);
    ASSERT_EQ(sc->GetTopmostSprite(), 10);
    // Empty sprites are also counted as occupied slots, mark them as "assets" to be certain
    sc->SetEmptySprite(15, true);
    sc->SetEmptySprite(20, true);
    ASSERT_EQ(sc->GetSpriteSlotCount(), 21);
    ASSERT_EQ(sc->GetTopmostSprite(), 20);
    sc->DeleteSprite(20);
    // NOTE: sprite slot count is uncertain here, it may be less, or kept at previous max size,
    // depending on how the SpriteCache's allocation policy works.
    ASSERT_EQ(sc->GetTopmostSprite(), 15);
    sc->RemoveSprite(15);
    ASSERT_EQ(sc->GetTopmostSprite(), 10);
}

TEST(SpriteCache, DefaultConstructedKeepsItsOwnTable)
{
    SpriteCache sc;
    FillSpriteCache(&sc);
    ASSERT_EQ(sc.GetSpriteSlotCount(), 11);
    ASSERT_EQ(sc.GetSpriteResolution(1), Size(1, 1));
    ASSERT_EQ(sc.GetSpriteResolution(2), Size(2, 2));
    ASSERT_EQ(sc.GetSpriteResolution(10), Size(10, 10));
    ASSERT_EQ(sc[10]->GetWidth(), 10);
}

TEST(SpriteCache, TableAttachedAfterConstruction)
{
    std::vector<SpriteInfo> spr_infos;
    SpriteCache sc;
    sc.SetSpriteInfos(&spr_infos);
    FillSpriteCache(&sc);
    ASSERT_EQ(spr_infos.size(), 11);
    ASSERT_EQ(spr_infos[1].Width, 1);
    ASSERT_EQ(spr_infos[2].Height, 2);
    ASSERT_EQ(spr_infos[10].Width, 10);
    ASSERT_EQ(spr_infos[10].Height, 10);
    ASSERT_EQ(sc.GetSpriteResolution(10), Size(10, 10));

    // After a Reset, nullptr brings the cache's own table back: the attached one is not written any more
    sc.Reset();
    sc.SetSpriteInfos(nullptr);
    sc.SetSprite(2, std::make_unique<Bitmap>(5, 5, 32));
    ASSERT_EQ(sc.GetSpriteResolution(2), Size(5, 5));
    ASSERT_EQ(spr_infos[2].Width, 2);

    // Callbacks set after construction are called: PrewriteSprite once per image saved
    int prewrites = 0;
    SpriteCache::Callbacks callbacks;
    callbacks.PrewriteSprite = [&prewrites](Bitmap *) { prewrites++; };
    sc.SetCallbacks(callbacks);
    sc.SetSprite(3, std::make_unique<Bitmap>(3, 3, 32));
    std::vector<uint8_t> storage;
    SpriteFileIndex index;
    HError err = sc.SaveToFile(std::make_unique<Stream>(std::make_unique<VectorStream>(storage, kStream_Write)), 0,
                               kSprCompress_None, index);
    ASSERT_TRUE(err);
    ASSERT_EQ(prewrites, 2);
}

TEST(SpriteCache, SaveToFileOnlyMemoryBitmaps)
{
    std::vector<SpriteInfo> spr_infos;
    auto sc = std::make_unique<SpriteCache>(spr_infos, SpriteCache::Callbacks());
    FillSpriteCache(sc.get());

    std::vector<uint8_t> storage;
    SpriteFileIndex index;
    HError err = sc->SaveToFile(std::make_unique<Stream>(std::make_unique<VectorStream>(storage, kStream_Write)), 0,
                                kSprCompress_None, index);

    ASSERT_TRUE(err);
    ASSERT_EQ(index.GetCount(), 11); // number of index entries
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

TEST(SpriteCache, SaveToFileAndInitBack)
{
    std::vector<uint8_t> storage;

    {
        std::vector<SpriteInfo> spr_infos_temp;
        auto sc_temp = std::make_unique<SpriteCache>(spr_infos_temp, SpriteCache::Callbacks());
        FillSpriteCache(sc_temp.get());
        SpriteFileIndex index;
        sc_temp->SaveToFile(std::make_unique<Stream>(std::make_unique<VectorStream>(storage, kStream_Write)), 0,
                            kSprCompress_None, index);
    }

    std::vector<SpriteInfo> spr_infos;
    auto sc = std::make_unique<SpriteCache>(spr_infos, SpriteCache::Callbacks());
    HError err = sc->InitFile(std::make_unique<Stream>(std::make_unique<VectorStream>(storage)), nullptr);

    ASSERT_TRUE(err);
    ASSERT_EQ(sc->GetSpriteSlotCount(), 11);
    ASSERT_EQ(sc->GetTopmostSprite(), 10);
    ASSERT_EQ(spr_infos.size(), 11);
    ASSERT_EQ(spr_infos[0].Width, 0);
    ASSERT_EQ(spr_infos[1].Width, 1);
    ASSERT_EQ(spr_infos[2].Width, 2);
    ASSERT_EQ(spr_infos[3].Width, 0);
    ASSERT_EQ(spr_infos[4].Width, 0);
    ASSERT_EQ(spr_infos[10].Width, 10);
    ASSERT_EQ(spr_infos[0].Height, 0);
    ASSERT_EQ(spr_infos[1].Height, 1);
    ASSERT_EQ(spr_infos[2].Height, 2);
    ASSERT_EQ(spr_infos[3].Height, 0);
    ASSERT_EQ(spr_infos[4].Height, 0);
    ASSERT_EQ(spr_infos[10].Height, 10);
}

// A sprite file made in memory, with sprites 1, 2 and 3 (slot 0 empty), each N x N for sprite N
static std::vector<uint8_t> MakeSpriteFile()
{
    std::vector<uint8_t> storage;
    SpriteCache source;
    for (int i = 1; i <= 3; ++i)
        source.SetSprite(i, std::make_unique<Bitmap>(i, i, 32));
    SpriteFileIndex index;
    source.SaveToFile(std::make_unique<Stream>(std::make_unique<VectorStream>(storage, kStream_Write)), 0,
                      kSprCompress_None, index);
    return storage;
}

// Takes slot 0, as the engine's sprite 0, which is the sprite file's: AddSprite on an empty cache would give slot 0
static void ReserveSpriteZero(SpriteCache &sc)
{
    sc.SetEmptySprite(0, true);
}

TEST(DynamicSpriteSet, SetGetReplaceRemove)
{
    DynamicSpriteSet set;
    EXPECT_EQ(nullptr, set.Get(5));
    EXPECT_FALSE(set.Has(5));
    EXPECT_EQ(0u, set.GetCount());
    EXPECT_EQ(0u, set.GetMemorySize());

    auto first = std::make_unique<Bitmap>(4, 4, 32);
    Bitmap *first_ptr = first.get();
    set.Set(5, std::move(first));
    EXPECT_EQ(first_ptr, set.Get(5));
    EXPECT_TRUE(set.Has(5));
    EXPECT_EQ(1u, set.GetCount());
    EXPECT_EQ(4u * 4u * 4u, set.GetMemorySize());

    // a bitmap put in an occupied slot replaces the one there
    auto second = std::make_unique<Bitmap>(2, 2, 32);
    Bitmap *second_ptr = second.get();
    set.Set(5, std::move(second));
    EXPECT_EQ(second_ptr, set.Get(5));
    EXPECT_EQ(1u, set.GetCount());
    EXPECT_EQ(2u * 2u * 4u, set.GetMemorySize());

    set.Set(7, std::make_unique<Bitmap>(3, 3, 32));
    size_t slots = 0;
    set.ForEachSlot(
        [&slots](sprkey_t index, Bitmap *bitmap)
        {
            EXPECT_TRUE(index == 5 || index == 7);
            EXPECT_NE(nullptr, bitmap);
            slots++;
        });
    EXPECT_EQ(2u, slots);

    std::unique_ptr<Bitmap> removed = set.Remove(5);
    EXPECT_EQ(second_ptr, removed.get());
    EXPECT_FALSE(set.Has(5));
    EXPECT_EQ(nullptr, set.Remove(5).get());
    EXPECT_EQ(3u * 3u * 4u, set.GetMemorySize());

    // a null bitmap empties the slot
    set.Set(7, nullptr);
    EXPECT_FALSE(set.Has(7));
    EXPECT_EQ(0u, set.GetMemorySize());

    set.Set(1, std::make_unique<Bitmap>(1, 1, 32));
    set.Clear();
    EXPECT_EQ(0u, set.GetCount());
    EXPECT_EQ(0u, set.GetMemorySize());
}

TEST(DynamicSpriteSet, SwapExchangesTheBitmaps)
{
    DynamicSpriteSet one;
    DynamicSpriteSet other;
    one.Set(1, std::make_unique<Bitmap>(4, 4, 32));
    other.Set(2, std::make_unique<Bitmap>(2, 2, 32));
    other.Set(3, std::make_unique<Bitmap>(2, 2, 32));
    Bitmap *bitmap1 = one.Get(1);
    Bitmap *bitmap2 = other.Get(2);

    one.Swap(other);
    EXPECT_EQ(2u, one.GetCount());
    EXPECT_EQ(bitmap2, one.Get(2));
    EXPECT_EQ(2u * 2u * 4u * 2u, one.GetMemorySize());
    EXPECT_EQ(1u, other.GetCount());
    EXPECT_EQ(bitmap1, other.Get(1));
    EXPECT_EQ(4u * 4u * 4u, other.GetMemorySize());
}

TEST(SpriteCache, DynamicSpritesAreInTheAttachedSet)
{
    std::vector<SpriteInfo> spr_infos;
    DynamicSpriteSet set;
    SpriteCache sc;
    sc.SetSpriteInfos(&spr_infos);
    sc.SetDynamicSprites(&set);
    ReserveSpriteZero(sc);

    const sprkey_t index = sc.AddSprite(std::make_unique<Bitmap>(4, 4, 32), SPF_DYNAMICALLOC);
    ASSERT_EQ(1, index);
    ASSERT_TRUE(set.Has(index));
    EXPECT_EQ(set.Get(index), sc[index]);
    EXPECT_TRUE(sc.DoesSpriteExist(index));
    EXPECT_TRUE(sc.IsSpriteLoaded(index));
    EXPECT_FALSE(sc.IsAssetSprite(index));
    EXPECT_FALSE(sc.IsAssetUnloaded(index));
    EXPECT_EQ(index, sc.GetTopmostSprite());
    EXPECT_EQ(4, spr_infos[index].Width);
    EXPECT_EQ(static_cast<uint32_t>(SPF_DYNAMICALLOC), spr_infos[index].Flags);
    // dynamic sprites are not in the cache's own size
    EXPECT_EQ(0u, sc.GetCacheSize());
    EXPECT_EQ(set.GetMemorySize(), sc.GetExternalSize());
    EXPECT_EQ(4u * 4u * 4u, sc.GetExternalSize());

    // SetSprite replaces the bitmap in the set
    ASSERT_TRUE(sc.SetSprite(3, std::make_unique<Bitmap>(2, 2, 32)));
    ASSERT_TRUE(sc.SetSprite(3, std::make_unique<Bitmap>(3, 3, 32)));
    EXPECT_EQ(2u, set.GetCount());
    EXPECT_EQ(3, sc[3]->GetWidth());
    EXPECT_EQ(3, sc.GetTopmostSprite());

    // RemoveSprite takes the bitmap out of the set, DeleteSprite frees it; the freed slot is taken again
    std::unique_ptr<Bitmap> removed = sc.RemoveSprite(3);
    ASSERT_NE(nullptr, removed.get());
    EXPECT_EQ(3, removed->GetWidth());
    EXPECT_FALSE(set.Has(3));
    EXPECT_EQ(index, sc.GetTopmostSprite());
    sc.DeleteSprite(index);
    EXPECT_FALSE(set.Has(index));
    EXPECT_FALSE(sc.DoesSpriteExist(index));
    EXPECT_FALSE(sc.IsSpriteLoaded(index));
    EXPECT_EQ(0u, sc.GetExternalSize());
    EXPECT_EQ(index, sc.AddSprite(std::make_unique<Bitmap>(1, 1, 32)));
    EXPECT_TRUE(set.Has(index));
}

TEST(SpriteCache, DynamicSpriteIsKeptWithNoCacheSize)
{
    SpriteCache sc;
    ReserveSpriteZero(sc);
    sc.SetMaxCacheSize(0u);
    auto image = std::make_unique<Bitmap>(4, 4, 32);
    Bitmap *image_ptr = image.get();
    const sprkey_t index = sc.AddSprite(std::move(image));
    ASSERT_GT(index, 0);
    EXPECT_EQ(image_ptr, sc[index]);
    EXPECT_TRUE(sc.IsSpriteLoaded(index));
    EXPECT_EQ(4u * 4u * 4u, sc.GetExternalSize());
}

TEST(SpriteCache, ResetEmptiesTheAttachedSet)
{
    DynamicSpriteSet set;
    SpriteCache sc;
    sc.SetDynamicSprites(&set);
    sc.AddSprite(std::make_unique<Bitmap>(4, 4, 32));
    sc.AddSprite(std::make_unique<Bitmap>(4, 4, 32));
    ASSERT_EQ(2u, set.GetCount());
    sc.Reset();
    EXPECT_EQ(0u, set.GetCount());
    EXPECT_EQ(0u, sc.GetExternalSize());
    EXPECT_EQ(-1, sc.GetTopmostSprite());
}

// Two games' dynamic sprites, each in its own table and set, attached in turn: the slots of the set detached are free
// while the other is attached, and its bitmaps and infos are left as they were
TEST(SpriteCache, SwitchingTheDynamicSetKeepsTheDetachedSprites)
{
    std::vector<SpriteInfo> infos_a;
    std::vector<SpriteInfo> infos_b;
    DynamicSpriteSet set_a;
    DynamicSpriteSet set_b;
    SpriteCache sc;
    sc.SwitchGameSprites(&infos_a, &set_a);
    ReserveSpriteZero(sc);
    ASSERT_EQ(1, sc.AddSprite(std::make_unique<Bitmap>(1, 1, 32), SPF_DYNAMICALLOC));
    ASSERT_EQ(2, sc.AddSprite(std::make_unique<Bitmap>(2, 2, 32), SPF_DYNAMICALLOC));
    Bitmap *bitmap_a1 = sc[1];
    Bitmap *bitmap_a2 = sc[2];
    const std::vector<SpriteInfo> infos_a_before = infos_a;

    sc.SwitchGameSprites(&infos_b, &set_b);
    EXPECT_FALSE(sc.DoesSpriteExist(1));
    EXPECT_FALSE(sc.DoesSpriteExist(2));
    EXPECT_TRUE(sc.DoesSpriteExist(0));
    EXPECT_EQ(0, sc.GetTopmostSprite());
    EXPECT_EQ(0u, sc.GetExternalSize());
    // the same number, free in this game
    ASSERT_EQ(1, sc.AddSprite(std::make_unique<Bitmap>(5, 5, 32), SPF_DYNAMICALLOC));
    EXPECT_NE(bitmap_a1, sc[1]);
    EXPECT_EQ(5, sc[1]->GetWidth());
    EXPECT_EQ(5, infos_b[1].Width);
    sc.DeleteSprite(1);
    ASSERT_EQ(1, sc.AddSprite(std::make_unique<Bitmap>(6, 6, 32), SPF_DYNAMICALLOC));
    EXPECT_EQ(bitmap_a1, set_a.Get(1));
    EXPECT_EQ(bitmap_a2, set_a.Get(2));
    ASSERT_EQ(infos_a_before.size(), infos_a.size());
    for (size_t i = 0; i < infos_a.size(); ++i)
    {
        EXPECT_EQ(infos_a_before[i].Width, infos_a[i].Width) << "sprite " << i;
        EXPECT_EQ(infos_a_before[i].Height, infos_a[i].Height) << "sprite " << i;
        EXPECT_EQ(infos_a_before[i].Flags, infos_a[i].Flags) << "sprite " << i;
    }

    sc.SwitchGameSprites(&infos_a, &set_a);
    EXPECT_EQ(bitmap_a1, sc[1]);
    EXPECT_EQ(bitmap_a2, sc[2]);
    EXPECT_EQ(Size(1, 1), sc.GetSpriteResolution(1));
    EXPECT_EQ(2, sc.GetTopmostSprite());
    EXPECT_EQ(set_a.GetMemorySize(), sc.GetExternalSize());
    EXPECT_EQ(6, set_b.Get(1)->GetWidth());
    EXPECT_EQ(6, infos_b[1].Width);

    // SetDynamicSprites alone does the same for the bitmaps
    sc.SetDynamicSprites(&set_b);
    EXPECT_TRUE(sc.DoesSpriteExist(1));
    EXPECT_FALSE(sc.DoesSpriteExist(2));
    EXPECT_EQ(set_b.Get(1), sc[1]);
    sc.SetDynamicSprites(&set_a);
    EXPECT_EQ(bitmap_a2, sc[2]);
}

// The contents of the attached set exchanged with another set's: attaching it again makes the cache follow them
TEST(SpriteCache, AttachingTheSetAgainFollowsItsContents)
{
    DynamicSpriteSet set;
    DynamicSpriteSet other;
    SpriteCache sc;
    sc.SetDynamicSprites(&set);
    ReserveSpriteZero(sc);
    ASSERT_EQ(1, sc.AddSprite(std::make_unique<Bitmap>(1, 1, 32)));
    ASSERT_EQ(2, sc.AddSprite(std::make_unique<Bitmap>(2, 2, 32)));
    other.Set(5, std::make_unique<Bitmap>(5, 5, 32));
    Bitmap *bitmap5 = other.Get(5);
    Bitmap *bitmap1 = set.Get(1);

    set.Swap(other);
    sc.SetDynamicSprites(&set);
    EXPECT_FALSE(sc.DoesSpriteExist(1));
    EXPECT_FALSE(sc.DoesSpriteExist(2));
    EXPECT_TRUE(sc.DoesSpriteExist(5));
    EXPECT_EQ(bitmap5, sc[5]);
    EXPECT_EQ(5, sc.GetTopmostSprite());
    EXPECT_EQ(set.GetMemorySize(), sc.GetExternalSize());
    EXPECT_GE(sc.GetSpriteSlotCount(), 6u);
    // the slots freed are taken again first
    EXPECT_EQ(1, sc.AddSprite(std::make_unique<Bitmap>(3, 3, 32)));

    sc.DeleteSprite(1);
    set.Swap(other);
    sc.SetDynamicSprites(&set);
    EXPECT_EQ(bitmap1, sc[1]);
    EXPECT_TRUE(sc.DoesSpriteExist(2));
    EXPECT_FALSE(sc.DoesSpriteExist(5));
    EXPECT_EQ(2, sc.GetTopmostSprite());
}

// RemoveSprite gives the image of a sprite file's sprite that is not in memory: the Editor renumbers a sprite by
// taking its image out of one slot and setting it in another, and lost an asset the cache had not loaded (or had
// let go of) to a placeholder
TEST(SpriteCache, RemoveSpriteLoadsAnAssetNotInMemory)
{
    std::vector<uint8_t> storage = MakeSpriteFile();
    std::vector<SpriteInfo> infos;
    DynamicSpriteSet set;
    SpriteCache sc;
    sc.SwitchGameSprites(&infos, &set);
    HError err = sc.InitFile(std::make_unique<Stream>(std::make_unique<VectorStream>(storage)), nullptr);
    ASSERT_TRUE(err);
    ASSERT_TRUE(sc.IsAssetUnloaded(2));

    std::unique_ptr<Bitmap> removed = sc.RemoveSprite(2);
    ASSERT_NE(nullptr, removed.get());
    EXPECT_EQ(2, removed->GetWidth());
    EXPECT_FALSE(sc.DoesSpriteExist(2));

    // to another slot and back, as two renumberings do
    ASSERT_TRUE(sc.SetSprite(5, std::move(removed)));
    removed = sc.RemoveSprite(5);
    ASSERT_NE(nullptr, removed.get());
    ASSERT_TRUE(sc.SetSprite(2, std::move(removed)));
    EXPECT_EQ(2, sc[2]->GetWidth());
    EXPECT_FALSE(sc.DoesSpriteExist(5));
}

// The cache writes the sprite file's sprites' infos into the table attached when it opens the file: another game's
// table attached later gets them from the table attached until then
TEST(SpriteCache, SwitchGameSpritesCarriesTheAssetInfos)
{
    std::vector<uint8_t> storage = MakeSpriteFile();
    std::vector<SpriteInfo> infos_a;
    DynamicSpriteSet set_a;
    SpriteCache sc;
    sc.SwitchGameSprites(&infos_a, &set_a);
    HError err = sc.InitFile(std::make_unique<Stream>(std::make_unique<VectorStream>(storage)), nullptr);
    ASSERT_TRUE(err);
    ASSERT_EQ(4u, infos_a.size());
    ASSERT_EQ(3, infos_a[3].Width);
    ASSERT_EQ(4, sc.AddSprite(std::make_unique<Bitmap>(8, 8, 32), SPF_DYNAMICALLOC));

    // the other game: a table that has a dynamic sprite of its own at slot 5, and an info past the cache's slots
    std::vector<SpriteInfo> infos_b(7);
    infos_b[5] = SpriteInfo(7, 7, 32, SPF_DYNAMICALLOC);
    infos_b[6] = SpriteInfo(9, 9, 32, 0u);
    DynamicSpriteSet set_b;
    set_b.Set(5, std::make_unique<Bitmap>(7, 7, 32));
    sc.SwitchGameSprites(&infos_b, &set_b);
    ASSERT_EQ(7u, infos_b.size());
    for (int i = 1; i <= 3; ++i)
    {
        EXPECT_EQ(i, infos_b[i].Width) << "sprite " << i;
        EXPECT_EQ(i, infos_b[i].Height) << "sprite " << i;
        EXPECT_EQ(Size(i, i), sc.GetSpriteResolution(i)) << "sprite " << i;
        EXPECT_TRUE(sc.IsAssetSprite(i)) << "sprite " << i;
    }
    // the first game's dynamic sprite is not carried
    EXPECT_FALSE(infos_b[4].IsValid());
    EXPECT_FALSE(sc.DoesSpriteExist(4));
    EXPECT_EQ(7, infos_b[5].Width);
    EXPECT_EQ(Size(7, 7), sc.GetSpriteResolution(5));
    EXPECT_EQ(set_b.Get(5), sc[5]);
    EXPECT_EQ(9, infos_b[6].Width);
    EXPECT_EQ(3, sc[3]->GetWidth());

    // and back: the first table keeps its dynamic sprite's info
    sc.SwitchGameSprites(&infos_a, &set_a);
    EXPECT_EQ(8, infos_a[4].Width);
    EXPECT_EQ(Size(8, 8), sc.GetSpriteResolution(4));
    EXPECT_EQ(Size(3, 3), sc.GetSpriteResolution(3));
    EXPECT_FALSE(sc.DoesSpriteExist(5));
}

TEST(SpriteCache, SaveToFileUsingInputFile)
{
    std::vector<uint8_t> storage1;
    std::vector<uint8_t> storage2;

    {
        std::vector<SpriteInfo> spr_infos_temp;
        auto sc_temp = std::make_unique<SpriteCache>(spr_infos_temp, SpriteCache::Callbacks());
        FillSpriteCache(sc_temp.get());
        SpriteFileIndex index;
        sc_temp->SaveToFile(std::make_unique<Stream>(std::make_unique<VectorStream>(storage1, kStream_Write)), 0,
                            kSprCompress_None, index);
    }

    std::vector<SpriteInfo> spr_infos;
    auto sc = std::make_unique<SpriteCache>(spr_infos, SpriteCache::Callbacks());
    sc->InitFile(std::make_unique<Stream>(std::make_unique<VectorStream>(storage1)), nullptr);
    FillSpriteCache2(sc.get());

    SpriteFileIndex index;
    HError err = sc->SaveToFile(std::make_unique<Stream>(std::make_unique<VectorStream>(storage2, kStream_Write)), 0,
                                kSprCompress_None, index);

    ASSERT_TRUE(err);
    ASSERT_EQ(index.GetCount(), 11); // number of index entries
    ASSERT_EQ(index.GetLastSlot(), 10);
    ASSERT_EQ(index.Widths.size(), 11);
    ASSERT_EQ(index.Heights.size(), 11);
    ASSERT_EQ(index.Offsets.size(), 11);
    ASSERT_EQ(index.Widths[0], 0);
    ASSERT_EQ(index.Widths[1], 1);
    ASSERT_EQ(index.Widths[2], 2);
    ASSERT_EQ(index.Widths[3], 3);
    ASSERT_EQ(index.Widths[4], 4);
    ASSERT_EQ(index.Widths[8], 8);
    ASSERT_EQ(index.Widths[10], 10);
    ASSERT_EQ(index.Heights[0], 0);
    ASSERT_EQ(index.Heights[1], 1);
    ASSERT_EQ(index.Heights[2], 2);
    ASSERT_EQ(index.Heights[3], 3);
    ASSERT_EQ(index.Heights[4], 4);
    ASSERT_EQ(index.Heights[8], 8);
    ASSERT_EQ(index.Heights[10], 10);
    soff_t off = SPRITE_FILE_HEADER_SZ;
    ASSERT_EQ(index.Offsets[0], off);
    off += EMPTY_DAT_SZ;
    ASSERT_EQ(index.Offsets[1], off);
    off += SPRITE_DAT_HEADER_SZ + (1 * 1 * 4);
    ASSERT_EQ(index.Offsets[2], off);
    off += SPRITE_DAT_HEADER_SZ + (2 * 2 * 4);
    ASSERT_EQ(index.Offsets[3], off);
    off += SPRITE_DAT_HEADER_SZ + (3 * 3 * 4);
    ASSERT_EQ(index.Offsets[4], off);
    off += SPRITE_DAT_HEADER_SZ + (4 * 4 * 4);
    for (size_t i = 5; i < 8; ++i)
        off += EMPTY_DAT_SZ;
    ASSERT_EQ(index.Offsets[8], off);
    off += SPRITE_DAT_HEADER_SZ + (8 * 8 * 4);
    ASSERT_EQ(index.Offsets[9], off);
    off += EMPTY_DAT_SZ;
    ASSERT_EQ(index.Offsets[10], off);
    off += SPRITE_DAT_HEADER_SZ + (10 * 10 * 4);
}
