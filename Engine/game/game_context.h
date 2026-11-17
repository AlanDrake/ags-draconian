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

#include <map>
#include <memory>
#include <vector>

#include "game/common_defines.h"
#include "game/dynobj/script_mouse.h"
#include "game/dynobj/script_objects.h"
#include "game/dynobj/script_system.h"
#include "game/game_def.h"
#include "game/game_state.h"
#include "game/render/viewport.h"
#include "game/room_limits.h"
#include "game/ui/cursor_graphic_state.h"
#include "gfx/dynamic_sprite_set.h"
#include "media/audio/audiodefines.h"

class AudioClip;
class Character;
class Dialog;
class InventoryItem;
class Room;
class RoomState;
struct AGSEvent;
struct AnimatingGUIButton;
struct AudioClipTypeDef;
struct ManagedObjectPool;
struct MouseCursorDef;
struct MoveListState;
struct OverlayState;
struct ScriptDataImage;
struct ScriptShaderRegistry;
struct ScriptState;
struct SpeechLipSyncLine;
struct VideoState;
struct ViewDef;
// The engine's live entity types; aliases of their definitions until they hold more (PLAN.md 5.1a step 3), as their
// module headers declare them
using AudioClipType = AudioClipTypeDef;
using MouseCursor = MouseCursorDef;
using View = ViewDef;
namespace AGS
{
namespace Common
{
class Bitmap;
} // namespace Common
} // namespace AGS

// An internal state id, telling how the new room was entered.
// This defines which events to run after room was loaded.
enum EnterNewRoomState
{
    kEnterRoom_None = 0,
    kEnterRoom_Normal = 1,       // changed to room and finished fade-in
    kEnterRoom_FirstTime = 2,    // same as normal, but this is first time this room is visited
    kEnterRoom_RestoredSave = 3, // loaded a room after restoring a save
};

// The pending change of room and how the room now loaded was entered (game/world/room.cpp, main/game_run.cpp)
struct RoomChangeState
{
    EnterNewRoomState InNewRoom = kEnterRoom_None;
    // The value InNewRoom had when the room was entered, kept for the events that run after the fade-in.
    EnterNewRoomState NewRoomWas = kEnterRoom_None;
    // Where to put the player character in the room being entered; 0 means no instruction. A value of 1000 or more
    // is an entrance at an edge of the room, set by Character.ChangeRoomAutoPosition: the thousands give the edge
    // (1000 left, 2000 right, 3000 bottom, 4000 top), the rest the coordinate along it (y for the sides, x for
    // bottom and top; 0 is the middle). Reset once applied.
    int Pos = 0;
    // Position and loop (facing) to give the player character in the room being entered, by Character.ChangeRoom;
    // SCR_NO_VALUE when not set. Reset once applied.
    int X = SCR_NO_VALUE;
    int Y = SCR_NO_VALUE;
    int Loop = SCR_NO_VALUE;
    // Whether to move the player character onto the walkable area after placing it at X, Y.
    bool PlaceOnWalkable = false;
};

// The speech in progress (game/world/character.cpp, game/dialog/)
struct SpeechState
{
    // Indexes of the currently speaking character and of the one playing a speech animation; -1 when none.
    int CharSpeaking = -1;
    int CharSpeakingAnim = -1;
    // Used while in dialog to track whether screen needs updating: set when a character said a line of speech
    int SaidSpeechLine = 0;
    // Set when a character said a line of speech; the text window options use it for the QFG4-style layout
    int SaidText = 0;
    // Sierra-style speech: the speaking character (index in FaceTalking, -1 when none, and FaceTalkChar) and the
    // state of its portrait's animation.
    int FaceTalking = -1;
    int FaceTalkView = 0;
    int FaceTalkWait = 0;
    int FaceTalkFrame = 0;
    int FaceTalkLoop = 0;
    int FaceTalkRepeat = 0;
    int FaceTalkAllowBlink = 1;
    int FaceTalkBlinkLoop = 0;
    Character *FaceTalkChar = nullptr;
    // Do override default portrait position during QFG4-style speech overlay update
    bool Qfg4OverridePlacementX = false;
    bool Qfg4OverridePlacementY = false;
};

