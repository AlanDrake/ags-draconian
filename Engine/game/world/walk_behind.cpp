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
#include "game/world/walk_behind.h"

#include <algorithm>

#include "debug/debug_log.h"
#include "game/dynobj/cc_walk_behind.h"
#include "game/dynobj/script_objects.h"
#include "game/game.h"
#include "game/game_context.h"
#include "game/game_state.h"
#include "game/lib/string.h"
#include "game/render/draw.h"
#include "game/world/room.h"
#include "game/world/room_context.h"
#include "game/world/room_state.h"
#include "gfx/bitmap.h"
#include "gfx/graphics_driver.h"
#include "script/script_runtime.h"


using namespace AGS::Common;
using namespace AGS::Engine;

// An info on vertical column of walk-behind mask, which may contain WB area
struct WalkBehindColumn
{
    bool Exists = false; // whether any WB area is in this column
    int Y1 = 0, Y2 = 0;  // WB top and bottom Y coords
};

std::vector<WalkBehindColumn> walkBehindCols; // precalculated WB positions
Rect walkBehindAABB[MAX_WALK_BEHINDS];        // WB bounding box


// Generates walk-behinds as separate sprites
void walkbehinds_generate_sprites()
{
    Room &room = Room::Current();
    const Bitmap *mask = room.WalkBehindMask.get();
    const Bitmap *bg = room.BgImages[room.BgFrame].get();

    const int color_depth = bg->GetColorDepth();
    Bitmap wb_bitmap; // temp buffer
    // Iterate through walk-behinds and generate a texture for each of them
    for (int wb = 1 /* 0 is "no area" */; wb < MAX_WALK_BEHINDS; ++wb)
    {
        const Rect pos = walkBehindAABB[wb];
        if (pos.Right > 0)
        {
            wb_bitmap.CreateTransparent(pos.GetWidth(), pos.GetHeight(), color_depth);
            // Copy over all solid pixels belonging to this WB area
            const int sx = pos.Left, ex = pos.Right, sy = pos.Top, ey = pos.Bottom;
            for (int y = sy; y <= ey; ++y)
            {
                const uint8_t *check_line = mask->GetScanLine(y);
                const uint8_t *src_line = bg->GetScanLine(y);
                uint8_t *dst_line = wb_bitmap.GetScanLineForWriting(y - sy);
                for (int x = sx; x <= ex; ++x)
                {
                    if (check_line[x] != wb)
                        continue;
                    switch (color_depth)
                    {
                    case 8: dst_line[(x - sx)] = src_line[x]; break;
                    case 16:
                        reinterpret_cast<uint16_t *>(dst_line)[(x - sx)] =
                            reinterpret_cast<const uint16_t *>(src_line)[x];
                        break;
                    case 32:
                        reinterpret_cast<uint32_t *>(dst_line)[(x - sx)] =
                            reinterpret_cast<const uint32_t *>(src_line)[x];
                        break;
                    default: assert(0); break;
                    }
                }
            }
            // Add to walk-behinds image list
            add_walkbehind_image(wb, &wb_bitmap, pos.Left, pos.Top);
        }
    }

    room.WalkBehindsCachedForBgNum = room.BgFrame;
}

// Edits the given game object's sprite, cutting out pixels covered by walk-behinds;
// returns whether any pixels were updated;
bool walkbehinds_cropout(Room &room, Bitmap *sprite, int sprite_x, int sprite_y, int baseline)
{
    if (room.NoWalkBehindsAtAll)
        return false;

    const int mask_color = sprite->GetMaskColor();
    const int color_depth = sprite->GetColorDepth();
    // taken once: the pixel writes below may alias anything, which would make the loop read the list's address again
    const RoomWalkBehind *walk_behinds = room.WalkBehinds;

    bool pixels_changed = false;
    // pass along the sprite's pixels, but skip those that lie outside the mask
    for (int x = std::max(0, 0 - sprite_x);
         (x < sprite->GetWidth()) && (x + sprite_x < room.WalkBehindMask->GetWidth()); ++x)
    {
        // select the WB column at this x
        const auto &wb_column = walkBehindCols[x + sprite_x];
        // skip if no area, or sprite lies outside of all areas in this column
        if ((!wb_column.Exists) || (wb_column.Y2 <= sprite_y) || (wb_column.Y1 > sprite_y + sprite->GetHeight()))
            continue;

        // ensure we only check within the valid areas (between Y1 and Y2)
        // we assume that Y1 and Y2 are always within the mask
        for (int y = std::max(0, wb_column.Y1 - sprite_y); (y < sprite->GetHeight()) && (y + sprite_y < wb_column.Y2);
             ++y)
        {
            const int wb = room.WalkBehindMask->GetScanLine(y + sprite_y)[x + sprite_x];
            if (wb < 1)
                continue; // "no area"
            if (walk_behinds[wb].Baseline <= baseline)
                continue;

            pixels_changed = true;
            uint8_t *dst_line = sprite->GetScanLineForWriting(y);
            switch (color_depth)
            {
            case 8: dst_line[x] = mask_color; break;
            case 16: reinterpret_cast<uint16_t *>(dst_line)[x] = mask_color; break;
            case 32: reinterpret_cast<uint32_t *>(dst_line)[x] = mask_color; break;
            default: assert(0); break;
            }
        }
    }
    return pixels_changed;
}

