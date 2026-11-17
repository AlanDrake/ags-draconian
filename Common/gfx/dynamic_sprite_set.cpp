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
#include "gfx/dynamic_sprite_set.h"

#include <utility>

#include "gfx/bitmap.h"

namespace AGS
{
namespace Common
{

DynamicSpriteSet::DynamicSpriteSet() = default;

DynamicSpriteSet::~DynamicSpriteSet() = default;

size_t DynamicSpriteSet::CalcBitmapSize(const Bitmap &bitmap)
{
    return bitmap.GetWidth() * bitmap.GetHeight() * bitmap.GetBPP();
}

void DynamicSpriteSet::Set(sprkey_t index, std::unique_ptr<Bitmap> &&bitmap)
{
    Remove(index); // freed when the returned pointer goes
    if (!bitmap)
        return;
    const size_t size = CalcBitmapSize(*bitmap);
    _memorySize += size;
    _bitmaps[index] = Slot{std::move(bitmap), size};
}

std::unique_ptr<Bitmap> DynamicSpriteSet::Remove(sprkey_t index)
{
    const auto it = _bitmaps.find(index);
    if (it == _bitmaps.end())
        return nullptr;
    std::unique_ptr<Bitmap> bitmap = std::move(it->second.Image);
    _memorySize -= it->second.MemorySize;
    _bitmaps.erase(it);
    return bitmap;
}

void DynamicSpriteSet::Clear()
{
    _bitmaps.clear();
    _memorySize = 0u;
}

void DynamicSpriteSet::Swap(DynamicSpriteSet &other) noexcept
{
    _bitmaps.swap(other._bitmaps);
    std::swap(_memorySize, other._memorySize);
}

} // namespace Common
} // namespace AGS
