# Definitions, live objects and the engine's contexts

The design of record of the engine's contexts (`EngineServices`, `Game`, `Room`), of definitions and live objects
(`XDef`, `XState`, `X`), of the field tables, of the save format and of restore and restart with two `Game` objects.
Each section states the design as it is in the code, the rules that follow, and the reason where a later session
could be tempted to redo a rejected option. What is planned and not built is marked "Not built", with its task.
The tasks are in PLAN.md (5.1, 5.1a, 5.8 to 5.15, 2.10, L.3); how each one went, with dates and measurements, is in
LOG.md. `AGENTS.md` is the short form of the rules here.

## 1. Where this started

Upstream's engine (`ags4`) keeps its state in about 200 globals, which the fork's phase 5 turned into contexts.
To map upstream's code onto the fork's:

- The globals most used were `game` (the `GameSetupStruct`), `play` (`GamePlayState`), `thisroom` (a `RoomStruct`),
  `croom` (a `RoomStatus`), `objs`, `charextra`, `guis`, `views`, `dialog`, `spriteset`, `gfxDriver`, `usetup`.
  Section 2 says where each went, section 3 how the types are named now, section 5 where `GamePlayState` went.
- **Nearly every "design" field is changed during play and saved**: 37 of `CharacterInfo`'s 40 data members, the
  options, cursors, inventory items, every frame of every view, dialog option flags and text, the whole of each GUI
  and control but the id, name, parent and events, in the room the region light and tint, walk-area scaling, masks
  and backgrounds. Only the audio clips and the event tables never change. This is why a definition cannot be the
  live object: the live object starts as a copy of the definition and the definition is never written.
- Upstream restores a save into the running game's objects, after destroying the room, the dynamic sprites and the
  managed pool; a failure after that quits. Nothing there starts a game without a save but `RunAGSGame`.
- Addresses tie the state to the process: the managed pool registers characters, GUI controls and script handles by
  the address of the globals; scripts import `&play`, `&palette[0]`, the `Static*Array` data; plugins hold
  `&game.chars[i]` (C4).
- Formats were described in more than one place: the game file read in Common and written by hand in the tools, save
  code as methods on Common records and in one file of 2,331 lines.
- `AGS.Native` (the editor's C++/CLI bridge) compiles `GUIMain`, `RoomStruct` and a `GameSetupStruct`; after 6.7 the
  editor reaches Common only through the C library (`ags_editor_native`, 6.7c), which keeps the GUI and font drawing
  native.
- Compile cost decides several choices below: about 2.4 s a file and 1.3 ms a line (MSVC, fit over `Engine/game`),
  so a file is only added for a reason and a header is light (section 9).

## 2. The model

### Lifetimes

Globals are placed by when they die.

| Lifetime | Class | Holds | Replaces |
|---|---|---|---|
| Game file loaded | `GameDef` (Common, `game_def.h`; never written after load) | the settings, the lists of `XDef` records, the compiled scripts | `GameSetupStruct`, its base, `LoadedGameEntities`, and `views`, `dialog`, `guis` as loaded |
| One play-through, until the next restore or restart | `Game` (Engine, `game/game_context.h`) | everything a save holds: the game's own state, live options and palette, the lists of live objects, a `RoomState` per room, overlays, move lists, viewports and cameras, the script heap (managed pool, script global data, the handle arrays) | `play`, `game.chars`, `charextra`, `guis`, `views`, `dialog`, `palette`, `scrObj`..., `Static*Array`, `pool` |
| Room loaded | `Room` (Engine, `game/world/room_context.h`; owned by `Game`) | the room's `RoomDef`, the working copies of masks and backgrounds, the room script instance, the bound `RoomState` | `thisroom`, `croom`, `objs`, `walkareabackup`, `roomscript` |
| Process | `EngineServices` (`platform/base/engine_services.h`) | the platform and graphics drivers, the asset manager, the sprite cache, `EngineConfig`, `ResPaths`, the loop flags, the screen across rooms, the input and debug state | `gfxDriver`, `platform`, `AssetMgr`, `spriteset`, `usetup`, `want_exit`... |

The definition lives as long as the process: the game file is loaded once, `unload_game` runs at shutdown (and in
tests that start a game again in the same object). Nothing reloads it; see "One game file per process" below.

Each context has one accessor that returns the current instance through a pointer: `Game::Current()`,
`Room::Current()`, `EngineServices::Current()`. The point is that a test or a restore can make another instance
current while old code runs. There is no `GameDef::Current()`: every reader of a definition has its `Game`, and the
definition is `Game::Current().Def()`.

**A function that uses a context more than once takes a local reference at its top** (`Game &game =
Game::Current();`, `EngineServices &services = EngineServices::Current();`, `Room &room = Room::Current();`); one
use takes the direct form. A definition read more than once, or once inside a loop, is `const GameDef &game_def =
game.Def();` after the `game` local. **A loop does not reload the accessor**: a helper called for each drawn or
updated entity takes the contexts from its caller as its first parameters, in the order `Game &`, `Room &`,
`EngineServices &` (`update_object_scale(Game &, Room &, ...)`). The reason is the extra pointer load on the draw
and update loops; it was measured at a few instructions a function (LOG.md "5.1a step 4a"). No campaign against
`Game::Current()`: a function is converted when it is edited anyway.

### Placements that are easy to get wrong

- **`EngineServices` is in the host ring**. It names the graphics driver, the platform driver and the asset manager
  by forward declaration and holds the configuration and `ResPaths` by value, so `EngineConfig` lives in the host
  ring too. The game and composition rings include it; the script VM does not (`scriptExecutor` is a global of the
  script ring); the two base-ring files that use it (`util/timer.cpp`, `debug/debug.cpp`) are in the layering
  baseline. A new process-wide value is a member of it, not a global.
- **The sprite cache is `EngineServices::Sprites`.** The cache used to be constructed on a reference to
  `game.SpriteInfos`, which it writes for dynamic sprites, and the texture cache of `draw.cpp` bound to it during
  static initialization. Now the cache is told its table and callbacks after construction (`SetSpriteInfos`,
  `SetCallbacks`; a table of its own until then), the game attaches its table once at engine start
  (`init_sprite_cache`), and `Game::SetCurrent` attaches another game's table (section 8, "Dynamic sprites").
- **The palette is game state**: a save holds it, so it is `Game::Palette`. The graphics drivers convert 8-bit
  bitmaps through a pointer given once, when the driver is created (`IGraphicsDriver::SetIndexedPalette`), and the
  game changes the colors in place. No call at each place that changes it, no copy that could go stale.
- **The draw caches** (textures per character, object, GUI, overlay) are derived from a `Game` and belong to neither
  context: they stay with the render code and are rebuilt when a `Game` becomes current.
- **Globals that stay** are listed with a reason in `Script/check_layers.py` (`EXTERN_ALLOWED`): constants, the
  stateless script managers, the script ring's own state (`pool`, `simp`, `scriptExecutor`: the ring cannot reach a
  context; the pool of the current game is the global `pool`, section 8), the crash handler's values,
  `pluginReaders`. The check fails on any other `extern` variable in an engine header.
- **The process's values are not `Game`'s** even when they were declared there: see the three kinds in section 8,
  "A value that no save holds".

### Definition, state and live object

A live object is built from its definition. It starts as a copy of the definition's fields and adds what exists only
during play. Fields are declared once, in plain structs, and a class is assembled from them:

```cpp
struct CharacterDef   { ... };  // Common: what the game file says, the starting values
struct CharacterState { ... };  // Engine: what exists only during play
class  Character : public CharacterDef, public CharacterState { /* behaviour */ };
```

- `XDef` is the record the game or room file holds. A plain struct in Common, with no engine include; the tools
  link it. The engine never writes it after load.
- `XState` is the play-only fields, a plain struct in the engine. A type with no play-only field has no state
  struct, and a live type that holds nothing more than its definition is an alias of it (`using View = ViewDef;`)
  until it gains a member.
- `X` is the live class that derives from both. The engine's functions and the script API take this one.
- A class hierarchy (the GUI controls) gets one struct per level, so that no record is inherited twice:
  `GUIButtonDef` holds the button's own fields and does not derive from `GUIControlDef`.
- Two bases must not share a member name. `CharacterInfo` and `CharacterExtras` both had `flags` (different bits)
  and both had save methods; the state's is `RuntimeFlags`, and the save methods are gone.
- Where a live struct repeated its record, deriving removed the copy and the types were reconciled (`RoomObject`'s
  `x`, `num`, `baseline`, four `blocking_` fields against a `Rect`); where the copy was narrower, the one field has
  the definition's type and the places that narrowed implicitly narrow explicitly.
- A definition that scripts hold a handle to needs a live object even if it never changes: the audio clip is its own
  script object, because the pool, the script exports and the audio code hold the addresses of the live list's
  elements, so the list is built once per game and not resized.
- Fields have the fork's names (STYLE.md "Naming"), the script's or the Editor's name in a trailing comment where it
  differs.

This differs from upstream's #2058 sketch in one point: there the runtime `Game` inherits the loaded data and the
loaded instances are disposed. Here the definitions are kept and never written, which is what makes the rest
possible: a new game is a `Game` built on the `GameDef`, a restore builds a second `Game` and reads the save into it,
a failed restore leaves the running game untouched, and tests build a `Game` on a small `GameDef`.

### `Game`

- **`Game` is played from a definition it does not own.** It holds a `GameDef *` given to its constructor
  (`explicit Game(GameDef &)`) and does not derive from `GameDef`. `Def()` returns it `const`; `MutableDef()`
  returns it writable to `load_game_file`, `preload_game_data` and `unload_game` only (`Script/check_layers.py`
  `CALL_RULES` fails on a call anywhere else; the tests, which play the loader, may). The engine's pair is two statics
  of `game.cpp`, definition first; a test fixture owns a `GameDef` and builds a `Game` on it; `NewOnSameDefinition()`
  makes the second game of a restore. The compiler keeps "the engine does not write the definition".
