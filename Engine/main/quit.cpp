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
// Quit game procedure
//
#include "main/quit.h"

#include <cstdio>

#include "data/assetmanager.h"
#include "debug/agseditordebugger.h"
#include "debug/debug_log.h"
#include "debug/debugger.h"
#include "debug/out.h"
#include "font/fonts.h"
#include "game/game.h"
#include "game/game_context.h"
#include "game/game_def.h"
#include "game/game_state.h"
#include "game/navigation/route_finder.h"
#include "game/render/draw.h"
#include "game/translation.h"
#include "game/video/video.h"
#include "game/world/room.h"
#include "gfx/bitmap.h"
#include "gfx/graphics_driver.h"
#include "gfx/sprite_cache.h"
#include "main/config.h"
#include "main/engine.h"
#include "media/audio/audio_system.h"
#include "platform/base/agsplatformdriver.h"
#include "platform/base/engine_config.h"
#include "platform/base/engine_services.h"
#include "platform/base/sys_main.h"
#include "platform/platform.h"
#include "plugin/plugin_engine.h"
#include "script/cc_common.h"
#include "script/dynobj/dynobj_manager.h"
#include "util/common.h"

using namespace AGS::Common;
using namespace AGS::Engine;

bool handledErrorInEditor;

void quit_tell_editor_debugger(const String &message, QuitReason reason)
{
    EngineServices &services = EngineServices::Current();
    if (services.Debug.EditorDebuggingInitialized)
    {
        if (reason & kQuitKind_GameException)
            handledErrorInEditor = send_exception_to_debugger(message.GetCStr());
        send_state_to_debugger("EXIT");
        services.Debug.EditorDebugger->Shutdown();
    }
}

void quit_check_dynamic_sprites(QuitReason reason)
{
    Game &game = Game::Current();
    if ((reason & kQuitKind_NormalExit) && (EngineServices::Current().CheckDynamicSpritesAtExit) &&
        (game.Options[OPT_DEBUGMODE] != 0))
    {
        // Check that the dynamic sprites have been deleted;
        // ignore those that are owned by the game objects.
        for (sprkey_t i = 1; static_cast<size_t>(i) < game.SpriteInfos.size(); i++)
        {
            if ((game.SpriteInfos[i].Flags & SPF_DYNAMICALLOC) && ((game.SpriteInfos[i].Flags & SPF_OBJECTOWNED) == 0))
            {
                debug_script_warn("Dynamic sprite %d was never deleted", i);
            }
        }
    }
}

void quit_shutdown_audio()
{
    set_our_eip(9917);
    shutdown_sound();
}

// Parses the quit message; returns:
// * QuitReason - which is a code of the reason we're quitting (game error, etc);
// * error_message - a simple error message.
// * full_message - a combined message to post into the engine output (stdout, log),
//             may include custom user text, explanation of error, callstack, etc.
QuitReason quit_check_for_error_state(const char *message, const String &error_text, const String &game_version,
                                      String &error_message, String &full_message)
{
    QuitReason reason;
    String error_is;
    String error_kind;
    if (message[0] == '|')
    {
        reason = kQuit_GameRequest; // no error
    }
    else if (message[0] == '!')
    {
        message++;

        if (message[0] == '|')
        {
            message++;
            reason = kQuit_UserAbort;
            error_is = "Abort key pressed.";
        }
        else if (message[0] == '?')
        {
            message++;
            reason = kQuit_ScriptAbort;
            error_is = !error_text.IsEmpty() ? error_text
                                             : "A fatal error was reported by the game script. "
                                               "Please contact the game author for support.";
            error_kind = "Game script requested abort.";
        }
        else
        {
            reason = kQuit_GameError;
            error_is = !error_text.IsEmpty()
                           ? error_text
                           : "A game error has occurred. Please contact the game author for support, as this is "
                             "likely to be a mistake in game logic or script and not an error in AGS engine.";
            error_kind = "Game script or data error.";
        }

        error_message = message;
    }
    else if (message[0] == '%')
    {
        message++;
        error_is = !error_text.IsEmpty()
                       ? error_text
                       : "A game warning has occured, while this game is configured to treat warnings as errors.";
        error_kind = "Game script or data error.";
        error_message = message;
        reason = kQuit_GameWarning;
    }
    else
    {
        error_is = !error_text.IsEmpty()
                       ? error_text
                       : "An internal error has occurred in AGS engine. Please note down the following information.\n"
                         "If the problem persists, contact the game author for support or post these details on the "
                         "AGS Technical Forum.\n";
        error_kind = "Internal engine error.";
        error_message = message;
        reason = kQuit_FatalError;
    }

    // Display an error, unless it's a normal game exit request
    if (reason != kQuit_GameRequest)
    {
        full_message = error_is;
        // Combine error with extra information, unless it was aborted by player's request
        if (reason != kQuit_UserAbort)
        {
            // Add extra note about the nature of error if there's a custom error text;
            // this is in case game's or engine's devs will require extra clarification
            if (!error_text.IsEmpty())
                full_message.AppendFmt("\n\n%s", error_kind.GetCStr());
            else
                full_message.AppendFmt("\n");

            full_message.AppendFmt("\nAGS engine version: %s", EngineServices::Current().Version.LongString.GetCStr());
            if (!game_version.IsEmpty())
                full_message.AppendFmt("\nGame version: %s", game_version.GetCStr());
            if (!error_message.IsEmpty())
                full_message.AppendFmt("\n\nError: %s", error_message.GetCStr());
        }

        // Print callstack even when player aborted the game by a hotkey,
        // because it may be done e.g. when the script is stuck in an endless loop somewhere.
        String callstack = cc_get_err_callstack();
        if (!callstack.IsEmpty())
            full_message.AppendFmt("\n\n%s", callstack.GetCStr());
    }

    return reason;
}

