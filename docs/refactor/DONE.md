# AGS Draconian refactor plan: finished tasks and steps

What `PLAN.md` said of each task and step that is finished, moved here so that the plan holds only what
is left to do. How each went (dates, measurements) is in `LOG.md` under the heading an entry names.


## Phase 0: Fork foundation

- [x] **0.1 Tag the fork point** `fork-point` at `4cd88beba`; the README says hard fork.
- [x] **0.2 Cherry-pick ledger** `docs/UPSTREAM.md`, process in CONTRIBUTING.md.
- [x] **0.3 Decisions D1–D6** recorded above.
- [x] **0.4 Toolchain floor:** C++17, CMake 3.16+, `v143`, Windows 7 defines (LOG.md).
- [x] **0.5 Repository hygiene:** `.gitignore` for local artefacts, `.gitattributes`.
- [x] **0.6 Agent context docs:** `AGENTS.md` and `docs/context/` (≤3k tokens per file, every claim
  dated and sourced). `docs/context/` is kept on par with upstream PR #3185 but covers `ags4`
  only; fork-only knowledge goes into `AGENTS.md` and `ALIGNMENT.md`. *Refresh:* `roadmap.md` at each upstream
  milestone change, `decisions.md` when a maintainer settles something (`docs/context/README.md`).
- [x] **0.7 Status logs to LOG.md** (28.6k → 18.0k tokens; LOG.md).
- [x] **0.8 The docs trimmed again** (LOG.md; once more in LOG.md "The docs trimmed for agents: history moved out").
  `AGENTS.md` holds rules and the map of where things are; `RUNTIME-SPLIT.md` the engine's design as built;
  `EDITOR.md` the editor's core and its MCP server; this file what is left to do; [OPEN.md](OPEN.md) every open
  item, one line each, deleted when a later task closes it; LOG.md the dates, the measurements and the history of
  all of them.

## Phase 1: Safety net

- [x] **1.1 Own the auto-test game:** fork `ags-test-games` with tests for fork-only features; since 1.7 built
  from source (LOG.md).
- [x] **1.2 Contract guard tests**, one per contract row C1–C5 (LOG.md).
- [x] **1.3 Engine unit tests:** 12 → 162 engine test cases, seven engine bugs fixed (LOG.md).
- [x] **1.4 Game corpus regression:** `ci/corpus/run.py` builds a private game and runs every room. Game paths
  come from arguments or a git-ignored file under `.compare/`, never the repo; the script works on a copy.
- [x] **1.5 Coverage, sanitizers and warnings:** `Common/` warning-free (`ags_warning_free`), sanitizer and
  coverage jobs on demand (`analysis.yml`, `prepush.py --only`) (LOG.md).
- [x] **1.6 Mechanical-change verifier** `Script/compare_objects.py` (STYLE.md "Commits").
- [x] **1.7 Auto-test game built in CI from source** by the tools of the same run (with 7.1j).

## Phase 2: Mechanical normalisation

- [x] **2.1 CI format gate** (now whole files, `format.yml`).
- [x] **2.2 One-time reformat**, module by module, hashes in `.git-blame-ignore-revs`.
- [x] **2.3 Mechanical modernisation:** `nullptr`, `override`, `<cmath>`-style headers, `using`, redundant `void`.
- [x] **2.4 clang-tidy gate:** `Script/tidy_diff.py` runs the root `.clang-tidy` on changed lines in
  `verify.yml` and as `prepush.py` stage `tidy`; it flags case styles, function size and new variables or
  parameters with a watchlist name (`chaa`).
- [x] **2.5 `#pragma once`, no `using namespace` in headers.**
- [x] **2.6 Self-contained headers (`header_check`), sorted includes.**
- [x] **2.7 Line endings renormalised.**
- [x] **2.8 CI shape and the pre-push check:** `verify.yml`, `ci.yml`, `Script/prepush.py` (LOG.md).

**Steps of 2.10 Compile time as a metric, then the cost per file:**

a. [x] `Script/refactor_metrics.py` reads a ninja log; the total and the median per first-party file are in
   BASELINE.md (MSVC and GCC), and each batch of phase 5 reports them before and after: 558 objects take 1676 to
   1731 s with MSVC and 1585 to 1604 s with GCC (LOG.md "2.10a").
