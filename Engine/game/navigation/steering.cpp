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
#include "game/navigation/steering.h"

#include <algorithm>
#include <cstdlib>

#include "gfx/bitmap.h"

namespace AGS
{
namespace Engine
{

using namespace AGS::Common;

namespace
{

bool IsWalkable(const Bitmap &mask, int resolution, const Point &at)
{
    if ((at.X < 0) || (at.Y < 0))
        return false;
    const int mask_x = at.X / resolution;
    const int mask_y = at.Y / resolution;
    if ((mask_x >= mask.GetWidth()) || (mask_y >= mask.GetHeight()))
        return false;
    return mask.GetScanLine(mask_y)[mask_x] != 0;
}

int Sign(float value)
{
    return (value > 0.f) ? 1 : ((value < 0.f) ? -1 : 0);
}

} // namespace

SteerResult SteerStep(const Bitmap &mask, int resolution, Point &pos, Pointf &remainder, int8_t &nudge_side,
                      Pointf step)
{
    const auto walkable = [&mask, resolution](const Point &at) { return IsWalkable(mask, resolution, at); };
    if (!walkable(pos))
    {
        remainder = Pointf();
        return SteerResult::Blocked;
    }

    // the whole pixels of this step; a remainder of the other sign is left from an earlier direction
    if (Sign(remainder.X) != Sign(step.X))
        remainder.X = 0.f;
    if (Sign(remainder.Y) != Sign(step.Y))
        remainder.Y = 0.f;
    const float want_x = remainder.X + step.X;
    const float want_y = remainder.Y + step.Y;
    const int move_x = static_cast<int>(want_x);
    const int move_y = static_cast<int>(want_y);
    remainder = Pointf(want_x - move_x, want_y - move_y);
    const bool x_longer = std::abs(move_x) >= std::abs(move_y);
    const int along_count = x_longer ? std::abs(move_x) : std::abs(move_y);
    const int across_count = x_longer ? std::abs(move_y) : std::abs(move_x);
    if (along_count == 0)
        return SteerResult::Waiting;

    // a pixel along the longer axis; across it, the unit and the side that the direction leans to (0 along an axis)
    const Point along = x_longer ? Point(Sign(step.X), 0) : Point(0, Sign(step.Y));
    const Point across = x_longer ? Point(0, 1) : Point(1, 0);
    const int lean = x_longer ? Sign(step.Y) : Sign(step.X);
    // the shift from `from` to the side, over walkable pixels, after which the pixel ahead is walkable; 0 if none is
    const auto nudge_shift = [&](const Point &from, int side)
    {
        for (int shift = 1; shift <= kSteerNudgeMax; ++shift)
        {
            const Point beside = from + across * (side * shift);
            if (!walkable(beside))
                return 0;
            if (walkable(beside + along))
                return shift;
        }
        return 0;
    };

    const Point start = pos;
    bool lost_along = false;
    bool lost_across = false;
    for (int i = 0; i < along_count; ++i)
    {
        const Point ahead = pos + along;
        // Bresenham's choice of the pixels that also move across
        if ((((i + 1) * across_count) / along_count) != ((i * across_count) / along_count))
        {
            const Point beside = pos + across * lean;
            const Point diagonal = ahead + across * lean;
            if (walkable(diagonal) && (walkable(ahead) || walkable(beside)))
            {
                pos = diagonal;
            }
            else if (walkable(ahead))
            {
                pos = ahead;
                lost_across = true;
            }
            else if (walkable(beside))
            {
                pos = beside;
                lost_along = true;
            }
            else
            {
                lost_along = true;
                lost_across = true;
            }
            continue;
        }
        if (walkable(ahead))
        {
            pos = ahead;
            continue;
        }

        int side = (lean != 0) ? lean : nudge_side;
        int shift = 0;
        if (side != 0)
        {
            shift = nudge_shift(pos, side);
        }
        else
        {
            const int shift_back = nudge_shift(pos, -1);
            const int shift_forth = nudge_shift(pos, 1);
            if ((shift_back > 0) != (shift_forth > 0))
            {
                side = (shift_back > 0) ? -1 : 1;
                shift = std::max(shift_back, shift_forth);
                nudge_side = static_cast<int8_t>(side);
            }
        }
        if (shift > 0)
            pos = ahead + across * (side * shift);
        else
            lost_along = true;
    }

    // the remainder of an axis whose move the mask stopped would only push into the wall again; the other axis's
    // goes on, so that a direction nearly straight into a wall slides along it at the rate of its other component
    const bool lost_x = x_longer ? lost_along : lost_across;
    const bool lost_y = x_longer ? lost_across : lost_along;
    if (lost_x)
        remainder.X = 0.f;
    if (lost_y)
        remainder.Y = 0.f;
    if (pos != start)
        return SteerResult::Moved;
    const bool goes_on = ((step.X != 0.f) && !lost_x) || ((step.Y != 0.f) && !lost_y);
    return goes_on ? SteerResult::Waiting : SteerResult::Blocked;
}

} // namespace Engine
} // namespace AGS
