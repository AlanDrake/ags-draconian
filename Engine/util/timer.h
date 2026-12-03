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
// Game update timer control.
//
//=============================================================================
#pragma once

#include "util/time_util.h"

// Sleeps for time remaining until the next game frame, updates next frame timestamp
void WaitForNextFrame();

// Sets the frames per second and returns the previous rate; a value of 0 or less changes nothing.
// max_fps_mode makes WaitForNextFrame not wait for the frame's time.
int setTimerFps(int new_fps, bool max_fps_mode);
bool isTimerFpsMaxed();
// Drops the frames missed so far: the next frame starts at the current time
void skipMissedTicks();