2. [x] A precompiled header of stable content, kept local: `CMake/PrecompiledHeaders.cmake`,
   `ags_precompile_headers`, nine targets; first-party compile time -17%, the median per object 2.69 to
   2.08 s. On for MSVC and GCC 11+ or Clang on Linux without a compiler launcher; the verifying builds
   pass `-DCMAKE_DISABLE_PRECOMPILE_HEADERS=ON` (LOG.md "2.10b item 2", BASELINE.md "With the precompiled
   header").

## Phase 3: Dead code removal

- [x] **3.1 Dead platforms:** PSP port, plugin PSP builds and branches, `AGS_PLATFORM_OS_PSP`, pre-Windows 7
  checks in the Editor, engine and installer; the script enum value and config name stay (LOG.md).
- [x] **3.2 Duplicate build systems** (D5): the Makefiles are gone, CMake builds the engine, tools, plugins and
  `debian/` (`Plugins/agslua/Makefile*` stays until the user decides). The hand-written `Solutions/*.vcxproj` stay,
  so `Script/check_build_lists.py` (the `buildlists` stage and a step of CI's Windows build job) compares each
  `.vcxproj`'s sources with its CMake target: 26 projects, 15 deliberate differences; the editor builds without
  `Compiler.Lib`; SDL2 stays dynamically linked in the release builds (LOG.md).
- [x] **3.3 Legacy compiler** (D3): one compiler, one preprocessor (C++), no `AGS.CScript.Compiler`; `FastString`
  lives in `Editor/AGS.Editor/Utils/` (LOG.md).

**Steps of 3.4 Legacy data-version paths:**

1. [x] **Game files:** games older than 3.99 get a clean error; `legacy version checks` 62 → 0 (LOG.md).
2. [x] **Room files:** `kRoomVersion_LowSupport = kRoomVersion_400`; the editor refuses projects older than
   3.99.99.01 ("open and save it with the AGS 4.0 editor first"); `ReadExt_363_Objects` and LZW backgrounds
   stay, 4.0 rooms use them; pre-4.0 room version checks 3 → 0 (LOG.md).
3. [x] **Savegames:** the pre-4.0 branches and 66 enum values are gone; pre-4.0 save version checks 82 → 10
   (LOG.md). The format itself was replaced by 5.12.
4. [x] **Script API:** the API level is a project setting (v321 to v400_33 in a 4.0 project), so the level gate
   and the four runtime switches stay; four wrappers nothing registered are gone, a test pins the gate (LOG.md).
- [x] **3.5 Unused functions:** confirmed by gc-sections links (GCC, MSVC, AGS.Native) and deleted: 283
  production functions and 10 test helpers; `dead-code candidates` 151 → 0, the 8 documented exceptions in
  `DEAD_CODE_EXCEPTIONS` (LOG.md).
- [x] **3.7 Obsolete API stubs:** `wgt2allg.*` folded into `BitmapHelper::BlitAllegroBitmap`; the stubs of the
  five built-in plugins dropped (272 → 198 lines), those of the closed-source and defunct plugins kept with their
  reasons in the file (LOG.md).

## Phase 4: Names and comments

- [x] **4.1 Parameter and local names:** the `refactor_metrics.py` watchlist from 4,855 names to the 909 that are
  the globals of 5.1; one name per concept (`ch`, `obj`, `room_obj`, `gui`, `btn`, `dst`, `err`); 7 batches, each
  file set in LOG.md "4.1 + 4.5 + 3.6 per file" with the conventions it set.

## Phase 5: Structure


**Steps of 5.1 Collect the globals:**

1. [x] Every global declared once, in its module's header; `extern` in `.cpp` → 0, by
   `Script/collect_externs.py`; `Script/check_layers.py` fails on a new one (LOG.md "5.1 step 1").
2. [x] **`EngineServices`** (`platform/base/engine_services.h`, host ring): the configuration, `ResPaths`, the
   platform and graphics drivers, the asset manager, the loop flags and the process-wide play values; 656 uses
   of 14 globals converted by `Script/use_context.py`; layering baseline 143 → 94 (LOG.md "5.1 step 2").
3. [x] **`GameDef`, `Game` and `Room`:** about 6,300 uses of 150 globals converted; `extern` variables in engine
   headers 190 → 41, each in `EXTERN_ALLOWED` of `Script/check_layers.py` with its reason; the sprite cache is
   `EngineServices::Sprites`. The criterion "the median compile time per file is not higher" is not met (+5.1%
   per object, +2.4% total; the user accepts it; BASELINE.md "After 5.1 step 3", LOG.md "5.1 step 3").
- [x] **5.1a Definitions apart from live objects** (RUNTIME-SPLIT.md 2 and 3). Nearly every field the game file
  holds is also changed during play and saved (37 of `CharacterInfo`'s 40), so the split is not by field: the
  **definition** (`XDef`, in `Common/game`, a plain struct that reads and writes itself in the game or room file)
  is kept as loaded and never written; `XState` holds the fields that exist only during play; the **live
  object** `X` is a class deriving from both (`class Character : public CharacterDef, public CharacterState`).
  Fields are declared once. `Def` and not `Info`: `GameInfo` is already the script type (C3). The name table is
  RUNTIME-SPLIT.md 3.

  1. [x] **`Character`:** `CharacterDef`, `CharacterState`, `class Character`, one list `Game::Characters`, no
     `chex`, 78 fields renamed (LOG.md "5.1a step 1").
  2. [x] **`RoomObject` and the room entities:** `RoomDef` and five entity definitions, `RoomState` with the live
     `RoomObject`, `RoomHotspot`, `RoomRegion`, `RoomWalkableArea`, `RoomWalkBehind`, `BindRoomState` and
     `RebindDefinition` for the two lifetimes, four shared parts in `entity_state.h` (LOG.md "5.1a step 2").
     `RoomStruct`, its subclass with the Allegro bitmaps, merges into `Room` once `AGS.Native` no longer compiles
     it (6.7e). The blocking rectangle's shape is in OPEN.md.
  3. [x] **The plain entities** (inventory item, cursor, audio clip and type, view, dialog, options, palette,
     sprite infos): ten definitions, live copies in `Game`, `Game::SpriteInfos` as the sprite cache's table
     (LOG.md "5.1a step 3").
  4. [x] **What is left of `GamePlayState`:** `GameState` (143 fields renamed, a table of 154 rows),
     `GameLoopState`, `PropertyOverrides` on the live objects (LOG.md "5.1a step 4").
  4a. [x] **The definition is no longer the game's base:** `Game` holds its `GameDef` by pointer, a `const` `Def()`,
     `MutableDef()` for the loader and `unload_game`, guarded by `Script/check_layers.py` (LOG.md "5.1a step 4a").
  5. [x] **GUI** ends at parts 1, 2 and 2b (LOG.md "5.1a step 5 parts 1 and 2"): the classes' data as nineteen records
     with tables, the save's "GUI" block as records, the properties' play values on the live objects. The rest
     (whole definitions in `GameDef`, the classes in `Engine/game/ui`, the drawing as functions with a host
     interface) is not built, because it adds types and code without a function; the classes stay in
     `Common/gui`, and the hooks stay (decided with 6.7c).
  6. 4.3 (struct field names) is done here, per struct, so each field is renamed once, in its final struct.
     Variables: a live object is `ch`/`obj`/`gui`, a definition `def` (STYLE.md "Reserved names").

  The script API sees the same handles (C3); plugins get the same opaque `AGSCharacter *` with a stable
  address (C4).
  *Guard:* a CMake target that compiles `Common/game` with no `Engine/` on the include path, the save
  round-trip tests, the auto-test game. *Compile time* (2.10b item 3): a
  step that splits a struct takes out of `game_def.h`, `game_state.h` and the context headers the includes
  the struct no longer needs, holds a new member of a context by the light-header rule (RUNTIME-SPLIT.md 9),
  and reports the total and the median against BASELINE.md "After 5.1 step 3", read on an idle machine.
  *Done when:* `Game` does not derive from `GameDef`, the engine reads the definition through the `const`
  `Game::Def()` and writes it only in the loader and `unload_game` (`Game::MutableDef()`, checked by
  `check_layers.py`), and nothing casts it away (met, step 4a; `GameDef::Current()` was never
  needed); `charextra` is gone (met, step 1); no `Common` struct has a field the engine writes during play (open:
  the GUI classes, step 5, whose live copies are still Common's classes; `RoomStruct`'s bitmaps, 6.7e); and
  `agf2dta`/`crmbuild` link no Engine object.
- [x] **5.2 Script bindings apart from logic:** each file's `Sc_*` block and `Register*API` is in
  `Engine/game/script_api/<type>_api.cpp` (44 files, 1,547 functions moved byte for byte by
  `Script/split_bindings.py`), and the 1,598 hand-written wrappers are generated by a C++17 template binder
  (`Engine/script/script_binder.h`; a row is `ScMethod<&Character_AddInventory>("Character::AddInventory^2")`;
  1,644 of 1,645 rows converted by `Script/convert_bindings.py`, each wrapper proved identical by
  `Script/compare_bindings.py`); `script_api.h` 840 → 81 lines. Kept on purpose: `Sc_System_Log` is hand-written
  (it formats without translating), and `script_api.h` keeps `ScriptSprintf` and the two macros of the plugins'
  C-variadic functions (C4). 69 rows carry a tag for a contract that differs from the signature (OPEN.md; LOG.md
  "5.2 step 1 and 5.3", "5.2 step 2").
- [x] **5.3 Reorganise `Engine/ac/`:** `Engine/ac/` and `Engine/gui/` are gone and `Common/ac/` holds
  `def_version.h` alone (CI and the packaging scripts of every platform name it; phase 7 may move it): 278 files
  moved by `docs/refactor/moves-5.3.tsv` (154 renamed to `snake_case`; also the path table for ports), the thirteen
  `global_*` file pairs folded into their domain files (`docs/refactor/fold-5.3.tsv`). `Engine/` is four rings,
  checked by `Script/check_layers.py` (prepush stage `layers`; the ring table is in its docstring): host, script
  VM, game, composition. `Engine/README.md` and `Engine/game/README.md` describe the layout; the tag `pre-5.3` is
  the last tree with the old paths (LOG.md "5.2 step 1 and 5.3"). The layering baseline,
  `Script/check_layers_baseline.txt`, only shrinks; what is left (`main/game_run.h`, `plugin/plugin_engine.h`, the
  `debug` and `util` files) is for later tasks.

**Steps of 5.5 Confine Allegro:**

1. [x] **Includes, text, paths, blender setup, start-up** (LOG.md "5.5 step 1"): AGENTS.md "Allegro is behind
   `Common/gfx`".
2. [x] **The profile** (LOG.md "5.5 step 1"): on the software renderer, blenders called per pixel through one path
   (`TransBlendBlt`, `_linear_draw_trans_sprite32`) were most of a private game's busy samples.
3. [x] **The blenders' divisions by table; the loop per span measured and not taken** (LOG.md "5.5 step 3"):
   `TransBlendBlt` keeps Allegro's loop.
4. [x] **The Editor's GDI drawing and the tools' inline glue** (LOG.md "5.5 step 4"): four Windows-only functions
   of `BitmapHelper` (`CreateGdiPalette`, `SelectPaletteIntoGdi`, `DrawToGdi`, `StretchToGdi`).
- [x] **5.8 Each format described once, in its layer** (RUNTIME-SPLIT.md 4). A component describes itself in
  the formats that live with it: the game file through the record's own methods, and the save format through its
  field rows (5.9, 5.12). No step here adds a file (a file costs about 2.4 s to compile, 2.10).
  1. [x] Common's save code gathered into the engine's save directory (LOG.md "5.8 step 1"); the file
     `savegame_components.cpp` it went to is gone since 5.12 step 5, and no `Savegame` method is left in
     `Common/`: the GUI's went when the "GUI" block became records (5.1a step 5 part 2).
  2. [x] **The game file's writers in Common, for the records the tools can link** (LOG.md "5.8 step 2"):
     characters, inventory items, cursors, views, audio clip types and audio clips write themselves (`WriteToFile`
     beside each reader; the tools convert their project struct and call it); `GameCompatRecord.*` and
     `GameCompat.RecordsAreWrittenAsTheyWereRead` guard C1 without the engine. **The header, the GUIs and the
     extension blocks stay written by hand in `Tools/data/data_file_writer.cpp`**: their writers would be methods
     of `GameDef` and of the GUI classes, and the tools cannot link a `GameDef`, which holds the GUI classes by
     value; the tools' round-trip tests and the build parity guard the two sides. The way to the rest is L.5.
  3. Optional: layout rows for the game file (RUNTIME-SPLIT.md 6), when a record's code is touched anyway.

  *Done when:* no `Savegame` method is left in `Common/`; every record of the game file that the tools can link
  has its writer beside its reader; build parity holds; the engine's and Common's file counts are not higher
  than before.

**Steps of 5.9 Field tables:**

1. [x] **The mechanism and the character:** `field_table.h`, the tables of `CharacterDef`, `CharacterState`,
   `AnimFlowParams` and `ViewAnimateParams`, the tests `FieldTable.*` (LOG.md "5.9: the design and step 1").
2. [x] **The character whole** (LOG.md "5.9 step 2"): the graphic space is a member of the state, the
   definitions' event tables are compared (`game/script_event_fields.h`), and `Character::UpdateDerivedValues`
   computes the `Derived` fields for the update and for a restore.
3. [x] **Script properties bound from the member, the character** (LOG.md "5.9 step 3"): `FieldGetter`,
   `FieldSetter`, `FlagGetter` and `FlagSetter` in `script_binder.h`, converted by `Script/bind_fields.py`.
   **It stops at the character** (the user): the other types' properties resolve a handle, call an accessor or
   read a context, which would need other templates.
4. [x] **The drift check of `agsdefns.sh`** (LOG.md "5.9 step 4", "The script API level floor"): `ScriptApiHeader.*`
   in `compiler_test` (Engine/game/README.md "Script bindings"); a project is built at the level v399 or higher
   and the header has no gate below it.
6. [x] The member-pointer trait is written once, `Common/util/member_pointer.h`, for the field tables, the
   tools' XML rows and the binder (with step 3).
- [x] **5.10 Shared parts, the logic** (RUNTIME-SPLIT.md 7). The shared structs exist (5.1a step 2); what
  follows is the logic over them: one implementation each of the view animation tick and its start, the move along a path, the graphic
  property setters (tint, light, opacity, scaling, rotation), the blocking rectangle and the
  `Run...Interaction` dispatch, used by characters, room objects, and where they have the part animated
  buttons, overlays and GUI objects. The types differ today (scale as percent or factor, flag polarity, the
  "none" values, default anchors, which setters mark the object changed), so each part starts with tests that
  pin today's behaviour per type (ground rule 3), and each difference removed is a behaviour commit the user
  decides. The script functions stay per type (C3) and call the shared code.
  1. [x] **Today's behavior pinned per type** (LOG.md "5.10 step 1"): `GameInteractions.*`, `GameAnimations.*`,
     `ObjectAnimation.*`, `OverlayAnimation.*`, `LoadedRoom.*`, `OverlayLayout.*`, the fixture `RecordingScripts`.
  2. [x] **The `Run...Interaction` dispatch once** (`RememberUsedInventory`, `RunModeInteraction`,
     `IsInteractionAvailableFor` in `game/event.cpp`).
  3. [x] **The differences between the types, decided by the user**, each a behavior change with its pinned test
     (`D<n>`; the table of what changed: LOG.md "5.10 step 2").
  4. [x] **One implementation where the decisions allow it:** the view animation's tick of objects, buttons and
     overlays (`StepViewAnim`) and the blocking rectangle (`BlockingRectAt`, `walkable_area.cpp`).
  5. [x] **D17, the scale of characters and objects as a float factor** (LOG.md "5.10 step 3"): the base only;
     every consumer keeps whole percents (`ScalePercent`, `ScaleFromPercent`, `entity_state.h`); what uses the
     fraction is F.2.
  6. **Left as copies, and 5.10 closed with them** (the user): the tint family, the two move starts, the
     animation's start. "5.10 defect 3" is in OPEN.md.
  *Done when:* each operation above has one implementation; the pinned tests pass or their change is recorded.
  Closed short of it: the three operations of step 6 keep their copies.
- [x] **5.11 Restore into a second `Game`; a new game from `GameDef`** (RUNTIME-SPLIT.md 8): `GameState()` and
  `StartGameValues` are a new game's starting state (LOG.md "5.11 step 1, first batch" and "second batch"); a
  restore reads into a second `Game` aside and makes it the running one by exchanging the contents member by
  member, a `Game` owns its `Room`, pool and dynamic sprites, a refused restore returns to the running game
  (`restore_flow` test game; LOG.md "5.11 step 2"); the reload that `RunAGSGame` needed is deleted, a value no
  save holds is the process's or a new game's, and `RestartGame()` without a restart point starts a new game
  from the definition (LOG.md "5.11 step 3"). The open items of its steps are in OPEN.md.
- [x] **5.12 A new save format** (RUNTIME-SPLIT.md 6a): the fork's own format is written from the field rows
  (one revision number for the whole save, names inside it, a snapshot of the saved schema as the guard) and is
  the only one the engine reads; an object that equals a new game's is left out; the old format's reader is
  deleted (D8) and a file with upstream's signature is refused (`kSvgErr_OtherEngineFormat`); the codec parses
  from a buffer (LOG.md "5.12 step 1" to "5.12 step 6"). The values still narrowed to 16 bits for the old
  format's sake are in OPEN.md.
- [x] **5.13 The save readers hardened** (LOG.md "5.13 step 1", "5.13 the restored character's numbers", "5.13
  step 2"): a restore's error means that the game goes on, so a save is checked while it is read; a fuzz target
  for `ReadSaveIntoGame` (`Engine/test/save_fuzz.cpp`, `prepush.py --only fuzz`). Not fixed: a float past `int`'s
  range converted to `int` (no fix: a saturating conversion cost too much on the hit test; LOG.md); a saved enum's
  number kept whatever it is (OPEN.md).
- [x] **5.14 A test that guards `Game::ExchangeContents`:** `GameEntities.ExchangedGamesHoldEachOthersContents`
  changes every exchanged member of two games, exchanges and compares both ways; each of the 101 statements of
  `ExchangeContents` that exchange, rebind or fix up something fails a test when taken out (19 did not before). The
  test guards the members it changes: a member added later is changed there by hand, and the `static_assert` on the
  size stays the only notice of one (LOG.md "5.14").
- [x] **5.15 The script VM: bytecode decoded at load** (D9; LOG.md "5.15", `docs/performance/script-vm-decoded.md`):
  the script is decoded once when it is loaded (fixups resolved, the offsets of locals as entry indexes, the
  kinds of the operands known); the bytecode on disk and the compiler do not change (C3). The compares before the
  `switch` stay (D11).
- [x] **5.16 The script VM: calls into the engine** (D9; LOG.md "5.16", `docs/performance/script-vm-engine-calls.md`):
  a call of a function of the engine or of a plugin is one instruction, decided when the imports are resolved
  (`kScmd_CallStatic`, `kScmd_CallMethod`, `kScmd_CallPlugin`, `kScmd_CallObjMethod`; `RuntimeScript::DecodeEngineCall`,
  `ScriptExecutor::CallDecoded`), kept by the user after its numbers; its cost to every other instruction is in
  OPEN.md "5.16". A change of the VM loop is looked at with `.compare/helpers/516/back_edge.py` before it is timed.
- [x] **5.17 The graphics drivers: the filters as data, D3D9 retired, the shared code once** (LOG.md "5.17 steps 1
  to 3a", "5.17 step 3b", "5.17 step 3c", "5.17 step 4", "5.17 step 5", "5.17 step 6").
  1. [x] **The screenshot comparison first:** a local scene matrix (`.compare/render-matrix`), each case saved per
     renderer and compared byte for byte with the baseline engine's; the references stay in `.compare/render-refs/`,
     never in the repository (they depend on the GPU and its driver).
  2. [x] **The filters as data:** one table in `gfxfilter.cpp` (`GfxFilterInfo::Linear`; `StdScale`, `Linear` are
     config values, C6), no filter classes.
  3. [x] **D3D11 does what D3D9 did:** the fake gamma (a display adjustment drawn on the screen frame only, not in
     render textures, screenshots or the fade's snapshot), the recovery after a removed device, the return to
     exclusive fullscreen; the renderers' own defects that the matrix found (3c).
  4. [x] **D3D9 deleted:** D3D11 is the default on Windows, and `D3D9` is read as D3D11 (AGENTS.md "No Direct3D 9
     driver").
  5. [x] **The shared code of D3D11 and OpenGL:** `VideoMemoryDriverT<TDriver, TBitmap, TBatch>` and
     `VideoMemoryDDB<TTexture>` (`Engine/gfx/videomemorydriver.h`), `RenderTexture`'s shared part as data, the
     blend modes as one table `kBlendModeDraws`; the moves in `docs/refactor/moves-5.17.tsv`, read by
     `port.py where`; the tree before them is the tag `pre-5.17-5`.
  6. [x] The software renderer shares nothing more (the user's choice).
  *Done when:* one filter table; no D3D9; D3D11 has the fake gamma and recovers from a removed device; what the
  two drivers share exists once; the matrix and the auto-test game pass on Software, D3D11 and OpenGL.

## Phase 6: Editor


**Steps of 6.0 `AGS.Types` UI-free:**

1. [x] **Property grid out** (also U.6; LOG.md "6.0 step 1"): the UI editor classes are in `AGS.Controls`, and
   the `[Editor]` and `[PropertyTab]` attributes name them by string through `EditorTypeNames`
   (`AGS.Types/PropertyGridExtras`); the base type's name is fully qualified, or the grid drops the editor
   silently. `PropertyGridAttributesTests` fails on a `UITypeEditor` or `PropertyTab` left in `AGS.Types`.
   *Open design note, to evaluate when step 2 is done and before 6.8, not earlier:* the string
   attributes still let the model name its WinForms editors; semantic attributes plus a host-side
   `TypeDescriptionProvider` would remove that (EDITOR-SPLIT.md §5). *Decided with the plan of 6.8
   (AVALONIA.md 1):* the strings stay while the WinForms editor does.

2. [x] **Plugin-facing surface, moved** (option B of the note below; LOG.md "6.0 step 2"): the 17 files are
   the assembly `AGS.Types.WinForms` (`Editor/AGS.Types.WinForms`, namespace `AGS.Types` kept), referenced by
   the editor, its tests and `AGS.Native`; `Utilities.PaintColorBlock` is `AGS.Controls.ColorBlock.Paint`.
   `AGS.Types` references no `System.Windows.Forms`, and `CoreAssemblyTests` fails on a use of it or of a
   `System.Drawing` type other than `Color`, `Point`, `Size` and `Rectangle` in its sources. A plugin is
   rebuilt with one more reference, its sources unchanged. Option A stays possible once 6.8 shows the shapes
   the new front end needs. *The plan's text of the step:*

   **Plugin-facing surface** (`EditorContentPanel : UserControl`, `ContentDocument`, `MenuCommand`'s
     `Keys`, `IDockingContainer`, `IScriptEditorControl`, `IGUIController`, `IRoomController`,
     `IAGSEditor`, the templates' `Icon`), with ags-for-mac's replacements as the template: a plain
     panel class with `View`/`HasFocus`, an `AGS.Types.Keys` with WinForms values, `IImage` and
     `IDrawingContext` abstractions. Breaks the editor plugin API (plugins recompile against the new
     `AGS.Types`; source changes are the type names): accepted, the plugin API is not part of C5; design the interfaces for the new editor, not for the old plugins.
     *Open design note (2026-12-05), for the user to decide before this step starts: move instead of
     abstract.* Measured on the fork (LOG.md "6.0 step 2, measured"): the plugin-facing surface is a closed
     cluster of 17 files, 1,284 lines (`EditorContentPanel`, `ContentDocument`, `MenuCommand(s)`,
     `BeforeShowContextMenuEventArgs`, `DockData`, the three templates, `IEditorComponent`, `IProjectTree`,
     `IGUIController`, `IRoomController`, `IScriptEditorControl`, `IScriptEditor`, `IDockingContainer`,
     `IAGSEditor`); no model class uses any of them, and they use nothing internal of `AGS.Types`.

     | | A: abstract (the text above) | B: move the cluster |
     |---|---|---|
     | What happens | `Keys`, `IImage`, `IDrawingContext`, a plain panel class in `AGS.Types`; a WinForms pane base, adapters and casts in the editor | the 17 files go as they are, `namespace AGS.Types` kept, into a small WinForms assembly that the editor, `AGS.Native` (for the templates' `Icon`) and plugins reference; `PaintColorBlock` out of `Utilities` |
     | Files and lines | about 75 files, about 800 lines changed and 600 new (estimated) | 17 moved (counted), about 8 project files and callers edited |
     | Types added | about 7 | none (one assembly) |
     | Plugin sources | change (`Keys`, images, the pane) | compile unchanged with one more reference |
     | Risk to the WinForms editor | medium: 16 panes' base and focus, 284 uses of `Keys` in 39 files become ambiguous, 8-bit room masks through `IImage` | low: the compiler checks a move |
     | Decided now | the shapes the Avalonia front end gets, before any of its code exists | where the files live; the shapes wait for 6.8 |

     After either, the model's `Color`, `Point`, `Size` and `Rectangle` (139 uses) compile for
     `netstandard2.0` and `net8.0` without `System.Drawing.Common`. With B the core of 6.3 takes a small
     persistence interface out of `IEditorComponent` (`ComponentID`, `ToXml`, `FromXml`, the save hooks),
     which A would need as well to keep `GetContextMenu` out of the core. Recommended: B, into a new
     assembly and not `AGS.Controls` (6.3's rule: controls do not know editor components). A stays right if
     a plugin must run in both editors, or once an Avalonia prototype shows the shapes it needs.

3. [x] **.NET differences, and the tests on Linux** (LOG.md "6.0 step 3"; what it left: OPEN.md "6.0 step 3"):
   the tests of the model and the core are the project `Editor/AGS.Editor.Core.Tests` (`net48` and `net8.0`,
   889 and 891 tests; the editor's project keeps 722), run on Windows for both frameworks and on Linux (`ci.yml`'s
   `editor-core-linux`, `prepush.py`'s stage `editorcore`). `Utilities.AnsiEncoding`, `RegisterCodePages`,
   `XmlEncodingName`, `InvalidFileNameChars` and `InvalidPathChars` give one answer on every framework and
   system (EDITOR.md "Where things are"). **A save writes the system's line end** (the user's decision, over
   CRLF everywhere). On Linux the lock file's check tells an open project from a stale file, and the MCP pipe
   keeps its server when a client of another user is refused, calls no server of another user and has a
   name per folder. **With it 6.0 is done:** the same `Game.agf` as before (C5), no reference to
   `System.Windows.Forms`, `System.Drawing.Common` or `System.Drawing.Design` (`CoreAssemblyTests`), tests
   pass on Linux. *The plan's text of the step:*

   **.NET differences**: `Encoding.Default` in `Utilities.cs` and
     `Translation.cs` is UTF-8 on .NET (Windows-1252 via the code-pages provider), the XML
     encoding name casing, `Path.GetInvalidFileNameChars()` off Windows, `Environment.NewLine`; the C5
     round-trip test covers each. ags-for-mac's compatibility rules (EDITOR-SPLIT.md §3) are the checklist.
     *From 6.1* (LOG.md "6.1 steps 3 to 7"): both assemblies are built for `net8.0`
     (`Solutions/.lib/<platform>/<configuration>/net8.0`) and no test runs them: the test project is `net48`
     and references the WinForms editor, so the tests of the model and the core need a project of their
     own for both frameworks, run on Linux by `ci.yml`'s job `editor-core-linux` (it only builds today) and
     by a `prepush.py` stage (the desktop's WSL has a .NET 8 SDK in `~/.dotnet`, the laptop's has none).
     Run by hand on Linux: the test game loads and saves, and the saved `Game.agf` and `Game.agf.user`
     differ from the ones written on Windows in their line ends only (LF). The Unix branch of the MCP
     pipe gets its test there (OPEN.md "6.1").

- [x] **6.1 SDK-style projects** (LOG.md "6.1 probe", "6.1 step 2", "6.1 steps 3 to 7"): the six C# projects
  are SDK-style with `PackageReference` (no `packages.config`, no `Solutions/packages`) and target `net48`
  (Windows 7 SP1, D6) with C# 7.3; `Editor/Directory.Build.props` holds what they share. `AGS.Types` and
  `AGS.Editor.Core` are also built for `net8.0`, on Linux too; not for `netstandard2.0`, which the plan
  named (nothing would load it, and it cannot make the MCP pipe with an access rule). MSBuild builds the
  editor, `dotnet build` the two libraries; the tests run with `dotnet test` on the built DLL.
  1. [x] The four source files no project compiled are deleted (`[delete]`).
  2. [x] **The three libraries** (LOG.md "6.1 step 2"): `Editor/Directory.Build.props` (output paths,
     `GenerateAssemblyInfo=false`) and `AGS.Types`, `AGS.Types.WinForms` and `AGS.Editor.Core` SDK-style at
     `net47` (the last two are newer than the probe and were converted beside `AGS.Types`); `/restore` in
     `prepush.py`'s MSBuild call and in `ci.yml`'s two build lines. Proof: the API and resource comparison
     of the probe (`.compare/helpers/60/s61/`).
  3. [x] **`AGS.Controls` and `AGSEditor`** with `PackageReference`. A form's resources keep the name of
     its class through `EmbeddedResourceUseDependentUponConvention` (`ResourceNamesTests`, written before
     the step with `GifDecoderTests`: neither the names nor the GIF import had a test).
  4. [x] **The tests** SDK-style; `dotnet test` on the built DLL in `prepush.py` and `ci.yml` (the cache is
     the global packages folder, the results are `.trx` files); the JUnit transform is deleted.
  5. [x] **`net48` and C# 7.3**; `AGS.Native` targets v4.8 with them, the installer asks for .NET Framework
     4.8.
  5a. [x] **Magick.NET 7.10.0 to 14.13.1** with `Magick.NET.SystemDrawing` 8.0.22, and no newer while D6
     holds: from 14.14.0 on the native DLL imports `WaitOnAddress`, which Windows 7 lacks. Of 165
     advisories 42 stay (3 high, 20 moderate, 19 low; none from 14.16.0 on), silenced on that package
     reference alone; the editor copies the native DLL of its platform only (`MagickCopyNativeWindows` is
     off).
  6. Not done, by the user's decision: `dotnet build` of the editor itself. The editor stays an MSBuild
     project: `dotnet build` cannot build `AGS.Native`, and the WinForms editor gets bug fixes only (D4).
  7. [x] **`AGS.Types` and `AGS.Editor.Core` for `net48` and `net8.0`**: the one source that differs is the
     MCP pipe (`Mcp/PipeTransport.cs`), the same access rule on Windows in both frameworks and a Unix domain
     socket of the current user on Linux and macOS; `ci.yml`'s job `editor-core-linux` builds both.

  *Done when:* `dotnet build` builds them, tests pass, `AGS.Types` builds for `net8.0`. *Set up:* both of
  the user's machines have a .NET SDK and the .NET Framework 4.8 targeting pack (the laptop's Build Tools
  got `Microsoft.NetCore.Component.SDK`, SDK 9.0.316, and `Microsoft.Net.Component.4.8.TargetingPack`).

**Steps of 6.3 Logic out of the big UI classes:**

1. [x] **The project and the pure pieces** (LOG.md "6.3 cut 1"): `IWorkProgress`, `ProjectFormat`,
   `ProjectVersion`, `ProjectFile.ReadUserData`, `ScriptNames`, `ObjectIDRepair`.
2. [x] **The upgrade** (LOG.md "6.3 cut 2"): the task types, the common task, the selection and order
   (`UpgradeGameTasks.SelectForGame`) and the run (`UpgradeGameTasks.Run`, behind `IUserMessages`); the wizard,
   the busy dialog and the six tasks whose bodies sit in components stay in the editor.
3. [x] **Load** (LOG.md "6.3 cut 3, prepared", "6.3 cut 3"): `ProjectFile.Load(gameFile, game, host, errors, out
   needToSave)` runs the load in the core, the editor's side behind `IProjectLoadHost` (`ProjectLoadTests`).
   **Left for later:** the six upgrade tasks stay editor classes because they make their wizard pages, so a load
   outside the editor upgrades with the common task only; the load fills the editor's one `Game`. **Decided
   (the user):** a load reads into a fresh `Game` that becomes the editor's only when the load succeeded, once
   the `CurrentGame` readers are fixed; that is also the fix for a load that fails over an open game (OPEN.md
   "6.3 cut 3"), which gets no guard of its own before.
4. [x] **Save** (LOG.md "6.3 cut 4"): `ProjectFile.Save(game, host)` runs the save in the core, the editor's side
   behind `IProjectSaveHost` (`ProjectSaveTests`); the `<Component>` sections of both files are ordered lists of
   `ProjectFileSection`. **Left for later:** a save outside the editor needs the build targets registered and
   has no component's section to write (OPEN.md "6.3 cut 4").
- [x] **6.6 Editor tests** (LOG.md "6.6"): load/save round trip (C5) and old-project upgrade, in the test process
  (`UpgradeGameCommonTaskTests`, `RoomXmlRoundTripTests`, `RoomXmlSample`) and through the editor itself:
  `AGSEditor.exe /resave <Game.agf>` opens a project, upgrades it without the wizard, saves it always and exits;
  `/compile` and `/maketemplate` refuse a project whose upgrade would show the wizard (exit code 1).
  `Script/compare_projects.py` is **the proof that 6.0 steps 2 and 3, 6.1 and 6.3 owe** (AGENTS.md "Verify"): the
  reference editor is the build of the tag `pre-6.3` and moves only with an intended change of what a save writes;
  both editors need the same engine files beside them. Not reachable in a test until 6.3 moves the code: the
  selection and order of the upgrade tasks as a unit, and each component's task alone.

**Steps of 6.7 Replace the C++/CLI bridge with C# plus a small C library:**

- [x] **6.7a Delete the old-game import** and its menu entries: 920 lines out, `thisgame` in `agsnative.cpp`
  from 189 lines to 73; the SCI font import went with it (LOG.md).
- [x] **6.7c The C library `ags_editor_native`** (LOG.md "6.7c"; EDITOR.md "The C library"), but for `.crm` files
  (PLAN.md 6.7c). *The plan's text:* `ags-for-mac`'s `libagsnative` conventions (UTF-8, `int` results with a
  thread-local last error, opaque handles, caller-owned buffers with stride, an API version, hidden symbols, one
  recursive mutex) and its image, sprite-file, font and GUI entry points with the `agsn_` names; not its room
  functions, constants, templates and struct layouts; a sprite file read slot by slot and written with raw copy
  (the sprite set lives in C#), `agsn_sprite_convert` from `sprite_utils`, a GUI preview from flattened
  descriptions into RGBA; a pixel comparison with the C++/CLI bridge before 6.7e. *As built:* 36 functions, the
  drawing shared with the bridge as one source, and the C# wrapper, planned for 6.7e, because the comparison
  needs it.
- [x] **6.7d The editor builds through the tools:** Build, Run, templates and translations run `agsbuild`,
  `agspak`, `crmbuild`, `po2tra`; the C# build code is gone; the output is byte-identical to the reference
  editor's (tag `pre-6.7d`) in every variant (LOG.md).
**Steps of 6.8 Avalonia front end:**

1. [x] **The plan document** (LOG.md "6.8: the plan document of the Avalonia front end"):
   [AVALONIA.md](AVALONIA.md), after the user's decisions (its section 1): the property grid's attribute
   strings stay; Avalonia 11.3, the program for `net48` (Windows, D6) and `net10.0`, the model and the core
   for both; stored paths are converted at load, in the model; the default branch and two projects.
   *The plan's text of the task before it:*

   **6.8 Avalonia front end** (after 6.3, 6.7 and 6.9), on a branch over `AGS.Editor.Core`, read-only
     views first (project tree, room viewer). Planned in its own document once the core exists. Before that
     document: the note on the property grid's attributes (DONE.md, 6.0 step 1); what the first run on Linux
     left is in OPEN.md "6.0 step 3" (stored paths with `\`, a project's line ends on another system). The
     project tree and a room's background and masks need no native code; a sprite, a font or a GUI preview
     needs 6.7c.

2. [x] **Step 0** (LOG.md "6.8 step 0"; AVALONIA.md 3.0). *The plan's text:* the libraries to `net10.0` (the
   `net10.0` target needs C# 8); stored paths held and written with `/`, in the model at load and in
   `agfreader`; the two projects with their CI jobs (Windows, Linux, and macOS without failing the run) and
   `prepush.py` rule. *As built:* MSBuild.exe builds the solutions for `net48` and `dotnet build` what is for
   `net10.0` and the two new projects, which no solution holds; the reference editor of `compare_projects.py`
   is the build of the tag `pre-6.8-1`; the program `AGSEditor` opens a project that needs no upgrade and
   shows the game's name in its window's title. Then, by the user's decision, the program and its tests are
   for `net10.0` alone, on Avalonia 12 and in C# 14: Windows 10 is the new editor's floor (AVALONIA.md
   decisions 2 and 15).
3. [x] **Slice 1, read-only** (LOG.md "6.8 slice 1"; AVALONIA.md 3). *The plan's text:* the project tree and
   the room viewer. No native code; the core gets the tree's nodes, the room layers' model (`[move]`), a
   reader of palette PNGs and the masks' colors. *As built:* `ProjectTreeNodes`, `PaletteImage`,
   `RoomMaskColors`, `RoomItemBounds` and `RoomLayers` in the core, which the WinForms components and
   filters call; in the program the tree and a room's document behind `Dock.Avalonia`, the views in XAML,
   56 icons as vector drawings. The checks by hand of AVALONIA.md 3.3 are the user's (OPEN.md "6.8 slice 1").
4. [x] **Slice 2** (LOG.md "6.8 slice 2"; AVALONIA.md 5). *The plan's text:* properties, events, undo and
   save: a grid over `PropertyAccess.Describe`, edits through `SetPropertiesCommand` and `CommandStack`, the
   Events tab from `GameObjectEvents`, `ProjectFile.Save`; into the core the converters' lists as one
   function, `GridEdits` and the `<Component>` sections of `Game.agf`. *As built:* `GameStatics.Fill`,
   `EntityPaths.PathOf`, `CommandGroup` (several objects, one step) and `ProjectSections` in the core;
   `GridEdits` stays in the WinForms editor (it names `GridItem`, and the new grid writes commands, which
   pass the same rules); a load keeps the project's build targets; in the program the grid with its two
   tabs, undo and redo, the menu, the save, the question at close and `--resave`. No cell yet for a
   property that `set` refuses, no chooser for a color, a sprite or a view (OPEN.md "6.8 slice 2"). After the
   user's try: the names' column is a share of the grid's width, and General Settings and Default Setup
   open as documents with a full grid, as in the WinForms editor (slice 4 listed them).
5. [x] **Slice 3** (LOG.md "6.8 slice 3"; AVALONIA.md 5). *The plan's text:* scripts, build, run, the MCP
   server: a text editor with autocompletion and call tips, the output panel, build and run through
   `agsbuild`, `IProjectFrontEnd` implemented by the new program; into the core `Build/`, `AutoComplete.cs`,
   `Utils/ScriptParsing.cs`, the UI-free files of `TextProcessing/` and `BuildTargets/`, the build's steps of
   `AGSEditor.cs` and `Tasks.cs`. *As built:* those in the core, and with them the build as one function for
   every front end (`ProjectBuild` over `IBuildHost`), the run (`TestRun`), the generated headers
   (`GeneratedHeaders`), the completion's rules out of `ScintillaWrapper` (`ScriptCompletion` over
   `IScriptText`), `ScriptGeneration`; the targets Data, Debug, Linux and Web (Windows and Android stay in the
   WinForms editor); a target's `acsetup.cfg` from `agfexport game-cfg --gfx-driver` (the editor's writer was
   native code); `IProjectFrontEnd.Sprites` may be null. In the program the script pane (AvaloniaEdit), Build,
   Rebuild, Run and Stop, the progress view, the output panel, `--tools-dir`, `--compile`, the MCP server
   (Tools > MCP server, `--mcp-server`) and its bridge (`--mcp <project folder>`). Three text generators and
   `TextProcessingHelper` stay in the WinForms editor; no hover tip, brace matching, folding, search across
   scripts or breakpoints yet (OPEN.md "6.8 slice 3").
6. [x] **Slice 4** (LOG.md "6.8 slice 4"; AVALONIA.md 5). *The plan's text:* the panes without pictures:
   dialogs, global variables, text parser, lip sync, custom property schema, translations, audio clips (list
   and import), general settings, default setup, new, delete, rename, folders and drag in the tree; into the
   core what each component does to the model at its commands, as rows of `EntityPaths` and commands. *As
   built:* rows for cursors, audio types, parser words, a dialog's options, global variables, schema items,
   dialogs, script modules, translations and audio clips; folders as paths with `FolderChangeCommand` and
   `MoveCommand`; an element's files change at the save (`Game.OwedFileChanges`, `ProjectFileChanges`); what a
   tree node can do as one core class (`ProjectTreeCommands`); the pass over all game texts with its three
   generators, a translation's Update, Compile and Make default, the audio import, and the follow-ups of the
   color depth, the resolution and the text format in the core. In the program the tree's menu, rename in
   place, Del and drag and drop, one list pane for global variables, parser words and schema items, the lip
   sync as a sheet, the dialog document, the translations' and the audio's commands, a date cell and the build
   targets' checklist. Not in the slice: copy and paste, "Change ID", import and export, "Find all usages",
   a cell for the text format (OPEN.md "6.8 slice 4").
7. [x] **Slice 5** (LOG.md "6.8 slice 5"; AVALONIA.md 5). *The plan's text:* room editing: masks painted,
   things moved, edges, backgrounds imported, the layers' lock and visibility in `.crm.user`; into the core the
   filters' logic without paint, `RoomDesignData`, a writer in `PaletteImage`, the background's 8-bit remap. No
   native code. *As built:* a room's images are held by the core with the room (`RoomImages`) and written by
   the save; every edit is a command (`MaskChangeCommand` for a stroke, `MaskResolutionCommand`,
   `BackgroundCommand`, the moves of `RoomThings`); the mask drawing (`MaskDrawing`), the design data and the
   palette arithmetic (`BackgroundPalette`) moved, and the WinForms editor calls them; the mask tools' logic is
   `MaskStroke`; rooms are made and deleted through their list's row (`RoomList`), their files at the save; PNG
   writers (`PaletteImage.Write`, `TrueColorPng`). In the program the room document edits: the area tools,
   picking, a baseline's drag, objects, characters and edges moved by a drag and by the arrows, the right
   button's menu, backgrounds imported, added, deleted and exported, masks imported and exported, the mask
   resolution in the grid, the layer tree's lock marks, `.crm.user`, New room and Delete in the tree. The
   WinForms filters keep their mouse code. Seven designs were taken without the user (AVALONIA.md, decisions 25
   to 31: for review). Not in the slice: the pane's tool keys, a room from a template or a `.crm` file, a
   room's new number, objects and characters as pictures (OPEN.md "6.8 slice 5").

- [x] **6.9 Room editor layer tree:** the last planned WinForms UI change, done before 6.8 so the Avalonia front
  end ports one settled design: the breadcrumb bar became a tree on the left of the room pane (`RoomLayerTree`
  without UI, `RoomLayerTreeView`), the unused area slots in a collapsed "Unused (n)" group (`RoomAreaUsage`), the
  bar and `AdressBarEx` deleted (LOG.md).
- [x] **6.10 The save question only when a save would change something** (LOG.md "6.10"):
  `GUIController.QueryWhetherToSaveGameBeforeContinuing` asks only when `AGSEditor.FindUnsavedChange()` gives a
  reason, found by comparing what a save would write with the files (`ProjectFile.GameFileIsCurrent`,
  `ProjectDialogs.FindUnsavedChange`, `BaseComponent.FindUnsavedChange`). The lasting design is the core's commands
  (6.3's note); the comparison stays as a test that the stack says "unsaved" whenever the bytes differ
  (`ChangesAgainstFilesTests`).

## Features

- [x] **F.1 Gamepad vibration** (LOG.md "F.1: gamepad vibration"). `Joystick.HasRumble`, `Rumble(low_frequency,
  high_frequency, duration_ms)` and `StopRumble` at the script API level `v400_34`, the fork's own. The request is
  kept per joystick and given to the motors while the game has the focus and no cutscene is skipped; a keep-alive
  every 100 ms sustains it on pads that hold a strength only for a moment; a DualShock 4 or DualSense on Bluetooth
  is switched to the report mode that can rumble when a script first asks. Tried by the user in a game.
- [x] **F.5 The player's preferred languages** (LOG.md "F.5"). For a game that picks its
  translation at the start: `static String[] System.GetPreferredLanguages()` at the script API level `v400_34` (no new
  level, as F.4), a list chosen by the user over a single value: the player's languages, most preferred first (the
  user: "in order of priority"), each once, as `de_CH` or `fr`; empty when the system gives none. From
  `SDL_GetPreferredLocales`, but on Linux and FreeBSD from the environment in gettext's order, which SDL does not keep.
  Tried by the user in a game; `prepush.py --auto` passed on the laptop. Left: the auto-test case with the test
  game's next release, the manual.
- [x] **F.6 Script names for sprites** (LOG.md "F.6"). A sprite may have a script name, typed in the sprite
  manager's property grid; a named sprite becomes `#define GFX_OPTIONS_BG 83` in `_AutoGenerated.ash`. Editor and
  tools only: no engine change, no game data, no script API level, no save revision. The name is optional,
  upper-cased by the setter, declared only when set, a plain `#define`, with no prefix added; deleting a named
  sprite is not refused. The project format: AGENTS.md "Facts that differ from upstream". **Not done:** no check in
  the tools (a name twice fails at "Macro ... is already defined"); no rename across scripts; no import of
  existing `#define` lines.
- [x] **F.8 Event handlers linked at a build** (LOG.md "F.8"; the rules: EDITOR.md "Events and custom
  properties"). The editor's build writes the name of a function with an event's default name into the empty
  event, in the model and the project files; the C++ tools are not touched. A name set by hand stays (one function
  for several events); an event whose default-named function already is another event's handler of the same object
  stays empty; an object without a script name has no default name. **Not done:** a warning for a function that
  looks like a handler of an object that does not exist; the convention in the tools.

## Upstream contributions

- [x] **U.4 Agent docs upstream** (PR #3185, base `master`). Review changes are made in the
  worktree first and carried over here; the fork's copy leaves out AGS 3 (`master`, 3.x).

## Finished parts of tasks that are still open

**6.3, the MCP server's third slice** (LOG.md "6.3: the MCP server's third slice"): the editor holds the sprite
file without write sharing; a sprite file save fails when a sprite cannot be read (`Common`); the tools `picture`
(sprites as a numbered sheet), `import_sprites` (a picture file, its cells or rectangles, script names) and
`replace_sprites`, each change one step of undo.

**Contract: `RunAGSGame`:**

Reason: it was the only thing that gave the loaded game file a shorter life than the process, it was untested and
it refused to run under the editor's debugger. `agsdefns.sh` is not edited (an Editor compiles its text); its
comment for the function should say "not supported" when the header is next touched. A relaunch of the engine on
the other game file would be the way back, "Later" (LOG.md "Decisions and contract: history").

**D11:**

On the i7-4790K measured, under Windows with Hyper-V, the `switch`'s one indirect jump was mispredicted at nearly every instruction (4.4–6.9 ns per dispatch, MSVC and clang-cl); the compares took 1.1–2.9 ns, and with GCC they cost nothing measurable against the `switch` (−2% to +6%). The order of the 14 compares comes from the instruction counts of two games: a new decoded instruction that becomes frequent goes into it, measured. No computed `goto` (MSVC lacks it, STYLE.md forbids new `goto`). The cause on Windows is not established (docs/performance/script-vm-decoded.md). A second machine (i7-9750H, Windows 10, hypervisor running) predicts the `switch` (1.2–1.5 ns): it is not the hypervisor alone; the i7-4790K with its hypervisor off is not tested. **More compares are not free with MSVC:** five more made every instruction about 0.6 ns slower (5.16, docs/performance/script-vm-engine-calls.md); the loop's generated code is looked at first (`.compare/helpers/516/back_edge.py`)

**Next up, the list of what is done:**

Kept current as tasks land. Model and effort are recommendations for an AI session. The open items of finished
tasks are in [OPEN.md](OPEN.md). Done (dates, measurements and bugs found on the way: [LOG.md](LOG.md)): phases
0–2, 3.1, 3.2 (with 3.2c), 3.3, 3.4-1 to 3.4-4, 3.5, 3.7, 4.1, 4.4 for the graphics drivers, 5.1 steps 1 to 3,
5.1a, 5.2, 5.3, 5.5 steps 1 to 4, 5.8, 5.9 steps 1 to 4 (step 3: the character, where it stops), 5.10 (closed with
three operations left as copies), 5.11 to 5.17, 2.10a, 2.10b item 2, 6.0, 6.1, 6.3's first step (the cuts 1 to
4) and the MCP server's first slices, 6.6, 6.7a, 6.7d, 6.8's plan and step 0, 6.9, 6.10, 7.1 (but 7.1n), F.1, F.3 (but its run on GLES2),
F.5, F.6, F.8. Left of 5.9: step 5 (`RoomDef`, with 6.7e, and `GameDef`). Pushed: everything up to F.6
(`770dfa6f3`, tag `pre-phase-6`); the commits of phase 6 after it are local. The redesign of the engine is closed:
5.4 to 5.7 are open beside phase 6, and no new redesign of the engine is opened before those. 5.5 step 5 is
postponed by the user, not waiting on a decision. The fork does not wait for upstream review: a fork-only move
that would conflict with an open offer is preceded by a tag of the pre-move tree for `port.py`.

**Next up, row 0:**

| 0 | **Phase 6, the editor.** Done: 6.0 step 1, 6.6 (the tests, `/resave`, `compare_projects.py`), 6.3 cuts 1 to 4 (`AGS.Editor.Core`: the upgrade, the load and the save run in the core; parity with the editor of `pre-6.3` on the test games and the private corpus), 6.10 and the dialog defects of its inventory (LOG.md "The dialog defects of the 6.10 inventory"; upstream is U.11), F.8, and the MCP server's first and second slices and its tool `compile` (6.3's note; EDITOR.md). **By the user:** a run of the editor by hand (open, the upgrade wizard on an old project, a save). **No push yet** (the user): phase 6 goes further first, since its local history may still be rewritten; `6f1d21cdf`, the tidy fix for the red Verify run, is the first of the local commits. **Decisions waiting** (each written out where named): 6.0 step 2, abstract or move the plugin surface (PLAN.md 6.0); the unreachable upgrade steps, delete or keep (OPEN.md "3.4-2"); 6.1's `net48`, the laptop's .NET SDK component and a probe branch for the CI steps (PLAN.md 6.1); what the editor does with a file it cannot read (PLAN.md 6.5); the rooms' optional upgrade step (OPEN.md "6.6"). **Next:** the server's third slice, design first: pictures and sprites (a sprite and a contact sheet of sprites as pictures, an import from a file or from a sheet's rectangles, a replace from a file: OPEN.md "6.3 MCP, the second slice"), then `create` and `delete` | The safety net exists and the first moves hold; the load and the save are in the core | Fable 5.2 designs and reviews; Opus 5.5, `high`, builds in a worktree (`.compare/helpers/60/` has the build, parity and smoke helpers) |

**Next up, row 1:**

| 1 | **4.5 + 3.6 on what had no comment pass**: done for every file outside the compiler, the tests and `Plugins/agspalrender` (LOG.md "Batch 9", "Batch 10"; findings OPEN.md "4.5 batch 9", "4.5 batch 10"); the tests get no pass of their own (STYLE.md "Tests": their comments are fixed when a test is edited). Left: `Plugins/agspalrender` (after 7.2), `Engine/gfx/ogl_headers.h` (50 lines), and the compiler (`Compiler/`), which waits for a plan by function groups. Files without a pass: `.compare/helpers/b10/untouched.py`; brief `.compare/briefs/brief-45-batch10.md` (agents never run `prepush.py`) | Comments that say what a declaration's signature does not, nothing for the obvious (STYLE.md "Comments") | Sonnet 5.5, `medium`, parallel subagents, Opus 5.5 supervises; the compiler's plan Fable 5.2 |

**2.9:**

Done: 2.9a to c (ccache, light runs, `prepush.py --auto`); 2.9d, every Windows
  build is x64 and the Linux i386 packages stay in full runs (LOG.md "2.9"); 2.9f, the time of the work itself:
  `prepush.py` runs its checks first, `--quick`, `--rerun-failed`, the `msbuild` stage builds what the paths need,
  the CMake option `AGS_IPO` for a tree of the work without whole-program optimisation, `ags_register_tests`
  (LOG.md "2.9f"). LTO stays in the verification builds (2.9e), and the auto-test game stays in the Windows
  CMake job. 
 The first push measured
  12 min 15 s on a fast runner, the usual one gives about 13 (LOG.md "2.9"); with LTO and the game where they
  are, the 10 minutes need another saving or a new target.

**4.3:**

 Done with 5.1a, per struct,
  with `Script/rename_fields.py` (STYLE.md "Commits"); a legacy field whose declaration line a commit changes gets
  its STYLE.md name in that commit or a `[rename]` beside it. Done: every struct the task names (the characters,
  the room's entities, the plain entities, `GameDef`, `GameState`).

**4.4:**

 5.3 renamed 154 of its 278
  moved files (`docs/refactor/moves-5.3.tsv`).
  *Done for the graphics drivers* (2026-12-03, LOG.md "4.4: the graphics driver files renamed"): `Engine/gfx` and
  `Engine/platform/windows/gfx`, map `docs/refactor/moves-4.4.tsv`; a later rename adds its rows there.

**4.5:**

 *Part done:* `Engine/README.md` (the rings, entry points,
  one line per directory) and `Engine/game/README.md` (the subfolders, where new code goes, the rules for script
  bindings) carry the engine; the other top-level directories stay open.

**5.1:**

 704 `extern` declarations in `Engine/`, 596 inline in `.cpp` files.
  Most shared: `game` (67 files), `thisroom` (31), `spriteset` (31), `gfxDriver` (28),
  `displayed_room` (20), `views` (18), `croom` (18), `playerchar` (17), `palette` (15), `platform`
  (13), `scsystem` (10), `objs` (10).
  The design is `RUNTIME-SPLIT.md`. A global is placed by when it dies: `GameDef` (the loaded game file, never
  written after load), `Game` (one play-through: everything a save holds), `Room` (the loaded room, owned by
  `Game`), `EngineServices` (the process). Each context has one accessor that returns the current instance
  (`Game::Current()`, `Room::Current()`, `EngineServices::Current()`), so a test or a restore can make another
  instance current; a function that uses one more than once takes a local reference at its top, which step 4
  turns into the parameter.

**5.5:**

 `Common/gfx/allegrobitmap.*` and `Common/gfx/blender.*` become the only includers of
  `allegro.h` (38 today); then decide on an own `Bitmap` backend. Guarded by 1.3's
  `bitmapdata_test`, `paletteop_test` and software-renderer screenshots.
  *With it* (D9): the software renderer's blended pixel paths call Allegro's blender
  through a function pointer per pixel (`Common/gfx/allegrobitmap.cpp`, the single-pixel path read; the blit
  and sprite loops not yet). Profile the auto-test game and the corpus game on the software renderer first;
  loops per span replace the per-pixel call only where the profile shows the cost.
  *Done when:* `allegro.h includes` ≤ 3 (42 before step 1, 6 after it, 4 after step 4: three files, and the
  metric counts lines; `blender.cpp` has two, its second being the library's internal header, which
  refuses to come before `allegro.h`).

**5.9:**

 One row per data member of a struct, in its source file
  (`Field<&CharacterDef::Baseline>("Baseline")`, `Common/util/field_table.h`), in the style of `xml_fields.h` and
  `script_binder.h`. From the rows: comparison and dump of two objects (tests, the check of a restore, later an
  inspector) and the save format (5.12). A row is a name, a member and a role (`Saved`, `FromDefinition`,
  `Derived`, `Transient`, `Opaque`), with no default, range, script exposure or change hook in it; the compiler
  counts the struct's members against the rows, so a field without a row does not build, which makes every
  `XDef` and `XState` an aggregate; no schema file; the script properties that only read or write a member or a
  flag bit are bound from the member in the binder; the drift check of `agsdefns.sh` needs no rows.
  5. **Each struct as 5.1a splits it**, its rows written when its fields have their final names. Done: the
     room's entities and shared parts, `RoomState`, `MoveList`, the overlays' states, the ten plain definitions,
     their states, `GameState` (154 rows), the GUI's records, lists of structs compared element by element
     (LOG.md "5.9: the design and step 1", "5.12 steps 4 and 5", "5.1a step 4"; RUNTIME-SPLIT.md 6). Left:

**6.3: the plan of the first step, and the MCP server's design note:**

  *Plan of the first step, project load, save and upgrade (from an inventory: LOG.md "6.3
  inventory"):* `AGS.Editor.Core` is for now an old-style .NET Framework 4.7 library like its neighbors (6.1
  converts it with them; 6.0 step 2 and 6.1 step 7 let it target `netstandard2.0`), strong-named, its types
  public and in `namespace AGS.Editor`, so no `using` changes. It references `AGS.Types` and never WinForms,
  `AGS.Controls`, the editor or the native bridge (`CoreAssemblyTests`). Each cut is proved by the editor's
  tests and by `compare_projects.py` against the editor of `pre-6.3`, on the test games' history and the
  private corpus.

  Stays in the UI: the sprite file and `InitSpritesAfterGameLoad` (native, until 6.7),
  `RefreshEditorAfterGameLoad`, the wizard, the recent games, the panes' `BeforeSaveGame`; a load keeps filling the
  editor's one `Game` until the `CurrentGame` readers are fixed; `UpgradeAllRoomsOptional` stays `async void` until
  its defect is decided (OPEN.md "6.6").
  *Design note, the MCP server:* an MCP server, so that an agent edits the game that is
  open in the editor. It belongs to the core: not a plugin (`IAGSEditor` has no save, build, debugger or entity
  creation) and not a server on files (the editor's `Game` in memory is the authoritative copy while a game is
  open, and `Game.agf` is not watched). Each tool is a core command that the menus call too, never a second
  implementation: about a dozen generic tools over the reflection the property grid uses (`get_state`, `list`,
  `describe`, `get`, `set`, `create`, `delete`, `find_usages`, `render`, `show`, `save_all`, `build`, `run`);
  scripts stay with the agent's own file tools. Transport: a named pipe named by a hash of the project path
  (`System.IO.Pipes`, a Unix socket on .NET 8) and a stdio bridge (`AGSEditor.exe /mcp <project dir>`), chosen
  over loopback HTTP (a port to agree on, an Origin check and a token, a server that ends with the editor). One
  call is one action on the UI thread through a dispatcher the front end gives, refused while a dialog or a
  build is active, and never opens a dialog; a change is logged and stays in memory until `save_all`. **The log is a command stack from its first slice**
  (the user, 2026-12-05, with 6.10): a command has `Do`, `Undo` and the document it changes (the game, a room,
  a script), the stack knows the position of the last save (`ProjectFile.Save` marks it), so that "unsaved",
  per document, and undo come from it for the front end of 6.8; 6.10's comparison then stays as the WinForms
  editor's answer (its panes write into the model without a command) and as a test that the stack says
  "unsaved" whenever the bytes differ. Order: the
  pipe, the read tools, `set`, `save_all` and `build` first (they need `AGS.Types` and the build runner only);
  `create`, `delete`, sprite import and event binding as each component's logic is extracted; a GUI's `render`
  after 6.7; run and observe at any time (log, errors and breakpoints over the debugger channel, which is
  Windows-only today, plus one new engine command for a screenshot; no input injection: a test script drives
  the game). *Built* (the rules: EDITOR.md; LOG.md "6.3: the MCP server's first slice", "6.3: the MCP server's
  second slice", "6.3: the MCP server's tool `compile`"): the first slice (the pipe and the bridge, `get_state`,
  `list`, `describe`, `get`, `set`, `undo`, `redo`, `save_all`, `build`, the command stack, `EditRules`), the second
  (rooms as documents, events and custom properties, a button's image, a dialog's script name, hidden properties,
  Undo and Redo in the File menu) and `compile` (a tenth tool over `AGSEditor.BuildGameForRun`, the build that Run
  does: into `_Debug`, nothing packed, no build target touched; `build` stays the Build EXE). Still refused by
  `set`, each with where it is changed: a room's number and mask resolution, the custom property schema, the build
  targets, a font's file, color depth, resolution, text format, a script's module information. Left for the next
  slices: `create`, `delete`, `find_usages`, `render` (a sprite or a GUI as a picture), `show`, `run`, a reload of
  the project (OPEN.md "6.3 MCP, the second slice").

**7.1:**

 Done (LOG.md): 7.1a–m,
  o, p: the parity harness `Script/compare_builds.py`, AGS 4 projects in every tool, one preprocessor,
  table-driven `Game.agf` reading with a drift guard, `crmbuild`, content parity, `agsbuild --json`, the
  auto-test game built by the tools in CI, incremental room and script builds, `po2tra`. 7.1n (MO
  files) is dropped unless upstream asks (#1780 keeps `.tra`).

**F.3:**

 OpenGL draws the blend modes
  with fixed blend states and fade-by-alpha shaders, approximations as D3D9's are (Dodge drawn twice, Burn darker
  than it should be); D3D11 draws nine of them exactly (Add, Darken, Lighten, Multiply, Screen, Burn, Subtract,
  Exclusion, Dodge: the area under the quad is copied into a scratch texture that the standard pixel shader
  reads; a custom shader or the tint keeps the approximation). After 5.17 step 5 the area, the mode table and the
  formulas exist once; OpenGL adds the copy (`glCopyTexSubImage2D`, in GLES2 too) and the GLSL, the formulas
  shared with the HLSL by macros. Checked against Software in 5.17's matrix; the cost of a copy per blended
  sprite and `mediump` precision in Burn and Dodge measured on GLES2 (Web).
  *Status (2026-12-03, LOG.md "F.3"):* done on the desktop: `kBlendShaderSrc` (`videomemorydriver.h`) holds the
  formulas and the blend with the destination once, in GLSL's names (the HLSL defines `vec3`, `vec4`, `mix`);
  OpenGL's blend program and `CopyBlendDestination`; OpenGL's nine modes identical to D3D11's in the matrix. Before
  it, D3D11's built-in shaders went back to being compiled at start (history rewritten: with D3D9 gone there is no
  reason to precompile them, the user). Left: the run on GLES2 (Web), OPEN.md; the shader asks `highp` where the
  GPU has it.

**F.4:**

 For a
  game played with a stick: `Character.PathFinder` and `Character.WalkDirection(float dx, float dy)`, both at the
  script API level `v400_34`, beside `Joystick.Rumble` (no new level). Decided by the user: a `WalkDirection`
  command expires two character updates after the last call (no saved state); `MoveDirection` comes later, when a
  game needs it. Before F.2, which would replace the steering's own sub-pixel remainder with the position's.
  1. `Character.PathFinder`: a `RoomPathfinder` with a source character (`prepare_walkable_areas(ch->ID)`, as
     the character's walks use). First the restore of both pathfinder types, which no save could do (found
     2026-12-04, upstream too: `AGSDeSerializer` knows neither type name): each is one `int32`, an entry of
     another size refused (a revision 5 `RoomPathfinder` has none); `kSaveRev_Current` 6 (a revision 5 save kept
     locally first).
  2. `Character.WalkDirection`: `game/navigation/steering.{h,cpp}` as a pure function with its tests, the
     steered state as a live one-stage `MoveList`, expiry; the auto-test case with the test game's next
     release.
  *Status (2026-12-04):* step 1 done: `RoomPathfinder::Create(source_char)`, `Character_GetPathFinder`,
  `kSaveRev_Pathfinders` (6); tests `LoadedRoomWithCharacters.*` (`room_state_test.cpp`: what each pathfinder sees
  of two solid characters, the restore, the refused revision 5 entry); the revision 5 save kept in
  `.compare/save-revisions/rev5-scalefactor` restores; `prepush --auto --quick --base HEAD` passed. No manual page
  in this repository (the header's comments only). Step 2 done the same day: `SteerStep`
  (`game/navigation/steering.{h,cpp}`, tests `Steering.*` in `route_finder_test.cpp`), `kMoveStage_Steered`,
  `MoveListOp::CalcMoveStep` (shared with `CalculateMoveStage`), `Character_WalkDirection`, five `Transient`
  members of `CharacterState`, expiry in `UpdateCharacterMoving`; tests `LoadedRoomWithCharacters.WalkDirection*`.
  Where it differs from the design: WALK-DIRECTION.md "As built" (expiry after one update; a straight pixel never
  slides at full speed). Committed the same day, one commit per step (step 1's cut from the shared tree and built
  and tested alone in a worktree); `prepush --auto --quick` passed on both, the rest of `--auto` is for the push.
  Left: the auto-test case (`test-walkdirection.asc`, with the test game's next release), a run in a game, the
  manual.