// Lip-sync speech settings (game/dialog/speech.cpp): game loops per character of text, the game's lip-sync lines
// (NumLines of them), and the line and phoneme being shown, CurLine -1 when none.
struct LipSyncState
{
    int LoopsPerCharacter = 0;
    std::vector<SpeechLipSyncLine> Lines;
    int NumLines = 0;
    int CurLine = -1;
    int CurLinePhoneme = 0;
};

// The results of the last text layout (game/lib/string.cpp, game/dialog/display.cpp)
struct TextLayoutState
{
    // The width of the widest line found by the last break_up_text_into_lines() call (or display code)
    int LongestLine = 0;
    // The efficient length of the last source text prepared for display.
    // TODO: refactor this out; currently it is set at the every get_translation call.
    // Be careful: a number of Say/Display functions expect it to be set beforehand.
    int SourceTextLength = -1;
};

// The mouse cursor's look and animation (game/ui/mouse.cpp, main/game_run.cpp)
struct CursorState
{
    // The cursor's graphic as drawn now
    CursorGraphicState GState;
    // Current mode, and current cursor look
    int Mode = 0;
    int Look = 0;
    // In game cursor hotspot offset
    int HotX = 0;
    int HotY = 0;
    // The frame of the cursor's animation shown now, and the game loops left until the next one.
    int Frame = 0;
    int Delay = 0;
    // The cursor's position at the last update of the cursor's animation.
    int LastX = -1;
    int LastY = -1;
};

// The legacy built-in dialogs and their controls (game/ui/csci_dialog.cpp, game/ui/my_*.cpp, game/ui/gui_dialog.cpp)
struct BuiltinDialogState
{
    // The id of the window on top, -1 when none is open.
    int TopWindowHandle = -1;
    // The fonts of the built-in dialogs' controls and of their labels.
    int ButtonFont = 0;
    int Font = 0;
    // A message code that a control posts for the next CSCIWaitMessage (CM_SELCHANGE of a list box); 0 when none.
    int PostedMessage = 0;
    // Position of the top window on the screen.
    int WinX = 0;
    int WinY = 0;
};

// Managed handles of the game entities' script objects, by object index; for the GUI controls, by GUI and then by
// control index (game/game_init.cpp fills them, the game/dynobj managers and the save code read them). The script
// system holds the addresses of the elements: a vector is sized once per game or room entity type.
struct ScriptHandles
{
    std::vector<int> Characters;
    std::vector<int> Objects;
    std::vector<int> Guis;
    std::vector<int> Hotspots;
    std::vector<int> Regions;
    std::vector<int> WalkableAreas;
    std::vector<int> WalkBehinds;
    std::vector<int> InvItems;
    std::vector<int> Dialogs;
    std::vector<std::vector<int>> GuiControls;
    // The audio clips' script objects, by clip index; the script imports the named clips by the elements' addresses
    std::vector<int> AudioClips;
    // The script objects of the joysticks, by device index (game/input/joystick.cpp), and of the touch pointers, by
    // pointer id (game/input/touch.cpp): created when the script first asks for one, 0 until then. The devices are the
    // process's; these lists grow as the script asks for devices, and a joystick's element goes when it disconnects.
    std::vector<int> Joysticks;
    std::vector<int> TouchPointers;
};

// The game events waiting to be run and the state of the room transition's script events (game/event.cpp)
// TODO: replace the transition flags with "current transition state" enum?
struct EventState
{
    // The events scheduled for the next events processing, in order
    std::vector<AGSEvent> Queue;
    // Whether the event being run was claimed by a script (EVENT_NONE, EVENT_INPROGRESS, EVENT_CLAIMED)
    int Claimed = EVENT_NONE;
    // while running "before fade-in" script event
    bool InEntersScreen = false;
    // used to report a mistake in "enter room" event
    bool DoneAsError = false;
    // while running "before fade-out" script event, stores a next room number
    // CHECKME: InLeavesScreen seems to be not used for anything?
    int InLeavesScreen = -1;
    // between previous "before fade-out" and next "after fade-in"; used to define a period during which the cursor
    // and "@overhotspot@" labels should be hidden
    bool InRoomTransition = false;
};

