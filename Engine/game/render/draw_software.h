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
// Software drawing component. Optimizes drawing for software renderer using
// dirty rectangles technique.
//
//=============================================================================
#pragma once

#include "gfx/bitmap.h"
#include "gfx/ddb.h"
#include "util/geometry.h"

// Sets the main viewport's position, which converts game screen coordinates to screen ones (in_room false)
void set_invalidrects_globaloffs(int x, int y);
// view_index is the room viewport's (>= 0), or -1 for the rects of the main viewport (the black screen background)
void init_invalid_regions(int view_index, const Size &surf_size, const Rect &viewport);
// The room viewports after view_index shift down by one
void delete_invalid_regions(int view_index);
// Deletes the room viewports' dirty rects; room_only is not used
void dispose_invalid_regions(bool room_only);
// Sets the camera's room offset; a changed position marks the whole camera surface dirty (view_index < 0: the black
// rects')
void set_invalidrects_cameraoffs(int view_index, int x, int y);
// Mark the whole screen dirty
void invalidate_all_rects();
// Mark the whole camera surface dirty; does nothing for a view_index below 0
void invalidate_all_camera_rects(int view_index);
// Mark certain rectangle dirty; in_room tells if coordinates are room viewport or screen coords
void invalidate_rect_ds(int x1, int y1, int x2, int y2, bool in_room);
// Mark rectangle dirty, treat pos as global screen coords (not offset by legacy letterbox mode)
void invalidate_rect_global(int x1, int y1, int x2, int y2);
// Paints the black screen background in the regions marked as dirty
void update_black_invreg_and_reset(AGS::Common::Bitmap *ds);
// Copies the regions of the room viewport's surface marked dirty from src to ds, then marks them clean.
// no_transform: the regions go to 0,0 of ds, otherwise to the viewport's position.
void update_room_invreg_and_reset(int view_index, AGS::Common::Bitmap *ds, AGS::Common::Bitmap *src, bool no_transform);
