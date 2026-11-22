# Definitions, live objects and the engine's contexts: the design for 5.1 and 5.1a

The design study of 2026-11-15 (PLAN.md "Next up" item 2), reviewed with the user the same day. Sources: the
fork's tree at `698243cf2`, read by three inventory passes (the structs per entity, the save and restore flow,
the field overlap between entity types), upstream issue #2058 and the wiki draft "AGS 4 Draft: major engine
refactor", and the ninja log of the last full MSVC build in `.compare/build`. The tasks are in PLAN.md (2.10,
5.1, 5.1a, 5.8 to 5.12, L.3); this file keeps the reasons and the evidence.

Each name below is marked **confirmed** (the user, 2026-11-15) or **proposed** (not yet confirmed). What the
tasks still have to design is listed in LOG.md "5.1 step 2 and 5.1a: the design".

## 1. What the code does today

- **203 globals**, one `extern` each, all in headers since 5.1 step 1. Uses in `Engine/` by a word count: `game`
  about 1,860, `play` 1,540, `thisroom` 320, `gfxDriver` 270, `guis` 265, `objs` 190, `dialog` 180, `charextra`
  170, `views` 170, `spriteset` 160, `usetup` 140.
- **Nearly every "design" field is changed during play and saved.** 37 of `CharacterInfo`'s 40 data members
  (all but `scrname` and the two event tables); the options and six more fields of `GameSetupStruct`; cursors,
  inventory items, audio clip types; every frame of every view; dialog option flags and text; the whole of each
  GUI and control but the id, name, parent and events; in `thisroom` the region light and tint, walk-area
  scaling, masks and backgrounds. Only audio clips and the event tables never change. One write is hidden: the
  sprite cache is constructed on a reference to `game.SpriteInfos` and updates it for dynamic sprites.
- **A restore destroys the running game before it reads the save.** `DoBeforeRestore` unloads the room, frees
  the dynamic sprites, resets the managed pool and the room states; most save components then write straight
  into the globals; any failure after that is `quit` ("AGS cannot properly revert to stable state"). The one
  recovery, `RetryWithClearGame`, reloads the game file and restores again.
- **Nothing rebuilds the state without a save** except `RunAGSGame`, by unloading and reloading the game file.
  `RestartGame()` restores slot 999, which exists only after `SetRestartPoint()`.
- **Addresses tie the state to the process.** The managed pool registers characters, GUI controls and the script
  handles by the address of the globals; scripts import `&play`, `&scmouse`, `&palette[0]`, the `Static*Array`
  data and `&_sc_PlayerCharPtr`; plugins hold `&game.chars[i]` and `&scrObj[i]`; script global data is restored
  into the live instances.
- **`GamePlayState` is five things in one struct** (section 5).
- **Formats are described in more than one place.** The game file is read in Common and written in
  `Tools/data/data_file_writer.cpp`: characters, inventory items and cursors through the Common struct's
  `WriteToFile`, views and GUIs by hand with a comment naming the reader they must match. Save code is methods
  on 14 Common files (which the tools compile without using), on engine structs, and the 2,331 lines of
  `savegame_components.cpp`.
- **`AGS.Native` compiles `GUIMain`, `RoomStruct` and a `GameSetupStruct`** (`thisgame`, 189 uses), part of it
  the old-game import that 6.7a deletes. After 6.7 the editor reaches Common only through the C library
  (`ags_editor_native`, 6.7c), which keeps the GUI and font drawing native (confirmed: the library stays).
- **A file costs about 2.4 s to compile, a line 1.3 ms** (MSVC MinSizeRel, fit over the 155 files of
  `Engine/game`; no precompiled header, no unity build). The 46 files of `script_api/` take 122 s of the 446 s
  of `Engine/game`. `game/game.h` is included by about 335 files.

## 2. The model

**Globals are placed by when they die.**

| Lifetime | Class | Holds | Replaces |
|---|---|---|---|
| Game file loaded | `GameDef` (Common, never written after load) | the settings, the lists of `XDef` records, the compiled scripts | `GameSetupStruct`, `GameSetupStructBase`, `LoadedGameEntities`, and `views`, `dialog`, `guis` as loaded |
| One play-through, until the next restore or restart | `Game` (Engine) | everything a save holds: the game's own state, live options and palette, the lists of live objects, a `RoomState` per room, overlays, move lists, viewports and cameras, the script heap (managed pool, script global data, the handle arrays) | `play`, `game.chars`, `charextra`, `guis`, `views`, `dialog`, `palette`, `scrObj`..., `Static*Array`, `pool` |
| Room loaded | `Room` (Engine, owned by `Game`) | the room's `RoomDef`, the working copies of masks and backgrounds, the room script instance, its `RoomState` | `thisroom`, `croom`, `objs`, `walkareabackup`, `roomscript` |
| Process | `EngineServices` | graphics driver, platform, assets, sprite cache, audio device, `EngineConfig`, script executor, plugins, the loop flags | `gfxDriver`, `platform`, `AssetMgr`, `spriteset`, `usetup`, `want_exit`... |

Three placements that are easy to get wrong:

- **`EngineServices` lives in the host ring** (`platform/base/engine_services.h`, done 2026-11-15) and names
  the graphics driver, the platform driver and the asset manager by forward declaration; it holds the
  configuration and `ResPaths` by value, so `EngineConfig` and what it needs came down to the host ring with
  it. The game and composition rings include it; the script VM does not need it (`scriptExecutor` is a global
  of the script ring); the two base-ring files that use it (`util/timer.cpp`, `debug/debug.cpp`) are in the
  layering baseline, as they already were for the platform driver. Services that describe the loaded game (the
  mounted packs, the voice and music flags, the text language) are set again by `RunAGSGame`.