// One play-through of a game: everything that changes while the game runs, which is what a save holds, played from
// a definition (GameDef, what the game file says) that the Game reads through Def() and does not own. What the game
// changes has a live copy here, with the name the definition gives the list or the value (Characters,
// InventoryItems, Guis, Options...; PLAN.md 5.1a); the definition's is Def().Characters... The game logic reaches the
// Game through Game::Current(); a function that uses it more than once takes a reference at its top, and one that
// reads the definition more than once, or inside a loop, a second one after it:
//     Game &game = Game::Current();
//     const GameDef &game_def = game.Def();
class Game
{
    // The definition the game is played from; outlives the Game
    GameDef *_def;
    // Own Scripts, ScriptData, Overlays, MoveLists, ShaderRegistry and Videos; declared before them, so that each exists
    // when its reference is bound to it
    std::unique_ptr<ScriptState> _scripts;
    std::unique_ptr<ScriptDataImage> _scriptData;
    std::unique_ptr<OverlayState> _overlays;
    std::unique_ptr<MoveListState> _moveLists;
    std::unique_ptr<ScriptShaderRegistry> _shaderRegistry;
    std::unique_ptr<VideoState> _videos;
    // The game's room: Room::Current() while the game is the current one
    std::unique_ptr<Room> _room;
    // The game's managed objects while another game is the current one. The managed pool (pool) holds the current
    // game's: SetCurrent exchanges its contents with the outgoing game's pool here, then with the incoming one's, so
    // this pool is empty while the game is the current one.
    std::unique_ptr<ManagedObjectPool> _parkedPool;

public:
    // A game played from the definition; the definition outlives it and is not owned
    explicit Game(GameDef &def);
    // Out of line: later members are vectors of types that are incomplete here. A game that is not the current one is
    // ended (EndGame) before it is destroyed: the destructors of its overlays free their dynamic sprites through the
    // current game.
    ~Game();
    Game(const Game &) = delete;
    Game &operator=(const Game &) = delete;

    // The game the engine works on
    static Game &Current() { return *_current; }
    // Makes another game the current one and returns the one that was; nullptr brings the engine's own game back.
    // Everything that is the current game's in the process follows: Room::Current() is the game's room, the managed
    // pool (pool) holds the game's objects (the outgoing game keeps its own in its parked pool), and the sprite cache,
    // if it is attached to the outgoing game's sprite table, is attached to the incoming game's table and dynamic sprites
    // (SpriteCache::SwitchGameSprites). Does nothing if the game is the current one already. A block that works on a
    // game aside makes it current with a CurrentGameScope.
    static Game *SetCurrent(Game *game);
    // Whether the current game is a game aside: one that a CurrentGameScope made current in place of another game, to
    // start it, read a save into it or end it. Nothing that a game aside does may reach what the engine shows, plays or
    // exports: the draw module's caches and notifications, the graphics driver's shaders, the room's screen; the
    // functions that would reach them return early (notify_sprite_changed, delete_shader_instance, the room surfaces'
    // release...).
    static bool IsCurrentAside() { return _asideDepth > 0; }

    // A new game on the definition of this one, not started (StartGame starts it), with this game's loaded data version:
    // the second game of a restore. A Game is otherwise built on the definition by the loader alone, which may write it
    // (MutableDef).
    std::unique_ptr<Game> NewOnSameDefinition() const;

    // The game's room, which Room::Current() is while the game is the current one
    Room &GetRoom() { return *_room; }
    const Room &GetRoom() const { return *_room; }

