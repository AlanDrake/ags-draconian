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
#pragma once

#include "device/sys_events.h"
#include "util/geometry.h"


namespace AGS
{
namespace Common
{
class Bitmap;
}
} // namespace AGS

namespace Mouse
{
int GetButtonCount();

bool IsLockedToWindow();
bool TryLockToWindow();
void UnlockFromWindow();

void SetMovementControl(bool on);
bool IsControlEnabled();
void SetTouch2MouseMode(TouchMouseEmulation mode, bool relative, float speed);
void SetMouse2Touch(bool enable);
void SetSpeedUnit(float unit);
float GetSpeedUnit();
void SetSpeed(float speed);
float GetSpeed();

// Updates limits of the area inside which the standard OS cursor is not shown;
// uses game's main viewport (in native coordinates) to calculate real area on screen
void UpdateGraphicArea();
// Limits the area where the game cursor can move on virtual screen; in native game coordinates
void SetMoveLimit(const Rect &r);

// Translates system mouse position to a position inside a game viewport,
// note that this can clamp to game cursor bounds.
Point SysToGamePos(int sys_mx, int sys_my);
inline Point SysToGamePos(const Point &sys_pt)
{
    return SysToGamePos(sys_pt.X, sys_pt.Y);
}

// Polls the cursor position, updates EngineServices::Input.MouseX and MouseY
void Poll();
// Set actual OS cursor position on screen; in native game coordinates
void SetPosition(const Point &p);
} // namespace Mouse