void walkbehinds_recalc()
{
    Room &room = Room::Current();
    // Reset all data
    walkBehindCols.clear();
    for (int wb = 0; wb < MAX_WALK_BEHINDS; ++wb)
    {
        walkBehindAABB[wb] = Rect(INT32_MAX, INT32_MAX, INT32_MIN, INT32_MIN);
    }
    room.NoWalkBehindsAtAll = true;

    // Recalculate everything; note that mask is always 8-bit
    const Bitmap *mask = room.WalkBehindMask.get();
    walkBehindCols.resize(mask->GetWidth());
    for (int col = 0; col < mask->GetWidth(); ++col)
    {
        auto &wb_column = walkBehindCols[col];
        for (int y = 0; y < mask->GetHeight(); ++y)
        {
            int wb = mask->GetScanLine(y)[col];
            // Valid areas start with index 1, 0 = no area
            if ((wb >= 1) && (wb < MAX_WALK_BEHINDS))
            {
                if (!wb_column.Exists)
                {
                    wb_column.Y1 = y;
                    wb_column.Exists = true;
                    room.NoWalkBehindsAtAll = false;
                }
                wb_column.Y2 = y + 1; // +1 to allow bottom line of screen to work (CHECKME??)
                // resize the bounding rect
                walkBehindAABB[wb].Left = std::min(col, walkBehindAABB[wb].Left);
                walkBehindAABB[wb].Top = std::min(y, walkBehindAABB[wb].Top);
                walkBehindAABB[wb].Right = std::max(col, walkBehindAABB[wb].Right);
                walkBehindAABB[wb].Bottom = std::max(y, walkBehindAABB[wb].Bottom);
            }
        }
    }

    room.WalkBehindsCachedForBgNum = -1;
}

int get_walkbehind_pixel(int x, int y)
{
    // the walk-behind mask has the room's size, unlike the masks scaled by room.MaskResolution
    return Room::Current().WalkBehindMask->GetPixel(x, y);
}

ScriptWalkbehind *Walkbehind_GetAtRoomXY(int x, int y)
{
    int area = get_walkbehind_pixel(x, y);
    area = area >= 0 && area < (MAX_WALK_BEHINDS) ? area : 0;
    return &Game::Current().ScWalkBehinds[area];
}

ScriptWalkbehind *Walkbehind_GetAtScreenXY(int x, int y)
{
    VpPoint vpt = Game::Current().Viewports.ScreenToRoom(x, y);
    if (vpt.second < 0)
        return nullptr;
    return Walkbehind_GetAtRoomXY(vpt.first.X, vpt.first.Y);
}

ScriptWalkbehind *Walkbehind_GetByName(const char *name)
{
    return static_cast<ScriptWalkbehind *>(ccGetScriptObjectAddress(name, ccDynamicWalkbehind.GetType()));
}

int Walkbehind_GetID(ScriptWalkbehind *wb)
{
    return wb->id;
}

int Walkbehind_GetBaseline(ScriptWalkbehind *wb)
{
    return Room::Current().WalkBehinds[wb->id].Baseline;
}

void Walkbehind_SetBaseline(ScriptWalkbehind *wb, int baseline)
{
    Room::Current().WalkBehinds[wb->id].Baseline = static_cast<int16_t>(baseline); // 16 bits, as before
}

const char *Walkbehind_GetScriptName(ScriptWalkbehind *wb)
{
    return CreateNewScriptString(Room::Current().WalkBehinds[wb->id].ScriptName);
}

#include "script/script_runtime.h"

void SetWalkBehindBase(int wb_id, int baseline)
{
    Room &room = Room::Current();
    if ((wb_id < 1) || (wb_id >= MAX_WALK_BEHINDS))
    {
        debug_script_error("SetWalkBehindBase: invalid walk-behind area specified: %d, range is 1..%d", wb_id,
                           MAX_WALK_BEHINDS - 1);
        return;
    }

    if (baseline != room.WalkBehinds[wb_id].Baseline)
    {
        room.WalkBehindBaselinesChanged = true;
        room.WalkBehinds[wb_id].Baseline = static_cast<int16_t>(baseline); // 16 bits, as before
        debug_script_log("Walk-behind %d baseline changed to %d", wb_id, baseline);
    }
}

int GetWalkBehindBase(int wb_id)
{
    if ((wb_id < 1) || (wb_id >= MAX_WALK_BEHINDS))
    {
        debug_script_error("SetWalkBehindBase: invalid walk-behind area specified: %d, range is 1..%d", wb_id,
                           MAX_WALK_BEHINDS - 1);
        return 0;
    }

    return Room::Current().WalkBehinds[wb_id].Baseline;
}
