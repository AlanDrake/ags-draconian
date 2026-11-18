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

#include <memory>
#include <set>
#include <utility>
#include <vector>

#include "debug/debugger.h"
#include "device/input_state.h"
#include "platform/base/engine_config.h"
#include "util/geometry.h"
#include "util/scaling.h"
#include "util/string.h"
#include "util/version.h"

class AGSPlatformDriver;
namespace AGS
{
namespace Common
{
class AssetManager;
class Bitmap;
class SpriteCache;
} // namespace Common
namespace Engine
{
class IGraphicsDriver;
}
} // namespace AGS

// Defines a package file location
struct PackLocation
{
    AGS::Common::String Name; // filename, for the reference or to use as an ID
    AGS::Common::String Path; // full path
};

// Game resource paths
// TODO: the asset path configuration should certainly be revamped at some
// point, with uniform method of configuring auxiliary paths and packages.
struct ResourcePaths
{
    PackLocation GamePak;        // main game package
    PackLocation AudioPak;       // audio package
    PackLocation SpeechPak;      // voice-over package
    AGS::Common::String DataDir; // path to the data directory
    bool VoiceAvail = false;     // tells whether voice files available in either location
    // Optional directories are represented by pairs of "path" and "filter".
    // Currently are only set for compatibility with Editor (game test runs from IDE),
    // see "--runfromide" command line arg.
    std::vector<std::pair<AGS::Common::String, AGS::Common::String>> OptDataDirs; // optional data directories
    AGS::Common::String VoiceDirSub; // full voice-over directory with optional sub-dir
};

// Configuration of the overall system behavior (platform/base/sys_main.h);
// affects coordination between engine and backend,
// event handling.
struct SystemConfig
{
    // Allows to disable the mouse device in the engine.
    // NOTE: this does *not* disable the mouse handling of the window
    // (moving, resizing, closing), only mouse interaction within the
    // game window.
    bool MouseEnabled = true;
    // Used to tell the current display mode
    Size DisplayMode;
};

// What the screen shows across a change of room, and across a restore or a restart, which change the game but not the
// screen (game/render/screen.cpp, game/event.cpp, game/world/room.cpp)
struct ScreenState
{
    ScreenState();
    ~ScreenState(); // out of line: Bitmap is incomplete here
    ScreenState(const ScreenState &) = delete;
    ScreenState &operator=(const ScreenState &) = delete;

    // The screen is black after a fade-out, until the next fade-in
    bool IsFadedOut = false;
    // A room transition is on screen: from leaving a room ("before fade-out") to the next room's "after fade-in";
    // the cursor and the "@overhotspot@" labels are hidden meanwhile
    bool InRoomTransition = false;
    // The picture of the game frame that a fade-out took before leaving a room, for the fade-in of the transitions
    // that need the old room's image (crossfade, dissolve); nullptr when none
    std::unique_ptr<AGS::Common::Bitmap> SavedViewportBitmap;
};

// What lives as long as the process: the engine's configuration and the services of the host (window and
// graphics, platform, game files). The game logic reaches them through EngineServices::Current(); a function
// that uses them more than once takes a reference at its top:
//     EngineServices &services = EngineServices::Current();
// The members describing the loaded game and its files (ResPaths, VoiceAvail, SeparateMusicLib, Assets,
// TextLanguage, TextLocaleName) are set again when another game is run; restoring a save does not change them.
struct EngineServices
{
private:
    // Owns Sprites; declared first, so that it exists when Sprites is bound to it
    std::unique_ptr<AGS::Common::SpriteCache> _sprites;

public:
    EngineServices();
    ~EngineServices(); // out of line: AssetManager and SpriteCache are incomplete here
    EngineServices(const EngineServices &) = delete;
    EngineServices &operator=(const EngineServices &) = delete;

    // The instance in use
    static EngineServices &Current() { return *_current; }
    // Makes another instance the current one, for a test, and returns the one that was;
    // nullptr brings the engine's own instance back
    static EngineServices *SetCurrent(EngineServices *services);

    AGS::Common::Version Version; // the engine's version
    // The configuration: defaults, the config files, the command line.
    // TODO: it is used for two purposes: storing the config options before the engine is initialized,
    // and storing certain runtime variables. Perhaps the two groups should be separated at some point.
    EngineConfig Config;
    ResourcePaths ResPaths; // where the game's packages and directories are
    // Whether voice-over can be played. engine_init_game_settings sets it from ResPaths.VoiceAvail, or to false
    // when the audio is disabled (ResPaths.VoiceAvail only tells whether the files are there);
    // Game_ChangeSpeechVox sets it again from the speech pack it switches to.
    bool VoiceAvail = false;
    // Whether the game's music and sounds come from a separate audio pack (ResPaths.AudioPak) and the audio is
    // enabled; set by engine_init_game_settings
    bool SeparateMusicLib = false;

