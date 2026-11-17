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
// DynamicSpriteSet: the bitmaps of the sprites made at run time (the dynamic
// sprites), by sprite number. A game owns one; the sprite cache, which is the
// one lookup for every sprite number, reads and writes the set attached to it
// (SpriteCache::SetDynamicSprites). The sprite's size and flags are in the
// sprite info table, not here.
//
//=============================================================================
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <unordered_map>

namespace AGS
{
namespace Common
{

class Bitmap;
// The sprite number, declared as gfx/sprite_file.h declares it (a redeclaration with another type does not compile),
// so that this header stays light: Engine/game/game_context.h includes it
typedef int32_t sprkey_t;

class DynamicSpriteSet
{
public:
    DynamicSpriteSet();
    ~DynamicSpriteSet(); // out of line: Bitmap is incomplete here
    DynamicSpriteSet(const DynamicSpriteSet &) = delete;
    DynamicSpriteSet &operator=(const DynamicSpriteSet &) = delete;

    // The memory a sprite's bitmap is counted for, in bytes (width * height * bytes per pixel): the measure of
    // GetMemorySize and of the sprite cache's sizes
    static size_t CalcBitmapSize(const Bitmap &bitmap);

    // Returns the bitmap of the given slot, or nullptr if the set has none there
    Bitmap *Get(sprkey_t index) const
    {
        const auto it = _bitmaps.find(index);
        return it != _bitmaps.end() ? it->second.Image.get() : nullptr;
    }
    // Tells if the set has a bitmap in the given slot
    bool Has(sprkey_t index) const { return _bitmaps.find(index) != _bitmaps.end(); }
    // Puts the bitmap in the given slot; the bitmap that was there is freed. A null bitmap empties the slot.
    void Set(sprkey_t index, std::unique_ptr<Bitmap> &&bitmap);
    // Takes the bitmap of the given slot out of the set and returns it; nullptr if the set has none there
    std::unique_ptr<Bitmap> Remove(sprkey_t index);
    // Frees every bitmap
    void Clear();
    // Exchanges the contents of the two sets: the bitmaps stay the same objects
    void Swap(DynamicSpriteSet &other) noexcept;

    // The number of slots that have a bitmap
    size_t GetCount() const { return _bitmaps.size(); }
    // The sum of the bitmaps' sizes, in bytes (CalcBitmapSize)
    size_t GetMemorySize() const { return _memorySize; }
    // Calls fn(sprkey_t index, Bitmap *bitmap) for every slot that has a bitmap, in no particular order; fn must not
    // change the set
    template <typename Fn>
    void ForEachSlot(Fn fn) const
    {
        for (const auto &slot : _bitmaps)
            fn(slot.first, slot.second.Image.get());
    }

private:
    struct Slot
    {
        std::unique_ptr<Bitmap> Image;
        // CalcBitmapSize of the bitmap when it was put here, what Remove takes off the memory size
        size_t MemorySize = 0u;
    };

    std::unordered_map<sprkey_t, Slot> _bitmaps;
    // The sum of the slots' sizes
    size_t _memorySize = 0u;
};

} // namespace Common
} // namespace AGS