// quit - exits the engine, shutting down everything gracefully
// The parameter is the message to print. If this message begins with
// an '!' character, then it is printed as a "contact game author" error.
// If it begins with a '|' then it is treated as a "thanks for playing" type
// message. If it begins with anything else, it is treated as an internal
// error.
// "!|" is a special code used to mean that the player has aborted (Alt+X)
void quit(const char *quit_message)
{
    EngineServices &services = EngineServices::Current();
    Game &game = Game::Current();
    const GameDef &game_def = game.Def();
    Debug::Printf(kDbgMsg_Info, "Quitting the game...");

    // Generate two error message: simple and full.
    // Simple is used to pass into debugger (IDE), full is reported with alert
    // popup and printed to the log.
    String error_message, full_message;
    // the game's version, if its file gives one (read without adding the key to the definition's map)
    const String game_version = game_def.GameInfo.count("version") > 0 ? game_def.GameInfo.at("version") : String();
    QuitReason reason = quit_check_for_error_state(quit_message, game.Play.GetGameErrorText(), game_version,
                                                   error_message, full_message);

#if defined(AGS_AUTO_WRITE_USER_CONFIG)
    if (reason & kQuitKind_NormalExit)
        save_config_file();
#endif // AGS_AUTO_WRITE_USER_CONFIG

    handledErrorInEditor = false;

    quit_tell_editor_debugger(error_message, reason);

    set_our_eip(9900);

    video_shutdown();
    quit_shutdown_audio();

    set_our_eip(9908);

    // Release game data and unregister assets
    quit_check_dynamic_sprites(reason);
    shutdown_game_state();
    unload_game();
    services.Assets.reset();

    // Be sure to unlock mouse on exit, or users will hate us
    sys_window_lock_mouse(false);
    engine_shutdown_gfxmode();

    services.Platform->PreBackendExit();

    // On abnormal exit: display the message (at this point the window still exists)
    if ((reason & kQuitKind_NormalExit) == 0 && !handledErrorInEditor)
    {
        services.Platform->DisplayAlert("%s", full_message.GetCStr());
    }

    // release the backend library
    // WARNING: no Allegro objects should remain in memory after this,
    // if their destruction is called later, program will crash!
    shutdown_font_renderer();
    BitmapHelper::ShutdownBitmapLibrary();
    sys_main_shutdown();

    services.Platform->PostBackendExit();

    set_our_eip(9903);

    services.ProperExit = 1;

    Debug::Printf(kDbgMsg_Alert, "***** ENGINE HAS SHUTDOWN");

    shutdown_debug();
    AGSPlatformDriver::Shutdown();

    set_our_eip(9904);
    exit(EXIT_NORMAL);
}
