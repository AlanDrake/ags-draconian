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
// A walk in a direction over a walkable mask (Character.WalkDirection): one movement step at a time, sliding along
// the edges of the mask (docs/refactor/WALK-DIRECTION.md).
//
//=============================================================================
#pragma once

#include <cstdint>

#include "util/geometry.h"

namespace AGS
{
namespace Common
{
class Bitmap;
}

namespace Engine
{

// How far a step that the mask stops straight ahead may shift sideways to go on, in pixels: a step of a floor edge
// this high is climbed
constexpr int kSteerNudgeMax = 2;

enum class SteerResult
{
    Moved,   // the position changed
    Waiting, // no pixel moved, but the walk goes on: a step shorter than a pixel, or a slide along a wall slower than
             // a pixel a step, whose length the remainder carries to the next step
    Blocked  // the mask stopped the step on every axis of the direction: the position is the one before it
};

// Moves pos (room coordinates) by one movement step, the vector step (the walk speed for the direction, in pixels),
// over mask, a walkable mask at the room's resolution (a pixel above 0 is walkable): pixel by pixel along the line,
// so that a step longer than a wall is thick does not cross it. For each pixel of the step's longer axis, the first
// that is walkable of:
//  1. the pixel the step asks for, straight or diagonal; a diagonal one with one of its two orthogonal neighbors
//     walkable, so that two walls touching at a corner are not passed between;
//  2. for a diagonal pixel, the pixel of either axis alone, the longer axis first;
//  3. for a straight pixel, the pixel shifted sideways by 1 to kSteerNudgeMax pixels over walkable pixels (a nudge),
//     toward the side of the direction's other component; a direction along an axis has no such side: it takes
//     the side in nudge_side, else the only side that is walkable (both are the tip of an obstacle, where it stops),
//     and keeps it in nudge_side;
// else the pixel's move is lost. Nothing moves against either component of the direction, so a walk cannot turn
// back on itself along an edge. remainder carries the fraction of a pixel between steps; the mask stopping a move
// clears it for that axis. A start off the mask does not move.
SteerResult SteerStep(const AGS::Common::Bitmap &mask, int resolution, Point &pos, Pointf &remainder,
                      int8_t &nudge_side, Pointf step);

} // namespace Engine
} // namespace AGS
