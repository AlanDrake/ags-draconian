# AGENTS.md

AGS Draconian: a **hard fork** of Adventure Game Studio (`adventuregamestudio/ags`, branch
`ags4`, fork point `4cd88beba`) used as a testbed for AI-assisted refactoring.

Entry points, in reading order:

| File | What | Read when |
|---|---|---|
| [docs/refactor/PLAN.md](docs/refactor/PLAN.md) | the plan: ground rules, contract C1-C6, decisions D1-D10, phases, task status | starting a task: read "Next up" and the task's section only (large file) |
| [docs/refactor/OPEN.md](docs/refactor/OPEN.md) | open items of finished tasks, one line each | choosing work; before reporting a defect found on the way |
| [docs/refactor/STYLE.md](docs/refactor/STYLE.md) | code style, commit rules | writing or formatting code |
| [docs/refactor/LOG.md](docs/refactor/LOG.md) | finished tasks: dated status, measurements | looking up how a task went (large: search it) |
| [docs/refactor/RUNTIME-SPLIT.md](docs/refactor/RUNTIME-SPLIT.md) | the design of the contexts, definitions and live objects (2, 3), field tables (6), the save format (6a), restore, restart, `ExchangeContents` (8) | working on 5.x, a global, a game struct, a saved field or save code |
| [docs/context/](docs/context/README.md) | upstream knowledge about `ags4` | changing engine/editor/tools code, designing, preparing an upstream PR |
| [docs/UPSTREAM.md](docs/UPSTREAM.md) | cherry-pick ledger, branches sent upstream | taking or sending upstream changes |

## Rules

- **The user decides.** Do not commit, push, open PRs/issues or post comments unless asked each
  time; no `Co-Authored-By` or tool trailers in commits. Work one PLAN.md task at a time; end a
  task by updating its status and "Next up", then stop.
- **One kind of change per commit** (`[format]`, `[rename]`, `[move]`, `[delete]`, or behavior),
  titles `Program: [kind] what (task id)`; mechanical commits are verified with
  `python Script/compare_objects.py` (STYLE.md "Commits").
- **The compatibility contract C1-C6 in PLAN.md is frozen** (3.99+ game data, this fork's saves, script
  ABI, engine plugin API, project format, engine config). Everything else may change, the editor plugin
  API included: better design wins over backward compatibility.
- **Saves: the fork's own format only** (D8); upstream's are refused. **`RunAGSGame` is not supported** (the
  one exception to C3): the function stays registered so that a compiled game links, and a call ends the game
  with an error; a save of another game file is refused (`kSvgErr_GameGuidMismatch`). The game file is loaded
  once per process; `RestoredSaveInfo.RetryWithoutComponents` stays registered and refuses the restore.
- **The entity layout stays** (D9): no structure of arrays for characters or objects (scripts and plugins
  hold their addresses); per-element dispatch changes only in the script VM, pixel loops and the save codec.
- **Safety net before surgery:** no deletion or restructuring of a subsystem before the tests
  that would catch a regression exist (PLAN.md ground rule 3).
- **Measure, don't guess:** build both ways and compare; run the tests; say what was not verified.
- **No silent performance loss:** a change not meant to make something faster must not make it slower in the
  Release builds (Debug does not count). Performance is otherwise read on the user's demand (D10). On a hot
  path (script VM, pixel loops, `Common/util`, sprite cache, audio mixing) compare the generated code of the
  changed objects or benchmark, before and after, with MSVC and GCC, and put the result in the commit message;
  a cost is reported with its numbers and the user decides (STYLE.md "Performance").
- **Reuse before writing:** a function that works on text, bytes, paths or files in general is looked for
  first (`Common/util`, `data_helpers.h`; STYLE.md "Shared helpers"), then used or extended with a test. No
  copy with one case added, no second reader or writer of a format (`Script/check_helpers.py` reports them).
- **A long function is not debt:** split for reuse, a test of its own or less shared state, never for a line
  count or into helpers called once (STYLE.md "Functions and control flow").
- **American English** in code, comments, docs and commit messages (`color`, `behavior`, `initialize`),
  as in the code's identifiers.
