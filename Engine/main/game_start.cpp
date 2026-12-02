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
// Game initialization
//

#include "main/game_start.h"

#include <cstdio>

#include "debug/debug_log.h"
#include "debug/debugger.h"
#include "debug/out.h"
#include "game/game.h"
#include "game/game_context.h"
#include "game/game_def.h"
#include "game/game_init.h"
#include "game/game_state.h"
#include "game/render/screen.h"
#include "game/ui/mouse.h"
#include "game/world/character.h"
#include "gfx/ali3dexception.h"
#include "main/game_run.h"
#include "media/audio/audio_system.h"
#include "platform/base/engine_config.h"
#include "util/common.h"
#include "util/timer.h"

using namespace AGS::Common;
using namespace AGS::Engine;

void start_game_load_savegame_on_startup(const String &load_save)
{
    if (!load_save.IsEmpty())
    {
        Debug::Printf(kDbgMsg_Info, "Try restore save on start: %s", load_save.GetCStr());
        int slot;
        String save_filepath;
        if (get_save_filepath_and_slot(load_save, save_filepath, slot))
        {
            current_fade_out_effect();
            try_restore_save(save_filepath, slot, true);
        }
        else
        {
            Debug::Printf(kDbgMsg_Error, "Not a acceptable save file name: %s", load_save.GetCStr());
        }
    }
}

void start_game()
{
    // the process's run time counts from the first game's start; a restart does not set it again
    set_runtime_start();
    BeginNewGame(true /* fade out */);
}

void initialize_start_and_play_game(int override_start_room, const String &load_save)
{
    Game &game = Game::Current();
    try
    { // BEGIN try for ALI3DEXception

        set_cursor_mode_with_role(kCursorRole_Walk);

        if (override_start_room)
            game.PlayerChar->Room = override_start_room;

        Debug::Printf(kDbgMsg_Info, "Engine initialization complete");
        Debug::Printf(kDbgMsg_Info, "Starting game");

        start_game_load_savegame_on_startup(load_save);

        // only start if not restored a save
        if (game.DisplayedRoom < 0)
            start_game();

        RunGameUntilAborted();
    }
    catch (Ali3DException gfx_exception)
    {
        quit(gfx_exception.Message.GetCStr());
    }
}
