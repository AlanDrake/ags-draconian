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
//
//
//=============================================================================
#pragma once

#include "util/string.h"

// Starts the process's run time (set_runtime_start) and begins the engine's game (BeginNewGame: "game_start", the first
// room), after the screen fades out
void start_game();
void initialize_start_and_play_game(int override_start_room, const AGS::Common::String &load_save);