    // The OS-specific driver; not owned.
    // TODO: AGSPlatformDriver::GetDriver() returns the same instance: one of the two ways could go.
    AGSPlatformDriver *Platform = nullptr;
    // The graphics driver in use, nullptr before the graphics mode is set; owned by its factory
    AGS::Engine::IGraphicsDriver *GfxDriver = nullptr;
    std::unique_ptr<AGS::Common::AssetManager> Assets; // the game's files
    // The game's sprites. The game ring gives it the sprite table of the current Game and its callbacks once, at
    // engine start (init_sprite_cache, game/game.h), before any sprite exists; unload_game resets it.
    AGS::Common::SpriteCache &Sprites;

    // The game text language: the game's own or the loaded translation's; set by SetGameTextLanguage
    // (game/translation.h) when the game is initialized and when the translation changes
    AGS::Common::String TextLanguage;
    // The UTF-8 locale found for TextLanguage; used for lexicographical string comparison
    AGS::Common::String TextLocaleName;

    // The state of the game loop that the host changes and reads:
    // above 0 while display_switch_out_suspend is pausing the game after it lost the input focus
    volatile int SwitchingAwayFromGame = 0;
    // whether the game does not have the input focus now
    volatile bool SwitchedAway = false;
    // whether the game is suspended after losing the input focus; the frame wait loops spin while it is set
    volatile bool GameUpdateSuspend = false;
    // requests to stop: set together when the window is closed or the debugger asks to exit
    volatile bool WantExit = false;
    volatile bool AbortEngine = false;
    // set to 1 when the engine exits through its own quit procedure; atexit_handler reports an exit without it
    int ProperExit = 0;

    // Log the script RTTI and the script table of contents when the scripts are loaded (command line)
    bool LogScriptRTTI = false;
    bool LogScriptTOC = false;

    // The engine's start-up (main/main.cpp):
    AGS::Common::String AppPath;         // Full path to the engine executable
    AGS::Common::String AppDirectory;    // Engine executable's directory
    AGS::Common::String CmdGameDataPath; // Game path from the startup options (before reading config)
    // Startup flags, set from parameters to engine
    int OverrideStartRoom = 0;
    bool JustRunSetup = false;
    bool JustTellInfo = false;
    // The keys of the information asked with --tell
    std::set<AGS::Common::String> TellInfoKeys;
    AGS::Common::String LoadSaveGameOnStartup;

    // Counts the times the running game was suspended for another one, by a restore whose save was read (also when the
    // restored game is then refused and the game resumes) or by a restart from the definition, so that code up the
    // stack can tell, comparing it across a call, that one happened (script.cpp, new_room). A restore that fails
    // before that (no such save, a save that cannot be read) leaves the game untouched and is not counted.
    int GameRestoredCount = 0;
    // Counts the times the loaded room was replaced (load_new_room) or put back after a refused restore (ResumeGame),
    // so that code up the stack can tell, comparing it across a call, that the room changed (script.cpp, event.cpp)
    int RoomChangeCount = 0;
    // The claim state of the script event that the engine is dispatching to the scripts one after another
    // (run_claimable_event, ClaimEvent; game/event.cpp): EVENT_NONE, EVENT_INPROGRESS or EVENT_CLAIMED
    // (game/runtime_defines.h). A restore or a restart run by a handler claims it (RunScriptFunction), so that no
    // further script handles the event in the game that came in.
    int EventClaimed = 0; // EVENT_NONE
    // The screen across rooms and games
    ScreenState Screen;
    // The player's gamma as the graphics driver has it (System.Gamma), 100 for none; a save holds it, and a restore
    // does not apply it (GameState::ReadFromSavegame)
    int GammaAdjustment = 100;
    // Whether quit checks, in a debug-mode game that exits normally, that the script deleted its dynamic sprites;
    // set to 0 when the engine is aborted.
    char CheckDynamicSpritesAtExit = 1;

    // The game-to-screen transformation
    // TODO: this is only required for low-level mouse processing;
    // when possible, move to mouse "manager" object, and assign at gfxmode init
    AGS::Common::PlaneScaling GameScaling;

    // The state of the input devices: the cursor's position, the modifier keys (device/)
    InputState Input;
    // The link to the editor's debugger, the debug flags, the FPS display (debug/debug.cpp)
    DebugState Debug;

    // The system config in use, set by sys_set_config (platform/base/sys_main.h)
    SystemConfig SysConfig;
    // The number of plugins that asked for the debugging hooks (AGSE_SCRIPTDEBUG; plugin/agsplugin.cpp)
    int PluginsWantingDebugHooks = 0;

private:
    static EngineServices *_current;
};