    // Exchanges the contents of this game, which must be the current one, with those of another game started from the
    // same definition (game_exchange.cpp): afterwards each object holds what the other held, and exchanging again gives
    // the first state back. What the script system, plugins and drivers hold into this object stays valid (C4): the
    // lists by definition index and the lists of handles exchange their elements, not their storage, and the play state
    // is exchanged as values. Each game's managed pool is rebound to its own static script objects
    // (ManagedObjectPool::RebindAddress); the rooms are exchanged by pointer, Room::Current() following this game; the
    // sprite cache, if attached to this game, is given its sprite table and dynamic sprites again; the script instances
    // (Scripts), which are the running program, stay, and exchange their global data with the other game's image
    // (ScriptData). Nothing else of the process is written: the caller rebuilds what it derived from the game that
    // was running (game_exchange.cpp lists it).
    void ExchangeContents(Game &other);

    // What the game file says, as loaded; never written while the game runs
    const GameDef &Def() const { return *_def; }
    // The same definition, writable: for the code that loads and unloads the game file (load_game_file,
    // preload_game_data, unload_game) and nothing else (Script/check_layers.py fails on another caller)
    GameDef &MutableDef() { return *_def; }

    // The game's own state: settings the script changes, play progress, blocking and transient state
    GameState Play;
    // The viewports and cameras of the game screen and the room
    GameViewports Viewports;