- **The sprite cache is `EngineServices::Sprites`** (5.1 step 3, 2026-11-15). `SpriteCache` used to be
  constructed on a reference to `game.SpriteInfos`, which it resizes and writes for dynamic sprites, and the
  texture cache of `draw.cpp` bound to it during static initialization. Now the cache can be told its table
  and callbacks after construction (`SetSpriteInfos`, `SetCallbacks`; a table of its own until then), the
  services own it, the game attaches its table once at engine start (`init_sprite_cache`), and the texture
  cache reaches it at use. A second `Game` attaches its own table when it becomes current (the dynamic
  sprites of each `Game` are 5.11's).
- **The palette is game state**: a savestate holds it, so it is `Game`'s. The three graphics drivers read the
  global to convert 8-bit bitmaps (`select_palette(palette)`); since 2026-11-15 they are given a pointer to
  it once, when the driver is created (`IGraphicsDriver::SetIndexedPalette`), and the game changes the colours
  in place as before: no call at each of the ten places that change it, no copy that could go stale. A second
  `Game` (5.11) gives its own palette when it becomes current.
- **The draw caches** (textures per character, object, GUI, overlay) are derived from a `Game` and belong to
  neither context: they stay with the render code and are rebuilt when a `Game` becomes current.

**A live object is built from its definition.** It starts as a copy of the definition's fields and adds what
exists only during play. Fields are declared once, in plain structs, and a class is assembled from them:

```cpp
struct CharacterDef   { ... };  // Common: what the game file says, the starting values
struct CharacterState { ... };  // Engine: what exists only during play
class  Character : public CharacterDef, public CharacterState { /* behaviour */ };
```

- `XDef`: the record the game or room file holds. A plain struct in Common, with no save code and no engine
  include; the tools link it.
- `XState`: the play-only fields. A plain struct in the engine. `CharacterState` is today's `CharacterExtras`
  plus the play-only fields now inside `CharacterInfo` (`walking`, `frame`, `wait`...). A type with no
  play-only field has no `State` struct.
- `X`: the live object. The engine's functions and the script API take this one.
- A class hierarchy (the GUI controls) gets one struct per level, so that no record is inherited twice:
  `GUIButtonDef` holds the button's own fields and does not derive from `GUIControlDef`.
- Two bases must not share a member name. `CharacterInfo` and `CharacterExtras` both had `flags` (different
  bits) and the two save methods: the state's is `RuntimeFlags` (5.1a step 1), the record's save methods left
  with 5.8 step 1.
- Where the live struct repeats its record today, deriving removes the copy and the types have to be
  reconciled. `RoomObject` repeats `RoomObjectInfo`: `x`/`X` (`int`/`int32_t`), `num`/`Sprite`
  (`uint16_t`/`int32_t`), `baseline`/`Baseline` (`int16_t`/`int32_t`), four `blocking_` fields against a
  `Rect`. Each difference is a behaviour commit with a test. The character has no such copies.
- A definition the scripts hold a handle to needs a live object even if it never changes (the audio clip: the
  pool registers its address and the engine writes its id).

This differs from upstream's #2058 sketch in one point: there the runtime `Game` inherits the loaded data and
the loaded instances are disposed. Here the definitions are kept and never written, which is what makes the
rest possible.

**What it gives.**

- New game: construct a `Game` from the `GameDef`.
- Restore: build a second `Game`, read the save into it, validate, make it the live one. A failed restore
  leaves the running game untouched (section 8, where two points are still to design).
- Retired: the "is the game clear" checks, `RetryWithClearGame`, `PreservedParams::GameOptions`,
  `DialogOption::OriginalText`, `walkareabackup` as a special case.
- Tests construct a `Game` from a small `GameDef` instead of poking globals.

**Access.** Each context has one accessor that returns the current instance through a pointer:
`Game::Current()`, `GameDef::Current()`, `Room::Current()`, `EngineServices::Current()` (confirmed), so a test
or a restore can make another instance current while old code runs. A function that uses a context more than
once takes a local reference at its top (`Game &game = Game::Current();`) and its body reads as today; that
local is what becomes the parameter in 5.1 step 4. The extra pointer load is measured on the script VM and the
draw loops before the first batch lands (STYLE.md "Performance").

**What 5.1 step 3 built (2026-11-15), and where it is a transitional shape.**

- `GameSetupStruct` and its base are one struct, `GameDef` (`Common/game/game_def.h`).
- **`class Game : public GameDef`** (`Engine/game/game_context.h`). The engine's one game is at once what the
  game file says and what the game changes, as `game` was: until an entity has a live copy, there is one
  object per datum. So `game.chars[i]` and `game.options[...]` read as before through `Game &game`, each use
  was converted once, and 5.1a moves or doubles a member between `GameDef` and `Game` without touching the use
  sites. `GameDef::Current()` does not exist yet: it gets a meaning when a definition is kept apart from the
  live game (5.1a step 1, 5.11). `Game` also holds `Play` (`GamePlayState`), `Viewports`, `CharExtras`, the
  script objects and handle arrays, the palette, and the loose globals grouped into state structs (`RoomChange`, `Speech`, `LipSync`, `TextLayout`,
  `Cursor`, `BuiltinDialogs`, `Scripts`, `Handles`, `Events`).
- **`class Room : public RoomStruct`** (`Engine/game/world/room_context.h`): `State` (was `croom`),
  `TempState`, `Objs`, `Script`, the walkable-area and walk-behind working state. One instance; a `Game`
  owns its `Room` once a second `Game` can exist (5.11). The number of the room on screen and the pending
  room change are the game's (`Game::DisplayedRoom`, `Game::RoomChange`): they exist while no room is loaded.
- **A loop does not reload the accessor.** A function that uses a context once inside a loop takes the local
  too, and a helper that is inlined into a loop over drawn or updated entities takes the context from its
  caller as its first parameter (`update_object_scale(Game &, Room &, ...)`): the first use of 5.1 step 4's
  rule, on about 45 functions of the draw and update paths.
- **Globals that stay** are listed with a reason in `Script/check_layers.py` (`EXTERN_ALLOWED`): constants,
  the stateless script managers, the script ring's own state (`pool`, `simp`, `scriptExecutor`: the ring
  cannot reach a context; one pool per `Game` is 5.11's), the crash handler's values, `pluginReaders`.
- **`GamePlayState` lost two of its five things** (section 5): the fields that describe the room on screen are
  members of `Room` (`BgFrame`, `WalkableAreasOn`, `EnteredAtX`..., reset by `Room::ResetPlayState()` where
  the play state is reset), and the viewports and cameras are a class of their own, `GameViewports`
  (`game/render/viewport.h`), held as `Game::Viewports`. The save bytes and the order in which these values
  are set, reset, saved and restored did not change.
- **`GameDef` holds what the loader reads**: `Views`, `Dialogs`, `Guis` and the six control lists, and the
  compiled scripts (`GlobalScript`, `DialogScript`, `ScriptModules`, `ScriptModuleNames`). The loader reads
  into them directly and `Game` inherits them; `LoadedGameEntities` keeps only what is needed while loading.
  The compiled scripts used to die at the end of `load_game_file`; they are kept until `unload_game` now
  (about 1.6 MB for the auto-test game), which is what a second `Game` built from the `GameDef` needs (5.11).

**What 5.1a step 1 built (2026-11-16): the character, the first entity with a live copy.**

- `struct CharacterDef` (`Common/game/character_def.h`, upstream's `CharacterInfo`): what the game file gives.
  It lost thirteen play-only fields, which `ReadFromFile` had long skipped as unused slots of the record
  (`prevroom`, `wait`, `idleleft`, `activeinv`, the three blink counters, `z`, `walkwait`, `walkwaitcounter`,
  `loop`, `frame`, `walking`), and the three methods the engine defined for it; it gained `BlendMode`,
  `GraphicAnchor` and `GraphicOffset`, which the loader used to read into a side struct (`CharDataEx`, gone)
  for the engine to copy.
- `struct CharacterState` (`Engine/game/world/character.h`, upstream's `CharacterExtras`): plain data, with
  those thirteen fields and without the three it had copies of.
- `class Character : public CharacterDef, public CharacterState`: all the behaviour (the methods of
  `CharacterExtras` without their `ch` parameter, the engine's methods of `CharacterInfo`), built by
  `explicit Character(const CharacterDef &def)`. Every engine function, the managed pool, `CCCharacter`, the
  plugin API's `GetCharacter` and the script objects take and hold a `Character *`; no layout was frozen
  (`AGSCharacter` is opaque, scripts reach one field by offset, through `CCCharacter`).
- **One live list, `Game::Characters`**, built in `InitGameState` from the definitions and cleared in
  `unload_game`; `Game::CharExtras` and every `chex` are gone. The definitions stay in
  `GameDef::Characters` as loaded.
- **The live list hides the definitions' list by name.** `Game` still derives from `GameDef`, so
  `Game::Characters` hides `GameDef::Characters`: through a `Game &` the name is the live list, which is what
  every engine use means, no use site had to change when the class arrived (`GameDef::chars` was renamed
  first), and nothing can write a definition by oversight. The definitions are read through
  `const GameDef &Game::Def() const`, in one place so far. The same works for each entity that gets a live
  copy; when the last has one, `Game` stops deriving from `GameDef` and holds the reference that `Def()`
  returns. **`GameDef::Current()` was not needed**: every reader of a definition has its `Game` at hand; it
  comes with the first that has not (5.11 at the latest), as `Game::Current().Def()`.
- **The starting values are still assigned in three places** (`InitAndRegisterCharacters`,
  `engine_init_game_settings`, the default member initializers): one constructor for the starting state is
  5.11 step 1. The three `[INTERNAL]` bits of `CHF_` stay in the definition's `Flags`: a save holds them
  there (5.12).
- The fields have their STYLE.md names (PLAN.md 4.3: `NormalView`, `SpeechColor`, `MoveListID`, `AnimWait`
  and `WalkAnimWait`, `Zoom`, `TintLevel`, `TintLight`...), renamed by `Script/rename_fields.py`, which
  resolves each reference through libclang.
- Measured (MSVC x64 `/O2`, LOG.md "5.1a step 1"): a character is 752 bytes as before (392 + 360 in two
  arrays, now one); every per-character update and draw function has the same or fewer instructions but
  `UpdateEffectiveValues` (11 to 12); no loop gained an accessor load; the state's fields sit at offset 376
  and up, so their accesses take a 4-byte displacement (more code bytes, not more instructions).

**What 5.1a step 2 built (2026-11-16): the room's entities, and the parts they share with the character.**

- **`RoomDef`** (`Common/game/room_def.h`, upstream's `RoomData`) with `RoomObjectDef`, `RoomHotspotDef`,
  `RoomRegionDef`, `RoomWalkableAreaDef`, `RoomWalkBehindDef`: what the room file gives. The five entity
  definitions, `RoomOptions` and `RoomEdges` are aggregates with field tables; each definition that has events
  declares its own `Events` table, and a walkable area and a walk-behind, which never had events, no longer
  carry an empty one (`RoomDef` went from 26,440 to 23,592 bytes). `RoomDef` itself is still a class: it owns
  the images and a hand-written copy (6.7e).
- **`RoomState`** (`Engine/game/world/room_state.h`, upstream's `RoomStatus`) holds the live entities of one
  room number: `Objects` (`class RoomObject : RoomObjectDef, RoomObjectState`), `Hotspots` (`RoomHotspot :
  RoomHotspotDef, RoomHotspotState`), `Regions`, `WalkAreas`, `WalkBehinds` (the last two have no state struct:
  nothing of them exists only during play). The object's second copy of its definition's fields is gone
  (`x`/`X`, `num`/`Sprite`, `baseline`/`Baseline`, the four `blocking_` values against `Rect BlockingRect`);
  where the copy was narrower, the one field has the definition's type and the places that narrowed implicitly
  narrow explicitly, each pinned by a test at the limit (the legacy save holds 16 bits, 5.12).
- **The live lists hide the definition's, as `Game::Characters` does.** `Room::Objects`, `Hotspots`,
  `Regions`, `WalkAreas`, `WalkBehinds` point at the lists of the bound `RoomState` (never null: at the
  temporary state's when no room is bound), so every `room.Objects[i]` of the engine is the live entity, and
  the room file's values are read through `const RoomDef &Room::Def() const`. With the lists of `RoomDef`
  made `const` in a scratch build the engine compiles: it does not write them.
- **Two lifetimes in one live entity, which is what the room adds to the character's model.** A field of the
  definition part is either *kept*: a room state holds it between visits and a save holds it (an object's
  position, sprite, baseline, flags, name, blocking rectangle; a hotspot's `Name`; a walk-behind's `Baseline`;
  a walkable area's `FaceDirectionRatio`); or *given again*: the room file's value at every load of the room,
  whatever a script did during the visit (a region's light and tint, a walkable area's scaling, the script
  names, events, interactions, properties, ids). `BindRoomState` is the one place that says which: a first
  visit builds the entities from the definitions (`StartObjectsFromDefinitions`,
  `StartEntitiesFromDefinitions`), a later visit or a restored state calls each entity's `RebindDefinition`,
  which takes the definition again but the kept fields. In the field tables the second kind has the role
  `FromDefinition` (section 6), and one test per entity type alters every row and checks both halves after
  save, restore and bind. Region light and tint and the scaling of the room that is loaded when a save is
  made are also saved, by the "Loaded Room State" component; that is unchanged.
- **Shared parts** (section 7), `Engine/game/world/entity_state.h`: `GraphicState` (tint, zoom, rotation,
  pivot, shader, sprite size, drawn size), `ViewAnimState` (`Loop`, `Frame`, `AnimWait`, `Anim`), `MoveState`
  (`MoveListID`, `MoveListHandle`, the constant `kNoMoveList` and the one predicate `IsMoving()`),
  `FrameSoundState` (volume, panning, speed): plain aggregates with tables, bases of `CharacterState` and
  `RoomObjectState`, no use site changed. 24 of the 26 candidate fields went in; `FrameOffsetX/Y` stayed in
  each struct (the character computes them at every update, the object only while it animates). The blocking
  rectangle is not shared yet: the object has a `Rect`, the character four fields (PLAN.md 5.1a step 2, "for
  a later review"). The view, the opacity, the graphic anchor's default and the flags differ between the two
  types and are not shared.
- Measured (MSVC x64 `/O2`, LOG.md "5.1a step 2"): the per-frame functions that touch a room object gained 0
  to 4 instructions (one pointer load, the live list being reached through `Room`); `sizeof(RoomObject)` went
  from 336 to 608 bytes, because the object now holds its definition part (strings, the property map, the
  event tables) where the definition was a separate array, and `sizeof(RoomState)` from 7,136 to 30,608, the
  four entity arrays having moved into it from the room. The order of the object's members was then measured
  (LOG.md "5.1a step 3"): it costs nothing that a timing run can see.

**What 5.1a step 3 built (2026-11-17): the plain entities, the options and the sprite table.**

- **Definitions** (`Common/game/*_def.h`, upstream's names in brackets): `InventoryItemDef`
  (`InventoryItemInfo`), `MouseCursorDef` (`MouseCursor`), `AudioClipDef` (`ScriptAudioClip`),
  `AudioClipTypeDef` (`AudioClipType`), `ViewDef`, `ViewLoopDef`, `ViewFrameDef` (`ViewStruct`, `ViewLoopNew`,
  `ViewFrame`), `DialogDef` and `DialogOptionDef` (`DialogTopic` and its nested `DialogOption`), `FontDef`
  (`FontInfo`). All are aggregates with field tables; their fields have the STYLE.md names (`Sprite`,
  `CursorHotspotX`, `Delay`, `LinkedAudio`, `IsRepeatingByDefault`...), as have `GameDef`'s own (`Name`,
  `ViewCount`, `BytesPerPixel`, `UniqueID`...).
- **A live copy in `Game` for everything the game changes**, under the definition's name, which it hides:
  `InventoryItems`, `MouseCursors`, `AudioClips`, `AudioClipTypes`, `Views`, `Dialogs`, `SpriteInfos`,
  `Options`, and six values (`PlayerCharacterID`, `DialogBulletSprite`, the three `InventoryCursorHotspot*`,
  `DefaultLipSyncFrame`). `StartFromDefinitions(Game &)` makes the copies, as the first statement of
  `InitGameState` (and in the tests' fixture); `unload_game` clears them. A live type is an alias of its
  definition while it holds nothing more (`using View = ViewDef;`); it becomes a class the day it gains a
  member (step 4: the item, the dialog, the audio clip). None has a state struct of fields that exist only
  during play, but those three.
- **The engine writes no member of `GameDef` after load but the GUI lists** (step 5). Shown by scratch builds
  with the members `const`: no error in the engine outside the tests' own loader. What is read from the
  definition on purpose: what runs before the game starts (`fill_game_properties`, `apply_debug_config`),
  `GameInfo`, and the member functions about cursor roles (the role is never changed).
- **The audio clip is its own script object**: the managed pool, the script exports and the audio code hold
  the addresses of the live list's elements, so it is built once per game and not resized, as the characters'.
- **The sprite table**: `Game::SpriteInfos` is the table the sprite cache is attached to and writes (sizes
  from the sprite file, dynamic sprites, `SPF_SURFACEACQUIRED`); `GameDef::SpriteInfos` keeps the game file's
  flags. It is copied in `StartFromDefinitions`, before the cache first writes it, and cleared in
  `unload_game` at the base's reset (the overlays freed before that read it). The full separation of sprite
  definitions from loaded sprites is section 8's.
- **Fix-ups of loaded data are the loader's**: a cursor's view past the game's views (`UpdateGameData`), an
  audio clip's id (`GameDef::ReadAudioClips`). The two channel counts, which no game file gives, are members of
  `Game`. `OPT_GLOBALTALKANIMSPD` is still split at start, on the live options.
- **Roles of a plain entity's fields**: `Saved` where a save holds it, `FromDefinition` for the rest, which
  here means "as the game start gave it": a live plain entity is rebuilt from the definition when the game
  starts, not when a save is restored, and nothing writes those fields during play (checked field by field).
  A list of structs (`Loops`, `Frames`, `Options`) is `FromDefinition`: a save cannot hold another count.

**What 5.1a step 4 built (2026-11-17): the game's own state.**

- **`GameState`** (`Engine/game/game_state.h`, upstream's `GamePlayState`, held as `Game::Play`) is what
  section 5 leaves: the settings the script changes, play progress, blocking and transient state. The base
  class of the six blocking loops, which had that name, is `GameLoopState` (`Engine/game/game_loop_state.h`).
  The script's struct `GameState` (`agsdefns.sh`) and the save component "Game State" are other things with
  frozen names; the script reaches the fields through `CCScriptGame`'s offset switch, whatever they are
  called in C++.
- **The play values of a custom property are a member of the live object**, `PropertyOverrides` (a map by
  property name): of `CharacterState`, and of the new `InventoryItemState`, `DialogState` and
  `AudioClipState`, so `InventoryItem`, `Dialog` and `AudioClip` are classes of a definition and a state
  struct like `Character`. The lookup is unchanged: the override, then the definition's value
  (`GameDef::CharacterProperties`...), then the schema's default. The GUI's and the GUI controls' lists
  (`GameState::GuiProperties`, `GuiControlProperties`) wait for the GUI's live classes (step 5); the room's
  lists stay in `RoomState`. Not done: the definition's values as a `Properties` member of each `XDef`, the
  room's shape.
- **Its fields have their names** (STYLE.md "Naming"; the script's variable or API property in a trailing
  comment where it differs). Three script switches with negative names stay the script's `int` in the
  script's sense, `DisableAntialiasing`, `DisableDialogParser`, `NoMultiLoopRepeat`, and the engine's logic
  asks `ShouldAASprites()`, `IsDialogParserEnabled()`, `ShouldRepeatMultiLoop()` (the user, 2026-11-17: a
  `bool` in the positive sense would be turned round twice per switch, at the script and at the save, and
  would not give a script back the number it wrote).
- **It is an aggregate with a counted field table** (154 rows): no constructor, its eight formerly private
  members public data that its methods still guard. 134 rows are `Saved` (three of them by other save
  components), 5 `Derived`, 15 `Transient` (section 6). `SavegameContent.EveryGameStateFieldIsRestored`
  alters every saved row, saves, resets, restores and compares.
- **Its header is lighter**: `game_state.h`, which the game context holds by value, no longer brings
  `speech.h`, `move_list.h` and `graphicsdriver.h` to every user of the context.

**What 5.1a step 4a built (2026-11-17): the definition is no longer the game's base.**

The paragraphs above that say `class Game : public GameDef` and "the live list hides the definition's by name"
describe how each step was done; this is where it ended.

- **The GUI lists have live copies** (`Game::Guis`, `GuiButtons`, `GuiInvWindows`, `GuiLabels`, `GuiListBoxes`,
  `GuiSliders`, `GuiTextBoxes`), the same classes as the definition's until the GUI is split into records and
  live classes (step 5). `StartFromDefinitions` copies them; `InitGameState`'s `GUI::RebuildGUI` links each live
  GUI to the live controls before anything else reads them, and the managed pool registers the live controls'
  addresses. A `GUIMain` owns nothing through a pointer (its controls are named by reference and index, a
  control's parent by index), and the game file's reader does not link a GUI to its controls, so the copy
  carries no pointer into the definition. With that, a scratch build with every public member of `GameDef`
  `const` leaves no error in the engine but the loader's own (`TryLoadGameScripts`) and `unload_game`'s reset.
- **`Game` is played from a definition it does not own.** It holds a `GameDef *` given to its constructor
  (`explicit Game(GameDef &)`); `Def()` returns it `const`, and `MutableDef()` returns it writable to
  `load_game_file`, `preload_game_data` and `unload_game`'s reset only (`Script/check_layers.py` fails on a call
  anywhere else; the tests, which play the loader, may). The engine's pair is two statics of `game.cpp`, the
  definition first; a test fixture owns a `GameDef` and builds a `Game` on it. So "the engine does not write the
  definition" is what the compiler keeps, and a second `Game` on the same definition (5.11) needs nothing more
  of this shape. `GameDef::Current()` was never needed: the definition is `Game::Current().Def()`.
- **A read of the definition is spelled as one**: `game.Def().CharacterCount`, or, in a function that reads it
  more than once or once inside a loop, `game_def.CharacterCount` through
  `const GameDef &game_def = game.Def();` after the `game` local (the rule of the contexts' locals, for the same
  reason: a loop does not reload the pointer). 369 reads were converted, 277 of them through the local in 100
  functions; the two the conversion script missed did not build.
- **Measured** (MSVC x64 `/O2`, ten sources of the draw, update, GUI, cursor and character code, 107,000
  instructions): +264 instructions (+0.25%); 97 functions grew, nearly all by 1 to 5 (the load of the pointer,
  sometimes a saved register), 6 shrank; no loop reloads the pointer (`update_character_move_and_anim`,
  `prepare_characters_for_drawing` read the count through a register as before); per drawn entity
  `get_local_tint`, `construct_object_gfx` and `CreateCompatBitmap` gained one instruction each,
  `apply_tint_or_light` none; `display_speech` gained 101 (an inlining change, once per spoken line).
  `sizeof(Game)` went from 76,880 to 72,872 bytes.
- **`class Room : public RoomStruct` keeps the transitional shape** (its live lists hide the definition's by
  name) until `AGS.Native` no longer compiles `RoomStruct` (6.7e).
- **The script timers are a class** (`ScriptTimerSet`, held as `GameState::ScriptTimers`): the one of the eight
  members that step 4 made public which keeps an invariant (an id that is not negative, a timeout above 0, a
  timer that stops at 1 until it is checked). An aggregate may hold a member of a class type with private data;
  it is one row, with a `FieldValue` specialization beside the table. The other seven stay public plain values
  (`GraphicState` holds a shader's id and handle as two public fields too).

**The design of 5.1a step 5 (the supervisor, 2026-11-22, from an inventory of every member of the GUI classes:
whether the game file, a save or a script gives it, the hooks each host implements, and who uses the classes).**

What the inventory found: the tools never write a GUI through the Common classes (`data_file_writer.cpp` writes
the section from its own plain records, the classes only read it back in a test); the engine, the C++/CLI bridge
(`AGS.Native`, which builds a `GUIMain` with setters and calls `DrawSelf` and `DrawControls`) and that test are
the users. Twelve functions and ten members of the classes are declared in Common and defined once per host
(`draw_gui_sprite`, `wouttext_outline`, `GUIControl::MarkChanged`, `GUIInvWindow::Draw`...). The script and the
pool hold the address of each control's `GUIControl` part in `Game`'s six lists. So the step is three parts,
each built and verified on its own:

1. **Records in place.** Every data member of the ten classes becomes a field of a plain aggregate with a table,
   one `Def` (what the game file holds) and one `State` (what exists only during play) per level of the
   hierarchy, and the class derives from its level's records: `GUIObjectDef`/`GUIObjectState`,
   `GUIDef`/`GUIState` (`GUIMain`), `GUIControlDef`/`GUIControlState`, `GUITextStyleDef`/`GUITextStyleState`
   (`GUITextBasedControl`: font, colours, alignment), `GUITextDef` (`GUITextFieldControl`: the text),
   `GUIButtonDef`/`GUIButtonState`, `GUILabelState`, `GUIInvWindowDef`/`GUIInvWindowState`,
   `GUIListBoxDef`/`GUIListBoxState`, `GUISliderDef`/`GUISliderState`, `GUITextBoxDef`. **The records are
   protected bases and the accessors stay** (the user, 2026-11-22): a setter marks the GUI for redraw, which a
   write to a public field would skip, and about 900 call sites keep their form; the save code and the tests
   reach a record through `Record<R>()` and `MutableRecord<R>()`. The classes stay in `Common/gui`; no behaviour
   changes.
2. **The "GUI" block as records** (save revision 4): the seven lists as entity lists (`EntityRecords` of each
   class's records, the objects equal to a new game's left out, the script names checked), the button animations
   as a list of records. The play values of the custom properties become `PropertyOverrides` of the live GUI and
   control and leave `GameState`. Deleted: the classes' `...Savegame` methods, `GuiSvgVersion`, the remapping of
   a save's controls by ranges (a save whose lists differ is refused by its names), and `KeepAcrossRestore`'s
   copy of the buttons' image offsets, which are saved fields. Three defects end with the bytes: the offsets in
   no save, a control's rotation saved as an integer, a list box's top item read and then set to 0.
   After it, as a series of its own: **the definition's property values become a member of each `XDef`**
   (`def.Properties`, `FromDefinition`; the user, 2026-11-22), for the character, the inventory item, the dialog,
   the audio clip, the GUI and its controls; `GameDef`'s parallel lists go.
3. **Not built (the user, 2026-11-22): the live classes in the engine, the drawing as functions.** The per-level
   records make it costly: a live control holds its levels as separate bases, so each control type would need a
   whole definition for `GameDef`, a struct of references for the draw function and a draw state, about 25 types
   and 600 to 1,000 lines (an estimate) for a `GameDef` free of play state and nothing a player, a script or the
   editor would see; the bridge already draws previews from the classes. The classes stay in `Common/gui`, and
   whether the hooks become a host interface is decided with 6.7c. What was designed: `GameDef` holds whole definitions (the records
   of a control's levels in one struct; the game file's reader fills them, `UpgradeGUI` works on them), the
   classes move to `Engine/game/ui` with the members each host defined (`GUIMain` becomes `GUI`, the namespace
   `GUI` `GUIUtil`), and what draws a control is a function in Common over its records, its draw state and a
   host interface for sprites, text and fonts, which replaces the link-time hooks and `GUI::Context`. The bridge
   fills definitions from the C# objects and calls the same functions; 6.7c's preview entry point is then a
   wrapper. The form in which a draw function takes a control's levels (a struct of references, or the levels as
   parameters) is decided with this part.

**What 5.1a step 5 parts 1 and 2 built (2026-11-22; LOG.md "5.1a step 5 parts 1 and 2").**

- **Nineteen records** in the classes' headers, their tables in the classes' sources, the names above. A class
  declares no data member of its own; each of the eleven declares `Record<R>()` and `MutableRecord<R>()` (a base's
  template cannot convert a derived class to its record). Three rows are `Opaque` for want of value operations
  (`GUIObjectState::Space`, `GUIDef::ControlRefs`, `GUIState::Controls`); a field whose name a predicate method
  has lost its prefix (`GUIObjectState::Changed`, `GUIState::ControlsChanged`). `GUIMain::_focusCtrl`, which
  nothing read or set, and the second `_textToDraw` of the button and the list box are gone.
- **What a save holds is the rows' roles.** `Saved`: what a script or the play changes (position, size, colours,
  flags, text, images, a list box's items, selection and top item, a slider's values, the control under the mouse
  and the pressed one, `Activated`, the transform, the shader, a button's image offsets, `PropertyOverrides`).
  `FromDefinition`: the id, the script name, a control's parent, a GUI's control references, a button's click
  action, a text box's flags. `Derived`: the caches (current image and colours, metrics, the text to draw, the
  draw order), computed by `UpdateDerivedValues()`, one virtual per level, after a restore. `Transient`: the
  input and redraw state (`Pushed`, `MouseOver`, `WasFocused`, `Changed`...).
- **`EntityRecords` takes a record through `RecordIn<R>(object)`**: the object itself for an entity whose records
  are public bases, `Record<R>()` for a GUI object. A block with several entity lists whose objects share record
  types states its types with `DescribeEachOnce`.
- **The block's layout** and what its reader checks are in section 6a's terms in `AGENTS.md` ("The save format").
  The play values of the properties are `GUIObjectState::PropertyOverrides`.
- **The game file's property values are `Properties` of each definition record** (`CharacterDef`,
  `InventoryItemDef`, `DialogDef`, `AudioClipDef`, `GUIObjectDef`; one `FromDefinition` row each): `GameDef`'s six
  parallel lists are gone, the game file's layout is unchanged, and a lookup reads the definition's values and
  the overrides from the same object.
- **`RunAGSGame` goes** (the user, 2026-11-17; an exception to C3). It was the only reason the loaded game file
  had a shorter life than the process: the definition had to be torn down and read again in place, and every
  service that describes the game (asset libraries, the sprite file, fonts, plugins, script symbols, the
  translation) had to be resettable. The script function is a stub that ends the game with an error, a save
  made by another game file is refused, `game.previous_game_data` is a plain script variable. What is left of
  the reload (`ReloadGameForRestore`: the same game file, then the restore) serves `RetryWithClearGame`
  alone and is deleted with it in 5.11 step 3; from then on the table of lifetimes at the top of this section
  has three rows: the definition lives as long as the process.

## 3. Names

The stem is the Editor's class name (`AGS.Types`). `ScriptX` handles, `CCX` managers, the Tools' `AGF::X` and
`DataUtil::XData` and the Editor's classes keep their names. `Data` is not used in Common because the Tools
have it (`DataUtil::GameData`, `CharacterData`...).

| | Status |
|---|---|
| The three words `XDef`, `X`, `XState` | confirmed |
| Fields declared once, in a struct; no field redeclared | confirmed |
| Room entities carry the `Room` prefix | confirmed |
| `GameDef`, `Game`, `Room`, `RoomState` | follow from the rule; `GameDef` replaces PLAN.md's earlier `GameData` |
| `Def`, not `Info`, as the suffix of a definition (below) | confirmed |
| `GUI` for the live class, the helper namespace `AGS::Common::GUI` (196 uses) renamed `GUIUtil` | confirmed |
| `EngineConfig` for `GameSetup` (`usetup`) | confirmed |
| `GameState` for what is left of `GamePlayState` (section 5), the blocking-loop base class renamed in the same commit; at the end of the sorting, not before | confirmed |
| `RoomDef` for `RoomData`; `RoomStruct` is not a definition and merges into the live `Room` (below) | confirmed |
| Where serialisation goes (section 4) | confirmed |
| The accessors `Game::Current()`, `GameDef::Current()`, `Room::Current()`, `EngineServices::Current()` | confirmed |

**The room has two types today, and only one is a definition.** `RoomData` is the whole record, with the
backgrounds and masks as pixel buffers; the tools and the room file code use it, so it is `RoomDef`.
`RoomStruct : RoomData` adds the same images as Allegro bitmaps and is, by its own header, "the Room data class
prepared for use at runtime", with a TODO to move it to the engine: it is the bitmap half of the live `Room`.
It stays in Common under its name only while `AGS.Native` compiles it (19 mentions; 6.7e moves the editor's
room code to the C library), then merges into `Room`. An earlier draft of this table had a base type for the
tools' part; no such type is needed.

**Why `Def` and not `Info`.** The first draft used the suffix `Info`, after the five records that have the suffix today.
The review found that `GameSetupStruct` has a member `GameInfo`: the map of the game's descriptive texts
(title, developer; 36 uses), which is also a script type, `builtin struct GameInfo` with
`GameInfo_GetTitle()` and its siblings, frozen by C3, and the `v363_gameinfo` block of the game file.
A class of that name for all the game data would sit beside script functions that belong to another thing. In
this code `Info` already means facts about a thing (`SpriteInfo`, `PluginInfo`, the script's game texts), and
this file calls the records "definitions" throughout; Box2D (`b2BodyDef` → `b2Body`) and RimWorld (`ThingDef`
→ `Thing`) name the same pattern so. Renamed: `CharacterInfo`, `InventoryItemInfo`, `RoomObjectInfo`,
`FontInfo`. Staying `Info`: the game texts' member and script type, `SpriteInfo`, `PluginInfo`. The engine's
557 uses of `CharacterInfo` become `Character` in 5.1a step 1 whatever the suffix; what is left to rename is
about 25 uses in Common and 5 in the Tools. The cost is distance from upstream, whose #2058 says
"`CharacterInfo` or `CharacterData`".

| Entity | Definition today | Definition | Live today | Live |
|---|---|---|---|---|
| Character (done, 5.1a step 1) | `CharacterInfo` | `CharacterDef` | `CharacterInfo` + `CharacterExtras` | `Character` (+ `CharacterState`) |
| Inventory item | `InventoryItemInfo` | `InventoryItemDef` | in place | `InventoryItem` |
| Cursor | `MouseCursor` | `MouseCursorDef` | in place | `MouseCursor` |
| View | `ViewStruct`, `ViewLoopNew`, `ViewFrame` | `ViewDef`, `ViewLoopDef`, `ViewFrameDef` | in place | `View`, `ViewLoop`, `ViewFrame` |
| Audio clip | `ScriptAudioClip` | `AudioClipDef` | the definition itself, registered as the script handle | `AudioClip` |
| Audio type | `AudioClipType` | `AudioClipTypeDef` | in place | `AudioClipType` |
| Font | `FontInfo` | `FontDef` | `Font` (inside `fonts.cpp`) | same |
| Dialog | `DialogTopic`, `::DialogOption` | `DialogDef`, `DialogOptionDef` | in place | `Dialog`, `DialogOption` (the options-screen class `DialogOptions` becomes `DialogOptionsState`) |
| GUI | `GUIMain` | `GUIDef` | in place | `GUI` |
| GUI controls | `GUIButton`, `GUILabel`... | `GUIButtonDef`... | in place | names as today |
| Room | `RoomData` | `RoomDef` | `thisroom` (a `RoomStruct`) | `Room` |
| Per-room state | none | none | `RoomStatus` | `RoomState` |
| Room object | `RoomObjectInfo` | `RoomObjectDef` | `RoomObject` | same |
| Hotspot | `RoomHotspot` | `RoomHotspotDef` | `HotspotState` | `RoomHotspot` |
| Region | `RoomRegion` | `RoomRegionDef` | `region_enabled[]`, values in `thisroom` | `RoomRegion` |
| Walkable area | `WalkArea` | `RoomWalkableAreaDef` | `WalkareaState`, values in `thisroom` | `RoomWalkableArea` |
| Walk-behind | `WalkBehind` | `RoomWalkBehindDef` | `walkbehind_base[]` | `RoomWalkBehind` |

`SpriteInfo`, `PluginInfo`, `ScreenOverlay`, `Viewport`, `Camera` and `MoveList` keep their names.

## 4. Where serialisation goes

**A component describes itself; a dead format is kept in one place.** (Revised 2026-11-15 after the user's
question; an earlier draft moved every format into a module of free functions.) A component that serialises
itself is the right design for a format that lives and changes with it. What is wrong today is something else:
save code sits on Common records, in the wrong layer; each format is two hand-written mirror functions that
can disagree; a component carries up to three formats, two of them history; and the readers fill globals.

Two families, which never mix: **game data** is the definitions (`GameDef`, `RoomDef`, the `XDef` records),
written when the game is built and only read by the engine; a **savestate** (a saved game) is the live objects
(`Game`, `Room`, each `X` with its `XState`), written and read by the engine during play.

```
project files --tools--> game data --engine, at load--> GameDef --construct--> Game <--> savestate
```

Game data:

| Format | Written by | Read by | Code lives | Described by | Change |
|---|---|---|---|---|---|
| Project files (`Game.agf`, `Rooms/<n>/data.xml`; C5) | the Editor | the Editor, the tools | `Editor/AGS.Types`, `Tools/data` | C# properties; the XML rows of `xml_fields.h` | none |
| Game file (C1) | the tools: project structs → `GameDef` → file | the engine at startup, into `GameDef` | `Common/game` | each `XDef` record's own `ReadFromFile` and `WriteToFile`; the block structure in `main_game_file.cpp` | the writers the tools write by hand (views, GUIs, the header) are added beside their readers; `data_file_writer.cpp` becomes the conversion from the project structs to a `GameDef` (5.8 step 2) |
| Room file (C1) | the tools (`crmbuild`) | the engine when a room loads, into `RoomDef` | `Common/game/room_file*.cpp` | that module | none |

Savestates:

| Format | Written by | Read by | Code lives | Described by | Change |
|---|---|---|---|---|---|
| New savestate | the engine | the engine, into a second `Game` built from the `GameDef` | one generic reader and writer in `Engine/game/save/` | each component: its field rows (section 6) in the struct's source file, and a function on the live class for what rows cannot say (handles, the derived fields to compute again) | new (5.9, 5.12; section 6a) |
| Today's savestate (C2) | the engine until 5.12, then nothing | the engine, for saves of older engines | all of it in `Engine/game/save/savegame_components.cpp` | hand-written code that no longer changes | the `...Savegame` methods of the six `Common/game` files move in first (5.8 step 1), the eight `Common/gui` files' with 5.1a step 5, the engine structs' own with 5.12; after 5.12 the file only reads |

The rows of an `XDef` struct sit beside it in Common although the savestate code is in the engine: a row
says what a field is, not how a save stores it, and the tools can use the same rows to dump or compare
records. A savestate never contains game data: it holds what differs from it, and the engine never writes the
game or room file.

So one thing moves into a single file, the old save code, because it is about to become a fossil that no
component should carry. No step adds a file per component: a file costs 2.4 s to compile (section 1). The GUI
classes keep their save methods until their data is plain records (5.1a step 5): their members are private.

## 5. `GamePlayState` sorted by owner

| What it holds | Examples | Goes to |
|---|---|---|
| Settings the script changes, play progress | `text_speed`, `speech_mode`, the dialog-options and top-bar fields, `do_once_tokens`, `randseed`, the music queue | stays: the game's own state |
| Blocking and transient state | `wait_counter`, `messagetime`, `in_cutscene`, `fast_forward`, `shakesc_*` | stays for now; some later to the blocking-loop classes |
| The current room | `room_width`, `room_height`, `bg_frame`, `walkable_areas_on`, `room_bg_modified`, `entered_at_x` | done 2026-11-16: all to `Room` (`LoadedWidth`, `LoadedHeight`, `BgFrame`, `BgFrameLocked`, `AnimBackgroundDelay`, `WalkableAreasOn`, `EnteredAtX`, `EnteredAtY`, `EnteredEdge`, `BgModified`, `MaskModified`, `ScriptFinished`); none to `RoomState`: none is kept per room between visits, and moving one there would make it persist. `LoadedWidth` and `LoadedHeight` are not the room's `Width` and `Height`: they are 0 until the first room is loaded and after `unload_game`, which the script's `game.room_width` shows in `game_start` |
| Per-object custom properties | `charProps`, `invProps`, `guiProps`, `dialogProps`, `guicontrolProps` | done 2026-11-17 for the character, the inventory item, the dialog and the audio clip: `PropertyOverrides` of each live object; the GUI's and the GUI controls' done 2026-11-22 (`GUIObjectState::PropertyOverrides`, 5.1a step 5 part 2) |
| What outlives a restore | `voice_avail`, `separate_music_lib`, `enable_antialiasing`, the text language | done 2026-11-15: `EngineServices::VoiceAvail`, `SeparateMusicLib`, `TextLanguage`, `TextLocaleName`; `ShouldAASprites()` reads `Config.AntialiasSprites`. The save keeps the `separate_music_lib` slot: read and dropped, written from the engine's value |
| Viewports and cameras | `_roomViewports`, `_roomCameras` | done 2026-11-16: `GameViewports`, held as `Game::Viewports` |

The legacy reader of the "Game State" component keeps its byte order and assigns to the fields where they are.
The script's `game.` variable is read through `CCScriptGame`'s offset switch, not the C++ layout (C3).

## 6. Field tables

The fork already describes `Game.agf` (`xml_fields.h`) and the script bindings (`script_binder.h`) by rows.
The same for records, in two kinds: **field rows** say what each data member of a struct is (5.9), **layout
rows** how a frozen format stores it.

### Field rows (5.9; designed with the user 2026-11-16 and built for the character)

How far to take data-driven code was left open by the design of 2026-11-15. It was decided against the real
`CharacterDef` (32 fields) and `CharacterState` (52), with the tables written and measured first. The names in
the code say *field*, not *property*: `PropertyDesc` and `Character.GetProperty` are the game's custom
properties.

```cpp
// Common/game/character_def.cpp. The struct declares: static AGS::Common::FieldTable<CharacterDef> Fields();
constexpr FieldRow<CharacterDef> kCharacterDefFields[] = {
    Field<&CharacterDef::Baseline>("Baseline"),
    Field<&CharacterDef::Name>("Name"),
    OpaqueField<&CharacterDef::Events>("Events"),
};
static_assert(FieldsCoverStruct(kCharacterDefFields), "CharacterDef: a field has no row in kCharacterDefFields");
```

- **A row is a name, a member and a role** (`Common/util/field_table.h`, header only). The member gives the
  address and, through its type, the operations (`FieldValue<V>`: equal, print, alter), which every row of that
  type shares: numbers, enums, `String`, points, vectors, maps and arrays of those have them, and so has a
  struct with a table of its own (`CharacterState::Anim`); a base class is one row (`BaseFields`); a member of
  a class type with private data is one row with a `FieldValue` specialization beside the table
  (`GameState::ScriptTimers`). **The role says what a restore gives the field** (reworded 2026-11-17, batch
  `roles`; until then `FromDefinition` and `Transient` each carried two or three meanings): `Saved` (a part of
  the state: a restored game has the value the saved one had), `FromDefinition` (the definition gives it: the
  object has the definition's value whenever it is built or loaded from its definition, a room's entity at
  every load of the room, a game's entity at the start of the game, and a save does not hold it: a region's
  light and tint, a walkable area's scaling, the script names), `Derived` (computed from other fields; a restore
  computes it again: the character's `EffectiveOffset`, `EffectiveAnchor`, `SpriteWidth`, `SpriteHeight`,
  `FrameOffsetX`, `FrameOffsetY`, `OffsetZoom`), `Transient` (what the running game is doing now: a save does
  not hold it and a new game has the member's initializer; so has a restored game, since 5.11 step 3: how the
  last wait was skipped, the location last named) or `Opaque` (not a value that can be
  compared or stored; listed so that the table is whole: the two event tables for now, which have no
  comparison). `FromDefinition` was added with the room's tables (the user, 2026-11-16): until then such a row
  borrowed `Derived`. `Transient` was added with `GameState`'s table (5.1a step 4, 2026-11-17, the supervisor's
  proposal): its 15 rows there are also the list of what 5.11's restore into a fresh `Game` has to settle, and
  `AudioClipState::PropertyOverrides` has it too (no save holds an audio clip's values and a restore clears
  them).
  **A row's role is about the member's own value.** For a member with rows of its own (a struct with a table,
  or a vector, a plain array or a `std::array` of such structs) `Saved` means "see its own rows", and any other
  role covers the whole member, every field in it at any depth. The comparison, the print and the alteration
  descend into a base, into such a member and, element by element, into such a list, so a difference is
  reported by field (`TintRed: 0 != 1`, `Anim.Delay: 0 != 1`, `Loops[2].Frames[0].Delay: 3 != 4`); a list is
  never resized by `AlterFields`, its length being the definition's or its owner's and not a value of the table
  (two lists of different lengths give one line, `Loops: 2 items != 3 items`); a list of plain values stays one
  value. So `ViewDef::Loops`, `ViewLoopDef::Frames` and `DialogDef::Options` are plain `Saved` rows whose
  elements carry the roles (a frame's `Sprite` is `Saved`, a loop's `FrameCount` is `FromDefinition`): the
  round-trip tests work on whole views and dialogs, and a writer that walks the rows (5.12) reaches every frame.
  Until this rule those three rows were `FromDefinition` and hid their elements.
  `AlterFields(object, role)` alters the rows of one role, which is how a test of a load shows both halves: a
  `Saved` field keeps the altered value, a `FromDefinition` field comes back as the definition's.
- **One row per data member, never more.** The bits of `Flags` are not rows: for a comparison and for a save
  `Flags` is one integer.
- **What a row does not hold** (the user, 2026-11-16, on these findings):
  - *the default:* it is the member initializer, as in `xml_fields.h`;
  - *a range:* nothing reads one yet, and the character's range-checked setters follow four policies
    (`AudioPanning`, `AudioSpeed`, the volume, the anchors and the rotation clamp silently; `Opacity`,
    `Transparency`, `BlinkInterval` and two flags quit; `Scaling` warns and clamps; `Frame`, `Baseline` and the
    blocking size check nothing), so a range in a row could not replace them without changing behaviour. A
    range is added to the row type when something reads it (a check of a restored save, an inspector);
  - *script exposure:* a binding is a function per property with an address of its own, which plugins call
    (C4), and the script VM is an engine ring that Common cannot name. Script properties are bound from the
    member in the engine's binding table (below), not from the row;
  - *behaviour:* no change hook. The engine writes these fields directly in hundreds of places, so a hook
    would fire only for writes through the table and code would come to rely on what the engine's own writes
    never trigger. After a write through the table (a restore, an inspector) the live class recomputes its
    `Derived` fields in one function; a test compares them, so a forgotten one fails.
- **A field without a row does not build.** `FieldsCoverStruct` counts the members of the struct at compile
  time (the largest number of initializers its aggregate initialization takes) against the rows; checked with
  MSVC, GCC 13, Clang with libc++ and GCC 8.3 (the Debian 10 builder image). So an `XDef` and an `XState` is an
  **aggregate**: no private data, no constructor written out, no virtual function. `CharacterDef` needed its
  event table public (`Events`) and its five defaulted special members deleted. A struct that keeps
  constructors (`AnimFlowParams`, `ViewAnimateParams`) has a table without the count. The count does not tell
  two rows of one member from two members (the table's test does, `FieldsAreDistinct`) and does not see the
  live class's own members (`Character::_graphicSpace`: it moves into the state, 5.9 step 2).
- **The table is in the struct's source file**, the struct declares `static FieldTable<X> Fields();` with a
  forward declaration, no include. In the header the two character tables cost about 0.13 s on each of the 35
  files that include `character.h` (0.85 s without, 0.98 s with, the fastest of 7 compiles of a file that
  includes only it, MSVC); in the source file once.
- **No schema file** (the user, 2026-11-16). A generator would have to run in every build system (CMake, the
  hand-written solutions, Xcode, Android) or its output be checked in with a drift check, and a generated
  struct is harder to read, to rename (`rename_fields.py`) and to port from upstream. With the count the only
  thing written twice is the field's name, and the compiler guards it. One schema for C++ and C# stays
  unplanned (L.3).
- **What reads the rows.** Today `DiffFields`, `PrintFields` and `AlterFields`: the test
  `SavegameContent.EveryCharacterFieldIsRestored` sets every saved field of a character, saves, restores and
  compares, and names a lost field (today's save code loses none of the 73; with a derived field marked saved
  it fails with `SpriteWidth: 1 != 0`). The hand-written test checked 20 of the 84 fields. Next: the comparison
  of two `Game` objects (5.11) and the new save format (5.12), which adds two operations per value type (read,
  write), not per row. A row's name becomes a part of the save format the day a save holds it: from then on a
  renamed member keeps its row's name.
- **Script properties are bound from the member, in the binder** (5.9 step 3). Of the character's 142
  property functions (152 binding rows; all types have 1,015), 77 are exact forms: 35 return a member, 14
  assign one, 28 test or set a flag bit; one is called by engine code by name. A function template makes each
  (`ScMethod<&FieldGetter<Character, &Character::Z>>("Character::get_Z")`), a plain function returning `int`
  or `float` whatever the member's width, since plugins call it as a C function. The script object's type is a
  template argument: a member of the second base is at another offset in `Character`. The generated code is
  the hand-written function's (`mov eax,[rcx+190h]`, MSVC `/O2`) when the template reads through a reference
  cast to the member's class; through `obj->*Member` MSVC adds a null test of the object, four instructions.
  So each conversion is proven by comparing the objects, as 5.2 step 2 was. A function with a check, a clamp,
  a view number plus one or a call after the write stays a named function (65 of the 142).
- **The drift check of `agsdefns.sh` needs no rows:** it compares the imports the compiler reads from
  `agsdefns.sh` with the registered names (`Engine/test/data/script_exports.txt`); no test does that today
  (5.9 step 4).

### Layout rows

```cpp
// How a frozen format lays a record out: beside the format. Order, width, padding.
inline constexpr LayoutRow<CharacterDef> kCharacterFileLayout[] = {
    Int32<&CharacterDef::NormalView>(),
    Int16<&CharacterDef::Baseline>(),
    Skip(2), // alignment padding in the file
};
```

- **Layout rows** are for the game file only, where C1 freezes order, width and padding: one loop for the
  reader and one for the writer, so the two cannot disagree; a hand-written row covers what a plain row cannot.
  They are optional: the game file code can also stay as moved (5.8 step 2). Saves need none (6a).
- One plain property of a character is written by hand in twelve places today (the C# property, the project
  struct, its XML row, the conversion, the field, four stream lines, getter, setter and two binding rows, the
  `agsdefns.sh` line). With field rows, members bound to the script and the new save format it is nine (the
  field's row replaces the four stream lines and the getter and setter go), and the compiler or a test guards
  each pair.

## 6a. The save format is free to change

The user, 2026-11-15: the current save format need not be kept; old saves are read by a legacy routine. C2
stays as written (saves made by 3.99+ engines load), and constrains reading only.

- **The legacy reader is gone** (5.12 step 5, 2026-11-22; PLAN.md D8: the engine reads the fork's format only,
  from revision 3 on). Until then it was the old code in one place (5.8 step 1), never extended, guarded by the
  `compat_restore` saves and by buffers of the old writers; "As built", step 5, says what was deleted.
- **The new format is written from the field rows** (5.12; the rows with the role `Saved`, section 6). Proposed shape: per type, the list of saved
  field names and types once, then the objects' values in that order. The reader matches the saved names
  against the current rows: a field the save lacks keeps the value the `Game` got from its definition, a field
  the engine no longer has is skipped. So adding a property needs no reader change and no version number of
  its own (the save's one revision goes up, "The design of 5.12" below).
- **Only what differs from the definition needs writing.** Today every frame of every view and the whole of
  every GUI go into each save. Because a `Game` starts as a copy of its definitions, an object equal to its
  definition can be left out.
- **A shared part is one block** in the new format, written by the part's rows wherever the part is used. The
  interleaving of section 7 concerns the legacy reader only.
- **Rows do not cover everything.** Managed objects (their managers serialise them already), script global
  data, plugin data, bitmaps, and the lists that grow during play (overlays, move lists, room states) keep
  writers of their own inside the new container.
- **Decided in 5.12 step 3** (the user, 2026-11-21; "As built", step 3, below): lists are not matched by script
  name. The names are in the save as a check: an index that has another script name in the game than in the
  save refuses the restore. The size and time against the old format are in LOG.md "5.12 step 2".

### The design of 5.12 (the supervisor, 2026-11-18; the versioning decided with the user)

From an inventory of what the seven components with field tables write against the rows (every `Saved` row
is written today but two, below; about thirty values a save holds are members of `Game`, of `Room` and of
the camera and viewport classes, which have no table), and from today's versioning: 67 version values in 16
enums, 69 version checks in the readers, 44 of which only read a field that was added, and the same release
repeated across the enums (`_34` in four, `_26` and `_18` in five), since a change of meaning cuts across
components.

**Versioning: one number for the whole save, names inside it** (the user, 2026-11-18).

```cpp
// savegame.h: the only version of the new format, a plain counter
enum SaveRevision
{
    kSaveRev_First = 1, // the first format written from the field rows
    kSaveRev_Current = kSaveRev_First
};
```

- A record describes itself: a block holds the names and shapes of its record types' saved fields once,
  then the values. The reader matches names: a field the save lacks keeps the value its object had (a new
  game's), a saved field the engine no longer has is skipped, an order or an integer width that changed
  needs nothing.
- The revision goes up with **every** change of what a save holds: a row added or dropped (no reader code,
  only the number), a meaning that changed under the same name, a new layout of a hand-written block (one
  step in `UpgradeRestoredGame(Game &, SaveRevision saved)`, or a branch in that block's reader, which is
  given the number). The engine refuses a revision above its own, as it refused a newer component: without
  the bump on an added row an older build would read a newer save and drop what it does not know.
- A test holds the saved schema (`Engine/test/data/save_schema.txt`, as `script_exports.txt` holds the script
  API) with the revision it was taken at: rows that changed without the number fail it. A meaning changed
  under the same name and shape is the one thing no test sees.
- No version per block, none per field. A plain counter, not a release number as upstream's `4000034`: the
  header already names the engine version that wrote the save, and the number changes more often than a
  release does.
- **Branches** (the user's question): two branches that each change what a save holds both take the next
  number, so a save made by a branch build may be misread once the branches are merged. Accepted: a save is
  promised to load from a commit on the main branch on, not from a test build. Considered and not taken: a
  list of named format features in the header instead of the number (a merge is then a union and nothing is
  renumbered; it costs a list of dropped field names kept for good).
- The legacy reader keeps its 16 enums, frozen. A legacy save counts as revision 0: the same upgrade steps
  run after it.

**The file.** A new signature, `AGS Draconian saved game`, so that an upstream engine says "not an AGS save"
instead of misreading the file, and the old signature alone selects the legacy reader. After it the header
has today's layout (the revision where the version was, the file format block, the environment, the user's
text and image), read by the same function, so a save list shows both formats. Then the blocks: a name tag,
flags (deflate), the sizes, the data, the closing tag; today's component framing without the version and the
checksum that was never computed.

**Records** (`Common/util/field_record.h`, and three operations per value type in `field_table.h`: shape,
write, read). A stored value is one of eight kinds: an integer of variable length (every integer, bool and
enum), a float, a double, a string, bytes, a list, a map (written in the order of its keys, so the same state
gives the same bytes: today the timers, the do-once tokens and every property list are written in the hash
table's order), a record. A table has a name, which is the record type's name in a save and stays when the
C++ type is renamed, as a row's name does. A record holds the rows of role `Saved`, by the rule of section
6: a `Saved` row over a member with rows of its own is a nested record, a row of another role is not in the
save at all. A base class is a nested record, so a shared part is described once per block (section 7). A
list of records keeps its length when it is read (the definition's): the elements both have are read and the
difference is reported to the block, which treats it as today's count mismatch.

**Blocks.** `Engine/game/save/savegame_blocks.cpp` is the new format; `savegame_components.cpp` becomes
the legacy reader.

| Block | Holds | Written from |
|---|---|---|
| Game Info | the game's info map, for `validate_restored_save` | a map value |
| Game State | `GameState`; the values of `Game` outside it (options, player, palette, speed, loop counter, cursor, the interface under the mouse); the current room's play values; cameras and viewports | the rows of `GameState`; small structs with tables that the block fills from the classes (a `Game` and a `Room` have no table; `RestoredData` already has such structs for the cameras, the viewports and the audio channels) |
| Audio | the audio types, the playing channels | the types' rows; the channel struct's |
| Characters, Inventory Items, Dialogs, Mouse Cursors, Views | the entity lists | the definition's and the state's rows of each entity |
| GUI, Overlays, AnimatedOverlays, Room States, Loaded Room State, Move Lists | as today | **carried**: the bytes of the legacy component at its last version, read by the legacy reader's function. A carried block is never changed, it is replaced: by records for the room states, the move lists and the overlays (they need `RoomState`'s table, 5.9 step 5), for the GUI when it has records (5.1a step 5) |
| Dynamic Sprites, Dynamic Surfaces, Script Modules, Managed Pool, RTTI, Plugin Data | bitmaps, the scripts' data, managed objects, the plugins' own bytes | carried, and they stay bytes: rows cannot describe them. Their writers leave the legacy file at the end |

An entity list is laid out for the prescan and for what follows: the list's length in the saved game and the
counts that `RestoredSaveInfo` gives a script (a view's loops and frames, a dialog's options), then the
schema, then the count of the objects written, each with its index. The first step writes every object; an
object equal to a new game's can then be left out without a change of the format.

**Only what differs from a new game** (step 2). The writer starts a game aside on the same definition, as a
restore does, and leaves out an object whose saved fields equal that game's (`SavedFieldsEqual`), whole
objects only: an object the play changed is in the save with all its fields, one it never changed is the
game's as the definition has it when the save is restored. So after a patch of the game an untouched
character has the patched definition and a played one keeps its saved state, never a mix of the two inside
one object. The reader starts from the same new game, so what is left out is what it already has. The
buffers a restore writes for itself (the components kept from the running game, the audio of a suspended
game) are written in full, with no second game.

**What the rows changed or showed** (the inventory): `CharacterDef::ScriptName` was a `Saved` row that no
save holds (the dialogs' and cursors' are `FromDefinition`; fixed); a dialog option's `Text` is stored only
when a script set it (`DFLG_TEXTSET`), which the block keeps (the text is blanked in the copy it writes and
the definition's is given back after the read); `HasSpeechVoice` was read as "any bit set" of the word it
shares with `IsSpeechVoiceBlocking` (a record stores each); the music library switch and the gamma were
written and dropped by the reader (not written any more); the reader ignored the errors of the three
property lists (a record's read has one error state).

**As built** (step 1, 2026-11-18; LOG.md "5.12 step 1"):

- **A record set.** Wherever a block holds an object it holds a counted set of records, each with its type's
  position in the block's schema before it (`ReadRecordSet`): a character is the set {`CharacterDef`,
  `CharacterState`}. A reader takes the types it knows and reads past the others by their saved shape, so a
  record type can be added to or dropped from an object like a field. Outside the records a block holds only
  its layout: counts of the items that follow, lengths of lists, indices.
- **A part of a record.** `GameState` is in two blocks: the Game State block holds every saved row but three,
  the Audio block holds `DefaultAudioTypeVolumes` (a restore that leaves the audio out must leave it too);
  `GuiProperties` and `GuiControlProperties` stay in the carried GUI block. `AddRecordTypePart` describes such a
  part and the three-argument `WriteRecord` writes it; a reader needs nothing, it reads the fields a block holds.
- **A block of records is read from memory**: the reader checks every count against what the stream has left
  before it allocates, and a stream that inflates as it reads cannot tell (`ReadRecordsBlock`). A carried block
  is read through the stream, as a component was.
- **Size**, measured on two games with the same state saved by the last engine of the old format and by this
  one, deflated as the engine writes: the fixture game's restart point 7,850 against 10,331 bytes, a private
  AGS 4 game's own save in one room 26,244 against 28,084 bytes. The data shrank (144 KB to 120 KB inflated in
  the second; the views 23 KB to 10 KB) and the names cost about 2 KB a save after deflate (the Game State block
  alone 410 to 1,925 bytes: 150 names), a fixed cost. Step 2 leaves out the objects that the play never changed.
- **The loop counter** is given to `SavegameBlocks::WriteAll` by its caller: the game ring does not include
  `main/game_run.h`. It is the process's value kept in a save; a member of a context would end the parameter.

**As built** (step 2, 2026-11-21; LOG.md "5.12 step 2"):

- **One function starts the game a save is read into**, `StartGameToReadInto` (`StartGame`, then
  `ClearForRestore`): `ReadSaveIntoGame` calls it for the restore's game and `StartSaveBaseline` for the game a
  save is compared with, so what the writer leaves out is what the reader's game has. The baseline is the
  current game only while it starts (a `CurrentGameScope` around that call); the writer reads the running game
  as the current one and the baseline through a pointer (`WriteAll`'s `baseline`), and `SaveGameState` ends it.
  It is made only when the selection has a block with an entity list; if it cannot be started the save is
  written whole, with a warning.
- **An entity's record types are stated once**: `EntityRecords<CharacterDef, CharacterState>` and its like
  (`savegame_blocks.cpp`) give the block's schema, write an object's record set, compare it with the baseline's
  (`SavedFieldsEqual` of each type) and read it. A record type added to an entity cannot miss the comparison,
  which would leave a played object out of the save.
- **Whole objects**, by index: an object is left out when every record equals the baseline's; one that differs
  in a field is written with all its records. Not left out: the "Game Info" and "Game State" records, cameras,
  viewports, the playing channels, the record set after the audio types.
- **An empty schema**: a block that writes no object of its list writes a schema of no type at the schema's
  place, which a reader reads as any other (1.3% of the measured save).
- **What a started game takes from elsewhere than the definition** in the six entity record types: nothing
  from the configuration, the translation, the fonts or the debug flag (those reach `GameState` and the
  options, written as before). The start computes a character's `ID`, `IdleTimeLeft`, `FullStepX`, `Loop` and
  the player's starting inventory from the definition: a baseline has to be a started game, not the definition.
- **The reader's steps for an object it reads** (`FinishRestoredCharacter`, `GiveDefinitionTexts`) hold for an
  object left out from its start (`StartGameValues`, `StartFromDefinitions`).
- **Floats** are compared with `==`: a field at -0.0 against a new game's 0.0 is equal and comes back as 0.0; a
  NaN equals nothing, so its object is written.
- **The buffers a restore writes for itself** pass no baseline: the suspended game's "Audio" block is read
  back into the running game, not into a new one.

**As built** (step 3, 2026-11-21; LOG.md "5.12 step 3"): revision 2, `kSaveRev_ListNames`.

- **Script names are a check, not a key** (the user, from the code of three options). A save holds an object
  under its index, and so does every other number in it: a script's variables, a character's `Following`, an
  inventory array, the pool's handles of the static objects. Following the names would move an object's own
  state to its new index and leave all of those on the old one, and the numbers in script variables cannot be
  found. So the index stays the key, and the four lists whose objects have script names (characters, inventory
  items, dialogs, mouse cursors) hold the name of every object of the saved list, written or left out, after
  the length and the counts and before the schema (`WriteListNames`, `ReadListNames`; one `NamedList` per list
  gives the message's name and the definition's script name). The reader and the prescan compare them with the
  game's definition for the indices both have, exactly: a difference is `kSvgErr_GameContentAssertion` whatever
  the restore's flags and whether or not the script has `validate_restored_save` ("Mismatching Characters: #2
  is "cBob" in the save and "cGuard" in the game."); a prescanned slot is left out of the script's list. A list
  that grew at its end loads as before (where the count's rule allows it). The cost that was accepted: a
  script name renamed by a patch refuses the saves made before it, since a rename cannot be told from a
  reorder. No names: views and audio types (the game data has none), the audio clip of a channel, the GUIs and
  the room's entities (carried blocks: they get names when they become records, step 4).
- **A layout that changed is a branch on the revision**, as the design allows for what is not a row:
  `ReadListNames` reads nothing for a save below `kSaveRev_ListNames`. The rows that changed need none: a
  revision 1 save lacks the three new values, which keep a new game's, and its `RandomSeed` is read past.
  A whole save of revision 1 was made by the last engine that wrote one, before the revision went up, since
  the unit tests only write the current one. Such saves are **kept on the developer's machine, not in the
  repository** (the user, 2026-11-21): `.compare/save-revisions/<name>/agssave.001`, a `compat_restore_local-*`
  case of `ctest` for each one that is there.
- **What became `Saved`**: `GameState::WaitSkippedBy` and `WaitSkippedByData` (the result of the last wait),
  `LocationNameSaveCursor` (it gives `RestoreCursorModeTo` and `RestoreCursorImageTo`, which were saved, their
  meaning), `SwapPortraitLastLastCharacter` (its sibling was saved). `RandomSeed` is deleted: it was saved and
  never applied, and applying it would give the same numbers after every restore of a save.
- **Values that the restore's room load must not take** (`KeptAcrossRoomLoad`, savegame.cpp):
  `load_new_room` sets a room up as entered, and a restored game is not entering it. Kept across the load:
  the script timer and the mouse's bounds (as before), `Room::AnimBackgroundDelay`, `GameState::BgAnimWait`,
  `Room::EnteredEdge`, `GameState::PlayerRegionID`. A value that `load_new_room` assigns and a save holds goes
  into that struct. Not kept, by design: the loaded size (the room file's), what `RebindDefinition` gives again.
- **Derived, not saved**: a room object's `FrameOffsetX/Y` are computed at every `update_object_scale` from
  `View`, `Loop` and `Frame` (0 for a plain sprite, and for a frame that the game's views do not have), as a
  character's are. The row's role was `Derived` before, with nothing that derived it at a restore. The
  buttons' image offsets cannot be derived (a stopped button keeps no view, loop or frame): they stay in
  `KeepAcrossRestore` until the GUI's block is records.
- **A saved number that the engine will index with is checked while the save is read**, where a refusal lets
  the running game go on (`CheckRestoredCursor` in `ReadSaveIntoGame`), not after the exchange.

**As built** (step 4, 2026-11-22; LOG.md "5.12 steps 4 and 5"): revision 3, `kSaveRev_RoomRecords`, which is
also the lowest revision read (`kSaveRev_LowestSupported`; the user dropped revisions 1 and 2, which held
these blocks as the old format's bytes).

- **The structs first** (5.9 step 5): `RoomState` is an aggregate with a table; the play values of the custom
  properties are each entity state's `PropertyOverrides`; a live class of the room has a table of base rows
  ("RoomObject" {Def, State}), which hides the two bases' `Fields()` and lets a list of the class be compared
  and stored element by element. `ScreenOverlayState` and `AnimatedOverlayState` are aggregates that their
  classes derive from privately (`GetState()`, a constructor from a state that computes the derived fields):
  the class keeps its interface, the table sees every field. `MoveList` has its table as it is.
- **A room state** in "Room States" and, for a room without a state of its own, in "Loaded Room State": the
  count of its objects (the reader sizes the list with it: a list of records keeps its length when it is read),
  then the record set {"RoomEntityNames", "RoomState"}. A state read starts as a new `RoomState`.
- **The rooms' script names are a check, as the game lists' are.** A state's entities hold their script names
  in their definition part (`FromDefinition`: the room file gives them at every load); the writer puts them
  into the "RoomEntityNames" record, the reader gives them to the entities. `CheckRestoredRoomNames`
  (`ReadSaveIntoGame`, before the games exchange) reads each such room's file without its images
  (`ReadRoomFileScriptNames`: the main block, `ObjScNames`, `v400_areanames`, into a `RoomDef` of its own, since
  the read game is current aside) and refuses the restore at the first index where the save and the file
  differ; a list that grew at its end passes; a room file that cannot be read is a warning. Not at the room's
  entry, where the restore can no longer be refused; not in a prescan, which would read every visited room's
  file for every slot. Measured on a game of 53 rooms: 32 ms with cold files, 6.5 ms afterwards.
- **What rows do not describe inside a block of records:** the loaded room's changed backgrounds and masks,
  written by `WriteBitmap` at their places in the layout; the reader checks a bitmap's stated size against what
  the block has left before it makes one.
- **Numbers that no count bounds are capped** (`kMaxSavedSlots`): an overlay's ID, an animation's overlay ID,
  the move lists' length, and a state's objects at the room file's limit: the reader sizes a list by them.
- **No baseline** for these blocks: a new game has no room state, overlay or move list. A block that writes no
  object writes an empty schema.
- **Size:** a room state's schema once per save and its names per visited room: the corpus save 25,066 to
  about 25,870 bytes (the block inflated shrank, 6,117 to 4,467).

**As built** (step 5, 2026-11-22): the engine reads one format.

- `savegame_blocks.cpp` writes and reads every block. Three kinds: records; bytes that rows cannot describe
  (dynamic sprites and surfaces, the scripts' data, the managed pool, the RTTI, the plugins' data), each with
  its writer and reader side by side and no version; and the GUI's block, the classes' own save methods
  (`Common/gui`, `AnimatingGUIButton`) at their one version, until 5.1a step 5 makes it records.
- Deleted with the old format: `savegame_components.cpp`, the structs' `ReadFromSavegame` methods and their
  version enums, the header without a file format block, the flags that said what an old save lacked
  (`HasOptions`, `HasLoopCounter`), the legacy half of `KeepAcrossRestore`.
- A file with upstream's signature is refused where the signature is read (`kSvgErr_OtherEngineFormat`), a
  revision below 3 where the header is read, each with a message that says why.
- The guards: the unit tests of the blocks (a whole game with every saved field altered through the tables
  comes back the same), `restore_flow`, and `compat_game_<release>`: a game built by a released 4.0 editor run
  by this engine, saved by it and restored.

**As built** (step 6, 2026-11-22; LOG.md "5.12 step 6"): the codec works on memory. `RecordOutput` appends to a
`std::vector<uint8_t>` and `RecordInput` parses a byte span; neither knows `Stream`. A block of records is written
into a buffer that goes to the stream in one `Write` (`WriteBlockData`), and read whole into a buffer, as before,
which its reader parses (`ReadRecordsBlock`). The block's functions take the `RecordOutput &` or `RecordInput &`,
never the stream, so a record read and a raw read cannot fall out of step. The schema is written and read by the
codec (`RecordOutput::WriteSchema`, `RecordInput::ReadSchema`), and the reader owns the schema it read; a second
`ReadSchema` replaces it and forgets what it matched against the first. What a layout holds outside records goes
through `WriteRaw`/`ReadRaw`, in practice the loaded room's bitmaps: `WriteBitmap` into a scratch buffer, and
`ReadBitmap` from a `MemoryStream` over the block's own bytes. The format and the revision are unchanged.

## 7. Shared parts

The overlap, by meaning, from the field-by-field comparison:

| Part | Fields | Who has it | State of the logic |
|---|---|---|---|
| Identity and interaction | id, script name, name, events, custom properties | room entities share `RoomObjectBase`; characters, inventory items and GUI objects repeat it | properties share helpers; the four `Run...Interaction` functions are near-identical copies |
| Graphic properties | tint (5 values and flags), opacity, blend mode, rotation, pivot, shader | characters, room objects, overlays; GUI objects have four of them | setters are copies with the same range checks; only blend-mode validation is shared |
| View animation | view, loop, frame, wait, `ViewAnimateParams` | characters, room objects, animated buttons, animated overlays | all call `CycleViewAnim`; the wrappers are copies that differ at the end of an animation; the cursor has its own loop |
| Movement | move list slot and handle | characters, room objects | both call `do_movelist_move`; the stage loop is copied |
| Blocking rectangle | x, y, width, height | characters, room objects | centred on the character, left-anchored on the object |
| Frame sound | volume, panning, speed | characters, room objects | shared (`CheckViewFrame`) |

What differs under the same name, each a behaviour question: scale (percent as `int16` on characters and
objects, a float factor on overlays and GUIs); flag polarity (`CHF_NOINTERACT`, `NOBLOCKING`, `MANUALSCALING`,
`NOLIGHTING` against the positive `OBJF_` forms); "none" values (no view is -1, `UINT16_MAX` or a quit; not
moving is 0 on characters, -1 or 0 on objects); default anchor ((0.5, 1), (0, 1), (0, 0)); setter side effects
(`SetObjectBaseline` marks the object changed and `Character_SetBaseline` does not; the object's light level is
not clamped).

In today's save streams the shared groups are interleaved with other fields; only the tail from `AudioSpeed`
on has the same layout in characters and objects. The legacy reader keeps reading them field by field; the new
format writes a part as one block (6a).

Two steps: the **data** in 5.1a (a group that a second type already has with the same meaning is declared once,
when that type is split; nothing visible changes), the **logic** in 5.10 (tests that pin today's behaviour per
type first). Part names are chosen when the second type is split.

## 8. Restore and reset with two instances (5.11)

| Obstacle | Way through |
|---|---|
| The managed pool registers objects by the address of the globals | one pool per `Game`; registration goes through the current `Game` |
| Scripts import `&play`, the static arrays, `&_sc_PlayerCharPtr` by address | a restore already unlinks and relinks the scripts; the exports are registered again after the exchange |
| Plugins hold `&game.chars[i]`, `&scrObj[i]` | **exchange the contents** (the user, 2026-11-17, of three ways shown as code: this, switching the pointer, one game with an in-memory snapshot). Exchanging the contents element by element (not the vectors' buffers) keeps the addresses (C4), but the pool filled during the read maps handles to the second instance's addresses and must be rebound. Switching the current pointer keeps the pool right and moves the addresses, so plugins would have to fetch their pointers again after a restore |
| Script global data is copied into the live instances | it is already read into `RestoredData` first; it becomes part of the `Game` |
| `validate_restored_save` runs in script with the restored state live | exchange, validate, exchange back on a refusal: with two instances a rollback is the same operation |
| Dynamic sprites live in the sprite cache and are freed first today | each `Game` owns its list of dynamic sprite slots; the hardest part, to design in 5.11 |
| Audio channels, draw caches | rebuilt after the exchange, as `DoAfterRestore` does today |
| The loaded room | the second `Game` loads its own `Room` |

**Sprites** (the target, the user 2026-11-16, confirmed 2026-11-17 against two smaller ways: the set staying the cache's, which is the first batch on the way, and holding the sprites aside during a restore; to design in detail in 5.11). The sprite cache holds two things
with different lifetimes today. The static sprites are read from the game's sprite file on demand, kept up to a
memory limit and evicted: an asset cache, which lasts as long as the game file and holds nothing a save needs.
The dynamic sprites are bitmaps a script creates; they sit in the same cache, locked against eviction, in the
same number space (a dynamic sprite's number is valid wherever a sprite number is, C3), and they are game
state: a save writes each bitmap, and a restore frees all of the running game's before it reads the save
(`DoBeforeRestore`), which is one reason a failed restore cannot go back. The target:

- a **sprite asset service** in `EngineServices` for the static sprites alone: number to bitmap, load and
  evict; its sizes and flags belong to the definition and are not written during play;
- the **dynamic sprites belong to `Game`**: a table of slot to bitmap and info, saved and restored with the
  game, destroyed with it;
- **one lookup in front of both**: a number in the game's dynamic table resolves there, any other goes to the
  asset service;
- a **restore** builds the second `Game`'s dynamic sprites inside it; on success the games are exchanged and
  the textures drawn from dynamic slots are dropped, on failure the second `Game` is discarded.

5.1a step 3 takes the first step only: `Game::SpriteInfos` is the live info table (a copy of the loaded one,
which hides it), and the cache is pointed at it instead of at the definition's.

**What 5.11 step 1 built (2026-11-17): the starting state of a `Game` no longer needs the engine's startup.**
A `Game` built on a `GameDef` is started by three things: the members' initializers (every constant; a test
holds the printed `GameState` of a started game), `StartFromDefinitions` (the live copies) and
`StartGameValues(Game &, const EngineConfig &, bool debug_mode)` (what the definition and the configuration
decide: the option-driven values of `GameState`, the characters' idle time and starting loop, the starting
inventory), which writes the game alone; a test starts three `Game` objects on one definition and compares
them by their field tables. Not yet part of that start, and for step 2 to place: the palette (the hardware
drivers hold the address of `game.Palette` and draw an 8-bit game's preload image before it is filled), the
character fields that `InitAndRegisterCharacters` writes inside the registration, the room context's values,
and two readings outside the game (the height of font 0 and the GUI module's colour depth, both the same for
every `Game` of one definition).

`RestartGame()` without a restart point fails today (the automatic first restart point went with the
pre-3.6.1 paths). Decided by the user, 2026-11-17: it starts a new game from the `GameDef`, with no save file,
which is a behaviour change; a new `Game` is built and started aside and made live as a restored one is.
Built in step 3 ("The design of step 3", below).

### The design of step 2 (the supervisor, 2026-11-17, from two inventories of the code: what holds an address into `Game`, `Room` or the pool, and every path of a dynamic sprite)

**Two ways to change the game the engine works on, each for one purpose.**

- **The current game is switched** (`Game::SetCurrent`, in a block through `CurrentGameScope`) to work on a
  game *aside*: to start a second game, to read a save into it, to end it. The switch moves everything that
  is "of the current game" in the process: `Game::_current`, `Room::_current` (the game's own `Room`), the
  managed pool, and the sprite cache's table and dynamic set. Nothing that the engine shows, plays or exports
  to scripts is touched while a game is current aside: no room is loaded, nothing is registered with the
  script system (`simp`), no plugin hook runs, the draw and texture caches are not notified.
- **The contents are exchanged** (`Game::ExchangeContents`) to make a second game the *running* one: the
  running `Game` object keeps its address, so what scripts (`simp`), plugins, the graphics driver and Allegro
  hold stays valid (C4), and going back is the same call.

**Working aside is silent.** While a `CurrentGameScope` is open (`Game::IsCurrentAside()`), the draw module
ignores what the game does: a sprite freed or replaced in a game aside drops no texture and calls no sprite
user, a script shader disposed there deletes no driver shader. Sprite numbers and shader numbers are per game,
and the caches are keyed by number: without this, ending a refused game would delete the running game's
shader of the same number. The driver's shader programs and instances are derived from the running game's
script objects: all are deleted when a game is suspended and built again by `RestoreShaders` when one is
entered or resumed.

**What a restore keeps from the running game** (as step 2 left it; step 3 settled the list, see "The design
of step 3": six of these values are the process's now, two kinds are still copied until 5.12, the rest has a
new game's value). Until step 2 the save was read into the running game's own
objects, so whatever no component writes kept the running game's value. A second game would have a new game's
values there, so `KeepAcrossRestore` (savegame.cpp) copies exactly these into it, one line each with its
reason, after the running game was suspended (the fade-out and the leave events change some of them) and
before the exchange; step 3 settles them one by one. They are: the `Transient` rows of `GameState` whose
comment says so (`RoomChanges`, `IsScreenFadedOut`, the wait's result, the location under the mouse,
`DialogRequestResult`, `IsSpeechInPostState`), the gamma (saved, and dropped by the reader on purpose), two
derived values that follow the fonts and the translation in use (`StandardGuiTextHeight`, `GameErrorText`),
the options that no save holds (40 to 98: a save has 0 to 39 and the lip-sync one), the buttons' image
offsets (set by a button's view animation; no save holds them, a defect for 5.12), and the members of `Game`
outside `Play` that no component writes (`RoomChange`, `Speech`, `TextLayout`, `BuiltinDialogs`, the cursor's
state, `Events`, the lip-sync position, the saved screen picture). `Paused`, `IfacePopped` and `MouseOnIface`
are not among them: the "Game State" component holds them. An audit of every restored type against its reader
(2026-11-17) found one more difference, which was a defect on both sides and is fixed instead of kept: the
character reader added the saved inventory quantities to the ones the character had, so an item lost before
the save came back if the character held it when the save was read (a new game's player starts with its
starting items); the reader now clears the quantities first. `RoomChanges` is the one that must stay for
good: code up the stack compares it across a call to tell that the room was changed under it, so it only
grows, and resuming a game after a refused restore adds one.

**Everything a play-through changes is a member of `Game`** (or of its `Room`). The read of a save writes
these, which were process-level until step 2: the room states (`room_statuses`), the overlays and animated
overlays, the move lists, the GUI button animations, the script shader registry (`ScriptShaderProgram`'s
statics), the video objects, the script handles of joysticks and touch pointers, the audio clips' handles
(`StaticAudioClipArray`, now `Handles.AudioClips`), the drawing surfaces of dynamic sprites, and the room's
drawing surface handles (`Room`). What the engine is doing *now* stays process-level, because a restore starts
only after the scripts were aborted and the blocking states shut: the wait state, the dialog in progress, the
executing scripts, the built-in dialogs. Derived state stays with its module and is rebuilt: draw and texture
caches, walk-behind columns, the pathfinder, the light table, `GUI::Context`.

**The managed pool.** The script ring's global `pool` is the pool of the current game; a game that is not
current keeps its pool in the `Game` (`Game::SetCurrent` exchanges the contents of the two
`ManagedObjectPool` objects). The VM's accesses to `pool` do not change, so there is nothing to measure on
that path. A pool holds the addresses of its own game's static script objects (characters, GUI controls,
`ScDialogs`...). After the contents of two games are exchanged, each pool is **rebound by address**: for every
static object of the lists that both games have, the address in one game is replaced by the address at the
same place in the other (`ManagedObjectPool::RebindAddress`). By address and not by handle, because no list
records the handles of audio channels, audio clips, regions, walkable areas and walk-behinds.

**The room.** A `Game` owns its `Room`; `Room::Current()` is the current game's. A game is *suspended*, not
unloaded, when another takes its place: its room stays loaded in its `Room` object, and only what the engine
derived from it is released (draw data, the background's texture, the names of the room's entities and the
room script's exports in `simp`). Resuming is the reverse. This is what lets a refused restore return to a
room with its overlays, modified backgrounds and running moves; unloading it would need a full snapshot, the
way the user did not take. The two `Room` objects are exchanged by pointer: no address into a room is
promised across a room change today.

**Scripts.** The script instances (`Game::Scripts`) belong to the running `Game` object and are never
exchanged: they are the linked program, and their addresses are in `simp`. Their global data is game state: a
game that is not running holds it as byte buffers (`Game::ScriptData`), and the exchange swaps the bytes in
place. The image of a restored game is the running game's data with the save's written over it, module by
module: a module that the save does not hold keeps the running game's data (kept so by the user's decision
in step 3; before step 2 such a save went through the reload, which gave the module its compiled data). An
image that holds nothing is a new game's: every instance gets its compiled data
(`RuntimeScript::ResetGlobalData`), which is what step 3's restart needs.

**Dynamic sprites.** `DynamicSpriteSet` (`Common/gfx`): slot to bitmap; the slot's size and flags are in the
game's `SpriteInfos`. The sprite cache marks the slots of the attached set in its slot table and answers
`operator[]` for them from the set; the sprite file's sprites keep the cache's storage, limit and eviction.
`SpriteCache::SwitchGameSprites(table, set)` attaches another game's pair and carries the asset sprites'
infos over (the cache writes a sprite's size and colour depth into the attached table when it is first
loaded, so a table that was not attached is stale). The save's reader puts a sprite into the set of the game
aside, which notifies nobody (below); the textures of dynamic slots are dropped when a game is suspended.

**What `ExchangeContents` does with each member.**

| Members | How |
|---|---|
| `Play`, `Viewports`, `RoomChange`, `Speech`, `TextLayout`, `Cursor`, `BuiltinDialogs`, `Events`, `DynamicSurfaces`, the scalars (`PlayerCharacterID`, `DisplayedRoom`, `Paused`, `FramesPerSecond`...), `Options`, `Palette`, `MainColTable`, `ScPlayerCharPtr` | swapped as values; the member's own address is what others hold |
| the lists by definition index: `Characters`, `InventoryItems`, `MouseCursors`, `AudioClips`, `AudioClipTypes`, `Views`, `Dialogs`, `Guis` and the six control lists; every vector of `Handles` (the inner ones of `GuiControls` too) | element by element, sizes equal by construction (both games started from one definition); the pool, `simp` and plugins hold element addresses |
| `SpriteInfos`, `DynamicSprites`, the room states, overlays, move lists, button animations, video objects, shader registry | contents swapped; then the cache is given the pair again and the asset infos are carried over |
| the `Room`, the pool | by pointer and by contents; the pools are rebound |
| `PlayerChar`, `Speech.FaceTalkChar`, the GUIs' pointers to their controls | fixed up after the swap (same index in the own lists; the GUIs linked to their own controls again) |
| `Scripts` (instances), `ScSystem`, `ScMouse`, `LipSync.Lines` (the voice pack's), the `Sc*` script objects (an id each, equal in both), `_def`, `LoadedDataVersion` | not exchanged: the process's or the definition's, the same in every `Game` |

A member added to `Game` must be placed in one of these rows: `game_exchange.cpp` holds a
`static_assert` on `sizeof(Game)` for the Windows x64 Release build, which fails until the new member is
handled there and the number updated.

**The restore, in order.**

1. *Start a second game* from the running one's definition, aside: `StartGame` (the live copies, the GUIs
   linked, the script objects registered in its pool, `StartGameValues`, the primary viewport), then the
   clearing a restore has always done before reading, on this game alone (pool emptied, viewports freed).
2. *Read the save into it*, aside. The plugins' data is kept as bytes, not delivered. An error here ends the
   second game and returns: **the running game was not touched** and goes on (today it has lost its room,
   sprites and pool by then, and the engine quits). **A component that the restore does not take from the
   save** (the script's `OPT_SAVECOMPONENTSIGNORE`: audio, dialogs, GUI, cursors, views) **is taken from the
   running game**: those components are written from it into memory and read into the second game by the
   same component code, so they keep their current state across the restore as they do today (an ignored
   audio component still leaves the music playing: the channels are not stopped).
3. *Suspend the running game*: the fade-out and the room's leave events, as today (they now run after a
   successful read, not before it); its audio is stopped, and kept as the save's audio component in memory;
   if the game has `validate_restored_save`, the plugins' data is kept the same way.
4. *Exchange the contents.*
5. *Enter the restored game*, which is today's `DoAfterRestore`: plugin data delivered, room loaded, audio
   started, GUIs, viewports, then `validate_restored_save` with the restored state live.
6. *Refused* (the script cancels, or step 5 fails): what step 5 built is released, the contents are exchanged
   back, the first game is resumed (room, audio and plugin data as kept, a fade-in as after a restore), the
   second game is ended, and the error is returned to a game that goes on.
   *Accepted*: the first game, now aside, is ended (its managed objects disposed while it is current, so that
   their managers free its own sprites, overlays and files).

What a script, a plugin or a player can see that differs from before step 2:

- a restore that fails while reading no longer fades out or runs the leave events, and the game goes on (the
  error is shown with `Display`); a save whose managed pool is cut short gives an error where it ended the
  engine (`quitprintf` on an unknown object type): the pool's reader checks each entry;
- a refused validation returns to the game instead of quitting; the error is shown while the screen is still
  faded out, then the game fades in as after a restore, and the plugins are told that the room is entered
  again (`AGSE_ENTERROOM`) if the refused game had loaded one;
- a game with `validate_restored_save` has its plugins asked for their save data at each restore (the copy
  kept for step 6);
- the plugins' restore event comes after the whole save was read and the contents exchanged (before the
  scripts are linked and the room is loaded, as before), not in the middle of the read; the plugins'
  managed-object readers still run while the save is read aside (they register objects in the pool being
  filled);
- every restore reads into a new game, so `kSaveRestore_ClearData` is always set and the reader never asks for
  the reload (`RetryWithClearGame`): a save with fewer entities than the game goes to the script's validation
  with the missing entities in their starting state, where it used to reload the game file first. What is
  left of the reload cannot be reached any more (the script's `RetryWithoutComponents` never reached the
  caller either: the feedback is copied before the validation runs); step 3 deleted it, and the flag;
- when the GUI component is ignored, the buttons' animations stay (they were removed); the joysticks' and touch
  pointers' script objects are made again on demand (their handles were left stale); the words of the last
  parsed sentence are the save's alone (they were added to the running game's).

Not covered by a test, to try in a real game before a release: the audio and the plugins' data given back
after a refusal (the test game runs without sound and without plugins), videos, script shaders, an 8-bit
game's palette after a refusal.

**Tests.** Unit tests (`Engine/test`): the set and the cache; two games switched and exchanged, compared by
their field tables, with handles resolving to the running object's addresses after the exchange; a save read
into a second game equals the game that wrote it; a truncated save leaves the running game as it was. A game
run by `ctest` like `compat_restore`, built by the tree's `agsbuild` from a small project in the repository
(the auto-test game saves but never restores): a restore, a truncated save after which the game goes on, a
validation that cancels and returns to the room with its overlay and dynamic sprite, and a restore after
that.

### The design of step 3 (the supervisor, 2026-11-18, from an inventory of every value a restore kept: its writers, readers, what a script sees of it, and what dropping the copy changes)

Step 2 left three things: the reload of the game file, which nothing reached any more; the list of values
that a restore copied from the running game because no save holds them (`KeepAcrossRestore`); and a
`RestartGame()` that failed without a restart point. Step 3 deletes the first, sorts the second and builds
the third on step 2's mechanism. Where this section and "The design of step 2" differ, this one is current.

**A value that no save holds is one of three kinds**, and the kind decides where it lives.

| Kind | What it is | Where it lives | At a restore | At a restart |
|---|---|---|---|---|
| the process's or the screen's | true of the engine as it runs now, whatever game is played | a member of `EngineServices` | untouched | untouched |
| game state that a save should hold | a play-through changes it and the save format has no place for it | a member of `Game`, copied by `KeepAcrossRestore`, each line marked "until 5.12" | the running game's | a new game's |
| a new game's | what the running game was doing, or what the start computes | a member of `Game`, a `Transient` or `Derived` row | a new game's | a new game's |

So a `Transient` row of a field table means one thing: after a restore the field has a new game's value (the
member's initializer or what the start gives). No row keeps the running game's value any more.

**The process's values** (the user, 2026-11-18: they leave `Game`; the other way shown was one function that
copies them for good). Six members were game state by declaration only:

| Was | Is | Why it is the process's |
|---|---|---|
| `Play.RoomChanges` | `EngineServices::RoomChangeCount` | code up the stack compares it across a call to tell that the room under it was replaced, so it only grows: a new game's count would be 1 after its room load, the same as a running game's in its first room, and the old frame's events would go on in the restored room |
| `Play.IsScreenFadedOut` | `EngineServices::Screen.IsFadedOut` | the screen is black because the game that ran faded out; the next game fades in from it |
| `Events.InRoomTransition` | `EngineServices::Screen.InRoomTransition` | the transition on screen began with the game that ran and ends with the next one's fade-in |
| `SavedViewportBitmap` | `EngineServices::Screen.SavedViewportBitmap` | the picture a crossfade or dissolve fades in from |
| `Play.GammaAdjustment` | `EngineServices::GammaAdjustment` | the player's setting, which the graphics driver holds; a save has always written it and the reader has always dropped it |
| `Events.Claimed` | `EngineServices::EventClaimed` | the claim state of the event the engine is dispatching now: a module that runs a restore claims it, so that no other module handles the same key or click in the restored game |

`EngineServices::GameRestoredCount`, which was there already, counts the times the running game was replaced:
a restore and a restart both add one, and `RunScriptFunction`, `RunEventInModules` and `new_room` compare it
across a script call.

**What a restore still copies** (`KeepAcrossRestore`), until 5.12 saves it: the options above
`OPT_HIGHESTOPTION_321` (a save holds 0 to 39 and the lip-sync one; a script sets some of the others with
`SetGameOption`, and two are kept on purpose whatever a save will hold: the mask of ignored save components,
which governed this very restore, and the parser's auto-translation, which follows the translation in use),
and the buttons' image offsets. The restricted options at or below 39, which a script cannot set, are not
taken from a save: `ReadGameSetupStruct` leaves them as the game has them.

**What became a new game's value** (the user, 2026-11-18, shown as the copies and what each change lets a
player or a script notice): everything else that the list held. For most nothing can be noticed: the member
is set before it is read (`RoomChange.InNewRoom`, the cursor's mode and look, which the save holds), or it
describes something that is not in progress when a restore runs (the speech, the built-in dialogs, the
lip-sync position, the result of a `dialog_request`). Three copies were defects, fixed by dropping them: a
pending `ChangeRoom`'s position and auto-position were applied in the restored game; the location that
`Mouse.SaveCursorUntilItLeaves` remembered replaced the restored cursor on the first frame; and
`Events.InLeavesScreen` only hid that `new_room` went on after its leave events with a game that a restore
had replaced (it ran the restored game's leave events, wrote into the replaced game's `Room`, which was
destroyed, and loaded the old target room; now it returns when `GameRestoredCount` changed). Four changes can
be noticed and were accepted: `Game.BlockingWaitSkipped` reads 0 after a restore until the next wait (its
sibling `BlockingWaitSkipType` is saved; 5.12 can save both); a restore asked for in a room's "before
fade-in" event no longer runs `validate_restored_save` and `on_event` as if inside that event; an animated
mouse cursor starts at its first frame; the built-in dialogs' row height follows font 0 as loaded now, a
translation's override included.

**Derived values are computed, not copied.** `Play.OverlayCount` is counted by `restore_overlays`, which also
gives the restored overlays their draw indexes (they all had 0, the walk-behinds' index, and the count went
negative). The error text and the other values that the translation in use gives a game (`NormalFont`,
`SpeechFont`, right-to-left and the alignments, the parser's auto-translation) are written by
`ApplyTranslation(Game &)`, which `init_translation` calls for the running game and `StartGame` for a new
one; `close_translation` puts the untranslated error text back.

**The scripts' data of a module that the save lacks stays the running game's** (the user, 2026-11-18, against
the compiled data). A save can lack a module that the game has, or hold a shorter one, when the game was
patched after the save and has `validate_restored_save`. Until step 2 such a save went through the reload,
so the module started from its compiled data; since step 2 it keeps what the running game had, which the
earlier text of this section wrongly called the old outcome. What speaks for it (the supervisor's reading,
not the user's words): a module added by a patch has the state that `game_start` gave it, which the compiled
data would not have, since `game_start` does not run after a restore. What it costs: a pointer variable of
such a module holds a handle of the pool that the restore replaced, which resolves to nothing or to another
object (LOG.md "Open items").

**The reload is gone.** `ReloadGameForRestore` and what scheduled it, `SaveRestoreFeedback`,
`RestoreGameStateOptions` (a restore takes the component selection), `kSaveRestore_ClearData` (every read is
into a new game), `PreservedParams::GameOptions`, `DialogOptionDef::OriginalText` (the original text is the
definition's) and `GameState::FreeProperties`. The game file is loaded once per process; `unload_game` runs
at shutdown (and in tests that start a game again in the same object). The script property
`RestoredSaveInfo.RetryWithoutComponents` stays registered and refuses the restore with a message that says
so (the user, 2026-11-18): it never worked, upstream's reload restored the save with every component again.

**A restart from the definition** (`RestartGameFromDefinition`, savegame.cpp; `restart_game` calls it when
the restart point's save does not exist, and restores the point as before when it does):

1. *A new game aside*: `StartGame` on the running game's definition. Its script data image is empty, so the
   exchange gives every script instance its compiled data. An error here leaves the running game untouched.
2. *The running game suspended* as for a restore: the fade-out and the room's leave events, audio stopped,
   scripts unlinked. Nothing can refuse after this, so nothing is kept for a resume.
3. *The contents exchanged.*
4. *The new game entered* (`EnterNewGame`, game_init.cpp): what the process takes from a game that starts
   (a new random seed, the scripts linked, the palette on screen, the GUI module's options, the fonts' render
   mode, the game speed, the window's title, the mouse's bounds, the audio's master volume), then
   `BeginNewGame`, which the engine's first start runs too (`start_game`): the room placeholder, the walk
   cursor, `game_start` in every module, the player's room loaded, `first_room_initialization`.
5. *The game that was running ended.*

`StartGame` gives a new game everything the first start gave its game later: the characters' inventory lists
(`FillInventoryLists`, in `StartGameValues`) and the translation's values. Not repeated: the script exports,
the plugins' start, the fonts, the script instances' creation. A restart asked for in `game_start` with no
restart point is refused (the new game's `game_start` would ask again). **Plugins are not told of a restart
and keep their own state**: the plugin API has no event for it (C4), and a restart point's restore gives them
the point's data, so a game with a plugin that holds game state sets a restart point.

**Tests.** `restore_flow` runs, after step 2's scenarios: a restart with no restart point (the scripts'
variables have their compiled values, `game_start` and the room's enter events ran again, the player and a
label are as at the fresh start, a new dynamic sprite gets the first slot again), a restore after it, a
restart with a restart point, and a restore asked for in a room's leave event. Unit tests: a game exchanged
in by a restart equals a newly started one; what `KeepAcrossRestore` leaves differs from a new game in the
options and the buttons' offsets only; the restricted options and a dialog option's text against the
definition; the overlays counted. Not covered: the translation's values on a started game (no translation
fixture), audio, plugins, videos and an 8-bit game through a restart.

## 9. Build time

The cost of a file is its headers. Consequences:

- The moves of section 4 add no file. The file count of the engine does not rise in 5.1, 5.1a or 5.8.
- `game/game.h` must not become the header that includes every entity. Chosen in 5.1 step 3 (2026-11-15) from
  a probe: forcing today's module headers for every member type into the 120 sources that use the contexts
  made those files 28% slower to compile (+0.95 s each; `Engine` +17%, the whole build +8%; the files without
  the forced include moved +4%, the noise). The count behind "about 335 files" was the word `game`, include
  paths counted in; `game/game.h` has 101 includers and 73 files named `game` or `play`. So:
  - the contexts have headers of their own (`game/game_context.h`, `game/world/room_context.h`), included only
    by the files that use a context; `game/game.h` stays the module's function declarations;
  - a member is held by value when its type is complete from a light header: the `GameDef` base and `Play`
    (what their users included already), a state struct of plain values declared in the context header, a
    `std::vector` of a forward-declared type (C++17, with the context's constructor and destructor out of
    line), an array of a type from a header without includes of its own (`game/dynobj/script_objects.h`);
  - a member whose type only a module header defines is held through a reference member bound to an object
    the context owns (`Game::Scripts`, `Room::TempState`, `EngineServices::Sprites`): one more load, the same
    syntax at the use;
  - a context header never includes a module header.
  What it cost in the end (BASELINE.md "After 5.1 step 3", MSVC on an idle machine): the build +2.4%, the
  median per object +5.1%, 0.27 s more on each of the 95 engine sources that include a context header. The
  by-value `GameDef` base, `Play` and `Viewports` are that cost: their three headers reach every user of
  `Game`, where a file used to include one: 42 of the 95 did not see both `game_def.h` and `game_state.h`
  before and carry 21 of the 26 s; a file that already saw both pays 0.08 s. Accepted by the user
  (2026-11-16). `Play` and `Viewports` through reference members would give back at most those 26 s for one
  more load per use: decided against. What lowers compile time from here is PLAN.md 2.10b, in its order: a
  precompiled header of stable content (the standard headers alone are 0.38 s of every file), and the big
  headers trimmed as 5.1a splits their structs. 5.1a step 1 (2026-11-16) took `game/world/character.h` out of
  `game_state.h`, which named nothing of it and passed it to every user of a context, and the definition's
  header out of `game_def.h` (a forward declaration, as for the views and dialogs): of the 451 first-party
  translation units, 34 see `character.h` where 104 did, and 40 see `character_def.h` where 119 did.
- Two numbers go into BASELINE.md and are taken before and after each batch from the ninja log: the total
  compile time and the median per file (2.10). Lowering the fixed cost (a precompiled header; unity builds
  only where `compare_objects.py` does not need per-file objects) is the second half of 2.10.

## 10. Wanted but out of reach under C1 to C6 (L.3)

What a new engine would do and the contract forbids here: identity by a stable id instead of the array index
in the script ABI (C3; inside saves it is open, 6a); handles instead of addresses for plugins (C4); blocking
calls as script coroutines instead of nested game loops (script semantics); one schema generating the C++ rows
and the C# properties. Saves as differences from the definitions were on this list until 2026-11-15 (6a).

## 11. Defects found on the way

Each read in the code on 2026-11-15. The first three are fixed since (the same day, a test each in
`Engine/test/savegame_components_test.cpp`, seen failing first; no stream byte changes):

- Fixed: `CharacterExtras::ReadFromSavegame` read the animation volume into a member nothing else used and
  rebuilt the animation with a local fixed at 100: the volume was lost on load. `RoomObject` did it correctly.
  The dead member `cur_audio_volume` is gone.
- Fixed: `AnimatedOverlay::ReadFromSavegame` read the wait counter into a local and never assigned `_wait`.
- Fixed: `RoomStatus` wrote the counts as hotspots, regions, walk areas, walk-behinds and read them as hotspots,
  regions, walk-behinds, walk areas. No existing save loads differently: both limits are 16 and have been since
  the counts came (`ddc9d21b7`, 2024-02; `MAX_WALK_AREAS` went from 15 to 16 a month before), read in the history,
  not tried with saves.
- Checked, open:
  - `init_object_states` assigns `flags` and `baseline` twice (`room.cpp`): the same values, redundant code,
    not a defect.
  - `move_object` (`object.cpp`) assigns `objs[id].moving = add_movelist(...)` on an object that is already
    moving without `OnStopMoving()`: the old move list slot is never freed (it stays in `movelists` and goes
    into saves) and `Object.MotionPath` keeps returning the earlier path. The character code stops first.
  - `GetObjectIDAtRoom` (`object.cpp`) tests a point in unscaled sprite pixels against the scaled size: above
    100% the hit area reaches past the sprite to the right and below, under 100% it shrinks to the top-left.
    `GetCharIDAtRoom` passes the unscaled size.
  - `RoomStatus::ReadFromSavegame` does not check the four counts against its fixed arrays: a damaged save
    with a count over the limit writes past them.
  Upstream `master` and `ags4` not checked for these.