- **The live list has the definition's name** (`game.Characters`, `InventoryItems`, `MouseCursors`, `AudioClips`,
  `AudioClipTypes`, `Views`, `Dialogs`, `Guis` and six control lists, `SpriteInfos`, `Options`, six values:
  `PlayerCharacterID`, `DialogBulletSprite`, the three `InventoryCursorHotspot*`, `DefaultLipSyncFrame`). The
  definition's is `game.Def().Characters`. So through a `Game &` a name is the live list, and nothing can write a
  definition by oversight. The `Room` does the same for its entity lists, below.
- **A game's start**: the live copies are made by `StartFromDefinitions` (`game/game_init.cpp`, first piece of
  `StartGameEntities`) and cleared by `unload_game`; `StartGame` runs `StartGameEntities`, `StartGameValues`,
  `ApplyTranslation`, the viewports and `SetStartingPalette`. A new game's state is the members' initializers (every
  constant; a test holds the printed `GameState` of a started game), the live copies, and `StartGameValues(Game &,
  const EngineConfig &, bool debug_mode)` (what the definition and the configuration decide), which writes the game
  alone and which `InitGameState` calls once the fonts are loaded. **A new starting value goes to one of these, never
  to `engine_init_game_settings`**, which sets up the engine for the game. What runs before a game starts reads
  `game.Def()` (`fill_game_properties`, `apply_debug_config`, `GameInfo`, the cursor-role functions).
- **Fix-ups of loaded data are the loader's**: a cursor's view past the game's views (`UpdateGameData`), an audio
  clip's id (`GameDef::ReadAudioClips`). The two audio channel counts, which no game file gives, are members of
  `Game`.
- **The sprite table**: `Game::SpriteInfos` is the table the cache is attached to and writes (sizes from the sprite
  file, dynamic sprites, `SPF_SURFACEACQUIRED`); `GameDef::SpriteInfos` keeps the game file's flags. It is copied in
  `StartFromDefinitions`, before the cache first writes it.
- **`GameState`** (`game/game_state.h`, `game.Play`) is upstream's `GamePlayState` less what section 5 moved out:
  the settings the script changes, play progress, blocking and transient state. The base class of the six blocking
  loops, which had that name, is `GameLoopState` (`game/game_loop_state.h`). The script's struct `GameState`
  (`agsdefns.sh`) and the save block "Game State" are other things with frozen names: the script reaches the fields
  through `CCScriptGame`'s offset switch, whatever they are called in C++. Three script switches with negative names
  (`DisableAntialiasing`, `DisableDialogParser`, `NoMultiLoopRepeat`) stay the script's `int` in the script's sense and
  the logic asks `ShouldAASprites()`, `IsDialogParserEnabled()`, `ShouldRepeatMultiLoop()`: a `bool` in the positive
  sense would be turned round twice per switch, at the script and at the save, and would not give a script back the
  number it wrote. `GameState` is an aggregate with a field table (section 6); its header is kept light, since the
  game context holds it by value.
- **The script timers are a class** (`ScriptTimerSet`, `GameState::ScriptTimers`): the one member that keeps an
  invariant (an id that is not negative, a timeout above 0, a timer that stops at 1 until it is checked). An
  aggregate may hold a member of a class type with private data as one row, with a `FieldValue` specialization
  beside the table.
- **Custom properties**: the values a script sets during play are the live object's `PropertyOverrides` (character,
  inventory item, dialog, audio clip, GUI and GUI control; a room's entity, and `RoomState::PropertyOverrides` for the
  room); the game file's are the definition record's `Properties` (one `FromDefinition` row each). A lookup takes both
  from the object (`get_int_property(ch->Properties, ch->PropertyOverrides, ...)`): the override, then the
  definition's value, then the schema's default.
- **Roles of a plain entity's fields**: `Saved` where a save holds it, `FromDefinition` for the rest, which means "as
  the game start gave it": a live plain entity is rebuilt from the definition when the game starts, not when a save
  is restored, and nothing writes those fields during play. A list of structs (`Loops`, `Frames`, `Options`) is
  `Saved` as a row whose elements carry the roles (section 6).

### `Room`

- **`class Room : public RoomStruct`** (`game/world/room_context.h`). `RoomDef` (`Common/game/room_def.h`, upstream's
  `RoomData`) is what the room file gives: its entity definitions, `RoomOptions` and `RoomEdges` are aggregates with
  field tables, each definition that has events declares its own `Events` table. `RoomDef` itself is still a class
  (it owns the images and a hand-written copy) and `RoomStruct` adds the same images as bitmaps: it stays in Common
  only while `AGS.Native` compiles it, then merges into `Room` (6.7e). Until then `Room` keeps the transitional
  shape: its live lists hide the definition's by name, and the room file's values are read through `room.Def()`.