    // The characters of the game, by character id, each started from its definition (StartFromDefinitions).
    // The managed pool, scripts and plugins hold the elements' addresses: built once per game.
    std::vector<Character> Characters;
    // The live copies of the other entities that the game changes, started from their definitions with the
    // characters (StartFromDefinitions) and cleared with them (unload_game); the definitions are
    // Def().InventoryItems...
    // The inventory items, by item index (item 0 is not used)
    std::vector<InventoryItem> InventoryItems;
    // The mouse cursors, by cursor mode. Def().HasCursorRole and the Def().GetMode* functions read the definitions'
    // roles, which the game does not change.
    std::vector<MouseCursor> MouseCursors;
    // The audio clips, by clip index. A clip is its own script object: the managed pool, the script exports and the
    // audio code hold the elements' addresses, so the list is built once per game and not resized until unload_game.
    std::vector<AudioClip> AudioClips;
    // The audio clip types, by type id
    std::vector<AudioClipType> AudioClipTypes;
    // The views, by view index
    std::vector<View> Views;
    // The dialogs, by dialog number
    std::vector<Dialog> Dialogs;
    // The GUIs, by GUI index, and their controls, by control index of each type: copies of the definitions' objects
    // (the same classes until the GUI is split into definitions and live objects, PLAN.md 5.1a step 5). A GUI refers
    // to its controls by pointer: the copied GUIs point at the definition's controls, or at none, until
    // StartGameEntities' GUI::RebuildGUI links them to these controls, the first thing that reads them after the copy.
    // The managed pool and the script exports hold the controls' addresses: the lists are built once per game.
    std::vector<AGS::Common::GUIMain> Guis;
    std::vector<AGS::Common::GUIButton> GuiButtons;
    std::vector<AGS::Common::GUIInvWindow> GuiInvWindows;
    std::vector<AGS::Common::GUILabel> GuiLabels;
    std::vector<AGS::Common::GUIListBox> GuiListBoxes;
    std::vector<AGS::Common::GUISlider> GuiSliders;
    std::vector<AGS::Common::GUITextBox> GuiTextBoxes;
    // The sprites' sizes and flags (SPF_*), by sprite number: the table the sprite cache writes (init_sprite_cache
    // attaches it, Game::SetCurrent switches it), with the sizes of the sprite file's sprites, the dynamic sprites and
    // the flags the engine sets during play. It starts as the definition's, which has the game file's flags, with the
    // sprite file's sprites' sizes if the cache has them (StartFromDefinitions), and is cleared by unload_game with the
    // definition's reset.
    std::vector<SpriteInfo> SpriteInfos;
    // The bitmaps of the dynamic sprites (made during play: SPF_DYNAMICALLOC), by sprite number: the set the sprite
    // cache keeps them in and reads them from (init_sprite_cache attaches it with SpriteInfos, which has their sizes
    // and flags). The engine reaches them through the cache, the one lookup for every sprite number. Emptied by
    // unload_game, with SpriteInfos.
    AGS::Common::DynamicSpriteSet DynamicSprites;
    // The DrawingSurface handles acquired on the dynamic sprites, by sprite number (game/render/dynamic_sprite.cpp).
    // Kept apart from ScriptDynamicSprite: a surface is temporary and few exist at one time (1-2), while a game may
    // have thousands of dynamic sprites, so a field there would cost memory out of proportion to the need. A
    // multimap, because old versions of the engine allowed more than one script drawing surface per sprite, and
    // their saves may still be restored. Cleared by unload_game.
    std::multimap<int, int> DynamicSpriteSurfaces;
    // Tells if the given sprite exists, by the live table (Def().IsSpriteValid reads the definition's table: the game
    // file's flags, no sizes)
    bool IsSpriteValid(int sprnum) const
    {
        return (sprnum >= 0) && (static_cast<size_t>(sprnum) < SpriteInfos.size()) && SpriteInfos[sprnum].IsValid();
    }
    // The game options (OPT_*), as the script and the engine change them; a save holds them. The definition's
    // values are Def().Options (what the engine reads before StartFromDefinitions, at startup, is there).
    int Options[GameDef::MAX_OPTIONS] = {0};
    // The values of the game that the script changes, which a save holds: the player character's id, the sprite
    // of the dialog options' bullet (0 for none), the inventory cursor's hotspot marker (its sprite, dot colour
    // and cross colour), and the lip-sync frame of the letters that no frame lists
    int PlayerCharacterID = -1;
    int DialogBulletSprite = 0;
    int InventoryCursorHotspotSprite = 0;
    int InventoryCursorHotspotColor = 0;
    int InventoryCursorHotspotCrossColor = 0;
    int DefaultLipSyncFrame = 0;
    // The number of audio channels that the game controls directly, and the backward-compatible channel limit
    // that may be exported to script and reserved by audio types: the same for every supported game, no game file
    // gives them
    int GameChannelCount = MAX_GAME_CHANNELS;
    int CompatGameChannelCount = MAX_GAME_CHANNELS;
    // The player character, and its handle for scripts (the script object "player").
    Character *PlayerChar = nullptr;
    int32_t ScPlayerCharPtr = 0;
    // The baseline of the character that the last search for a character at a room point found, compared with
    // ObjLowestYp and the walk-behind's to tell which is in front.
    int CharLowestYp = 0;
    // The baseline of the object that GetObjectIDAtRoom found last, -1 if none; GetLocationTypeImpl (game.cpp)
    // compares it with CharLowestYp and the walk-behind's to tell which is in front.
    // TODO: return it together with the object ID instead of through a member.
    int ObjLowestYp = 0;
    // The number of the room that is loaded now.
    int DisplayedRoom = -10;
    // The pending change of room
    RoomChangeState RoomChange;
    // Fixed game fps, set by script
    int FramesPerSecond = 40;
    // Pause nesting level, above 0 while the game is paused.
    int Paused = 0;
    // Data format version of the loaded game; kGameVersion_Undefined until load_game_file has read the whole
    // game data (gamedataver is set earlier, by the preload of the game's description)
    // TODO: get rid of this member, use gamedataver
    GameDataVersion LoadedDataVersion = kGameVersion_Undefined;

    // The script objects of the game entities are registered in the managed pool by address once per game: they
    // must not move (the room entities' arrays are fixed, the vectors are sized once at game init).
    // Script objects of the dialogs, by dialog number
    std::vector<ScriptDialog> ScDialogs;
    // The script objects of the inventory items, by item index.
    std::vector<ScriptInvItem> ScInvItems;
    // The script objects of the room's hotspots, by hotspot index.
    ScriptHotspot ScHotspots[MAX_ROOM_HOTSPOTS];
    // The script objects of the room objects, by object index.
    ScriptObject ScObjects[MAX_ROOM_OBJECTS];
    // The script objects of the room's regions, by region index.
    ScriptRegion ScRegions[MAX_ROOM_REGIONS];
    // The script objects of the room's walkable areas, by area number.
    ScriptWalkableArea ScWalkableAreas[MAX_WALK_AREAS];
    // The script objects of the room's walk-behinds, by walk-behind number.
    ScriptWalkbehind ScWalkBehinds[MAX_WALK_BEHINDS];