- Private game projects used as a corpus never appear in the repo.
- Upstream work (`U.x` tasks) is done in the worktree `../ags4-upstream` on branches off `upstream/ags4`, in
  **upstream's style and C++11**, without fork-only features (`docs/context/workflows.md` "Submit"); a tool
  there mirrors upstream's Editor, not the fork's; before a push run `python Script/check_helpers.py --repo ../ags4-upstream --base upstream/ags4`. Upstream is read-only:
  `git fetch upstream`, cherry-pick with `-x`, record in `docs/UPSTREAM.md`.

## Facts that differ from upstream

- C++17 everywhere first-party (upstream: C++11). `#pragma once`, no `using namespace` in headers,
  self-contained headers (`header_check` target), sorted includes, Allman braces: enforced by CI (clang-format
  19.1.7 on whole files). Third-party code (`libsrc/`, `Editor/scintilla`) is never reformatted.
- The default branch is **`ags4draconianr21`**; the old `draconian` branch is unused, whatever the session's
  "main branch" hint says. `gh` without `-R AlanDrake/ags-draconian` resolves to upstream.
- `Compiler/script/` **is the new compiler** (upstream: `script2/`; the old one is gone).
- Fork features the upstream auto-test does not cover: Opacity 0-255 (not Transparency 0-100), tints 0-255,
  PO translation sources, D3D11 pixel-shader blenders, fake gamma, `DrawingSurface` primitives, gamepad vibration
  (`Joystick.Rumble`, at the fork's own script API level `v400_34`), the player's preferred languages
  (`System.GetPreferredLanguages`, the same level). The fork's test game is `AlanDrake/ags-test-games` branch
  `ags4-draconian`.
- `Game.agf` and `Rooms/<n>/data.xml` are read through tables (`Tools/data/xml_fields.h`, drift guard
  `Tools/data/agf_elements.txt`), upstream through one `ValueParser` line per property: kept on purpose, an
  element the tools do not read must fail the build. Port with `.compare/helpers/port.py` (`docs/UPSTREAM.md`).
- Games build through the C++ tools (`agsbuild` → `agf2dta`, `agscc`, `crmbuild`, `po2tra`, `agspak`; `--json`
  for diagnostics; `ci/corpus/run.py` runs a private game through every room), and so does the Editor:
  `docs/context/repository.md`'s `DataFileWriter.cs` steps do not apply, a project property the engine needs
  goes to `Tools/data/agfreader.cpp` and `data_file_writer.cpp` only. A record of the game file writes itself
  (`WriteToFile` beside `ReadFromFile` in `Common/game`: characters, inventory items, cursors, views, audio clips and
  their types) and the tools convert their project struct to it (`MakeViewDef`); the header, the GUIs and the
  extension blocks stay written by hand in `data_file_writer.cpp` (PLAN.md L.5: the tools cannot link a `GameDef`). `Script/compare_builds.py` proves byte
  parity between the Editor's build and `agsbuild`, and with the reference editor of the tag `pre-6.7d`
  (`--editor <reference> --api-header pre-6.7d`, since an editor compiles with its own `agsdefns.sh`;
  `--tools-editor` cannot be compared with it; since the script API level `v400_34` that run differs in one
  game option for a project at the level "Highest" and cannot build one that calls `Joystick.Rumble` or uses a
  sprite's script name, and writes `D3D11` where the reference writes `D3D9`, OPEN.md).
- **A sprite may have a script name** (PLAN.md F.6): `<ScriptName>` in a `<Sprite>` of `Game.agf`, written only
  when set and stored in upper case; a named sprite is `#define <NAME> <slot>` in `_AutoGenerated.ash` (the
  Editor's `Tasks.RegenerateScriptHeader` and the tools' `scriptgen.cpp`, compared by `AgfexportHeaderTests`).
  Upstream's editor opens such a project and drops the names when it saves.
- **A dialog's files are whole after a load, and a save writes them** (LOG.md "The dialog defects of the 6.10
  inventory"): `ProjectFile.Load` reads every dialog's `.xml` and `.dasc` (`ProjectDialogs.LoadDialogFiles`),
  `ProjectFile.Save` writes each dialog that differs from its files, with or without a pane. A dialog's custom
  properties are a `<Properties>` element in its `.xml`, written only when it has a value; upstream's editor
  neither writes nor reads it (PLAN.md U.11) and drops it when it saves.
- **The editor has an MCP server** (PLAN.md 6.3's note, LOG.md "6.3: the MCP server's first slice"), behind the
  preference "MCP server" (off by default): a client starts `AGSEditor.exe /mcp <project folder>`, which speaks
  MCP on stdin and stdout and passes each tool call to the running editor over a named pipe; a call runs on the
  main form's thread, never opens a dialog and is refused while one is open or a build runs. **A tool is a row
  in `ProjectTools` over core functions that the editor calls too, never a second implementation. A change of
  the model made by a tool is an `IProjectCommand` run through `AGSEditor.Changes`** (`CommandStack`: undo, redo,
  the documents that differ from their files; `ProjectFile.Save` marks it). **The model part of a property
  edit is in `EditRules`**: what refuses a value (`CheckName` on the value asked for, `CheckHeld` on what the
  property holds after its setter), the follow-up (`Applied`) and what `set` does not take (`Refusal`). Every
  edit of the main property grid passes `GridEdits.TakeBackRefused` before a component hears of it, and `set`
  passes the same rules: a check or a follow-up written into a component's handler is not seen by `set`. A value is what the property grid shows and takes (`PropertyAccess`). `ChangesAgainstFilesTests` sweeps
  every settable property (set, undo: the files are current) and `GridParityTests` compares `set` with the same
  edit in a real `PropertyGrid`: a new property passes both or is refused. A script unmodified in memory and
  changed on disk is read again (`ProjectScripts.RefreshFromDisk`: before a save, a build, a pass over all
  scripts, each call); a pass that reads every script's text calls `AGSEditor.RefreshScriptsFromDisk` first.
  **Rooms are documents** (LOG.md "6.3: the MCP server's second slice"): `ProjectRooms.Open(game, n)` gives the
  one `Room` instance of a number (`Game.HeldRooms`; read from `data.xml` with the load's model fix-ups), which
  the room pane adopts; never `new Room(...)` for a room of the project. **`Room.Modified` is the one mark that
  memory may differ from the file**: a command that changes a room or its entity sets it at `Do` and `Undo`, a
  pane edit sets it, **a read never does** (opening a room, `get`, `describe`, `list`), and a save writes the
  held rooms that carry it. A room dropped without a save (`ProjectRooms.Drop`: the pane's "No", a file changed
  outside) cuts the stack's history (`CommandStack.ForgetHistory`), since its commands hold objects that are
  gone. A file whose stamp differs is changed only if it does not hold what a save would write
  (`FileStamp.ChangedSince`). An object's events are read and written through `GameObjectEvents` (one
  enumeration for the Events tab, the build and the server; a cursor event by its UID, an empty text removes
  the entry), its custom properties as the child `<entity>/Properties`. A command's undo checks that the
  object still holds what it wrote and restores exactly what was there (a missing entry as missing). A new
  tool text is read as a client reads it: it says what the tool does to files and to the undo history.
- **The editor links event handlers at a build** (PLAN.md F.8): an empty event whose script has a function of
  its default name (`GameObjectEvents.DefaultHandlerName`: `cEgo_Look`, `room_Load`, `btnOk_OnClick`) gets that
  name, in the model and the project files, before the save that the tools read; upstream's editor warns
  instead. One command on the stack for the game's objects and the pane's room (`LinkHandlersCommand`), the
  other rooms' `data.xml` written at once. The tools link nothing: `agsbuild` alone builds what the files hold.
  The default name has one definition, in `GameObjectEvents`; no other code builds it.
- **No Direct3D 9 driver** (PLAN.md 5.17 step 4): Direct3D 11 is the default on Windows, then OpenGL, then
  Software; `D3D9` in an `acsetup.cfg`, on the command line or in a project is read as `D3D11` (C5, C6:
  `load_common_config`, the Editor's `GraphicsDriver` conversion, the tools' `MakeGfxDriverConfig`). Upstream's
  D3D9 commits are not taken (`docs/UPSTREAM.md`).
- Windows 7+ only; PSP is gone (`eOS_PSP` and the `"psp"` config name stay). Game data from 3.99 on, rooms
  from 4.0 on (`kGameVersion_LowSupported`, `kRoomVersion_LowSupport`; the `v363_objects` block and LZW
  backgrounds stay, 4.0 rooms use them); the editor opens 4.0+ projects only. **A project is
  built at the script API level v399 or higher** (`kLowestProjectScriptAPI`, `data_helpers.h`): `agsdefns.sh` has no
  gate on a lower level (upstream's has; a ported declaration loses such a gate), the Editor reads a lower level
  as v399, `agscc` and `agsbuild` refuse one. The engine still registers what a game compiled at a lower level
  imports (C1, C3; `script_api_drift.txt` lists those names).
- **Allegro is behind `Common/gfx`** (PLAN.md 5.5): only `gfx/bitmapdata.h` (`RGB`, `PALETTE`), `gfx/allegrobitmap.h`
  (`BITMAP`) and `gfx/blender.cpp` include its headers, and `gfx/allegrobitmap.cpp` its `winalleg.h` on Windows
  (the Editor draws to GDI through `BitmapHelper::DrawToGdi` and its three neighbors); no other file gets
  such an include. Text is read by `Utf8` (`util/utf8.h`;
  the `...Lenient` functions read as the script's strings, the parser and the text renderer always did, bad
  bytes included: C3), paths by `Path`; a blender is set through `gfx/blender.h`, the library started and the
  pixel formats set through `BitmapHelper` (`SetArgbPixelFormats` assigns constants on purpose). Upstream's
  `ustr*`, `ugetc`, `set_uformat` and `canonicalize_filename` calls have no counterpart here.
- CMake and the hand-written Windows solutions are the build systems (no Makefiles but `Plugins/agslua`'s and
  `Plugins/agspalrender`'s).
- The engine's layout and names are the fork's own: upstream's paths map to the fork's through
  `docs/refactor/moves-5.3.tsv` then `moves-4.4.tsv` (old `global_*.cpp` functions: `fold-5.3.tsv`), fields and types through
  `fields-5.1a.tsv` and `types-5.1a.tsv`; `port.py where <commit or range>` prints them as hints. A later
  rename or move of a field or type changes its line by hand.

## Where things are (fork)

`docs/context/repository.md` applies, with these differences:
`Editor/AGS.Editor.Core/Changes`, `Model` and `Mcp` with `Editor/AGS.Editor/Mcp` (the command stack, the paths
and rules, the MCP server), `Editor/AGS.Editor/Build/` (the editor's tool runners; no `DataFileWriter.cs`, no `ScriptCompiler.cpp` in
`AGS.Native`, `AGS.CScript.Compiler` is gone, `FastString` is in `Editor/AGS.Editor/Utils/`), `Tools/crmbuild`,
`ci/corpus/`, and `Script/` (`prepush.py`, `compare_objects.py`, `compare_builds.py`, `compare_projects.py`, `refactor_metrics.py`,
`tidy_fix.py`, `rename_fields.py`). Local helpers and build trees: the git-ignored `.compare/` and `.tidy/`.

**The engine's layout** (`Engine/README.md`, `Engine/game/README.md`): four rings, each including only itself
and the rings below: host (`util`, `debug`, `platform`, `device`, `gfx`, `media`, `resource`), script VM
(`script`), game (`game`), composition (`main`, `plugin`); Common is under all. `Script/check_layers.py` checks
includes against `Script/check_layers_baseline.txt` (it only shrinks) and fails on an `extern` in an engine
source file: a global is declared once, in its module's header. **A new script API function:** its logic in
the domain file under `Engine/game/` (declared in its header); one table row in
`Engine/game/script_api/<type>_api.cpp` (`ScMethod<&Type_Name>("Type::Name^2")` or `ScStatic<...>`; the wrapper
is generated from the signature by `Engine/script/script_binder.h`, a tag in the row where the script's
contract differs); its declaration in `agsdefns.sh` with it: `ScriptApiHeader.*` (`compiler_test`) compares the
header's imports with `Engine/test/data/script_exports.txt`, and a name registered and not declared, or declared and
not registered, fails unless `Engine/test/data/script_api_drift.txt` lists it under its reason (the list is exact:
a name that is fixed is taken out of it). **A property that only returns or assigns a data member of the script object, or tests or
sets one bit, has no function:** its row binds the member
(`ScMethod<&FieldGetter<Character, &Character::Z>>("Character::get_Z")`, `FieldSetter`, `FlagGetter`,
`FlagSetter`; a check, a clamp or a call after the write needs a function). `Script/bind_fields.py` converts
existing functions, only where the code stays identical. The script reads game state by offset
(`Engine/game/dynobj/script_game.cpp`).

**Contexts** (RUNTIME-SPLIT.md 2). A value that lives as long as the process (the configuration
`EngineConfig`, `ResPaths`, the drivers, the loop flags, and values no save holds such as `GameRestoredCount`)
is a member of `EngineServices` (`Engine/platform/base/engine_services.h`; `EngineServices::Current()`, local `services`). The
game's and the room's are members of `Game` (`Engine/game/game_context.h`, played from a `GameDef` it holds by
pointer; `Game::Current()`, local `Game &game`) and `Room` (`Engine/game/world/room_context.h`;
`Room::Current()`, local `Room &room`): `game.Characters`, `.Options`, `.Play` (upstream's `play`), `.Views`,
`room.Options` (`thisroom`), `room.State` (`croom`), `room.Objects` (`objs`). **A new value is a member of its
context, not a global**; the few globals that stay are listed in `Script/check_layers.py` (`EXTERN_ALLOWED`),
which fails on any other `extern` variable in an engine header. A function that uses a context once takes the
direct form (`Game::Current().ViewCount`); more than once, or in a loop, a local as its first statement; a
helper called per entity takes the contexts as its first parameters (`Game &`, `Room &`, `EngineServices &`).
No campaign against `Game::Current()`: convert a function when it is edited anyway. Context headers stay light
(RUNTIME-SPLIT.md 9): a member whose type needs a module header is a `std::vector` of a forward-declared type
or a reference.

**Definitions and live objects** (RUNTIME-SPLIT.md 2, 3). `XDef` is the record the game or room file holds
(Common), `XState` the fields that exist only during play, `X` the live class that derives from both (an alias
of `XDef` while it holds no more). The live list has the definition's name; the definition is read through
`game.Def()` or `room.Def()` (more than once, or in a loop: `const GameDef &game_def = game.Def();`).
**The engine writes no member of `GameDef` after load**: `Def()` is `const`; only `load_game_file`,
`preload_game_data`, `unload_game` and the tests call `Game::MutableDef()` (`CALL_RULES` in `check_layers.py`).

Definitions are in `Common/game/*_def.h`; upstream's names map through `types-5.1a.tsv` (`CharacterInfo` and
`CharacterExtras`: `CharacterDef` and `CharacterState`).

- **Fields have STYLE.md names** (`ch->NormalView`), the script's or the Editor's name in a trailing comment
  where it differs. Rename a field with `Script/rename_fields.py` as a `[rename]` commit of its own. A script
  switch with a negative name stays the script's `int`; the logic asks a positive predicate.
- **Starting a game:** `StartFromDefinitions` (`game_init.cpp`) makes the live copies; what runs before the
  game starts reads `game.Def()`. A starting value goes into a member's initializer or `StartGameValues`,
  never into `engine_init_game_settings`. **What a new game's entity gets at its start goes into
  `StartGame`**: a value given anywhere else is missing in an object a save left out.
- **More than one `Game`** (RUNTIME-SPLIT.md 8). A `Game` owns its `Room`, managed pool and dynamic sprites;
  everything a play-through changes is a member of `Game` or `Room`: **a module static with game state is a
  defect**, since a save is read into another `Game`. `CurrentGameScope` makes a game current *aside* (to
  start it, read a save into it, end it): code reached aside must not load a room, export to the script
  system, call a plugin or touch the driver (only `ExportGameEntities`, once, gives addresses to the script
  system). `Game::ExchangeContents` (`game_exchange.cpp`) makes a game aside the *running* one by swapping
  contents, so addresses that scripts, plugins and the driver hold stay valid.
  **A member added to `Game` is placed in `ExchangeContents`** (swapped, element by element, fixed up, or not
  exchanged with the reason) **and changed in its test** (`ChangeEveryGroup` and `ContentLines` of
  `GameEntities.ExchangedGamesHoldEachOthersContents`, which fails when a statement of the exchange is taken
  out): a `static_assert` on `sizeof(Game)` there fails the Windows x64 Release build until it is, and the
  number is updated. Nothing notices a field added to `OverlayState`, `LipSyncState` or `ScriptHandles`, which
  are exchanged field by field: the rule is all there is.
- **A restore** reads the save into a second `Game` aside and exchanges only after a successful read: **an
  error means the game goes on**, so a saved number the engine will index with is checked while the save is
  read (`CheckRestoredCursor`), not after the exchange. A value that `load_new_room` assigns and a save holds
  goes into `KeptAcrossRoomLoad` (`savegame.cpp`). A value no save holds is one of three kinds: the process's
  or the screen's is a member of `EngineServices`, never of `Game`; game state that a save should hold and does
  not yet is copied by `KeepAcrossRestore`; anything else has a new game's value after a restore. Code that runs a script and then goes on compares
  `GameRestoredCount` across the call. `ctest -R restore_flow` covers restore and restart (`RestartGame()`).
- **The save format** (RUNTIME-SPLIT.md 6a): one revision for the whole save (`SaveRevision`, `savegame.h`),
  blocks written from the field tables in `Engine/game/save/savegame_blocks.cpp`, names matched by the reader.
  **Adding a saved field** is adding its row, raising `kSaveRev_Current` by one and regenerating
  `Engine/test/data/save_schema.txt` (`SaveSchema.MatchesTheSnapshot` fails until then and prints the command);
  no reader code. A record type added to an entity goes into its `EntityRecords<...>`; a change of meaning
  under an unchanged name is a step in `UpgradeRestoredGame`. An index is the key, a script name a check.
  **A reader checks a saved count against the block's size before it sizes a list** (`CheckSavedCount`) and a
  saved slot or handle against a bound. A saved value outside a table goes through a small struct with one
  (`SavedGameValues`, `savegame_internal.h`); a layout change of a byte block is a branch on the revision in
  its reader. Before the revision goes up, a whole save of the outgoing one is written by the unchanged engine
  and kept **on the developer's machine, never in the repository** (`.compare/save-revisions/`). After a change to a save reader or the format also
  run the fuzz target (`prepush.py --only fuzz`).
- **A room's live entities** have definition fields that a room state keeps and a save holds, and fields the
  room file gives again at every load (`RebindDefinition`); what can be computed from saved fields is
  `Derived`, not saved. **A character's `Derived` field is computed in `Character::UpdateDerivedValues`**, which the
  update and a restore call in the running game (a game aside has no sprite sizes); its test fails for a row left
  out. Shared play fields of a character and a room object: `Engine/game/world/entity_state.h`.
  A custom property's play value is the live object's `PropertyOverrides`, the game file's the definition's
  `Properties`: a lookup takes both (`get_int_property(ch->Properties, ch->PropertyOverrides, ...)`).
- **Field tables** (RUNTIME-SPLIT.md 6; `Common/util/field_table.h`): **every data member of an `XDef`,
  `XState`, `GameState` and GUI record has a row** in its struct's table, in its source file
  (`kCharacterDefFields`); a field without a row does not build, so these structs stay aggregates. **An enum
  that is a field's type has a fixed underlying type** (`enum CursorRole : int`). A table's name and rows'
  names are part of the save format and stay when the C++ name changes. Roles: `Saved`, `FromDefinition`,
  `Derived`, `Transient`, `Opaque`. A member of a class type with private data is one row with a `FieldValue`
  specialization beside the table (an event table's is `game/script_event_fields.h`, for the tables that have one); a table's rows live in a source that every target using it links. A test
  that checks a save uses `DiffFields`/`AlterFields`, not field names.
  The GUI classes (`Common/gui`) keep their data in records as protected bases: the engine uses their
  accessors (setters mark the GUI for redraw), the save code and tests `Record<R>()`/`MutableRecord<R>()`.
  `RoomDef` and `GameDef` have no table yet.

## Verify before you report done

| When | What |
|---|---|
| while editing, once per batch | the one program the change needs, in a tree with `-DAGS_IPO=OFF` (`.compare/helpers/build_dev.py engine_full_test`, `.tidy/dev`), then its tests by name (`ctest --test-dir .tidy/dev -R <pattern>`); no build of every target, no `prepush.py`, no WSL (an agent of a parallel batch stops here) |
| a step is finished | `python Script/prepush.py --auto --quick` |
| after a failure is fixed | `python Script/prepush.py --rerun-failed` |
| before a push, or when a task's commits are reported done | `python Script/prepush.py --auto`, once; `sanitizers` only when asked or at the very end |

`prepush.py --auto` runs the stages the changed files need (`AUTO_RULES`) and lists changed files no stage
verifies (`--dry-run`, `--list`); without `--auto` every stage runs, which a repository-wide change needs.
`--quick` leaves out `libcxx`, `emscripten`, `linux` and `msbuild`, except
where nothing else builds the code (editor code keeps `msbuild`; a platform `#if` or a platform directory other
than `windows` keeps `emscripten`). On demand with `--only`: `sanitizers`, `coverage`, `fuzz`. `AGS_IPO` is ON
in every build that verifies or is given to users; nothing is measured in a tree with it off. A googletest
program's tests are registered with `ags_register_tests(<target>)`. CI confirms, it does not discover. Also:
the auto-test game; `compare_objects.py` for mechanical commits; `compare_builds.py` for tool or `agfreader`
changes; `compare_projects.py` for a change to the editor's project load, save or upgrade code, or to how
`AGS.Types` reads and writes a project (two editors run `AGSEditor.exe /resave` on copies of the same projects,
the reference being the build of the tag `pre-6.3`; the saved folders must be identical). A game run on the user's desktop passes `--windowed --background` and an absolute `--user-data-dir`.

CI: `verify.yml` (every push), `ci.yml` (`ags4draconian*`, PRs; `gh workflow run ci.yml -f full=true` for
every platform). Windows builds are x64 only. A local build may use a precompiled header (`CMake/PrecompiledHeaders.cmake`; never a game
header in it); what verifies disables it, so a missing `#include` it hides fails there. `-DAGS_WARNINGS_AS_ERRORS=ON`
makes a warning in an `ags_warning_free(<target>)` target an error. A sanitizer report in first-party code is fixed, not suppressed; one inside
third-party code goes into `ci/sanitizers/lsan.supp` or `ubsan.supp` with its stack and reason, as narrow as
possible.

**What has broken CI:**

- **MSVC-only verification** (8): GCC, Clang, libc++, GLES2, old glibc and old GCC (8, 11; template and
  `constexpr` code) reject what MSVC and GCC 13 accept (STYLE.md
  "Portability"). A change to code Windows does not compile (`platform/` other than `windows`, `*_posix.*`,
  non-Windows `#if` branches, GL code shared with GLES2), repo-wide edits included, needs the `emscripten` and
  `linux` stages; report what no local build compiled (macOS, iOS, Android, FreeBSD, the Debian 10 builder).
- **One build description only** (3): a new, moved or deleted `.cpp`, tests included, goes in `CMakeLists.txt`
  (the engine's: `Engine/CMakeLists.txt`) and the `Solutions/` `.vcxproj` + `.filters`, and a file the macOS
  build compiles also in `OSX/xcode/AGSKit` (`buildlists` checks). A new `.vcxproj` goes in the script's
  `PROJECTS` table; a new test target also needs a `Tests.App` project, `ci.yml` and `prepush.py` `TEST_RUNNERS`.
- **CI-only jobs changed blind** (3): the Linux builder image (Debian 10, GCC 8, glibc 2.28), Android, macOS,
  new workflows. Ask the user for a probe branch (a name outside `ags4draconian*`), then one full run.
- **Red run:** read every failed job, fix in one batch, push once.
