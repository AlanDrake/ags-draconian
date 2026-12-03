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
#include "gfx/sprite_cache.h"

#include <algorithm>

#include "debug/out.h"
#include "game/game_struct_defines.h"
#include "gfx/bitmap.h"
#include "platform/platform.h"
#include "util/memory_compat.h"

using namespace AGS::Common;

// Internal SpriteCache's flags, not serialized in game data
//
// Tells that the sprite is found in the game resources.
#define SPRCACHEFLAG_ISASSET 0x01
// Tells that the sprite is assigned externally and cannot be autodisposed.
#define SPRCACHEFLAG_EXTERNAL 0x02
// Tells that the asset sprite failed to load
#define SPRCACHEFLAG_ERROR 0x04
// Locked sprites are ones that should not be freed when out of cache space.
#define SPRCACHEFLAG_LOCKED 0x08

// High-verbosity sprite cache log
#if DEBUG_SPRITECACHE
#define SprCacheLog(...) Debug::Printf(kDbgGroup_SprCache, kDbgMsg_Debug, __VA_ARGS__)
#else
#define SprCacheLog(...)
#endif


namespace AGS
{
namespace Common
{

SpriteCache::SpriteCache() : ResourceCache(DEFAULTCACHESIZE_KB * 1024u)
{
    SetCallbacks(Callbacks());

    // Generate a placeholder sprite: 1x1 transparent bitmap
    _placeholder.reset(BitmapHelper::CreateTransparentBitmap(1, 1));
}

SpriteCache::SpriteCache(std::vector<SpriteInfo> &sprite_infos, const Callbacks &callbacks) : SpriteCache()
{
    SetSpriteInfos(&sprite_infos);
    SetCallbacks(callbacks);
}

SpriteCache::~SpriteCache() = default;

void SpriteCache::SetSpriteInfos(std::vector<SpriteInfo> *infos)
{
    _sprInfos = infos ? infos : &_ownSprInfos;
}

void SpriteCache::SetDynamicSprites(DynamicSpriteSet *set)
{
    _dynamic = set ? set : &_ownDynamic;
    // the slots of the dynamic sprites that the set does not have become free; only the cache's marks are cleared,
    // the attached table may not be the one of these sprites' game
    for (size_t i = 0; i < _spriteData.size(); ++i)
    {
        if (_spriteData[i].IsExternal() && !_dynamic->Has(static_cast<sprkey_t>(i)))
            _spriteData[i] = SpriteData();
    }
    // the set's slots become dynamic sprites
    _dynamic->ForEachSlot(
        [this](sprkey_t index, Bitmap *)
        {
            if (index < 0 || EnlargeTo(index) != index)
                return;
            if (!_spriteData[index].IsExternal())
                ResourceCache::Dispose(index); // an asset's bitmap loaded in this slot
            _spriteData[index].Flags = SPRCACHEFLAG_EXTERNAL | SPRCACHEFLAG_LOCKED;
        });
    _topmostSprite = TraceTopmostSpriteBack();
}

void SpriteCache::SwitchGameSprites(std::vector<SpriteInfo> *infos, DynamicSpriteSet *dynamic)
{
    std::vector<SpriteInfo> *new_infos = infos ? infos : &_ownSprInfos;
    if (new_infos != _sprInfos)
        CopyAssetInfos(*_sprInfos, *new_infos);
    SetSpriteInfos(infos);
    SetDynamicSprites(dynamic);
}

void SpriteCache::CopyAssetInfos(const std::vector<SpriteInfo> &from, std::vector<SpriteInfo> &to) const
{
    if (to.size() < from.size())
        to.resize(from.size());
    const size_t count = std::min(from.size(), _spriteData.size());
    for (size_t i = 0; i < count; ++i)
    {
        if (_spriteData[i].IsAssetSprite())
            to[i] = from[i];
    }
}

void SpriteCache::SetCallbacks(const Callbacks &callbacks)
{
    _callbacks.AdjustSize = (callbacks.AdjustSize) ? callbacks.AdjustSize : DummyAdjustSize;
    _callbacks.InitSprite = (callbacks.InitSprite) ? callbacks.InitSprite : DummyInitSprite;
    _callbacks.PostInitSprite = (callbacks.PostInitSprite) ? callbacks.PostInitSprite : DummyPostInitSprite;
    _callbacks.PrewriteSprite = (callbacks.PrewriteSprite) ? callbacks.PrewriteSprite : DummyPrewriteSprite;
}

size_t SpriteCache::GetSpriteSlotCount() const
{
    return _spriteData.size();
}

sprkey_t SpriteCache::GetTopmostSprite() const
{
    return _topmostSprite;
}

/* // FIXME: this method is not implemented properly, dont use until its fixed.
bool SpriteCache::HasFreeSlots() const
{
    // FIXME: this is entirely wrong!! this does not account for empty slots!!
    return !((_spriteData.size() == SIZE_MAX) || (_spriteData.size() > MAX_SPRITE_INDEX));
}
*/

bool SpriteCache::IsAssetSprite(sprkey_t index) const
{
    return index >= 0 && (size_t)index < _spriteData.size() && // in the valid range
           _spriteData[index].IsAssetSprite();                 // found in the game resources
}

bool SpriteCache::IsSpriteLoaded(sprkey_t index) const
{
    // the cache's storage first: a sprite of the sprite file is the common case and costs what it did before the
    // dynamic sprites had a set of their own; a dynamic sprite is never in the storage
    return ResourceCache::Exists(index) || _dynamic->Has(index);
}

bool SpriteCache::IsAssetUnloaded(sprkey_t index) const
{
    return index >= 0 && (size_t)index < _spriteData.size() && // in the valid range
           _spriteData[index].IsAssetSprite() &&               // found in the game resources
           !ResourceCache::Exists(index);
}

void SpriteCache::Reset()
{
    _file.Close();
    ResourceCache::Clear();
    _dynamic->Clear();
    _spriteData.clear();
    _topmostSprite = -1;
}

bool SpriteCache::SetSprite(sprkey_t index, std::unique_ptr<Bitmap> &&image, int flags)
{
    assert(index >= 0); // out of positive range indexes are valid to fail
    assert(image);
    if (index < 0 || EnlargeTo(index) != index)
    {
        Debug::Printf(kDbgGroup_SprCache, kDbgMsg_Error, "SetSprite: unable to use index %d", index);
        return false;
    }

    if (!image || image->GetSize().IsNull() || image->GetColorDepth() <= 0)
    {
        DeleteSprite(index); // free previous item in this slot anyway
        Debug::Printf(kDbgGroup_SprCache, kDbgMsg_Error, "SetSprite: attempt to assign an invalid bitmap to index %d",
                      index);
        return false;
    }

    const int spf_flags = flags;
    (*_sprInfos)[index] = SpriteInfo(image->GetWidth(), image->GetHeight(), image->GetColorDepth(), spf_flags);
    // an asset's bitmap loaded in this slot is freed
    if (!_spriteData[index].IsExternal())
        ResourceCache::Dispose(index);
    _spriteData[index].Flags = SPRCACHEFLAG_EXTERNAL | SPRCACHEFLAG_LOCKED; // NOT from asset file
    _dynamic->Set(index, std::move(image));
    _topmostSprite = std::max(_topmostSprite, index);
    SprCacheLog("SetSprite: (external) %d", index);
    return true;
}

void SpriteCache::SetEmptySprite(sprkey_t index, bool as_asset)
{
    assert(index >= 0); // out of positive range indexes are valid to fail
    if (index < 0 || EnlargeTo(index) != index)
    {
        Debug::Printf(kDbgGroup_SprCache, kDbgMsg_Error, "SetEmptySprite: unable to use index %d", index);
        return;
    }
    // make sure it's free
    if (_spriteData[index].IsExternal())
    {
        _dynamic->Remove(index);
        _spriteData[index] = SpriteData();
    }
    else
    {
        ResourceCache::Dispose(index);
    }
    if (as_asset)
        _spriteData[index].Flags = SPRCACHEFLAG_ISASSET;
    RemapSpriteToPlaceholder(index);
    _topmostSprite = std::max(_topmostSprite, index);
    SprCacheLog("SetEmptySprite: %d", index);
}

std::unique_ptr<Bitmap> SpriteCache::RemoveSprite(sprkey_t index)
{
    assert(index >= 0); // out of positive range indexes are valid to fail
    if (index < 0 || (size_t)index >= _spriteData.size())
        return nullptr;
    std::unique_ptr<Bitmap> image =
        _spriteData[index].IsExternal() ? _dynamic->Remove(index) : ResourceCache::Remove(index);
    InitNullSprite(index);
    if (_topmostSprite == index)
        _topmostSprite = TraceTopmostSpriteBack(index);
    SprCacheLog("RemoveSprite: %d", index);
    return image;
}

void SpriteCache::DeleteSprite(sprkey_t index)
{
    assert(index >= 0); // out of positive range indexes are valid to fail
    if (index < 0 || (size_t)index >= _spriteData.size())
        return;
    if (_spriteData[index].IsExternal())
        _dynamic->Remove(index);
    else
        ResourceCache::Dispose(index);
    InitNullSprite(index);
    if (_topmostSprite == index)
        _topmostSprite = TraceTopmostSpriteBack(index);
    SprCacheLog("RemoveAndDispose: %d", index);
}

sprkey_t SpriteCache::EnlargeTo(sprkey_t topmost)
{
    assert(topmost >= 0);
    if (topmost < 0 || topmost > MAX_SPRITE_INDEX)
        return -1;
    if ((size_t)topmost < _spriteData.size())
        return topmost;

    size_t new_size = topmost + 1;
    // We must remember that spriteinfos are external data, and we should not truncate it
    if (_sprInfos->size() < new_size)
        _sprInfos->resize(new_size);
    _spriteData.resize(new_size);
    return topmost;
}

sprkey_t SpriteCache::GetFreeIndex()
{
    if (_spriteData.size() >= MAX_SPRITE_SLOTS)
        return -1;

    // FIXME: inefficient if large number of sprites were created in game;
    // use "available ids" stack, see managed pool for an example;
    // IMPORTANT: must keep in mind that SpriteCache's interface allows
    // to set any arbitrary sprite ID with SetSprite and SetEmptySprite!
    for (sprkey_t i = MIN_SPRITE_INDEX; static_cast<size_t>(i) < _spriteData.size(); ++i)
    {
        // slot empty
        if (!DoesSpriteExist(i))
        {
            (*_sprInfos)[i] = SpriteInfo();
            _spriteData[i] = SpriteData();
            return i;
        }
    }
    // enlarge the sprite bank to find a free slot and return the first new free slot
    return EnlargeTo(static_cast<sprkey_t>(_spriteData.size()));
}

bool SpriteCache::SpriteData::IsAssetSprite() const
{
    return (Flags & SPRCACHEFLAG_ISASSET) != 0;
}

bool SpriteCache::SpriteData::IsExternal() const
{
    return (Flags & SPRCACHEFLAG_EXTERNAL) != 0;
}

bool SpriteCache::SpriteData::IsError() const
{
    return (Flags & SPRCACHEFLAG_ERROR) != 0;
}

bool SpriteCache::DoesSpriteExist(sprkey_t index) const
{
    return (index >= 0 && (size_t)index < _spriteData.size()) && // in the valid range
           _spriteData[index].IsValid();                         // has assigned sprite
}

Size SpriteCache::GetSpriteResolution(sprkey_t index) const
{
    return DoesSpriteExist(index) ? (*_sprInfos)[index].GetResolution() : Size();
}

Bitmap *SpriteCache::operator[](sprkey_t index)
{
    // invalid sprite slot
    assert(index >= 0); // out of positive range indexes are valid to fail
    if (!DoesSpriteExist(index) || _spriteData[index].IsError())
        return _placeholder.get();

    // A dynamic sprite is in the attached set
    if (_spriteData[index].IsExternal())
    {
        Bitmap *dynamic_image = _dynamic->Get(index);
        return dynamic_image ? dynamic_image : _placeholder.get();
    }
    // Try get image from cache
    auto &image = ResourceCache::Get(index);
    if (image)
        return image.get();
    // If no ready image, but has an asset, then try loading one
    if (_spriteData[index].IsAssetSprite())
    {
        auto *bitmap = LoadSprite(index);
        if (bitmap)
            return bitmap;
    }
    return _placeholder.get();
}

void SpriteCache::DisposeAllFreeCached()
{
    ResourceCache::DisposeFreeItems();
}

sprkey_t SpriteCache::AddSprite(std::unique_ptr<Bitmap> &&image, int flags)
{
    sprkey_t index = GetFreeIndex();
    if (index >= 0 && SetSprite(index, std::move(image), flags))
        return index;

    return NO_SPRITE_INDEX;
}

void SpriteCache::PrecacheSprite(sprkey_t index)
{
    assert(index >= 0); // out of positive range indexes are valid to fail
    if (index < 0 || (size_t)index >= _spriteData.size())
        return;
    if (!_spriteData[index].IsAssetSprite())
        return; // cannot precache a non-asset sprite

    if (!ResourceCache::Exists(index))
        LoadSprite(index);
    SprCacheLog("Precached %d", index);
}

std::unique_ptr<Bitmap> SpriteCache::LoadSpriteNoCache(sprkey_t index)
{
    // invalid sprite slot
    assert(index >= 0); // out of positive range indexes are valid to fail
    if (!DoesSpriteExist(index) || _spriteData[index].IsError())
        return std::unique_ptr<Bitmap>(BitmapHelper::CreateBitmapCopy(_placeholder.get()));

    // A dynamic sprite is in the attached set
    if (_spriteData[index].IsExternal())
    {
        Bitmap *dynamic_image = _dynamic->Get(index);
        return std::unique_ptr<Bitmap>(
            BitmapHelper::CreateBitmapCopy(dynamic_image ? dynamic_image : _placeholder.get()));
    }
    // Try get image from cache
    auto &image = ResourceCache::Get(index);
    if (image)
        return std::unique_ptr<Bitmap>(BitmapHelper::CreateBitmapCopy(image.get()));
    // If no ready image, but has an asset, then try loading one
    if (_spriteData[index].IsAssetSprite())
    {
        // TODO: see to optimize this later; the problem is with _callbacks.PostInitSprite
        // that assumes that the sprite can be accessed from cache by index.
        auto *bitmap = LoadSprite(index);
        if (bitmap)
            return ResourceCache::Remove(index);
    }
    return std::unique_ptr<Bitmap>(BitmapHelper::CreateBitmapCopy(_placeholder.get()));
}

size_t SpriteCache::CalcSize(const std::unique_ptr<Bitmap> &item)
{
    assert(item);
    return item ? DynamicSpriteSet::CalcBitmapSize(*item) : 0u;
}

Bitmap *SpriteCache::LoadSprite(sprkey_t index, bool lock)
{
    assert((index >= 0) && ((size_t)index < _spriteData.size()));
    if (index < 0 || (size_t)index >= _spriteData.size())
        return nullptr;
    assert((_spriteData[index].Flags & SPRCACHEFLAG_ISASSET) != 0);

    PixelBuffer pxbuf;
    HError err = _file.LoadSprite(index, pxbuf);
    if (!pxbuf)
    {
        Debug::Printf(kDbgGroup_SprCache, kDbgMsg_Warn,
                      "LoadSprite: failed to load sprite %d:\n%s\n - remapping to placeholder.", index,
                      err ? "Sprite does not exist." : err->FullMessage().GetCStr());
        RemapSpriteToPlaceholder(index);
        return nullptr;
    }

    // Let the external user convert this sprite's image for their needs
    Bitmap *image = new Bitmap(std::move(pxbuf));
    image = _callbacks.InitSprite(index, image, (*_sprInfos)[index].Flags);
    if (!image)
    {
        Debug::Printf(kDbgGroup_SprCache, kDbgMsg_Warn,
                      "LoadSprite: failed to initialize sprite %d, remapping to placeholder.", index);
        RemapSpriteToPlaceholder(index);
        return nullptr;
    }

    // save the stored sprite info
    (*_sprInfos)[index].Width = image->GetWidth();
    (*_sprInfos)[index].Height = image->GetHeight();
    (*_sprInfos)[index].ColorDepth = image->GetColorDepth();

    // Add to the cache, lock if requested or if it's sprite 0
    const bool should_lock = lock || (index == 0);
    ResourceCache::Put(index, std::unique_ptr<Bitmap>(image), kCacheItem_Locked * should_lock);
    _spriteData[index].Flags = SPRCACHEFLAG_ISASSET | SPRCACHEFLAG_LOCKED * should_lock;
    SprCacheLog("Loaded %d, normal size %zu KB", index, _cacheSize / 1024);

    // Let the external user to react to the new sprite;
    // note that this callback is allowed to modify the sprite's pixels,
    // but not its size or flags.
    // FIXME: redo this to let pass the Bitmap itself, not sprite's index,
    // as using a sprite index requires accessing a SpriteCache, which we may not want
    _callbacks.PostInitSprite(index);
    return image;
}

void SpriteCache::RemapSpriteToPlaceholder(sprkey_t index)
{
    assert((index >= 0) && ((size_t)index < _spriteData.size()));
    if ((index >= 0) && ((size_t)index < _spriteData.size()))
    {
        (*_sprInfos)[index] =
            SpriteInfo(_placeholder->GetWidth(), _placeholder->GetHeight(), _placeholder->GetColorDepth(), 0);
        _spriteData[index].Flags |= SPRCACHEFLAG_ERROR;
        SprCacheLog("RemapSpriteToPlaceholder: %d", index);
    }
}

void SpriteCache::InitNullSprite(sprkey_t index)
{
    assert((index >= 0) && ((size_t)index < _spriteData.size()));
    if ((index >= 0) && ((size_t)index < _spriteData.size()))
    {
        (*_sprInfos)[index] = SpriteInfo();
        _spriteData[index] = SpriteData();
    }
}

std::vector<std::pair<bool, BitmapData>> SpriteCache::PrepareSpriteData()
{
    // Gather a list of sprites;
    // the list contains pairs, where first element tells whether the sprite
    // exists at all (either have a ready image, or found in a input file).
    // SaveSpriteFile will either use a ready image or load missing images
    // before saving to the destination.
    std::vector<std::pair<bool, BitmapData>> sprites;
    for (size_t i = 0; i < _spriteData.size(); ++i)
    {
        const sprkey_t index = static_cast<sprkey_t>(i);
        Bitmap *image = _spriteData[i].IsExternal() ? _dynamic->Get(index) : ResourceCache::Get(index).get();
        if (image)
        {
            // optionally convert a sprite's pixel data for the saving
            _callbacks.PrewriteSprite(image);
            sprites.push_back(std::make_pair(true, image->GetBitmapData()));
        }
        else
        {
            sprites.push_back(std::make_pair(_spriteData[i].IsAssetSprite(), BitmapData()));
        }
    }
    return sprites;
}

sprkey_t SpriteCache::TraceTopmostSpriteBack(sprkey_t start_with)
{
    if (_spriteData.size() == 0)
        return -1;
    if (start_with < 0)
        start_with = static_cast<sprkey_t>(_spriteData.size()) - 1;
    for (; start_with >= 0 && !DoesSpriteExist(start_with); --start_with)
        ;
    return start_with;
}

HError SpriteCache::SaveToFile(const String &filename, int store_flags, SpriteCompression compress,
                               SpriteFileIndex &index)
{
    return SaveSpriteFile(filename, PrepareSpriteData(), &_file, store_flags, compress, index);
}

HError SpriteCache::SaveToFile(std::unique_ptr<Stream> &&out, int store_flags, SpriteCompression compress,
                               SpriteFileIndex &index)
{
    return SaveSpriteFile(std::move(out), PrepareSpriteData(), &_file, store_flags, compress, index);
}

HError SpriteCache::InitFile(std::unique_ptr<Stream> &&sprite_file, std::unique_ptr<Stream> &&index_file)
{
    Reset();

    std::vector<GraphicResolution> metrics;
    HError err = _file.OpenFile(std::move(sprite_file), std::move(index_file), metrics);
    if (!err)
        return err;

    // Initialize sprite infos
    size_t new_size = metrics.size();
    // We must remember that spriteinfos are external data, and we should not truncate it
    if (_sprInfos->size() < new_size)
        _sprInfos->resize(new_size);
    _spriteData.resize(new_size);
    for (size_t i = 0; i < metrics.size(); ++i)
    {
        if (!metrics[i].IsNull())
        {
            // Existing sprite
            _spriteData[i].Flags = SPRCACHEFLAG_ISASSET;
            (*_sprInfos)[i].Width = metrics[i].Width;
            (*_sprInfos)[i].Height = metrics[i].Height;
            (*_sprInfos)[i].ColorDepth = metrics[i].ColorDepth;
            Size adjusted_size =
                _callbacks.AdjustSize(Size(metrics[i].Width, metrics[i].Height), (*_sprInfos)[i].Flags);
            (*_sprInfos)[i].Width = adjusted_size.Width;
            (*_sprInfos)[i].Height = adjusted_size.Height;
        }
        else
        {
            // Mark as empty slot
            InitNullSprite(static_cast<sprkey_t>(i));
        }
    }

    _topmostSprite = TraceTopmostSpriteBack();
    return HError::None();
}

// Store the sprite info
void SpriteCache::DetachFile()
{
    _file.Close();
}

} // namespace Common
} // namespace AGS