    // The speech in progress
    SpeechState Speech;
    // Lip-sync speech settings
    LipSyncState LipSync;
    // The results of the last text layout
    TextLayoutState TextLayout;

    // The script objects of the GUIs, by GUI index.
    std::vector<ScriptGUI> ScGuis;
    // currently displayed pop-up GUI (-1 if none)
    int IfacePopped = -1;
    // index of GUI the cursor was on
    int MouseOnIface = -1;
    // The script object "mouse", registered with the script system by address
    ScriptMouse ScMouse;
    // The mouse cursor's look and animation
    CursorState Cursor;
    // The legacy built-in dialogs
    BuiltinDialogState BuiltinDialogs;

    // The game's scripts and the script callbacks that run on the non-blocking thread (game/script.h)
    ScriptState &Scripts;
    // The scripts' global data of a game that is not the running one (game/script.h); the running game's is in its
    // script instances (Scripts). ExchangeContents moves it between the two.
    ScriptDataImage &ScriptData;
    // The values behind the script's System properties (screen size, colour depth, OS...)
    ScriptSystem ScSystem;
    // Managed handles of the game entities' script objects
    ScriptHandles Handles;
    // The game events waiting to be run, and the room transition's script events
    EventState Events;
    // The script objects of the audio channels, by channel index.
    ScriptAudioChannel ScAudioChannels[MAX_GAME_CHANNELS];
    // The current palette of an 8-bit game; scripts import it by address, the graphics driver keeps its address.
    RGB Palette[256] = {};
    // The light table of an 8-bit game, built from the palette for the region light levels.
    COLOR_MAP MainColTable = {};
    // Stores cloned surfaces (see DrawingSurface.CreateCopy)
    // TODO: hide these behind some kind of an interface
    std::unique_ptr<AGS::Common::Bitmap> DynamicSurfaces[MAX_DYNAMIC_SURFACES];
    // The picture of the game frame taken before leaving a room, for the transitions that need the old room's image.
    std::unique_ptr<AGS::Common::Bitmap> SavedViewportBitmap;

    // The states of the rooms by room number, which a room keeps between visits and a save holds; created at the first
    // visit (GetRoomState), nullptr for a room not visited. A room numbered MAX_ROOMS or above has none: it uses
    // Room::TempState.
    std::unique_ptr<RoomState> RoomStates[MAX_ROOMS];
    // The overlays and their animations (game/render/overlay.h)
    OverlayState &Overlays;
    // The move lists of the moving characters and room objects (game/world/move_list.h)
    MoveListState &MoveLists;
    // The animations of the GUI buttons, in the order they started (game/ui/button.cpp)
    std::vector<AnimatingGUIButton> ButtonAnimations;
    // The numbers and names that the script shaders and their instances take (game/dynobj/script_shader.h)
    ScriptShaderRegistry &ShaderRegistry;
    // The non-blocking videos (game/video/video.h)
    VideoState &Videos;

private:
    friend class CurrentGameScope;

    static Game *_current;
    // The number of CurrentGameScope objects that made another game current (IsCurrentAside)
    static int _asideDepth;
};

// Makes a game the current one (Game::SetCurrent) for the life of the object, and the game that was current again at
// its end: for a block that works on a game aside, such as starting it (StartGame) or ending it (EndGame). While a scope
// has made another game than the one that was current the current one, that game is aside (Game::IsCurrentAside).
class CurrentGameScope
{
public:
    explicit CurrentGameScope(Game &game) : _was(Game::SetCurrent(&game)), _isAside(_was != &game)
    {
        if (_isAside)
            Game::_asideDepth++;
    }
    ~CurrentGameScope()
    {
        if (_isAside)
            Game::_asideDepth--;
        Game::SetCurrent(_was);
    }
    CurrentGameScope(const CurrentGameScope &) = delete;
    CurrentGameScope &operator=(const CurrentGameScope &) = delete;

private:
    Game *_was;
    bool _isAside;
};
