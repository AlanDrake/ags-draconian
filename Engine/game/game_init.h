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
// This unit provides game initialization routine, which takes place after
// main game file was successfully loaded.
//
//=============================================================================

#pragma once


#include "game/main_game_file.h"
#include "util/error.h"
#include "util/string.h"

class Game;
class Room;
struct GameState;
struct EngineConfig;

namespace AGS
{
namespace Engine
{


// Error codes for initializing the game
enum GameInitErrorType
{
    kGameInitErr_NoError,
    kGameInitErr_UnknownDataVersion,
    // currently AGS requires at least one font to be present in game
    kGameInitErr_NoFonts,
    kGameInitErr_EntityInitFail,
    kGameInitErr_PluginNameInvalid,
    kGameInitErr_ScriptInitFailed
};

// Returns the message for a game init error code
Common::String GetGameInitErrorText(GameInitErrorType err);

typedef Common::TypedCodeError<GameInitErrorType, GetGameInitErrorText> GameInitError;
typedef Common::ErrorHandle<GameInitError> HGameInitError;

// Sets up the engine's game for play using preloaded data (the game's GUIs, views, dialogs and compiled scripts are
// already in the game, read there by the loader): the steps of StartGame but the palette and the room's values
// (engine_init_game_settings gives them), with the engine's own between them: the sprite cache's slots and the GUI
// module's context, the game's script objects exported to the script system (ExportGameEntities), the fonts and the
// lip sync data, the save file suffix, the text parsers, the mouse's area, the reserved audio channels, the draw
// caches, the engine API, the plugins, and the runtime scripts created from the compiled ones and linked
HGameInitError InitGameState(const Common::LoadedGameEntities &ents, GameDataVersion data_ver);
// Starts a game from its definition, as a new game starts: its live copies (StartGameEntities, which registers its
// static script objects with the managed pool), its starting values (StartGameValues), the values that the translation
// in use gives a game (ApplyTranslation), its main and UI viewports, its GUIs' play state, its primary room viewport
// and camera, its palette (SetStartingPalette) and its room's values (SetStartingRoomValues). Writes that game, its room
// and the managed pool alone, so that a game aside may be started: the game must be the current one
// (CurrentGameScope). Nothing of the process is written: the script system's symbols, the fonts, the draw caches, the
// GUI module, the audio, the plugins are the engine's (InitGameState). Reads the definition, the configuration, the
// sprite cache, the translation in use, and two values outside the game that are the same for every game of one
// definition: the height of font 0 and GUI::Context's colour depth.
Common::HError StartGame(Game &game, const EngineConfig &config, bool debug_mode);
// Makes the game that a restart started from its definition (StartGame) and made the running one (ExchangeContents)
// ready to play, as the engine's first start makes its game: the randomizer seeded, the scripts linked again (the
// exchange gave them their compiled data), the player character, the palette on screen, the GUI module's options that
// follow the game, the fonts' render mode, the game speed, the window's title, the mouse's bounds, the audio's master
// volume, the ignored input cleared; then the game is begun (BeginNewGame), its "game_start" run and its first room
// loaded. Not done again: what the engine does once for the process (the script exports, the plugins, the fonts, the
// lip-sync data, the parsers, the draw data, the script instances). Quits if the scripts cannot be linked.
void EnterNewGame();
// Begins the play of a game that has just started from its definition: a placeholder room, the walk cursor, the mouse
// at the centre of the screen, the scripts' "game_start" in every module, then, unless a restore made inside it loaded
// a room, the player character's room loaded (load_new_room) and the room transition begun (first_room_initialization).
// The screen fades out before the room loads if fade_out: the engine's first start (start_game); a restart has faded it
// out already, leaving the running game's room (RestartGameFromDefinition).
void BeginNewGame(bool fade_out);
// The first step of a start: the live copies (StartFromDefinitions), the GUIs linked to the live controls
// (GUI::RebuildGUI), the static script objects given their ids and registered with the managed pool by their addresses
// in the game (the audio channels and clips, the characters, the dialogs, the GUIs and their controls, the inventory
// items, the room entities), their handles in Game::Handles, and the player character (setup_player_character). The
// game must be the current one. Fails if a GUI refers to a control that does not exist.
Common::HError StartGameEntities(Game &game);
// Exports the game's named script objects to the script system (simp): each by the address of its handle in
// Game::Handles, the static arrays of handles and "player" (Game::ScPlayerCharPtr). Done once, for the engine's game
// (InitGameState): the script system and plugins keep these addresses, which ExchangeContents keeps valid.
void ExportGameEntities(Game &game);
// Makes what the game changes during play copies of its definitions (Game::Def()): the live characters,
// inventory items, mouse cursors, audio clips, audio clip types, views and dialogs, the sprite table, the game options
// and the values that the script changes. The first step of StartGameEntities; the elements' addresses are registered
// after it. If the sprite cache is attached to the game's sprite table, the infos that the cache wrote for the sprite
// file's sprites are kept in it, and so is its size.
void StartFromDefinitions(Game &game);
// Gives a game the rest of its starting state, after its live copies (StartFromDefinitions) and their registration:
// every value of its play state, its options and its characters that the definition, the configuration and the
// engine's debug mode (debug_mode: the command line's --test) decide (a character's ID is its index, its effective
// graphic values follow from its definition's, the player holds the starting items, each character's inventory list
// follows what it holds: FillInventoryLists), and three of the members' initializers again (the tests start a Game
// again in the same object after unload_game, which does not reset them). Writes nothing but the game. Reads the
// game, its definition, the configuration, and two values outside them: the height of font 0 (the font module: the
// game's fonts must be loaded) and the GUI's colour depth (GUI::GetStandardColor: InitGameState sets it from the
// definition before). InitGameState calls it once the fonts are loaded.
void StartGameValues(Game &game, const EngineConfig &config, bool debug_mode);
// Gives the game the palette it starts with: the definition's colours, but those of the rooms' backgrounds
// (PAL_BACKGROUND), which a room gives when it is loaded. The engine's start calls it in engine_init_game_settings, after
// the preload image (an 8-bit game's is drawn with this palette, which is still black then).
void SetStartingPalette(Game &game);
// Gives a game's room context the values it has before the game's first room is loaded: a new Room's
// (Room::ResetPlayState), with every walkable area enabled
void SetStartingRoomValues(Room &room);
// Ends a game that is not the running one: makes it current for the time of the call (CurrentGameScope), stops its
// videos and removes their controls, disposes its managed objects (from its own pool), removes its overlays, whose
// destructors would otherwise free their dynamic sprites through the game current when it is destroyed, frees its
// dynamic sprites from its own set and table, and frees what the load of its room made (ReleaseRoomResources: a game
// that ran before a restore keeps its room loaded, suspended). Nothing of the process is reset (the script system's
// symbols, the plugins, the fonts, the draw caches, the sprite file): the game is aside while it is ended
// (Game::IsCurrentAside), so a sprite or a shader instance that it frees does not reach the draw module or the
// graphics driver, which hold the running game's by the same numbers. The video thread is stopped after it if the
// running game has no video. The game can be destroyed after it while another is the current one.
void EndGame(Game &game);
// Applies accessibility options, some of them may override game settings
void ApplyAccessibilityOptions(GameState &play, const EngineConfig &setup);
// Applies configurable behavior options for this game, which are the runtime behavior switches (the engine's
// defaults, plus the overrides from the config); the caller gives the GUIs the text direction switch (GUI::Options)
void ApplyBehaviorOptions(GameState &play, const EngineConfig &setup);
// Prints behavior options to the log
void PrintBehaviorOptions(const GameState &play);

// Registers any persistent script objects that are missing from the managed pool,
// e.g. if restoring a save made before they were added to the game.
void RegisterMissingManagedObjects(Game &game);

} // namespace Engine
} // namespace AGS