- **`RoomState`** (`game/world/room_state.h`, upstream's `RoomStatus`) holds the live entities of one room number:
  `Objects` (`RoomObject : RoomObjectDef, RoomObjectState`), `Hotspots`, `Regions`, `WalkAreas` (each a `Def` with a
  `State`) and `WalkBehinds` (a `Def` alone: nothing of it exists only during play), the room's `PropertyOverrides`,
  its script data and shader handle. `Room::Objects`, `Hotspots`, `Regions`, `WalkAreas`, `WalkBehinds` point at the
  lists of the bound state (never null: at `TempState`'s when no room is bound), so `room.Objects[i]` is the live
  entity. `Game::RoomStates[]` holds a state per visited room number; a room numbered `MAX_ROOMS` or above uses
  `Room::TempState`.
- **Two lifetimes in one live entity.** A field of the definition part is either *kept*: the room state holds it
  between visits and a save holds it (an object's position, sprite, baseline, flags, name and blocking rectangle; a
  hotspot's `Name`; a walk-behind's `Baseline`; a walkable area's `FaceDirectionRatio`); or *given again*: the room
  file's value at every load of the room, whatever a script did during the visit (a region's light and tint, a
  walkable area's scaling, script names, events, interactions, properties, ids). `BindRoomState` is the one place that
  says which: a first visit builds the entities from the definitions (`StartObjectsFromDefinitions`,
  `StartEntitiesFromDefinitions`), a later visit or a restored state calls each entity's `RebindDefinition`, which
  takes the definition again but the kept fields. In the field tables the second kind is `FromDefinition`, and one
  test per entity type alters every row and checks both halves after save, restore and bind. Region light and tint
  and the scaling of the room that is loaded when a save is made are saved by "Loaded Room State".
- **An object has no second copy of its definition's fields** (`obj.X`, `obj.Baseline`, one `Rect BlockingRect`). Its
  frame offset (`FrameOffsetX/Y`) is `Derived`: computed at every `update_object_scale` from `View`, `Loop` and
  `Frame`, 0 for a plain sprite.
- **The room on screen** (what upstream keeps in `GamePlayState`) is `Room`'s: `LoadedWidth`, `LoadedHeight`,
  `BgFrame`, `BgFrameLocked`, `AnimBackgroundDelay`, `WalkableAreasOn`, `EnteredAtX/Y`, `EnteredEdge`, `BgModified`,
  `MaskModified`, `ScriptFinished`, reset by `Room::ResetPlayState()` where the game state is reset. None is kept per
  room between visits, so none is in `RoomState` (moving one there would make it persist). `LoadedWidth` and
  `LoadedHeight` are not the room's `Width` and `Height`: they are 0 until the first room is loaded and after
  `unload_game`, which the script's `game.room_width` shows in `game_start`. The number of the room on screen and the
  pending room change are the game's (`Game::DisplayedRoom`, `Game::RoomChange`): they exist while no room is loaded.

### The GUI

- **Every data member of the GUI classes is a field of a plain record with a table**, one `Def` (what the game file
  holds) and one `State` (what exists only during play) per level of the hierarchy: `GUIObjectDef/State`,
  `GUIDef/GUIState` (`GUIMain`), `GUIControlDef/State`, `GUITextStyleDef/State` (font, colors, alignment),
  `GUITextDef`, `GUIButtonDef/State`, `GUILabelState`, `GUIInvWindowDef/State`, `GUIListBoxDef/State`,
  `GUISliderDef/State`, `GUITextBoxDef`: nineteen records, in the classes' headers, their tables in the classes'
  sources. The classes stay in `Common/gui` (the editor's bridge draws previews from them) and derive from their
  level's records as **protected bases, with their accessors kept**: a setter marks the GUI for redraw, which a write
  to a public field would skip, and about 900 call sites keep their form. The save code and the tests reach a record
  through `Record<R>()` and `MutableRecord<R>()` (a base's template cannot convert a derived class to its record);
  each of the eleven classes declares the two. **A field added to a GUI class is a field of its level's record with a
  row, never a member of the class.** Three rows are `Opaque` for want of value operations (`GUIObjectState::Space`,
  `GUIDef::ControlRefs`, `GUIState::Controls`).
- **Roles**: `Saved` is what a script or the play changes (position, size, colors, flags, text, images, a list box's
  items, selection and top item, a slider's values, the control under the mouse and the pressed one, `Activated`, the
  transform, the shader, a button's image offsets, `PropertyOverrides`); `FromDefinition` the id, script name, a
  control's parent, a GUI's control references, a button's click action, a text box's flags; `Derived` the caches
  (current image and colors, metrics, the text to draw, the draw order), computed again after a restore by
  `UpdateDerivedValues()`, one virtual per level; `Transient` the input and redraw state (`Pushed`, `MouseOver`,
  `WasFocused`, `Changed`...).
- **`Game` holds live copies of the GUIs and controls** (`Guis`, `GuiButtons`, `GuiInvWindows`, `GuiLabels`,
  `GuiListBoxes`, `GuiSliders`, `GuiTextBoxes`; the same classes as the definition's), copied by `StartFromDefinitions`.
  `GUI::RebuildGUI` links each live GUI to the live controls before anything else reads them, and the pool registers
  the live controls' addresses. A `GUIMain` owns nothing through a pointer (its controls are named by reference and
  index, a control's parent by index), so the copy carries no pointer into the definition.
- **Not built, and will not be (5.1a step 5 part 3).** The live classes in the engine with the
  drawing as functions: `GameDef` holding whole definitions, the classes moved to `Engine/game/ui` (`GUIMain` becomes
  `GUI`, the namespace `GUI` `GUIUtil`), and a draw function in Common over a control's records, its draw state and
  a host interface for sprites, text and fonts, replacing the link-time hooks (twelve functions and ten members of
  the classes are declared in Common and defined once per host) and `GUI::Context`. It was rejected for cost: a live
  control holds its levels as separate bases, so each control type would need a whole definition for `GameDef`, a
  struct of references for the draw function and a draw state, about 25 types and 600 to 1,000 lines (an estimate)
  for a `GameDef` free of play state, and nothing a player, a script or the editor would see. The hooks
  stay as they are (6.7c): the engine, Common's tests and the editors' shared drawing
  (`Editor/Native/editor_drawing.cpp`) define them once each.

### One game file per process

`RunAGSGame` is not supported (an exception to C3). It was the only reason the loaded game file had a shorter life
than the process: the definition had to be torn down and read again in place, and every service that describes the
game (asset libraries, the sprite file, fonts, plugins, script symbols, the translation) had to be resettable. The
script function stays registered, so that a compiled game links, and a call ends the game with a game error;
`game.previous_game_data` is a plain script variable the engine never sets; a save made by another game file is
refused (`kSvgErr_GameGuidMismatch`). The script property `RestoredSaveInfo.RetryWithoutComponents` stays registered
and refuses the restore with a message that says so: it asked for the reload and never worked.

## 3. Names

The stem is the Editor's class name (`AGS.Types`). `ScriptX` handles, `CCX` managers, the Tools' `AGF::X` and
`DataUtil::XData` and the Editor's classes keep their names. `Data` is not used in Common because the Tools have it
(`DataUtil::GameData`, `CharacterData`...). Room entities carry the `Room` prefix. A field is declared once, in a
struct, and not redeclared by the class that derives from it. `EngineConfig` is upstream's `GameSetup` (`usetup`),
`GameDef` replaces the earlier `GameData`, `GameState` is what is left of `GamePlayState`.

| Entity | Upstream | Definition (Common) | Live (Engine) |
|---|---|---|---|
| Character | `CharacterInfo`, `CharacterExtras` | `CharacterDef` | `class Character : CharacterDef, CharacterState` |
| Inventory item | `InventoryItemInfo` | `InventoryItemDef` | `class InventoryItem : InventoryItemDef, InventoryItemState` |
| Cursor | `MouseCursor` | `MouseCursorDef` | alias `MouseCursor` |
| View | `ViewStruct`, `ViewLoopNew`, `ViewFrame` | `ViewDef`, `ViewLoopDef`, `ViewFrameDef` | aliases `View`, `ViewLoop`, `ViewFrame` |
| Audio clip | `ScriptAudioClip` | `AudioClipDef` | `class AudioClip : AudioClipDef, AudioClipState` (its own script object) |
| Audio type | `AudioClipType` | `AudioClipTypeDef` | alias `AudioClipType` |
| Font | `FontInfo` | `FontDef` | the font module's own copy |
| Dialog | `DialogTopic`, `DialogOption` | `DialogDef`, `DialogOptionDef` | `class Dialog : DialogDef, DialogState`, alias `DialogOption` |
| GUI and controls | `GUIMain`, `GUIButton`... | the records of section 2 | the classes keep their names (`GUIMain`...) |
| Room | `RoomData` | `RoomDef` | `class Room : RoomStruct` (merge: 6.7e) |
| Per-room state | `RoomStatus` | none | `RoomState` |
| Room object | `RoomObjectInfo`, `RoomObject` | `RoomObjectDef` | `class RoomObject : RoomObjectDef, RoomObjectState` |
| Hotspot, region, walkable area | `RoomHotspot`, `RoomRegion`, `WalkArea` | `RoomHotspotDef`, `RoomRegionDef`, `RoomWalkableAreaDef` | `RoomHotspot`, `RoomRegion`, `RoomWalkableArea`, each a `Def` and a `State` |
| Walk-behind | `WalkBehind` | `RoomWalkBehindDef` | `RoomWalkBehind` (a `Def` alone) |

`SpriteInfo`, `PluginInfo`, `ScreenOverlay`, `Viewport`, `Camera` and `MoveList` keep their names. The options-screen
class is `DialogOptionsState` (a `GameLoopState` in `dialog.cpp`), so that `Dialog` is the live dialog.

**`RoomStruct` is not a definition.** `RoomData` is the whole record, with the backgrounds and masks as pixel buffers;
the tools and the room file code use it, so it is `RoomDef`. `RoomStruct : RoomData` adds the same images as bitmaps
and is, by its own header, "the Room data class prepared for use at runtime": it is the bitmap half of the live
`Room`. It stays under its name while `AGS.Native` compiles it (6.7e).

**Why `Def` and not `Info`.** `GameSetupStruct` has a member `GameInfo`: the map of the game's descriptive texts
(title, developer), which is also a script type, `builtin struct GameInfo` with `GameInfo_GetTitle()` and its
siblings, frozen by C3, and the `v363_gameinfo` block of the game file. A class of that name for all the game data
would sit beside script functions that belong to another thing. In this code `Info` already means facts about a thing
(`SpriteInfo`, `PluginInfo`, the game texts), and this file calls the records "definitions" (Box2D's `b2BodyDef` to
`b2Body` and RimWorld's `ThingDef` to `Thing` name the same pattern). Staying `Info`: the game texts' member and
script type, `SpriteInfo`, `PluginInfo`. The cost is distance from upstream, whose #2058 says "`CharacterInfo` or
`CharacterData`".

## 4. Where serialisation goes

**A component describes itself; a dead format is not kept.** Two families, which never mix: **game data** is the
definitions (`GameDef`, `RoomDef`, the `XDef` records), written when the game is built and only read by the engine;
a **savestate** is the live objects (`Game`, `Room`, each `X` with its `XState`), written and read by the engine
during play. A savestate never contains game data: it holds what differs from it, and the engine never writes the game
or room file.

```
project files --tools--> game data --engine, at load--> GameDef --construct--> Game <--> savestate
```

| Format | Written by | Read by | Code lives | Described by |
|---|---|---|---|---|
| Project files (`Game.agf`, `Rooms/<n>/data.xml`; C5) | the Editor | the Editor, the tools | `Editor/AGS.Types`, `Tools/data` | C# properties; the XML rows of `xml_fields.h` |
| Game file (C1) | the tools: project structs to the file | the engine at startup, into `GameDef` | `Common/game` | each `XDef` record's own `ReadFromFile` (and `WriteToFile` for characters, inventory items, cursors, views, audio clip types and audio clips); the block structure in `main_game_file.cpp` |
| Room file (C1) | the tools (`crmbuild`) | the engine when a room loads, into `RoomDef` | `Common/game/room_file*.cpp` | that module |
| Savestate | the engine | the engine, into a second `Game` built from the `GameDef` | one writer and reader of every block in `Engine/game/save/savegame_blocks.cpp` | each record's field rows (section 6) in the struct's source file, and a function on the live class for what rows cannot say (handles, the derived fields to compute again); section 6a |

The rows of an `XDef` sit beside it in Common although the savestate code is in the engine: a row says what a field
is, not how a save stores it, and the tools can use the same rows to dump or compare records. The `...Savegame`
methods of the Common records and the engine structs are gone (5.8 step 1, 5.12). No step adds a file per component
(a file costs 2.4 s to compile).

**The game file's writers (5.8 step 2), as far as built:** a record that the tools write has `WriteToFile` beside its
`ReadFromFile`, the mirror of it (same order, the same padding and reserved slots), and the tools convert their project
struct to the record and call it (`MakeViewDef`, `MakeAudioClipDef` in `Tools/data/data_file_writer.cpp`): characters,
inventory items, cursors, views, audio clip types and audio clips. A reader that is not the inverse of the file is
written from what the record keeps (an empty loop's extra frame is not written; a clip's ID is the file's).
`GameCompat.RecordsAreWrittenAsTheyWereRead` reads the released game files of `Common/test/data/compat` and expects
each record's writer to give the bytes it was read from. **Not built:** the header (`GameDef::ReadFromFile`'s twin),
the GUIs and the extension blocks, which the tools write by hand: their writers would be methods of `GameDef` and of
the GUI classes, and the tools cannot link a `GameDef`, which holds the GUI classes by value. They stay so (the
user, 2026-12-01); the way to one writer of the whole file is a `GameDef` that holds the GUI's records and no GUI class
(PLAN.md L.5).

## 5. Where `GamePlayState` went

Upstream's `GamePlayState` was five things in one struct. Now:

| What it holds | Examples | Now |
|---|---|---|
| Settings the script changes, play progress | `text_speed`, `speech_mode`, the dialog-options and top-bar fields, `do_once_tokens`, `randseed`, the music queue | `GameState`, `game.Play` |
| Blocking and transient state | `wait_counter`, `messagetime`, `in_cutscene`, `fast_forward`, `shakesc_*` | `GameState` too, for now; some later to the blocking-loop classes |
| The current room | `room_width`, `room_height`, `bg_frame`, `walkable_areas_on`, `room_bg_modified`, `entered_at_x` | members of `Room` (section 2) |
| Per-object custom properties | `charProps`, `invProps`, `guiProps`, `dialogProps`, `guicontrolProps` | `PropertyOverrides` of each live object (section 2) |
| What outlives a restore | `voice_avail`, `separate_music_lib`, `enable_antialiasing`, the text language | `EngineServices::VoiceAvail`, `SeparateMusicLib`, `TextLanguage`, `TextLocaleName`; `ShouldAASprites()` reads `Config.AntialiasSprites` |
| Viewports and cameras | `_roomViewports`, `_roomCameras` | `GameViewports` (`game/render/viewport.h`), `Game::Viewports` |

The script's `game.` variable is read through `CCScriptGame`'s offset switch, not the C++ layout (C3).

## 6. Field tables

The fork already describes `Game.agf` (`xml_fields.h`) and the script bindings (`script_binder.h`) by rows. The same
for records: **field rows** say what each data member of a struct is, in the struct's source file. The names in the
code say *field*, not *property*: `PropertyDesc` and `Character.GetProperty` are the game's custom properties.

### Field rows

```cpp
// Common/game/character_def.cpp. The struct declares: static AGS::Common::FieldTable<CharacterDef> Fields();
constexpr FieldRow<CharacterDef> kCharacterDefFields[] = {
    Field<&CharacterDef::Baseline>("Baseline"),
    Field<&CharacterDef::ScriptName>("ScriptName", FieldRole::FromDefinition),
    OpaqueField<&CharacterDef::Events>("Events"),
};
static_assert(FieldsCoverStruct(kCharacterDefFields), "CharacterDef: a field has no row in kCharacterDefFields");
```

- **A row is a name, a member and a role** (`Common/util/field_table.h`, header only). The member gives the address
  and, through its type, the operations (`FieldValue<V>`: equal, print, alter, and the record's shape, write and
  read), which every row of that type shares: numbers, enums, `String`, points, vectors, maps and arrays of those have
  them, and so has a struct with a table of its own; a base class is one row (`BaseFields`); a member of a class type
  with private data is one row with a `FieldValue` specialization beside the table. A table has a name
  (`return {"CharacterDef", kCharacterDefFields};`), which with the rows' names is a part of the save format: both
  stay when the C++ name changes.
- **The role says what a restore gives the field.** `Saved`: a part of the state, a restored game has the value the
  saved one had. `FromDefinition`: the definition gives it, the object has the definition's value whenever it is
  built or loaded from it (a room's entity at every load of the room, a game's entity at the start of the game), and a
  save does not hold it (a region's light and tint, a walkable area's scaling, the script names). `Derived`: computed
  from other fields, a restore computes it again (a character's `EffectiveOffset`, `EffectiveAnchor`, `SpriteWidth`,
  `SpriteHeight`, `FrameOffsetX/Y`, `OffsetScale`: `Character::UpdateDerivedValues`, below). `Transient`: what the
  running game is doing now; a save does not hold it, and a new game and a restored one have the member's initializer
  or what the start gives. `Opaque`: not a value that can be compared or stored, listed so that the table is whole (the
  graphic space of a character, a room object and a GUI object: `Space`, two matrices and a box without a comparison).
- **The event tables are values** (`Interactions`, `Events` of a character, an inventory item, a room's hotspots,
  objects and regions, a GUI object): `FromDefinition` rows, compared and altered as the script module and the
  handlers' function names in order (one `FieldValue` for every type derived from `ScriptEventsBase`,
  `Common/game/script_event_fields.h`, which a table with such a row includes). A handler's `Enabled` and `Checked`
  are no part of the value: they are the engine's cache of whether the script has the function, filled as handlers are
  looked up during play.
- **One function computes a character's derived fields:** `Character::UpdateDerivedValues(const Game &)` gives the
  seven `Derived` fields and the graphic space from the other fields, the game's views, sprite table and options. The
  update calls it for the characters of the displayed room (`update_character_scale`, after the scaling), a restore for
  every character once the restored game is the running one (`UpdateRestoredCharacters`, from `EnterRestoredGame`).
  Only the running game can: a game aside has no sizes of the sprite file's sprites in its `SpriteInfos` before the
  exchange. So the start of a game and the read of a save into the second game compute the view lock's pair alone
  (`UpdateEffectiveValues`), and a new game's character has the rest from its first update. `GameEntities.
  RestoreComputesTheCharactersDerivedFieldsAgain` fails for a `Derived` row that the function leaves out. A room
  object's are still computed in two places (`update_object_scale`, `FinishRestoredRoomObject`; OPEN.md).
- **A row's role is about the member's own value.** For a member with rows of its own (a struct with a table, or a
  vector, plain array or `std::array` of such structs) `Saved` means "see its own rows", and any other role covers the
  whole member, every field in it at any depth. The comparison, the print and the alteration descend into a base,
  into such a member and, element by element, into such a list, so a difference is reported by field (`TintRed: 0 !=
  1`, `Loops[2].Frames[0].Delay: 3 != 4`); a list is never resized by `AlterFields`, its length being the
  definition's or its owner's and not a value of the table (two lists of different lengths give one line, `Loops: 2
  items != 3 items`); a list of plain values stays one value. So `ViewDef::Loops`, `ViewLoopDef::Frames` and
  `DialogDef::Options` are plain `Saved` rows whose elements carry the roles (a frame's `Sprite` is `Saved`, a loop's
  `FrameCount` is `FromDefinition`); a writer that walks the rows reaches every frame. `AlterFields(object, role)`
  alters the rows of one role, which is how a test of a load shows both halves: a `Saved` field keeps the altered
  value, a `FromDefinition` field comes back as the definition's.
- **`Transient` means one thing** after a restore: the field has a new game's value (section 8, "A value that no save
  holds"). No row keeps the running game's value.
- **One row per data member, never more.** The bits of `Flags` are not rows: for a comparison and for a save `Flags`
  is one integer.
- **What a row does not hold**, and why:
  - *the default*: it is the member initializer, as in `xml_fields.h`;
  - *a range*: nothing reads one, and the character's range-checked setters follow four policies (silent clamp,
    quit, warn and clamp, no check), so a range in a row could not replace them without changing behaviour. A range
    is added to the row type when something reads it (a check of a restored save, an inspector);
  - *script exposure*: a binding is a function per property with an address of its own, which plugins call (C4),
    and the script VM is a ring that Common cannot name. Script properties are bound from the member in the
    engine's binding table, not from the row;
  - *behaviour*: no change hook. The engine writes these fields directly in hundreds of places, so a hook would fire
    only for writes through the table and code would come to rely on what the engine's own writes never trigger.
    After a write through the table (a restore, an inspector) the live class recomputes its `Derived` fields in one
    function; a test compares them, so a forgotten one fails.
- **A field without a row does not build.** `FieldsCoverStruct` counts the members of the struct at compile time (the
  largest number of initializers its aggregate initialization takes) against the rows; it works with MSVC, GCC, Clang
  with libc++ and GCC 8.3 (the Debian 10 builder image). So **every `XDef` and `XState` is an aggregate**: no private
  data, no constructor written out, no virtual function. A struct that keeps constructors (`AnimFlowParams`,
  `ViewAnimateParams`) has a table without the count. The count does not tell two rows of one member from two members
  (`FieldsAreDistinct`, in the tables' tests, does) and does not see a live class's own members, so the live classes
  declare none (`Character` and `RoomObject` hold their graphic space in the state). A live class with two
  parts has a table of base rows (`RoomObject`: "Def", "State"), without the count; `RoomState`, `MoveList` and the
  overlays' states (`ScreenOverlayState`, `AnimatedOverlayState`: aggregates that their classes derive from privately,
  `GetState()`) have tables. Not yet: `RoomDef` and `GameDef` (private members, owned buffers; `RoomDef` with 6.7e).
- **An enum that is a field's type has a fixed underlying type** (`enum CursorRole : int`; a `static_assert` in
  `FieldValue`): a damaged save holds any number, and only then is every number a value of the enum.
- **The table is in the struct's source file**; the struct declares `static FieldTable<X> Fields();` with a forward
  declaration and no include. In the header the two character tables cost about 0.13 s on each of the 35 files that
  include `character.h`; in the source file they cost once. A table's rows live in a source that every target using the
  table links (`AnimFlowParams`' are in `move_list.cpp`: `engine_test` links a part of the engine).
- **No schema file.** A generator would have to run in every build system (CMake, the hand-written solutions, Xcode,
  Android) or its output be checked in with a drift check, and a generated struct is harder to read, to rename
  (`rename_fields.py`) and to port from upstream. With the count, the only thing written twice is the field's name, and
  the compiler guards it. One schema for C++ and C# stays unplanned (L.3).
- **What reads the rows**: `DiffFields`, `PrintFields` and `AlterFields` (tests; `SavegameContent.
  EveryCharacterFieldIsRestored` sets every saved field of a character, saves, restores and compares, and names a lost
  field; `EveryGameStateFieldIsRestored` does the same for `GameState`), and the save format (`WriteRecord`,
  `ReadRecord`, `SavedFieldsEqual`; section 6a), which adds the operations per value type, not per row. A row's name is
  a part of the save format since a save holds it: a renamed member keeps its row's name.
- **Script properties bound from the member** (5.9 step 3, the character): a property that only returns or assigns a
  member, or tests or sets one bit, is a row with a function template and no function of its own
  (`ScMethod<&FieldGetter<Character, &Character::Z>>("Character::get_Z")`, `FieldSetter`, `FlagGetter`, `FlagSetter`,
  `script_binder.h`; a path of members reaches `Pivot.X`). The instantiation is a plain function that takes and returns
  an `int`, a `float` or a `bool` whatever the member's width, since plugins call it as a C function (C4); the script
  object's type is a template argument, because a member of the second base is at another offset in `Character`. The
  template reads through a reference cast to the member's class: through `obj->*Member` MSVC adds a null test of the
  object, four instructions. A flag setter clears the bit and then sets it, the form most hand-written ones had; an
  `if`/`else` compiles to other code. A function is converted only when the code is identical (`Script/bind_fields.py`
  compiles both and compares; `Script/compare_bindings.py` proves the built engine): 74 of the character's 139, four
  flag setters of another form stay, and what has a check, a clamp, a view number plus one or a call after the write
  stays a named function.
- 5.9 is done when every `XDef` and `XState` has its rows (the build fails for a field without one) and a test compares
  two `Game` objects started from one definition as equal (the latter exists, 5.11 step 1).

**Not built:**

- *`GetEvents()` replaced by the member* (a part of 5.9 step 2 as planned): the accessor stays on the definitions,
  because the game file's reader of the event tables is one template over them and the GUI classes
  (`ReadScriptEventsTablesForObjects`, `Common/data/data_helpers.h`), and a GUI class holds `Events` in a record that
  is a protected base.
- *Script properties bound from the member, beyond the character* (5.9 step 3 built the character, above): the other
  51 types have 855 property functions, of which the templates reach 6 (`AudioClip`). The rest resolve a handle or an
  id to the live object first (90), call an accessor of a class with private data (154, the GUI classes), read a
  context without a script object (122, `Game`, `Speech`, `DialogOptions`), or do one of those after a validity check
  of the object (140); counted by a text classifier, 22 of 24 right in its last spot check. Reaching them takes a
  resolver and accessor templates, which is more than "a member or a bit": not designed.
- *5.9 step 4*, the drift check of `agsdefns.sh`, is built and needs no rows: `ScriptApiHeader.*` (`compiler_test`)
  compiles the header in every configuration a project can choose (each script API level, the strictness switches;
  the compiler keeps the names of unused imports under `SCOPT_KEEPUNUSEDIMPORTS`) and compares the imports with the
  registered names (`Engine/test/data/script_exports.txt`): every import registered, no setter registered for a
  `readonly` attribute, every registered name declared. What fails today is `Engine/test/data/script_api_drift.txt`,
  each name under its reason; the list is exact, so a fixed name must be taken out of it.
- *Layout rows* (5.8 step 3, optional): for the game file only, where C1 freezes order, width and padding, one loop for
  the reader and one for the writer so the two cannot disagree (`Int32<&CharacterDef::NormalView>()`, `Skip(2)`); saves
  need none. One plain property of a character is written by hand in twelve places in upstream's code (C# property,
  project struct, XML row, conversion, field, four stream lines, getter, setter, two binding rows, the `agsdefns.sh`
  line); with field rows, members bound to the script and the save format it would be nine.

## 6a. The save format

The fork's save format is its own and the only one the engine reads (5.12; PLAN.md C2 and D8). A file with upstream's signature (a save of an AGS 4.0 engine,
or of this fork before 5.12) is refused where the signature is read (`kSvgErr_OtherEngineFormat`), and there is no
legacy reader, no `ReadFromSavegame` method and no version per component.

### The design of 5.12

- **One revision number for the whole save, names inside it.** `SaveRevision` (`savegame.h`) is a plain counter (not a
  release number as upstream's `4000034`: the header already names the engine version that wrote the save, and the
  number changes more often than a release does). It goes up by one with **every** change of what a save holds: a row
  added or dropped (no reader code, only the number), a meaning that changed under the same name (one step in
  `UpgradeRestoredGame(Game &, SaveRevision saved)`, `savegame.cpp`, none today), a new layout of a hand-written
  block (a branch on the revision in that block's reader, which is given it, none today). The engine refuses a
  revision above its own, as it refused a newer component: without the bump on an added row an older build would read
  a newer save and drop what it does not know. The engine reads from `kSaveRev_LowestSupported` (5, `kSaveRev_ScaleFactor`)
  to `kSaveRev_Current`; revisions 1 to 4 were development builds' and are refused with a message that says why. The
  reason for one number: upstream had 67 version values in 16 enums, 69 version checks in the readers, 44 of which only
  read a field that was added, and the same release repeated across the enums since a change of meaning cuts across
  components.
- **A test holds the saved schema** (`Engine/test/data/save_schema.txt`, as `script_exports.txt` holds the script API)
  with the revision it was taken at: `SaveSchema.MatchesTheSnapshot` fails when rows changed without the number and
  prints the command that regenerates it. A meaning changed under the same name and shape is the one thing no test
  sees.
- **Adding a saved field** is adding its row, taking `kSaveRev_Current` up by one and regenerating the snapshot: no
  reader code, no version check.
- **Branches**: two branches that each change what a save holds both take the next number, so a save made by a branch
  build may be misread once the branches are merged. Accepted: **a save is promised to load from a commit on the main
  branch on**, not from a branch's test build. Considered and not taken: a list of named format features in the header
  instead of the number (a merge is then a union and nothing is renumbered; it costs a list of dropped field names kept
  for good).
- **Fixtures of earlier revisions** are whole saves written by the unchanged engine on the 4.0.0.30 fixture game before
  the revision went up (the unit tests write the current revision only). They are kept on the developer's machine,
  never in the repository: `.compare/save-revisions/<name>/agssave.001`, for which `Engine/CMakeLists.txt` adds a
  `compat_restore_local-<name>` case when the build is configured (none today: revisions 1 to 3 are not read). CI has
  none.
- **Only what differs from a new game is written** (below, "Entity lists"). Rows do not cover everything: managed
  objects, script global data, plugin data, bitmaps and the dynamic sprites keep writers of their own inside the
  container.

### The file

The signature `AGS Draconian saved game` (`SavegameSource::Signature`; upstream's is `UpstreamSignature`, so that an
upstream engine says "not an AGS save" instead of misreading the file), then the header: the revision, the file
format block (`SavegameFileFormat`: its size, flags and the offsets of the environment info, the user description and
the game data), the environment info (engine, version, game GUID, game name, game file, data version, color depth,
unique id), the user's text and image, so that a save list shows any save. Then `<Blocks>`, the blocks, `</Blocks>`.
A block is a name tag, a header of four `int32` (the header's size, the flags, whose one bit is deflate, the data's size,
its size inflated), the data and the closing tag; a block the selection leaves out is read past by its size, and a name
the engine does not know is an error. The sizes in a header are checked against what the stream holds before anything is
made of that size, and a deflated size above 1032 times the stored one is not believed (`kMaxDeflateRatio`). The header
comment of `savegame_blocks.cpp` holds the layout of each block.

### Records

`Common/util/field_record.h` and three operations per value type in `field_table.h` (shape, write, read), working on
memory: `RecordOutput` appends to a `std::vector<uint8_t>` and `RecordInput` parses a byte span; neither knows
`Stream`. A block of records is written into a buffer that goes to the stream in one `Write` (`WriteBlockData`) and read
whole into a buffer that its reader parses (`ReadRecordsBlock`); a block's functions take the `RecordOutput &` or
`RecordInput &`, never the stream, so a record read and a raw read cannot fall out of step.

- **A stored value is one of eight kinds** (`FieldKind`): an integer of variable length (every integer, bool and enum;
  zigzag, LEB128), a float, a double, a string, bytes, a list, a map (written in the order of its keys, so the same
  state gives the same bytes: upstream wrote the timers, the do-once tokens and every property list in the hash
  table's order), a record.
- **A record describes itself**: a block holds a schema, the names and shapes of its record types' saved fields once
  (`RecordSchema`, `RecordOutput::WriteSchema`, `RecordInput::ReadSchema`; the reader owns the schema it read and a
  second `ReadSchema` replaces it), then the values. The reader matches names (`ReadRecord`): a field the save lacks
  keeps the value its object had (a new game's), a saved field the engine no longer has is skipped by its saved
  shape, an order or an integer width that changed needs nothing.
- **A record holds the rows of role `Saved`**, by the rule of section 6: a `Saved` row over a member with rows of its
  own is a nested record, a row of another role is not in the save at all. A base class is a nested record, so a shared
  part is described once per block. A list of records keeps its length when it is read (the definition's): the elements
  both have are read and the difference is reported to the block.
- **A record set**: wherever a block holds an object it holds a counted set of records, each with its type's position in
  the schema before it (`ReadRecordSet`): a character is the set {`CharacterDef`, `CharacterState`}. A reader takes the
  types it knows and reads past the others by their saved shape, so a record type can be added to or dropped from an
  object like a field. Outside the records a block holds only its layout: counts of the items that follow, lengths of
  lists, indices.
- **A part of a record**: `GameState` is in two blocks, "Game State" holding every saved row but one and "Audio" holding
  `DefaultAudioTypeVolumes` (a restore that leaves the audio out must leave it too). `AddRecordTypePart` describes such
  a part and the three-argument `WriteRecord` writes it; a reader needs nothing.
- What a `Game`, a `Room`, a camera, a viewport or an audio channel holds outside a table goes through a small struct
  with a table (`SavedGameValues`, `SavedRoomValues`, `RestoredData::CameraData`; `savegame_internal.h`).
- What rows do not describe inside a block of records: the loaded room's changed backgrounds and masks, written by
  `WriteBitmap` into a scratch buffer and read by `ReadBitmap` from a `MemoryStream` over the block's bytes, through
  `WriteRaw` and `ReadRaw`; the reader checks a bitmap's stated size against what the block has left before it makes
  one.

### Blocks

`savegame_blocks.cpp` writes and reads every block, in the order its table `kBlocks` gives, which the readers depend
on (the managed objects after the entities they point to, the scripts' data before them, the move lists after the
characters and the room); the names, order and `SaveCmpSelection` flags are those of upstream's save components, which
is what lets the script's component selection work.

- **Fourteen blocks are records written from the field tables**: Game Info (the game's info map, for
  `validate_restored_save`), Game State, Audio, Characters, Dialogs, GUI, Inventory Items, Mouse Cursors, Views,
  Overlays, AnimatedOverlays, Room States, Loaded Room State, Move Lists.
- **Six are bytes that rows cannot describe** (bitmaps, the scripts' data, managed objects, the plugins' own bytes),
  each with its writer and reader side by side and no version: Dynamic Sprites (there is a second, alternate block
  of the same name that holds only the sprites objects own, for a selection without the dynamic sprites), Dynamic
  Surfaces, Script Modules, Managed Pool, RTTI, Plugin Data.
- **The "GUI" block** holds seven entity lists (the GUIs, then buttons, labels, inventory windows, sliders, text boxes,
  list boxes): the heads of all seven first (a list's length, for the GUIs each one's control count, which
  `RestoredSaveInfo.GUIControlCount` gives a script, and the script names, checked as the characters'), then one
  schema, then each list's objects that differ from a new game's, then the button animations (`AnimatingGUIButton`,
  every one: a new game has none). After an object is read the reader checks the saved numbers that the engine indexes
  with (`FinishRestoredGuiObject`) and the class computes its `Derived` fields again (`UpdateDerivedValues()`).
  A GUI class's record types are stated once (`GUIButtonRecords`...).
- **Room blocks**: a room state (a state of "Room States", and the temporary one inside "Loaded Room State") is the
  count of its objects (the reader sizes the list with it: a list of records keeps its length when it is read), then the
  record set {"RoomEntityNames", "RoomState"}. "Room States" holds the schema, the count of the states written (the
  rooms visited) and each as its room number and a room state. The move lists and overlays are lists of records with
  no baseline.
- **The buffers a restore writes for itself** (the components kept from the running game, the audio of a suspended
  game) are written in full, with no baseline: the suspended game's "Audio" block is read back into the running game,
  not into a new one.

### Entity lists

**An entity list holds only the objects that differ from a new game's.** `SaveGameState` starts a baseline game aside
(`StartSaveBaseline`, through `StartGameToReadInto`, the function a restore starts its game with, so that what the
writer leaves out is what the reader's game has) and the writer leaves out an object whose every record has
`SavedFieldsEqual` with the baseline's. The baseline is current only while it starts (a `CurrentGameScope` around that
call); the writer reads the running game as the current one and the baseline through a pointer (`WriteAll`'s
`baseline`), and `SaveGameState` ends it. It is made only when the selection has a block with an entity list
(`HoldsEntityLists`); if it cannot be started the save is written whole, with a warning.

- **Whole objects only**: an object the play changed is in the save with all its fields, one it never changed is the
  game's as the definition has it when the save is restored. After a patch of the game an untouched character has the
  patched definition and a played one keeps its saved state, never a mix of the two inside one object.
- **An entity's record types are stated once** (`EntityRecords<CharacterDef, CharacterState>`, `savegame_blocks.cpp`),
  which gives the block's schema, the write, the comparison and the read (`RecordIn<R>(object)` takes a record from an
  object whose records are public bases, `Record<R>()` for a GUI object; a block with several entity lists whose
  objects share record types states its types with `DescribeEachOnce`). A record type added to an entity goes there: a
  type that missed the comparison would leave a played object out of the save.
- **What a new game's entity gets at its start goes into `StartGame`**: a value given anywhere else is missing in an
  object that a save left out. The start computes a character's `ID`, `IdleTimeLeft`, `FullStepX`, `Loop` and the
  player's starting inventory from the definition: a baseline has to be a started game, not the definition. The
  reader's steps for an object it reads (`FinishRestoredCharacter`, `GiveDefinitionTexts`) hold for an object left out
  from its start (`StartGameValues`, `StartFromDefinitions`).
- **Not left out**: the "Game Info" and "Game State" records, cameras, viewports, the playing channels. A new game has
  no room state, overlay or move list, so those blocks write every object.
- **An empty schema**: a block that writes no object writes a schema of no type at the schema's place
  (`kEmptySchemaWithoutObjects`), which a reader reads as any other.
- **Floats are compared with `==`**: a field at -0.0 against a new game's 0.0 is equal and comes back as 0.0; a NaN
  equals nothing, so its object is written.
- **A dialog option's `Text`** is saved only while a script has changed it (`DFLG_TEXTSET`), which a row cannot say:
  the text is blanked in the copy the block writes and the definition's is given back after the read
  (`GiveDefinitionTexts`).

### Names are a check, not a key

A save holds an object under its index, and so does every other number in it: a script's variables, a character's
`Following`, an inventory array, the pool's handles of the static objects. Matching by script name would move an object's
own state to its new index and leave all of those on the old one, and the numbers in script variables cannot be found.
**So the index is the key and the script name is a check**: the
lists of characters, inventory items, dialogs and mouse cursors hold the script name of every object of the saved list,
written or left out, after the length and the counts and before the schema (`WriteListNames`, `ReadListNames`; one
`NamedList` per list gives the message's name and the definition's script name), and the GUIs and their controls hold
theirs in the "GUI" block. The reader and the prescan compare them with the game's definition for the indices both have,
exactly: a difference is `kSvgErr_GameContentAssertion` whatever the restore's flags and whether or not the script has
`validate_restored_save` ("Mismatching Characters: #2 is "cBob" in the save and "cGuard" in the game."); a prescanned slot
is left out of the script's list. A list that grew at its end loads as before (where the count's rule allows it). The
accepted cost: a script name renamed by a patch refuses the saves made before it, since a rename cannot be told from a
reorder. No names for views and audio types (the game data has none) and the audio clip of a channel.

**A room's entities are checked the same way.** A state's entities hold their script names in their definition part
(`FromDefinition`: the room file gives them at every load); the writer puts them into the "RoomEntityNames" record
(`SavedRoomNames`), the reader gives them to the entities. `CheckRestoredRoomNames` (in `ReadSaveIntoGame`, before the
games exchange) reads each such room's file without its images (`ReadRoomFileScriptNames`, `room.cpp`: the main block,
`ObjScNames`, `v400_areanames`, into a `RoomDef` of its own, since the read game is current aside) and refuses the
restore at the first index where the save and the file differ ("Mismatching Room 5 Objects: #2 is ..."); a list that
grew at its end passes; a room file that cannot be read is a warning. **Not at the room's entry**, where the restore can
no longer be refused, and **not in a prescan**, which would read every visited room's file for every slot.

### Every saved count is checked before it is used (5.13)

A byte-block reader checks a saved count against the block's size before it makes a list of that length or loops over
it (`CheckSavedCount`), and a block of records is read from memory so that its reader checks every count against what the
stream has left before it allocates (a stream that inflates as it reads cannot tell). A saved slot or handle is checked
against a bound before a table grows to it: `kMaxSavedSlots` (65536) for an overlay's ID, an animation's overlay ID, the
move lists' length and a dynamic sprite's slot above the definition's sprites, 2^22 for a managed handle
(`kMaxRestoredHandle`, `managed_object_pool.cpp`). A saved number that the engine will index with is checked while the
save is read, where a refusal lets the running game go on (`CheckRestoredCursor` in `ReadSaveIntoGame`), not after the
exchange. An enum that is a field's type has a fixed underlying type (section 6).

### Values that the restore's room load must not take

`load_new_room` sets a room up as entered, which a restored game is not. A value that it assigns and a save holds goes
into `KeptAcrossRoomLoad` (`savegame.cpp`): the script timer, the mouse's bounds, `Room::AnimBackgroundDelay`,
`GameState::BgAnimWait`, `Room::EnteredEdge`, `GameState::PlayerRegionID`. Not kept, by design: the loaded size (the room
file's) and what `RebindDefinition` gives again.

### Guards

`RoomSaveBlocks.WholeGameComesBackTheSameThroughTheBlocks` (every saved field of a game altered through the tables),
`SaveSchema.MatchesTheSnapshot`, `restore_flow` (section 8), and `compat_game_<release>`, in which the engine runs a game
built by a released 4.0 editor (`Common/test/data/compat/<release>/game.ags`), lets it save and restores that save.
**The save reader's fuzz target** is `Engine/test/save_fuzz.cpp` (Clang's libFuzzer with ASan and UBSan,
`prepush.py --only fuzz`, `--fuzz-seconds`): it reads each input as a whole save file into a game aside of the tests'
game (`Engine/test/test_game.h`); a finding is a crash, a sanitizer report, a time-out or 2.5 GB of memory. Run it after
a change to a save reader or to the format.

## 7. Shared parts

The overlap between entity types, by meaning, from a field-by-field comparison:

| Part | Fields | Who has it | State of the logic |
|---|---|---|---|
| Identity and interaction | id, script name, name, events, custom properties | room entities share `RoomObjectBase`; characters, inventory items and GUI objects repeat it | properties share helpers; the cursor-mode dispatch of characters, objects, hotspots and inventory items is one function (`RunModeInteraction`, `game/event.cpp`); the region's is no cursor dispatch |
| Graphic properties | tint (5 values and flags), opacity, blend mode, rotation, pivot, shader | characters, room objects, overlays; GUI objects have four of them | setters are copies with the same range checks; only blend-mode validation is shared (one implementation of the tint family was longer than the copies) |
| View animation | view, loop, frame, wait, `ViewAnimateParams` | characters, room objects, animated buttons, animated overlays | objects, buttons and overlays tick through `StepViewAnim` (the wait, `CycleViewAnim`, the next wait; a frame's sound and event only when the frame number changed); the character has its own tick (speech, idle); the cursor has its own loop |
| Movement | move list slot and handle | characters, room objects | both call `do_movelist_move`; the stage loop is copied |
| Blocking rectangle | x, y, width, height | characters, room objects | one function, `BlockingRectAt`: centred under the sprite in both (on `X`, and on `X + Width/2` for the object, whose default anchor is its left edge), the set height in rows, 6 rows by default |
| Frame sound | volume, panning, speed | characters, room objects | the call is shared (`CheckViewFrame`); the volume, panning and speed passed follow each type's properties |

**The data is shared** (5.1a step 2): the play fields that a character and a room object both have are declared once in
`Engine/game/world/entity_state.h` as plain aggregates with tables and bases of `CharacterState` and `RoomObjectState`:
`GraphicState` (tint, scale, rotation, pivot, shader, sprite size, drawn size; the scale is a float factor that every consumer reads as its nearest whole percent, `ScalePercent`, until F.2 uses the fraction), `ViewAnimState` (`Loop`, `Frame`,
`AnimWait`, `Anim`), `MoveState` (`MoveListID`, `MoveListHandle`, `kNoMoveList`, the one predicate `IsMoving()`),
`FrameSoundState` (volume, panning, speed). `FrameOffsetX/Y` stayed in each struct. The blocking rectangle is not shared:
the object has a `Rect`, the character four fields (PLAN.md 5.1a step 2, "for a later review"). The view, the opacity,
the graphic anchor's default and the flags differ between the two types and are not shared. **In the save format a shared
part is one nested record**, written by its rows wherever it is used (section 6a).

**What differs under the same name, each a behaviour question**: scale (percent as `int16` on characters and objects, a
float factor on overlays and GUIs); flag polarity (`CHF_NOINTERACT`, `NOBLOCKING`, `MANUALSCALING`, `NOLIGHTING` against
the positive `OBJF_` forms); "none" values (no view is -1, `UINT16_MAX` or a quit; not moving is 0 on both,
`MoveState::kNoMoveList`); default anchor ((0.5, 1), (0, 1), (0, 0)); setter side effects (`SetObjectBaseline` marks the
object changed and the character's baseline is bound from the member). The differences in behaviour that a script
could see were read in the code, pinned by tests and decided by the user: PLAN.md 5.10's table (D1 to D21).

**The logic (5.10)**: today's behaviour of the five operations is pinned per type, differences included (74 tests; a
script fixture, `RecordingScripts` in `Engine/test/test_game.h`, whose functions record that they ran), and the
`Run...Interaction` dispatch is one implementation (`RememberUsedInventory`, `RunModeInteraction`,
`IsInteractionAvailableFor`): each type keeps its entity check, its `ObjectEvent` and, for the hotspot, its walk
between the used item and the handlers. With the differences decided, the view animation's tick (`StepViewAnim`) and the blocking rectangle
(`BlockingRectAt`) are one implementation each. **Not built**: the tint family (one implementation was longer than
the copies), the two move starts (too different for one function) and the scale of characters and objects as a
float (PLAN.md 5.10 item 5). The script functions stay per type (C3) and call the shared code.

## 8. Restore and reset with two instances (5.11)

| Obstacle | Way through |
|---|---|
| The managed pool registers objects by the address of the globals | one pool per `Game`; the global `pool` is the current game's |
| Scripts import `&play`, the static arrays, `&_sc_PlayerCharPtr` by address | a restore already unlinks and relinks the scripts; the exports are registered again after the exchange |
| Plugins hold `&game.chars[i]`, `&scrObj[i]` | **exchange the contents** (chosen from three ways shown as code: this, switching the pointer, one game with an in-memory snapshot). Exchanging the contents element by element (not the vectors' buffers) keeps the addresses (C4), but the pool filled during the read maps handles to the second instance's addresses and must be rebound. Switching the current pointer keeps the pool right and moves the addresses, so plugins would have to fetch their pointers again after a restore |
| Script global data is copied into the live instances | it is read into `RestoredData` first; it becomes part of the `Game` |
| `validate_restored_save` runs in script with the restored state live | exchange, validate, exchange back on a refusal: with two instances a rollback is the same operation |
| Dynamic sprites live in the sprite cache | each `Game` owns its dynamic sprites (below) |
| Audio channels, draw caches | rebuilt after the exchange |
| The loaded room | each `Game` owns its `Room` |

### Two ways to change the game the engine works on

- **The current game is switched** (`Game::SetCurrent`, in a block through `CurrentGameScope`) to work on a game
  *aside*: to start a second game, to read a save into it, to end it. The switch moves everything that is "of the
  current game" in the process: `Game::_current`, `Room::_current` (the game's own `Room`), the managed pool, and the
  sprite cache's table and dynamic set. Nothing that the engine shows, plays or exports to scripts is touched while a
  game is current aside: no room is loaded, nothing is registered with the script system (`simp`), no plugin hook runs,
  the draw and texture caches are not notified.
- **The contents are exchanged** (`Game::ExchangeContents`) to make a second game the *running* one: the running `Game`
  object keeps its address, so what scripts (`simp`), plugins, the graphics driver and Allegro hold stays valid (C4), and
  going back is the same call.

**Working aside is silent.** While a `CurrentGameScope` is open (`Game::IsCurrentAside()`), the draw module ignores what
the game does: a sprite freed or replaced in a game aside drops no texture and calls no sprite user, a script shader
disposed there deletes no driver shader. Sprite numbers and shader numbers are per game and the caches are keyed by
number: without this, ending a refused game would delete the running game's shader of the same number. Code reached
aside must not load a room, export to the script system, call a plugin or touch the driver (only `ExportGameEntities`,
once, gives addresses to the script system). The driver's shader programs
and instances are derived from the running game's script objects: all are deleted when a game is suspended and built
again by `RestoreShaders` when one is entered or resumed.

**Everything a play-through changes is a member of `Game`** (or of its `Room`), because a save is read into another
`Game`: the room states (`RoomStates`), the overlays and animated overlays, the move lists, the GUI button animations,
the script shader registry, the video objects, the script handles of joysticks and touch pointers, the audio clips'
handles (`Handles.AudioClips`), the drawing surfaces of dynamic sprites, and the room's drawing surface handles. **A
module static with game state is a defect.** What the engine is doing *now* stays process-level, because a restore
starts only after the scripts were aborted and the blocking states shut: the wait state, the dialog in progress, the
executing scripts, the built-in dialogs. Derived state stays with its module and is rebuilt: draw and texture caches,
walk-behind columns, the pathfinder, the light table, `GUI::Context`.

**The managed pool.** The script ring's global `pool` is the pool of the current game; a game that is not current keeps
its pool in the `Game` (`Game::SetCurrent` exchanges the contents of the two `ManagedObjectPool` objects). The VM's
accesses to `pool` do not change, so there is nothing to measure on that path. A pool holds the addresses of its own
game's static script objects (characters, GUI controls, `ScDialogs`...). After the contents of two games are exchanged,
each pool is **rebound by address**: for every static object of the lists that both games have, the address in one game
is replaced by the address at the same place in the other (`ManagedObjectPool::RebindAddress`). By address and not by
handle, because no list records the handles of audio channels, audio clips, regions, walkable areas and walk-behinds.

**The room.** A game is *suspended*, not unloaded, when another takes its place: its room stays loaded in its `Room`,
and only what the engine derived from it is released (draw data, the background's texture, the names of the room's
entities and the room script's exports in `simp`). Resuming is the reverse. This is what lets a refused restore return to
a room with its overlays, modified backgrounds and running moves; unloading it would need a full snapshot, which was not
chosen. The two `Room` objects are exchanged by pointer: no address into a room is promised across a room change.

**Scripts.** The script instances (`Game::Scripts`) belong to the running `Game` object and are never exchanged: they are
the linked program, and their addresses are in `simp`. Their global data is game state: a game that is not running holds it
as byte buffers (`Game::ScriptData`), and the exchange swaps the bytes in place. **The image of a restored game is the
running game's data with the save's written over it, module by module** (`CaptureScriptData`, `ReadSaveIntoGame`): a
module that the save lacks, or the tail of one that the save holds shorter, keeps the running game's data. The reason: a
module added by a patch has the state that `game_start` gave it, which the compiled data would not have, since
`game_start` does not run after a restore. The cost: a pointer variable of such a module holds a handle of the pool that
the restore replaced, which resolves to nothing or to another object (OPEN.md). An image that holds nothing is a new game's:
every instance gets its compiled data (`RuntimeScript::ResetGlobalData`), which a restart needs.

**Dynamic sprites.** `DynamicSpriteSet` (`Common/gfx`) is a slot to bitmap map, one per `Game` (`Game::DynamicSprites`,
saved and restored with the game, destroyed with it); the slot's size and flags are in the game's `SpriteInfos`. The sprite
cache marks the slots of the attached set in its slot table and answers `operator[]` for them from the set, so **the cache
stays the one lookup for every sprite number** (a dynamic sprite's number is valid wherever a sprite number is, C3); the
sprite file's sprites keep the cache's storage, limit and eviction (an asset cache that lasts as long as the game file and
holds nothing a save needs). `SpriteCache::SwitchGameSprites(table, set)` attaches another game's pair and carries the
asset sprites' infos over (the cache writes a sprite's size and color depth into the attached table when it is first
loaded, so a table that was not attached is stale). The save's reader puts a sprite into the set of the game aside, which
notifies nobody; the textures of dynamic slots are dropped when a game is suspended. The original target was a separate
sprite asset service in `EngineServices` for the static sprites with a lookup in front of both; what is built is the
attached-set arrangement above.

### What `ExchangeContents` does with each member

| Members | How |
|---|---|
| `Play`, `Viewports`, `RoomChange`, `Speech`, `TextLayout`, `Cursor`, `BuiltinDialogs`, `Events`, `DynamicSurfaces`, the scalars (`PlayerCharacterID`, `DisplayedRoom`, `Paused`, `FramesPerSecond`...), `Options`, `Palette`, `MainColTable`, `ScPlayerCharPtr` | swapped as values; the member's own address is what others hold |
| the lists by definition index: `Characters`, `InventoryItems`, `MouseCursors`, `AudioClips`, `AudioClipTypes`, `Views`, `Dialogs`, `Guis` and the six control lists; every vector of `Handles` (the inner ones of `GuiControls` too) | element by element, sizes equal by construction (both games started from one definition); the pool, `simp` and plugins hold element addresses |
| `SpriteInfos`, `DynamicSprites`, the room states, overlays, move lists, button animations, video objects, shader registry | contents swapped; then the cache is given the pair again and the asset infos are carried over |
| the `Room`, the pool | by pointer and by contents; the pools are rebound |
| `PlayerChar`, `Speech.FaceTalkChar`, the GUIs' pointers to their controls | fixed up after the swap (same index in the own lists; the GUIs linked to their own controls again) |
| `Scripts` (instances), `ScSystem`, `ScMouse`, `LipSync.Lines` (the voice pack's), the `Sc*` script objects (an id each, equal in both), `_def`, `LoadedDataVersion` | not exchanged: the process's or the definition's, the same in every `Game` |

**A member added to `Game` must be placed in one of these rows**, and changed in the test of the exchange (5.14):

- *The `static_assert` on `sizeof(Game)`* in `game_exchange.cpp`, for the Windows x64 Release build, fails until the new
  member is handled there and the number is updated. It does not see a member that lands in padding, one that another
  platform's or configuration's `#if` adds, or a field added to `OverlayState` (behind a pointer), `LipSyncState` or
  `ScriptHandles`, the three structs that are exchanged field by field.
- *The test* `GameEntities.ExchangedGamesHoldEachOthersContents`: two games, every exchanged member changed differently in
  each (`ChangeEveryGroup`), exchanged and compared both ways, then exchanged back (`ContentLines`); the members that stay
  are expected to stay. Every statement of `ExchangeContents` that exchanges, rebinds or fixes up something fails a test
  when it is taken out (101 statements, each switched off in a scratch build; LOG.md "5.14"). It guards the members that
  it changes: a new member gets a change in `ChangeEveryGroup` and a line in `ContentLines` by hand, and where the
  `static_assert` does not fire, nothing but this rule asks for it.

### The restore, in order

`RestoreGameState` (`savegame.cpp`):

1. *Start a second game* from the running one's definition, aside (`NewOnSameDefinition`, `StartGameToReadInto`: `StartGame`
   with the live copies, the GUIs linked, the script objects registered in its pool, `StartGameValues`, the primary
   viewport, then the clearing a restore has always done before reading, on this game alone).
2. *Read the save into it*, aside (`ReadSaveIntoGame`; the plugins' data is kept as bytes, not delivered). In order: the
   blocks, `UpgradeRestoredGame`, `CheckRestoredCursor`, `CheckRestoredRoomNames`, the scripts' data image. An error here
   ends the second game and returns: **the running game was not touched** and goes on. **A component that the restore does
   not take from the save** (the script's `OPT_SAVECOMPONENTSIGNORE`: audio, dialogs, GUI, cursors, views) **is taken from
   the running game**: those components are written from it into memory and read into the second game by the same block
   code, so they keep their current state across the restore (an ignored audio component still leaves the music playing:
   the channels are not stopped).
3. *Suspend the running game* (`SuspendRunningGame`): the fade-out and the room's leave events (they run after a successful
   read, not before it), its room suspended, its audio stopped and kept as the "Audio" block in memory, the plugins' data
   kept if the game has `validate_restored_save`, its scripts unlinked. `EngineServices::GameRestoredCount` goes up here.
4. *Give the restored game what it keeps from the running one* (`KeepAcrossRestore`: two options, below) and *exchange the
   contents*.
5. *Enter the restored game* (`EnterRestoredGame`): the plugins' data delivered, the scripts linked, the room loaded
   (`LoadRestoredRoom`, with `KeptAcrossRoomLoad`), audio started, GUIs, viewports, then `validate_restored_save` with the
   restored state live, then the plugins' post-restore event.
6. *Refused* (the script cancels, or step 5 fails): what step 5 built is released (`LeaveEnteredGame`), the contents are
   exchanged back, the first game is resumed (`ResumeGame`: room, audio and plugin data as kept, a fade-in as after a
   restore), the second game is ended, and the error is returned to a game that goes on. *Accepted*: the first game, now
   aside, is ended (its managed objects disposed while it is current, so that their managers free its own sprites, overlays
   and files).

**What a script, a plugin or a player can see that is not as in upstream**:

- a restore that fails while reading no longer fades out or runs the leave events, and the game goes on (the error is shown
  with `Display`); a save whose managed pool is cut short gives an error where it ended the engine;
- a refused validation returns to the game instead of quitting; the error is shown while the screen is still faded out, then
  the game fades in as after a restore, and the plugins are told that the room is entered again if the refused game had loaded
  one;
- a game with `validate_restored_save` has its plugins asked for their save data at each restore (the copy kept for step 6);
- the plugins' restore event comes after the whole save was read and the contents exchanged, not in the middle of the read; the
  plugins' managed-object readers still run while the save is read aside (they register objects in the pool being filled);
- every restore reads into a new game: a save with fewer entities than the game goes to the script's validation with the
  missing entities in their starting state; there is no reload of the game file (`RetryWithClearGame` and its flags are
  deleted);
- when the GUI component is ignored, the buttons' animations stay; the joysticks' and touch pointers' script objects are made
  again on demand; the words of the last parsed sentence are the save's alone;
- a restore asked for in a room's "before fade-in" event no longer runs `validate_restored_save` and `on_event` as if inside
  that event; an animated mouse cursor starts at its first frame; the built-in dialogs' row height follows font 0 as loaded
  now, a translation's override included.

### A value that no save holds is one of three kinds

The kind decides where it lives.

| Kind | Where it lives | At a restore | At a restart |
|---|---|---|---|
| the process's or the screen's: true of the engine as it runs now, whatever game is played | a member of `EngineServices` | untouched | untouched |
| game state that a save should hold and does not yet | a member of `Game`, copied by `KeepAcrossRestore` (nothing today) | the running game's | a new game's |
| a new game's: what the running game was doing, or what the start computes | a member of `Game`, a `Transient` or `Derived` row | a new game's | a new game's |

The process's values: `RoomChangeCount` (code up the stack compares it across a call to tell that the room under it was
replaced, so it only grows: a new game's count would be 1 after its room load, the same as a running game's in its first
room, and the old frame's events would go on in the restored room), `Screen.IsFadedOut` (the screen is black because the
game that ran faded out; the next game fades in from it), `Screen.InRoomTransition`, `Screen.SavedViewportBitmap` (the
picture a crossfade or dissolve fades in from), `GammaAdjustment` (the player's setting, which the graphics driver holds; a
save has never held it), `EventClaimed` (the claim state of the event the engine is dispatching now: a module that runs a
restore claims it, so that no other module handles the same key or click in the restored game). `GameRestoredCount` counts the
times the running game was replaced, a restore and a restart both adding one; `RunScriptFunction`, `RunEventInModules` and
`new_room` compare it across a script call and stop when it changed (a restore or a restart may have replaced the game under
them).

`KeepAcrossRestore` copies two options only, kept on purpose whatever the save: `OPT_SAVECOMPONENTSIGNORE` (the mask that
governed this very restore) and `OPT_AUTOTRANSPARSERSAID` (which follows the translation in use). The restricted options, which a
script cannot set, are the game's: a save does not give them. Derived values are computed, not copied: `Play.OverlayCount` is
counted by `restore_overlays`, which also gives the restored overlays their draw indexes; the values that the translation in
use gives a game (the error text, `NormalFont`, `SpeechFont`, right-to-left and the alignments, the parser's auto-translation)
are written by `ApplyTranslation(Game &)`, which `init_translation` calls for the running game and `StartGame` for a new one.

### A restart from the definition

`RestartGame()` (`restart_game`, `game.cpp`) restores the restart point's save if it exists; otherwise it starts a new game
from the `GameDef` by the restore's mechanism, with no save file (`RestartGameFromDefinition`):

1. *A new game aside*: `StartGame` on the running game's definition. Its script data image is empty, so the exchange gives every
   script instance its compiled data. An error here leaves the running game untouched. A restart before the first room is loaded
   (in `game_start`) is refused: the new game's `game_start` would ask again.
2. *The running game suspended* as for a restore. Nothing can refuse after this, so nothing is kept for a resume.
3. *The contents exchanged.*
4. *The new game entered* (`EnterNewGame`, `game_init.cpp`): what the process takes from a game that starts (a new random seed,
   the scripts linked, the palette on screen, the GUI module's options, the fonts' render mode, the game speed, the window's
   title, the mouse's bounds, the audio's master volume), then `BeginNewGame`, which the engine's first start runs too
   (`game_start` in every module, the player's room loaded, `first_room_initialization`).
5. *The game that was running ended.*

**What a game needs at its start goes into `StartGame`**, or it is missing after a restart (the characters' inventory lists
by `FillInventoryLists` in `StartGameValues`, the translation's values). Not repeated at a restart: the script exports, the
plugins' start, the fonts, the script instances' creation. **Plugins are not told of a restart and keep their own state**: the
plugin API has no event for it (C4), and a restart point's restore gives them the point's data, so a game with a plugin that
holds game state sets a restart point.

### Tests

Unit tests (`Engine/test`): the set and the cache; two games switched and exchanged, compared by their field tables, with
handles resolving to the running object's addresses after the exchange; a save read into a second game equals the game that
wrote it; a truncated save leaves the running game as it was; a game exchanged in by a restart equals a newly started one;
`KeepAcrossRestore` leaves a new game's values but the two options. The test game `Engine/test/data/restore_flow`
(`ctest -R restore_flow`; its `make_fixture.py` rebuilds it) runs a truncated save, a refused one, one with a component
ignored, a plain one, a restart with and without a restart point (the scripts' variables have their compiled values,
`game_start` and the room's enter events ran again, a new dynamic sprite gets the first slot again), a restore after it and a
restore asked for in a room's leave event. **Not covered by a test**, to try in a real game before a release: the audio and the
plugins' data given back after a refusal, videos, script shaders, an 8-bit game's palette after a refusal or a restart, the
translation's values on a started game (OPEN.md).

## 9. Build time

The cost of a file is its headers. Consequences:

- The moves of section 4 add no file.
- **`game/game.h` must not become the header that includes every entity.** Forcing today's module headers for every member
  type into the 120 sources that use the contexts made those files 28% slower to compile (+0.95 s each; `Engine` +17%, the
  whole build +8%). So:
  - the contexts have headers of their own (`game/game_context.h`, `game/world/room_context.h`), included only by the files
    that use a context; `game/game.h` stays the module's function declarations;
  - a member is held by value when its type is complete from a light header: a state struct of plain values declared in the
    context header, a `std::vector` of a forward-declared type (C++17, with the context's constructor and destructor out of
    line), an array of a type from a header without includes of its own (`game/dynobj/script_objects.h`), and the light
    `GameState` and `GameViewports`;
  - a member whose type only a module header defines is held through a reference member bound to an object the context owns
    (`Game::Scripts`, `Room::TempState`, `EngineServices::Sprites`): one more load, the same syntax at the use;
  - a context header never grows a new include of a module header (`game/ui/gui.h` and its like).
- **What it cost** (BASELINE.md "After 5.1 step 3", MSVC on an idle machine): the build +2.4%, the median per object +5.1%,
  0.27 s more on each of the 95 engine sources that include a context header. The by-value `GameDef` header, `GameState` and
  `GameViewports` are that cost: their headers reach every user of `Game`, where a file used to include one. Accepted;
  `Play` and `Viewports` through reference members would give back at most 26 s for one more load per use: decided against.
- What lowers compile time from here is PLAN.md 2.10b, in its order: a precompiled header of stable content (the standard
  headers alone are 0.38 s of every file), and the big headers trimmed as 5.1a splits their structs. The two numbers in
  BASELINE.md (the total compile time and the median per file, from the ninja log) are taken before and after each batch.

## 10. Wanted but out of reach under C1 to C6 (L.3)

What a new engine would do and the contract forbids here: identity by a stable id instead of the array index in the script
ABI (C3; inside saves the index is the key and the script name a check, 6a); handles instead of addresses for plugins (C4);
blocking calls as script coroutines instead of nested game loops (script semantics); one schema generating the C++ rows and
the C# properties.

## 11. Defects found on the way

The defects found while this design was made are fixed (the animation volume of a character and the wait counter of an
animated overlay, lost on load; the room status's counts read in another order than written), or they went with the code
that held them (the old save reader). The open ones are in OPEN.md: `move_object` on an object that is already moving leaks
its move list, and `GetObjectIDAtRoom` tests a point against the scaled size (5.1; neither is checked against upstream).
