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
// RoomStruct, the Room data class prepared for use at runtime.
// TODO: actually, should move this to the Engine side.
//
//=============================================================================
#pragma once

#include "game/room_def.h"
#include "gfx/bitmap.h"

namespace AGS
{
namespace Common
{

typedef std::shared_ptr<Bitmap> PBitmap;

// TODO: review this later, probably not a good idea to publicly inherit RoomDef?
class RoomStruct : public RoomDef
{
public:
    RoomStruct() = default;
    // Construct a RoomStruct object by copying data from RoomDef
    RoomStruct(const RoomDef &room_data);
    // Construct a RoomStruct object by moving (owning) data from RoomDef
    RoomStruct(RoomDef &&room_data);
    ~RoomStruct();

    // Reinitialize RoomStruct by copying data from RoomDef
    RoomStruct &operator=(const RoomDef &room_data);
    // Reinitialize RoomStruct by moving (owning) data from RoomDef
    RoomStruct &operator=(RoomDef &&room_data);

    // Initializes bitmaps from RoomDef's pixel buffers.
    // CHECKME: this should be a private method; currently only accessed by a
    // (possibly temporary) code in the Editor.
    void InitBitmaps();
    // Releases room resources
    void Free();

    Bitmap *GetBackgroundImage(int index) const;
    void SetBackgroundImage(int index, std::unique_ptr<Bitmap> &&bmp, PALETTE *bg_palette = nullptr);

    // Gets bitmap of particular mask layer
    Bitmap *GetMask(RoomAreaMask mask) const;
    // Assigns bitmap for the particular mask layer
    void SetMask(RoomAreaMask mask, std::unique_ptr<Bitmap> &&bmp);
    // Copies contents of a provided bitmap onto the particular mask layer;
    // this is done by blitting; if bitmap is of different size than the room's mask,
    // then it's either cropped or remaining unfilled parts are erased to zero.
    void CopyMask(RoomAreaMask mask, const Bitmap *bitmap);

    // Background bitmaps
    std::vector<PBitmap> BgImages;

    // Region masks
    PBitmap HotspotMask;
    PBitmap RegionMask;
    PBitmap WalkAreaMask;
    PBitmap WalkBehindMask;
};

} // namespace Common
} // namespace AGS
