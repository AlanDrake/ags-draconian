# AGS Draconian refactor plan

A staged plan for making a codebase that grew from a 1990s DOS program consistent, testable and
easy to navigate, **without breaking the games built on it**. Style: [STYLE.md](STYLE.md). Starting
numbers: [BASELINE.md](BASELINE.md) (`python Script/refactor_metrics.py`). How finished tasks went
(dated status, measurements, bugs found on the way, the full definitions): [LOG.md](LOG.md).

## How to use this plan

Phases 0–2 come first, in order (safety net and tooling); phases 3–7 then overlap **module by
module** (`Engine/game/render/overlay.cpp` can be in phase 4 while the Editor is in phase 6). Phase 5 needs
3 and 4; 7.1 (the C++ build tools, D7) needs only phase 2, and 6.7d waits for it. Every task has a
**done when** line a machine can check. Each phase is useful on its own.

This fork is a testbed for **AI-assisted refactoring**: a task fits one session and is backed by an
automatic verifier (tests, the 1.2 contract snapshots, 1.6's object comparison, the metrics
script). A session reads `AGENTS.md`, "Next up" and the task's section (not this whole file),
STYLE.md. It ends a task by ticking the box, moving the task's definition and a dated status to
LOG.md, leaving a one-line result here, and updating "Next up". Commits and PRs name the task ID (`3.2`). Upstream's intent is in
`docs/context/` (on par with upstream PR #3185, AGS 4 only); the fork's plan against it is
`ALIGNMENT.md`; the evidence behind the editor split (6.0, 6.7c, U.6) is `EDITOR-SPLIT.md`; the design of the
engine's contexts, definitions and live objects (5.1, 5.1a, 5.8 to 5.12) is `RUNTIME-SPLIT.md`.

## Ground rules

1. **Hard fork.** Upstream is not merged wholesale; fixes are cherry-picked by hand and recorded in
   `docs/UPSTREAM.md`. That is what makes the reformat, renames and moves affordable.
2. **The compatibility contract is sacred** (below). Anything not on it may change.
3. **Safety net before surgery.** No structural change to a subsystem until phase 1 has given it
   tests that would catch a regression.
4. **One kind of change per commit** (STYLE.md "Commits"): format, rename, move, delete or
   behaviour. Mechanical commits are verified by object-code comparison (1.6).
5. **Ratchets, not big bangs.** CI enforces style; BASELINE.md metrics may only go down, or the PR
   says why.
6. **Boy-scout rule, with limits.** A fix may rename a function's locals and fix its comments in a
   *separate* preceding commit; the surroundings are not refactored in the same PR.
7. **Check upstream before designing.** Before adding structure or an API, read
   `docs/context/decisions.md` and `roadmap.md`, and use upstream's names and shape unless there is
   a stated reason not to (ALIGNMENT.md). Work meant for upstream is upstream style and C++11 from
   the start.
8. **Lessons go into the docs, not the chat:** `AGENTS.md`, `STYLE.md` or `docs/context/`, in the
   same session.

## Compatibility contract

Frozen unless a task explicitly versions it; each row gets a guard test in phase 1.

| # | Interface | Where it lives | Why it's frozen |
|---|---|---|---|
| C1 | Game data: `.ags`, `.crm`, sprite file + index, `.tra`, `.wfn`, **from 3.99 onward** (D1) | `Common/game/*`, `Common/gfx/sprite_file.*`, `Common/data/*` | Games built with 3.99/4.x editors must keep loading |
| C2 | Savegames written by **this fork's engine in its own format** (5.12), from revision 3 on (`kSaveRev_LowestSupported`: revisions 1 and 2, which only development builds of 2026-11-18 to 22 wrote, were dropped with the old format, the user, 2026-11-22). *Until 2026-11-22:* savegames written by 3.99+ engines; the user dropped them (D8) | `Engine/game/save/*` | Players' saves |
| C3 | Script ABI: exported API names and signatures, `game.*`/`system.*` field offsets, bytecode | `Register*API()` in `Engine/game/script_api/`, `Engine/game/dynobj/script_game.cpp` and friends, `Engine/script/scriptexecutor.cpp`, `Editor/AGS.Editor/Resources/agsdefns.sh` | Compiled scripts link by name and offset |
| C4 | Plugin API: `IAGSEngine` vtable order, `AGS_Engine*` exports | `Engine/plugin/agsplugin.h` | Binary plugins |
| C5 | Editor project format (`Game.agf`, `.user`, room sources) | `Editor/AGS.Types` | Existing projects. *The editor plugin API left this row on 2026-11-04:* a new editor is a big step and the plugin surface (`EditorContentPanel`, `MenuCommand`, `IGUIController`, `IRoomController`, `IAGSEditor`) follows the better design; plugins recompile against the new `AGS.Types` (6.0 step 2, EDITOR-SPLIT.md §3) |
| C6 | Engine command line and `acsetup.cfg` keys | `Engine/main/main.cpp`, `Engine/main/config.cpp` | Launchers, store builds, players' configs |

C3 is defined by offsets and names, **not** C++ layout: `GamePlayState` fields are read through the
offset switch in `CCScriptGame::ReadInt32`, so renaming or reordering them is safe while that table
stays correct.

*One exception to C3* (the user, 2026-11-17): **`RunAGSGame` is not supported.** The import stays registered,
so that a compiled game links; a call ends the game with a game error ("running another game file is not
supported by this engine"); `game.previous_game_data` keeps its offset as a plain script variable that the
engine never sets; a save made by another game file is refused (`kSvgErr_GameGuidMismatch`). It was the only
reason the loaded game file had a shorter life than the process, it was not tested, it refused to run under
the editor's debugger, and the value it passed to the next game was lost on the way (upstream `ags4` has the
same order of the assignment and the reset; read in the code, not run). `agsdefns.sh` is not edited (its text
is what an Editor compiles): its comment for the function should say "not supported" when the header is next
touched. A relaunch of the engine on the other game file would keep the feature without the in-process
reload: "Later", if a game wants it.

C2 is the fork's own save format (the user, 2026-11-22; D8). The saves of upstream's engines, of any version,
and of this fork before 5.12 are not loaded: the fork is mature enough not to need them. The legacy reader
that still loads them (the decision of 2026-11-15: a new format written, the old one read) is deleted by 5.12
step 5; until then it stays as it is, is not extended and gets no fix.

## Decisions

Recorded 2026-10-31.

| ID | Question | Decision | Consequences | Unblocks |
|---|---|---|---|---|
| D1 | Oldest game version loaded (C1) | **3.99 and later** (`kGameVersion_399`) | All 3.x upgrade paths can go; room versions need care (3.4). *2026-11-08:* the editor follows: the one `.crm` reader is Common's, so after 3.4-2 the editor opens and imports **AGS 4.0 projects and rooms only**; a 3.x project is upgraded with upstream's 4.0 editor first. Legacy importers are rebuilt, if wanted, after the planned phases (L.1), not kept through them | 3.4 |
| D2 | Platforms | **Windows, Linux, macOS, Android, Web, iOS.** PSP goes; FreeBSD stays for now (shares the POSIX code) | iOS has no CI, no Mac and no project file on `ags4`: ignored until the refactor is done (7.3, 2026-11-09) | 3.1, 7.3 |
| D3 | Legacy script compiler | **Removed**; `script2` is the only compiler | 3.3 | 3.3 |
| D4 | Editor UI | **Avalonia is the main candidate**; WinForms goes into maintenance. *2026-11-03:* upstream plans no cross-platform editor but welcomes the core split (#1092, #3177); a-riddle-fan's `ags-for-mac` (3.6.x, .NET 10 + Avalonia, `AGS.Native` replaced by a CMake C library) is studied before 6.7c. *2026-11-13:* the room layer tree (6.9) is the last WinForms UI change, done before 6.8 to avoid designing the room pane twice | Work goes into a UI-free core and replacing the C++/CLI bridge, which Avalonia can't use (phase 6) | 6.x |
| D5 | Native build system | **CMake**; MSBuild for the C# projects and the hand-written Windows solutions, which stay (re-decided 2026-11-07, 3.2c) | Makefiles go; the `Solutions/*.vcxproj` are checked against the CMake targets (3.2c) | 3.2 |
| D6 | Minimum Windows | **Windows 7+** | No `v141_xp`; `AGS.Native` targets `0x0601`; no newer APIs without a runtime check | 0.4, 3.1 |
| D7 | How games are built | **One implementation, in C++: the tools in `Tools/`** (`agsbuild` running `agf2dta`, `agscc`, `crmbuild`, `po2tra`, `agspak`, ...). The editor saves and runs `agsbuild` or single tools. The C# build code (`DataFileWriter.cs`, `DialogScriptConverter.cs`, script-header generation, translation writer, C# preprocessor) is deleted at parity. *Revised 2026-11-01 after maintainer review* (replaced a C# build core argued from commit counts) | Builds need only a C++ toolchain (Linux i386, FreeBSD, CI without the editor); the data writer sits next to the engine's reader. Cost: `Game.agf` has a C# and a C++ reader, so a new property needs both; 7.1g makes a missed one fail tests | 1.7, 3.3, 6.3, 6.7d, 7.1 |
| D8 | Saves of other engines (C2) | **Not loaded** (the user, 2026-11-22): the engine reads the fork's save format only | The legacy reader, its fixtures and its tests are deleted (5.12 step 5); the defects known in it close with it; a save with upstream's signature is refused with a message that says why. A later upstream save version is no concern | 5.12 step 5, 5.13 |
| D9 | A data-oriented redesign of the engine | **The entity layout stays; the per-element paths are what changes** (the user, 2026-11-22) | No structure of arrays for characters or objects: about 0.1% of a frame to gain (LOG.md "5.1a step 3", the layout benchmark), and scripts and plugins hold their addresses (C3, C4). Where one dispatch, type test or virtual call per element is paid: the script VM (5.15), the software renderer's pixel loops (5.5, after a profile), the save codec (5.12 step 6) | 5.15 |
| D10 | When performance is measured | **On the user's demand, at milestones** (the user, 2026-11-22): no benchmark target kept in step with every change, no ledger per step | One task that is run when asked (2.11). **The hot paths keep their check** (the user, 2026-11-22: they are critical): a change in the script VM, the pixel loops, `Common/util`, the sprite cache or the audio mixing compares the generated code or benchmarks, before and after, as STYLE.md "Performance" says. What is dropped is measuring everything at every commit: a change outside the hot paths says what it could cost and is not timed | 2.11 |

## Next up

Kept current as tasks land. Model and effort are recommendations for an AI session. Done: phases
0–2, 3.1, 3.3, 3.4-1, 3.4-2, 3.4-3, 3.4-4, 3.5, 3.7, 4.1, 5.1 steps 1 to 3 (2026-11-16), 5.1a steps 1 to 4a (2026-11-17), 5.8 step 1 (2026-11-15), 5.9 step 1 (2026-11-16), 5.11 (steps 1 and 2 2026-11-17, step 3 2026-11-18), 5.12 steps 1 (2026-11-18), 2 and 3 (2026-11-21), 4 and 5 (2026-11-22, with 5.9 step 5's `RoomState`), 6 (2026-11-22), 5.13 (step 1 2026-11-22, step 2 2026-11-23), 2.10a (2026-11-15), 2.10b item 2 (2026-11-16), 5.2, 5.3 (2026-11-14), 6.7a (2026-11-15), 6.7d,
6.9, 7.1 (but 7.1n) (LOG.md); 3.2 with 3.2c
(CI-confirmed 2026-11-08). The fork does not wait for upstream review (the user, 2026-11-09): a fork-only
move that would conflict with an open offer is preceded by a tag of the pre-move tree for `port.py`.

| # | Task | Why now | Model / effort |
|---|---|---|---|
| 2 | **5.1a step 5 parts 1, 2 and 2b: the run before a push.** Committed 2026-11-22 (`bcec2825f`..`a96059141`, not pushed; LOG.md "5.1a step 5 parts 1 and 2") after `prepush.py --auto --quick`: the GUI classes' data as records, the save's "GUI" block as records (revision 4; 5.12 has nothing left), the property values in each `XDef`. `prepush.py --auto` passed 2026-11-22 (with 5.13 step 1's work; `linux` after `74296f2bc`, a test constant that GCC did not link; LOG.md "5.13 step 1"). Left: the push of the 11 local commits (with 5.13 step 1's), then one CI run, when the user says | The commits are verified locally with every compiler `prepush.py` has; CI's builder image, macOS and Android have not seen them | the user |
| 2b | **5.14 a test that guards `ExchangeContents`.** 5.13 is done: step 1 and the restored character's numbers 2026-11-22 (five commits, not pushed), step 2, the fuzz target and what it found, 2026-11-23 (five commits, not pushed; `prepush.py --auto --quick` passed, the last 30-minute fuzz run had no finding; LOG.md "5.13 step 2"). Before the push: `prepush.py --auto` once (`libcxx` has not seen step 2). After a change to a save reader or to the save format: `prepush.py --only fuzz` | The exchange is the one place where a member left out goes unnoticed in a build that the `static_assert` does not cover | Opus 5.5, `high` |
| 2c | **0.8 the docs trimmed**: `AGENTS.md` back to rules, the open items below into a file of their own, the sizes this plan claims corrected | `AGENTS.md` is 40 KB in every session and this section is 160 lines; after rows 2 to 2b have written their part | Sonnet 5.5, `medium`; Fable 5.2 reviews what leaves `AGENTS.md` |
| 3 | **5.1a step 5 ends with row 2** (the user, 2026-11-22): part 3 is not built. The GUI classes stay in `Common/gui` with their records, `GameDef`'s lists hold them and the engine plays on copies, the hosts keep defining the link-time hooks. Moving the classes to the engine and drawing through functions over the records would add about 25 types and 600 to 1,000 lines for no function (an estimate; RUNTIME-SPLIT.md 2). Whether the hooks become one host interface is decided when 6.7c is written, which can also define them itself as `AGS.Native` does | The redesign of the engine closes here; next is 5.15 | none |
| 4 | **Steps of phase 5 for subagents, in any order:** 5.9 steps 2 to 4 (step 3, the script properties bound from the member, is a converter script and an object comparison); 5.10 (the logic a character and an object share: tests that pin each type first, each difference removed is a behaviour commit the user decides); 5.8 step 2 (the game file's missing writers into Common) | Each is specified in its section and independent of 5.11 and 5.12 | Sonnet 5.5 or Opus 5.5 subagents, in batches built once per batch; Fable 5.2 `high` supervises |
| 5 | **4.5 + 3.6 on what had no comment pass** (770 first-party files, ~280k lines): batch 8 done (2026-11-13, LOG.md: `game`, `gamestate`, `room`, `dialog`, `savegame`, `game_init`, `script`, `guimain`, `engine`); next, the untouched files most-churned first (a ranking by commits since 2024, the batch-6 stray-rename files among them), then the D3D/OpenGL drivers with the `emscripten` and `linux` stages, and the compiler (7,440-line parser: its own plan, by function groups). Brief `.compare/briefs/brief-45-fileset.md` (agents never run `prepush.py`; the supervisor runs it once on the combined branch) | The files have their final paths since 5.3 (map: `docs/refactor/moves-5.3.tsv`; the brief's file lists use the old ones), and a comment pass is cheaper before 5.1 and 5.2 step 2 edit them again | Sonnet 5.5, `medium`, parallel subagents; the parser plan Fable 5.1 |
| 6 | **Upstream, when convenient:** the PR of `ags4-41-fixes` (the 4.1 bugs of AGS 4 features; rebased and checked 2026-11-22, `docs/UPSTREAM.md`; the user opens it); U.8 (the 1.5b-2 fixes; `String(ptr, length)` separately if at all; 1.5b-4 leaks only if the user confirms); under review: U.3 (#3188, #3189; #3187 merged), U.4 (#3185), U.6 (#3192) | Real defects, small | Sonnet 5.5, `medium` (U.6: the user first) |

Decided with the review of 2026-11-22 (the user):
- **Now, by the user:** the 21 local commits of 5.11 and 5.12 steps 1 to 3 are pushed and one full CI run is
  started (no CI compiler has seen them: the builder image's GCC 8, macOS, Android); `docs/performance/` is
  committed.
- **The redesign of the engine closes with rows 2 to 3.** After them: 5.15 (the script VM decoded at load, the
  one step meant to make the engine faster than upstream's), then 5.4 to 5.7 and phase 6. No new redesign of
  the engine is opened before those.
- **No campaign against `Game::Current()`** (1,067 calls in 90 files, 84 functions that take `Game &`): a
  function takes its context as a parameter when it is edited for another reason (5.4, 5.10).
- **Performance is read on demand** (D10, 2.11), not at every commit; the check of a change on a hot path
  stays as it is.

Open items from finished tasks (details in LOG.md "Open items"):
- From the row of 5.1, 5.1a and 5.11 steps 1 and 2 (finished 2026-11-17; every step with its measurements is in
  LOG.md, "5.1 step 1" to "5.11 step 2"). For the user to decide: the upstream PRs for the defects upstream also
  has; `NoMultiLoopRepeat` (a `CHECKME`: retire the script variable?); the blocking rectangle's shape. Decided
  2026-11-17: the cost of step 4a's pointer (+0.25% instructions on ten hot sources with MSVC, +0.032% on the
  whole engine with GCC), `Game::MutableDef`, the names `PropertyOverrides`, `Transient`, `ScriptTimerSet`,
  `StartGameValues` and the local `game_def`, and the cost of 5.11 step 2's sprite lookup (0.5 ns on a file
  sprite's read, 1.1 ns on `IsSpriteLoaded`, MSVC). Compile time, in 2.10b's order: its item 1 (`tools_test`
  links `common`) any time; the batch builds are made in `.tidy/dev`, which has the local precompiled header
  (`.tidy/build` stays without it for clang-tidy and the rename tool); the header moves that the two trims
  proposed are small and each frees about 80 translation units. Left by 5.2 and 5.3: the host half of
  `asset_helper.h`; the signature fixes that 5.2 step 2's tags mark (each a behaviour change to decide). What
  only CI compiles: the Linux builder image's GCC 8 has seen the counted field tables only as a local syntax
  check (GCC 13 compiled 5.11 steps 2 and 3 on 2026-11-18, the `linux` stage).
- 5.11 step 3 (2026-11-18; the list is LOG.md "Open items"). Decided by the user: the six process values are
  members of `EngineServices`; every other leftover of the running game is a new game's value after a restore;
  the script data of a module that the save lacks stays the running game's (its pointers then hold handles of
  the replaced pool: open); `RestoredSaveInfo.RetryWithoutComponents` stays a refusal (never worked upstream
  either: a bug report candidate). Closed by 5.12 step 3: the game state that no save held, the four saved
  fields that the restore's room load overwrote, `Play.RandomSeed`, the saved cursor id used unchecked. Found
  and not fixed: two `SetGameOption` values that change nothing, the eleven readers of the static script
  objects that trust a saved index. Not covered by a test: the
  translation's values on a started game, audio, plugins, videos and an 8-bit game through a restart. Plugins
  are not told of a restart from the definition (no event in the plugin API).
- 5.12 step 3 (2026-11-21; the list is LOG.md "Open items"). Found and not fixed: an 8-bit game's palette
  background slots are replaced by the restore's room load (a script's `SetPalRGB` or `CyclePalette` on them is
  lost; no 8-bit fixture to test a fix); a restored room object whose saved view, loop, frame or sprite the
  patched game no longer has is read past a list in four places (the frame offset alone is guarded); the
  plugins' "enter room" event runs during a restore's room load; a disabled object keeps its last frame offset
  for `Object.GraphicPosition`. Not shown by a test: the entry edge and the background animation's wait across
  a restore (kept by the same six lines as the two that are tested). A renamed script name refuses the saves
  made before it (accepted with the decision: the engine cannot tell a rename from a reorder). Candidates for
  upstream, which has the same code: the camera's shader, the region event after a restore, the frame offset.
- 5.11 step 2 (2026-11-17; the list is LOG.md "Open items"): defects found and not fixed (the inventory items' sprite callback under the item's index, a text-window GUI registered with
  the plain GUI manager when the save's pool lacks it, the shader names never made unique, the engine's exit
  code 0 after an error, `AGSDeSerializer` ending the engine on an unknown type); not covered by a test: the
  audio and the plugins' data given back after a refused restore, videos, script shaders, an 8-bit game.
- 0.4: the CodeQL setting, `D3DCOMPILER_47` on Windows 7, the macOS 10.9 deployment target.
- 2.5, found by 5.1 step 1 (2026-11-15): no script or workflow checks `#pragma once`; nine headers lacked it and
  have it now (`9078a8c83`), the two `resource.h` files of Visual Studio's resource editor are left. A check in
  the `format` stage would make "enforced" true.
- 5.1's design (2026-11-15, RUNTIME-SPLIT.md 11): the three save defects are fixed, a test each (a character's
  animation volume lost on load, an animated overlay's wait counter not restored, `RoomStatus` reading the
  walk-area and walk-behind counts in the other order than it writes them; no existing save loads differently).
  Open, found on the way: `move_object` on an object that is already moving leaks its move list and leaves
  `Object.MotionPath` on the earlier path; `GetObjectIDAtRoom` tests against the scaled size; `RoomStatus::
  ReadFromSavegame` does not check its counts against the fixed arrays. Upstream `master` and `ags4` not
  checked for any of the six.
- 5.1 step 2 (2026-11-15): `ApplyBehaviorOptions` no longer uses its `GameSetupStruct &` parameter (its name is
  commented out; three callers pass `game`); `util/timer.cpp` is frame pacing that needs the host (five baseline
  lines) and belongs in the host ring; `Game_ChangeSpeechVox` and `ResourcePaths::VoiceAvail` keep two
  meanings of "voice available" (`EngineServices::VoiceAvail` is the one the game reads).
- 5.1 step 3 (2026-11-15), found on the way, none fixed (each is a behaviour change with its own test):
  `DialogOptions::RunKey` fills the parameters of the `dialog_options_text_input` callback and runs the key-press
  callback instead (`game/dialog/dialog.cpp`; the same in upstream `ags4` at `7c4967917`, `Engine/ac/dialog.cpp`
  line 1495), so the text-input callback never runs from there; `UpdateOverlayState` calls
  `ScreenOverlay::SetSpriteNum` for every animating overlay on every frame, which resets its image and marks it
  changed even when the frame is the same; `Game::LoadedDataVersion` (was `loaded_game_file_version`) is not
  `gamedataver` only because `--tell data` prints it after the pre-read, when it is still undefined; the private
  members of the old base sit in the middle of `GameDef` (kept so that the fold changed no offset) and
  `StaticAudioClipArray` was a global (`Game::Handles.AudioClips` since 5.11 step 2); `debug/debugger.h` brings its
  `DBG_*` macros to the includers of `engine_services.h`.
- 5.1a steps 2 to 4 (2026-11-16 and 17; the list is LOG.md "Open items"): six defects fixed in the fork that
  upstream `ags4` also has (candidates for a PR: the `SetAreaLightLevel` bound, `get_walkbehind_pixel`'s mask,
  `Object.DestinationX/Y`, a walkable area's `FaceDirectionRatio`, `ViewFrame.YOffset`, the GUI controls'
  property values kept by a restore); found and not fixed: a restore appends the saved parsed words (gone
  with 5.11 step 2, where a restore reads into a new game; the component-level test is still disabled),
  `OverlayCount` after restoring a save with overlays (fixed in 5.11 step 3), a room object's frame
  offsets after a restore (fixed in 5.12 step 3), the `Transient` fields a restore leaves from the game played
  before (settled in 5.11 step 3); a property
  map's entries are saved in the hash map's order; for the user: `NoMultiLoopRepeat` (`CHECKME`), the blocking
  rectangle's shape, the header moves the trims proposed.
- 1.4: the `agfreader` items are closed: a project without `<Settings>` is refused by `AGFReader::Open` and `ReadFields`
  refuses a missing element (2026-11-12, test `AGFReader.OpenReportsMissingSettings`); `StrUtil::Unescape`'s read past
  the end went with its rewrite in `28badf14b` (U.3). Left: the `ReadAllData` wrappers drop `ReadFields`' error, so an
  invalid value or an unknown element under `UnknownElements::Fail` goes unreported there.
- 1.2: the `DataUtil::GameSettings` scalars start at `Settings.cs`'s defaults (`1bfcbfbb6`, `GameFPS` 60 in
  `5edb9f059`); upstream `ags4` (#3187, merged 2026-11-12) has the wrong `EXPECT_FALSE(s.PixelPerfect)` (should be
  `EXPECT_TRUE`) in `AGFReaderBlocks.GameSettingsDefaults`: fixed by the `ags4` PR (`ags4-41-fixes`).
- The editor writes the last-opened room's colours into the game palette (2026-11-12, LOG.md 7.1f): `RoomsComponent.
  CopyGamePalette` copies the `PaletteEntry` references (a class), so `CopyToAGSBackgroundPalette` sets the game's
  Background slots, and a save puts them in `Game.agf`; an 8-bit game's `game28.dta` then depends on the room opened
  last (by the reference editor at build time too). Upstream `ags4` has the same line. Fixed in the fork only, for build
  parity (the user, 2026-11-12: low priority upstream, no effect on a real game): `PaletteEntry.Clone`, tests
  `PaletteEntryTests`. A project saved before the fix keeps the room colours it already has in its Background slots.
- 3.4-1: constants left behind (`GUI::DataVersion`, always-on behaviour switches, three dialog option
  offsets, `FindNearestWalkablePoint`'s old method).
- 3.4-2: the editor's project upgrade steps below the 3.99.99.01 floor, unreachable now and kept for L.1
  (`UpgradeGameCommonTask`, `ScriptsComponent`'s `SetRestartPoint()` step).
- 3.4-3: upstream's readers misread GUI saves 4000000-4000009 (no control refs; FIXME in `GUIMain::SkipSavestate`)
  and keep `dialog_options_zorder` for Game State 4000000-4000023; the floors could rise to 1765a7451's (2024-02).
- 3.4-4, a decision for the user: a script API level floor for 4.0 projects (the editor and `agscc` refuse levels
  below v399 or v400). It would free the gated registration, the four runtime switches and the `SCRIPT_API_v3xx` /
  `SCRIPT_COMPAT_v3xx` gates in `agsdefns.sh` (298 mentions below v399, 324 below v400); it costs a C3 change (C3 as frozen covers games compiled at those
  levels) and needs a clear error for an existing project or game that uses one. The way up for such a
  project: L.2.
- 3.5: `CCStaticObjectArray` and the `kScValStaticArray` branches of the script VM are unreachable (nothing makes such a
  value) but need a Release codegen comparison to go; `stream.h`'s big-endian branch does not compile
  (`ReadAndConvertArrayOfInt24`); the `DEBUG_SPRITECACHE` and `DEBUG_PATHFINDER` builds fail; `= delete` or keep for the
  unused copy/move members (`RoomData`, `OpenAlSource`, `SDLDecoder`, `Bitmap::operator=`); leftovers constant now
  (`RunEventInModules`' last parameter, the write-only `SPRCACHEFLAG_LOCKED` and `DebugManager::_freeGroupID`).
- **4.1's bugs by upstream branch** (checked 2026-11-12 by reading each function on `upstream/master` and
  `upstream/ags4`; details in LOG.md "4.1 + 4.5 + 3.6 per file"). A bug on both goes to `master` (upstream merges it up);
  one in an AGS 4 feature to `ags4`. The fork's commits use the fork's names: a port renames back. Upstream:
  `master`'s went in as #3212 (merged 2026-11-15, without the push button, which waits for a refactor of
  `checkcontrols()`); `ags4`'s are on `ags4-41-fixes`, rebased 2026-11-22, PR not opened (`docs/UPSTREAM.md`). Still
  open in the fork: lip-sync and the push button want a run in a game, and the reader gives
  `RunGameLoopsWhileDialogOptionsDisplayed` true for an absent element where `Settings.FromXml` gives false (no
  effect on 4.0 projects).
  - `master`, fixed in the fork: `is_pos_in_sprite` with a zero size (`df791c714`), `File.ReadRawChar` (`f04c500e3`),
    `DynamicSprite.Tint` / `Width`, `Height`, `ColorDepth` / `GetDrawingSurface` on a deleted sprite (`9ce810048`,
    `2b1389a2e`, `964ffb429`), `DisplayTopBar`'s time and font (`ea271ea5d`, `0becab61f`),
    `InventoryItem.CursorHotspotAlignment` (`a3e21a6e3`), older saves' `audio_speed` (the half of `8a25d5732` without
    the view anchor), the `FaceDown` turn (`63da172bd`, test `818449240`), a point above the room (`6e8d72c93`), voice
    lip-sync with a pack other than `speech.vox` (`405cb0086`: `init_voicepak` reloads the sync data, the bare clip name
    is compared; `4c07f1e11`: a named pack's `syncdata.dat` is under its folder), the dialogs' push button follows the mouse (`14c94fcc9`), 4-bit `BitmapData` pixels (`d90b789ab`),
    `GetDiskFreeSpaceMB`'s failed call (`96493c8ce`), `lzwcompress`'s little-endian store (`a0085f0fa`), the
    `DataUtil::GameSettings` defaults (the tools, part of #3187's code: `1bfcbfbb6`, `5edb9f059`); cosmetic: the
    `SetPixels` and `Overlay.Height` warning names (`599acd6fd`, `6b718c3d1`), `|`/`&` for `||`/`&&` (`6c237db78`,
    `c2c23c177`, `0fd70e037`'s `CSCIWaitMessage`, `a8ee0fa4b`), `ListBox_AddItem`'s dead check (`f21086076`).
  - `ags4`, fixed in the fork: `DrawingColor` after `Release()` (`1c83f49aa`; `master` guards it), the scanner's
    `IsHexDigit` (`b59fd4b94`), `SetScale` registered twice (`9846f97d4`, `ac3bc8730`), the pivot of older saves
    (`d228d1baa`), `Joystick.GetHat` (`4b1ce87fb`), `Overlay.Tint` on a removed overlay (`9d81c631c`),
    `UpdateOverlayState`'s assert (`578f83fb2`), the save prescan of views (`edadb75aa`), older saves' view anchor (the
    other half of `8a25d5732`), `Speech.SkipStyle`'s read-back with the gamepad/touch flags (`e036d4ade`), the tools'
    `WriteGlobalMessagesBlock` (`f161028ac`: not dead but harmful: the engine does not skip the block for 400_33+, so
    a `Game.agf` with any global message gave a game that did not start; the tools only, `ags4`'s editor no longer
    writes it).
  - Fork only, all fixed: the editor's palette leak and `agfreader` without `<Settings>` (2026-11-12, below), Ctrl+D's
    "trnsp" and the Opacity range checks (`603365067`, `c81711ba6`, `e903548c7`).
- Bugs found by the comment pass (task 3; LOG.md "Batch 8"), open in the fork, all on upstream `master` and `ags4` too
  (so for a `master` PR after #3212; the user decides): the viewport/camera renumbering in
  `DeleteRoomViewport`/`DeleteRoomCamera` (`[index]` for `[i]`), `Game.SetAudioTypeVolume`'s unchecked `change_type`
  (out-of-bounds read), the dialog options' text-input key running the key-press handler instead of
  `dialog_options_text_input`, `get_room_bg_surface` never finding background 0, `MakeSaveGameDir`'s empty "remapped
  to" path; smaller ones listed there.
- Sprite placement (2026-11-12, LOG.md "Sprite placement and the Direct3D 9 half-pixel offset"), in long-term
  testing by the user: the software renderer's scaling, hit tests on the truncated scaled size, truncated frame
  offsets, and a camera stretch by integer maths (exact agreement of all renderers at any zoom) are left. Characters
  and room objects use their own origin rule since 2026-11-13 (`Common::SpriteOriginRule`; an unflipped even-width
  one stands a pixel right of earlier versions). The auto-test's expectations are in `ags-test-games` tag
  `draconian-auto-test-3`, which must be pushed with the engine commits. The D3D9 fix is prepared for upstream
  (`docs/UPSTREAM.md`, `ags4-d3d9-halfpixel`).
- 6.9 (LOG.md), both on `upstream/ags4` too: every loaded room's hotspots and regions subscribe to
  `InteractionSchema.Instance.Changed` and are never detached; `IRoomController.GetAreaMaskPixel` checks
  `x > mask.Width`/`y > mask.Height` (should be `>=`; one mask column past the edge reads the next row, on the last
  row past the array) and copies the whole mask for each pixel.
- Scripts in a git worktree: `refactor_metrics.py`, `prepush.py`'s `linux` and `msbuild` stages fail there.
- Stale: `Tools/test/directory_test.cpp`'s googletest comment; `FetchGoogleTest.cmake`'s pin for GCC < 5.

Ignored until the refactor is done: the iOS port (7.3, 2026-11-09).

---

## Phase 0: Fork foundation

- [x] **0.1 Tag the fork point** `fork-point` at `4cd88beba`; the README says hard fork.
- [x] **0.2 Cherry-pick ledger** `docs/UPSTREAM.md`, process in CONTRIBUTING.md.
- [x] **0.3 Decisions D1–D6** recorded above.
- [x] **0.4 Toolchain floor:** C++17, CMake 3.16+, `v143`, Windows 7 defines (2026-11-01).
- [x] **0.5 Repository hygiene:** `.gitignore` for local artefacts, `.gitattributes`.
- [x] **0.6 Agent context docs:** `AGENTS.md` and `docs/context/` (≤3k tokens per file, every claim
  dated and sourced). `docs/context/` is kept on par with upstream PR #3185 but covers `ags4`
  only (AGS 3 removed 2026-11-04); fork-only knowledge goes into `AGENTS.md` and `ALIGNMENT.md`. *Refresh:* `roadmap.md` at each upstream milestone
  change, `decisions.md` when a maintainer settles something (`docs/context/README.md`).
- [x] **0.7 Status logs to LOG.md** (2026-11-03: 28.6k → 18.0k tokens; 2026-11-04, finished-task
  definitions and long statuses moved).
- [ ] **0.8 The docs trimmed again** (the review of 2026-11-22). Sizes then: `AGENTS.md` 40 KB, read by every
  session; this file 121 KB (`AGENTS.md` says "~10k tokens"), "Next up" with its open items 160 lines;
  `LOG.md` 350 KB; `RUNTIME-SPLIT.md` 110 KB. Not before the sessions on 5.12 have written their part.
  - `AGENTS.md` keeps the rules a session must follow ("a member added to `Game` is placed in
    `ExchangeContents`", "adding a saved field is adding its row...") and the map of where things are; the
    account of how the save format, a restore and a restart work moves to `RUNTIME-SPLIT.md`, with a pointer.
    It also takes the decisions of 2026-11-22: D8 to D10, the length of a function (STYLE.md).
  - The open items leave "Next up" for `docs/refactor/OPEN.md`, one line each, sorted: for the user to
    decide, to fix (with the task that takes it), candidate for upstream, not covered by a test. An item
    that a later task closed is deleted, not struck.
  - The sizes this file and `AGENTS.md` claim are corrected.

  *Done when:* `AGENTS.md` is under 20 KB and "Next up" under 40 lines; no rule was lost (the reviewer reads
  the diff of `AGENTS.md` rule by rule).

## Phase 1: Safety net

- [x] **1.1 Own the auto-test game:** fork `ags-test-games` with tests for fork-only features
  (2026-11-01; since 1.7 built from source).
- [x] **1.2 Contract guard tests**, one per contract row C1–C5 (2026-11-04; LOG.md). Left: sending
  `ags4-save-roundtrip` (#2814) upstream (#3147's tests went into #3187).
- [x] **1.3 Engine unit tests** (2026-11-05): 12 → 162 engine test cases, seven engine bugs fixed
  (LOG.md).
- [x] **1.4 Game corpus regression:** `ci/corpus/run.py` builds a private game and runs every room
  (2026-11-02). Game paths come from arguments or a git-ignored file under `.compare/`, never the
  repo; the script works on a copy.
- [x] **1.5 Coverage, sanitizers and warnings** (2026-11-06; LOG.md): `Common/` warning-free
  (`ags_warning_free`), sanitizer and coverage jobs on demand (`analysis.yml`, `prepush.py --only`).
  Open: 87 narrowing conversions (MSVC), the other directories' warnings.
- [x] **1.6 Mechanical-change verifier** `Script/compare_objects.py` (2026-11-01; STYLE.md "Commits").
- [x] **1.7 Auto-test game built in CI from source** by the tools of the same run (2026-11-02, with 7.1j).

## Phase 2: Mechanical normalisation

Configs: `/.clang-format`, `/.clang-tidy`, `/.editorconfig`, `DisableFormat` stubs in third-party
folders.

- [x] **2.1 CI format gate** (now whole files, `format.yml`).
- [x] **2.2 One-time reformat**, module by module, hashes in `.git-blame-ignore-revs` (2026-11-01).
- [x] **2.3 Mechanical modernisation:** `nullptr`, `override`, `<cmath>`-style headers, `using`,
  redundant `void` (2026-11-01).
- [x] **2.4 clang-tidy gate** (2026-11-05, confirmed on CI): `Script/tidy_diff.py` runs the root
  `.clang-tidy` on changed lines in `verify.yml` and as `prepush.py` stage `tidy`; it flags case styles,
  function size and new variables or parameters with a watchlist name (`chaa`).
- [x] **2.5 `#pragma once`, no `using namespace` in headers** (2026-11-01).
- [x] **2.6 Self-contained headers (`header_check`), sorted includes** (2026-11-02).
- [x] **2.7 Line endings renormalised** (2026-11-01).
- [x] **2.8 CI shape and the pre-push check** (2026-11-04): `verify.yml`, `ci.yml`, `Script/prepush.py`.
- [ ] **2.9 CI and pre-push time.** 2.9a–c done 2026-11-07 (ccache, light runs, `prepush.py
  --auto`; LOG.md). **2.9d** done 2026-11-08, landed 2026-11-09 (LOG.md): every Windows build
  is x64 (editor, engine, tools, installer), no x86 build is left where an x64 one exists, the Linux i386
  packages stay in full runs; the plugin DLLs are x64 with nothing to ship (the user, 2026-11-09). Open:
  upstream's workflows failing on the port
  branches; the laptop for the WSL stages. LTO stays in the verification builds (the user, 2026-11-07),
  and so does the auto-test game in the Windows CMake job (the user, 2026-11-09).
  *Done when:* CI confirms a push that changes a few files in under 10 minutes. The first push measured
  12 min 15 s on a fast runner, the usual one gives about 13 (LOG.md 2.9, 2026-11-09); with LTO and the
  game where they are, the 10 minutes need another saving or a new target.
  **2.9f** the time of the work itself (2026-11-22; LOG.md "2.9f"): `prepush.py` runs its
  checks first and stops on a failure there, `--quick` leaves the second compilers for the run before a push,
  `--rerun-failed`, the `msbuild` stage builds the solutions that the paths need; the CMake option `AGS_IPO`
  (ON) lets the tree of the work link without whole-program optimisation (one file and its test program: 115 s
  to 4 s); `ags_register_tests` asks a test program for its tests when `ctest` runs, where `gtest_add_tests`
  searched the sources at every configure (108 s to 3.4 s). The verification builds keep LTO
  (2.9e). Open, the user's to decide: the same option for `prepush.py`'s own `build` tree, whose links are
  most of its 225 s median.
- [ ] **2.10 Compile time as a metric, then the cost per file** (2026-11-15, RUNTIME-SPLIT.md 9). A first
  reading of the ninja log of a full MSVC MinSizeRel build: a file of `Engine/game` costs about 2.4 s plus
  1.3 ms per line (no precompiled header, no unity build), so the 46 small files of `script_api/` take 122 s of
  the directory's 446 s.
  a. **Done 2026-11-15.** `Script/refactor_metrics.py` reads a ninja log and reports the total
     compile time and the median per first-party file; both go into BASELINE.md (MSVC and GCC), and each batch
     of phase 5 reports them before and after. Before 5.1 step 2. Result: all 558 first-party objects take
     1676 to 1731 s with MSVC and 1585 to 1604 s with GCC (median 2.6 to 2.7 s and 2.4 s per object); the
     run-to-run spread is 1 to 3%, 4% on the MSVC median (BASELINE.md "compile time", LOG.md 2.10a).
  b. Lower the fixed cost: a precompiled header for the engine targets, unity builds where
     `compare_objects.py` does not need one object per file (it compares per file, so not in its build).
     Measured both ways; the user decides. The fixed cost is about 2.4 s of a file's 2.7 s (2.10a), so first
     a trace of what it is made of (`-ftime-trace`, `/d1reportTime`): standard and SDL headers argue for a
     precompiled header (stable content only: std, SDL, gtest for the tests; one CI job built with
     `CMAKE_DISABLE_PRECOMPILE_HEADERS=ON` so missing includes still fail; phase 5's readings taken without
     it), game headers for the `game.h` design of 5.1 step 3. Unity builds only for `script_api/`, after
     phase 5 and against the precompiled header's result. Not pursued (the user, 2026-11-15): C++20 modules
     (the Debian 10 image's GCC 8, the hand-written projects, include-based tools and ports), ThinLTO (Clang
     only and already CMake's choice there; the slow links are MSVC `/GL` and GCC, which runs `-flto=auto`
     on 11+), a precompiled header for the vendored libraries (almost all C, built once, ccache).
     **The order, from what 5.1 step 3 measured** (2026-11-16; BASELINE.md "After 5.1 step 3": the step cost
     2.4% of the build, median per object +5%, which the user accepts; the front end alone parses the
     standard headers in 0.38 s, `game_def.h` or `game_state.h` in about 1.0 s, the three contexts in 1.18 s,
     of a context user's 3.7 s median):
     1. *Any time, small* (Sonnet 5.5, `medium`): `tools_test` stops compiling Common sources of its own and
        links the `common` library (`main_game_file.cpp` alone is 6 s of the 40 s step 3 added; count the
        others). The `buildlists` stage and `Tests.App` follow. Done when the object count and the total drop
        and `tools_test` passes.
     2. *Before the long series of 5.1a (steps 2 to 4), or beside 5.1a step 1 in a worktree: it touches CMake
        files only* (Opus 5.5, `high`): the precompiled header, **stable content only**: the standard headers,
        SDL, Allegro, and the `Common/util` and `platform` basics that every file includes (the trace chooses:
        `/d1reportTime`, `-ftime-trace`), gtest for the test targets. Not the game headers: they change in
        every step of phase 5 and would rebuild everything. CMake targets only (`target_precompile_headers`);
        the hand-written solutions stay as they are. Guards: one CI job and `prepush.py`'s `headers` stage
        build without it (`CMAKE_DISABLE_PRECOMPILE_HEADERS=ON`), so a missing include still fails;
        `compare_objects.py` and the BASELINE.md readings of phase 5 are taken without it, as before; GCC 8
        (the Debian 10 image), Emscripten and the libc++ check must accept it or be excluded, said which.
        Judged by two clean builds each way on an idle machine (the user's go, nothing else running): the total
        and the median against "After 5.1 step 3", and an incremental build after a change to
        `game_context.h`, which is what a phase 5 batch pays. The user decides on the numbers.
        **Done 2026-11-16, kept local** (the user, who took the readings of a busy machine as good enough:
        none was taken on an idle one; Sonnet 5.5 in a worktree, checked by the supervisor; LOG.md "2.10b
        item 2", BASELINE.md "With the precompiled header"): `CMake/PrecompiledHeaders.cmake`,
        `ags_precompile_headers(<target> [ENGINE] [GTEST])`, one header per target for `common`, `engine`,
        `libtools`, `compiler` and the five test targets (nine, 27 s to build, 540 MB). Content, chosen from
        the include counts of 551 objects and the parse times: 19 standard headers, `platform.h`, `types.h`,
        `util/string.h`, `debug/assert.h`; for the engine five more standard headers and glm (0.29 s, half
        its files); gtest (0.86 s) for the tests. Not Allegro (0.04 s) nor SDL (a seventh of the engine's
        files), which would also carry their macros to files that do not include them. *Local* means: it is
        on only for MSVC, and GCC 11+ or Clang on Linux, without a compiler launcher; `compare_objects.py`,
        `prepush.py`, `linux_jobs.sh`, `verify.yml` and `analysis.yml` pass
        `-DCMAKE_DISABLE_PRECOMPILE_HEADERS=ON`, and the `ci.yml` jobs with ccache get none (MSVC's cannot
        be cached, GCC's needs ccache settings nobody tested). So no CI job builds with it: the batch
        builds do, in a directory of their own (`.tidy/dev`), since clang-tidy cannot read the compile
        database of an MSVC build that uses it and `.tidy/build` stays without for `tidy_fix.py`.
        Indicative, on a busy machine: first-party compile time 1,708.6 to 1,410.5 s (-17%), the median per
        object 2.69 to 2.08 s, the rebuild after a change to `game_context.h` 44 to 49 s down to 28 to
        37 s. Found: `ags_snowrain` calls `floor` and `sin` unqualified on floats and took the float
        overloads once `<cmath>` came with the header, so the built-in plugins' sources are left out of it;
        with that, the disassembly of all 558 objects matches the build without (names of statics and a
        gtest path string apart). GCC 13 with it: builds as Release with warnings as errors, 1,218 tests
        pass. Not run: Clang with libc++, the Visual Studio generator.
     3. *With each step of 5.1a, not as a task of its own:* the two big headers lose what they no longer
        need when their structs are split (`game_def.h` still includes `main_game_file.h`, with its own TODO,
        and through it `guimain.h` and `cc_script.h`; `game_state.h` still includes `roomstruct.h` and
        `graphicsdriver.h`, which the room fields and the viewports needed), and the game headers are looked
        at again for the precompiled header once 5.1a has settled them.
     4. *After phase 5:* the unity build of `script_api/` (46 files, about 125 s), against the precompiled
        header's result.
     **Decided against, for compile time** (2026-11-16): holding `Game`'s parts (`Play`, `Viewports`) through
     reference members to keep `game_state.h` out of the context header. At best it gives back the 26 s that
     step 3 added (1.5% of the build), for one more pointer load at every use, and item 2 removes more than
     that for every file. The cost of step 3 is concentrated: 42 of the 95 context users did not see both big
     headers before and now do; a file that already saw both pays 0.08 s.

  *Done when:* the two numbers are in BASELINE.md and in `refactor_metrics.py`; (b) is decided with its
  measurements.
- [ ] **2.11 Runtime readings, on the user's demand** (D10; the user, 2026-11-22: not at every step, at the
  milestones the user names). Never started by a session on its own, and run alone on the machine. What a
  reading holds, each part asked for or left out by the user:
  - *End to end:* an instruction count of the auto-test game on the software renderer, GCC Release
    (proposed: callgrind in the WSL distro, not tried yet), against a fixed reference (the fork point or a
    tag the user names), so that the sum of the steps is seen and not each step against the one before.
  - *The paths no step timed:* a save, a restore, a restart and a game's start on the fixture game and the
    corpus game; the memory of a running game (`RoomState` went from 7 KB to 30 KB, a `Game` is 75 KB and a
    save or a restore holds two). L.4 is read here.
  - *The micro-benchmarks that exist,* run again: the VM loop, the sprite cache, the object update pass.
    They are local today (`.compare/helpers`: `perf`, `511s2`, `layout`, `512`); the first reading moves
    them into one `engine_bench` target, built on demand and by no CI job.
  - The result is a dated section of BASELINE.md, "runtime", with what was accepted since the reading
    before it (2026-11-22, from LOG.md: about +0.03% of the engine's instructions each for 5.1 step 2 and
    5.1a step 4a with GCC, 0.5 ns on a file sprite's read, 0.25 ms on a save).

  *Done when:* never, as a task; a reading is done when its section is in BASELINE.md.

## Phase 3: Dead code removal

Delete first, restructure after. Each removal is a `[delete]` commit verified by the test suite and
the corpus run (1.4).

- [x] **3.1 Dead platforms** (2026-11-04): PSP port, plugin PSP builds and branches,
  `AGS_PLATFORM_OS_PSP` (0 refs), pre-Windows 7 checks in the Editor, engine and installer; the
  script enum value and config name stay (LOG.md).
- [x] **3.2 Duplicate build systems** (D5; 3.2c confirmed by CI 2026-11-08). 3.2a/b done 2026-11-05: the Makefiles are gone, CMake
  builds the engine, tools, plugins and `debian/` (LOG.md; `Plugins/agslua/Makefile*` stays until the
  user decides).
  **3.2c, re-decided 2026-11-07** (LOG.md): the hand-written `Solutions/*.vcxproj` stay, so the two build
  descriptions must not drift: (1) a script compares every `.vcxproj`'s source list with its CMake
  target, with a short checked-in list of deliberate differences, run by `prepush.py` and CI; (2)
  `AGS.Native` stops linking `Compiler_md.lib` and `AGS.Editor.Full.sln` stops building `Compiler.Lib`
  (unused since 6.7d-12). SDL2 stays dynamically linked in the release builds.
  *Done when:* a source file in one build description and not the other fails `prepush.py` and CI;
  the editor builds without `Compiler.Lib`.
  *Status (2026-11-07, LOG.md):* done locally: `Script/check_build_lists.py` (26 `.vcxproj`, 15 deliberate
  differences, no drift), the `buildlists` stage, the step in CI's Windows build job; the editor builds
  without `Compiler.Lib`, build parity holds. CI (2026-11-08): both steps green, "26 .vcxproj match their
  CMake targets (15 deliberate differences)".
- [x] **3.3 Legacy compiler** (D3; 2026-11-07): one compiler, one preprocessor (C++), no
  `AGS.CScript.Compiler`; `FastString` lives in `Editor/AGS.Editor/Utils/` (LOG.md).
- [ ] **3.4 Legacy data-version paths** (D1). The largest deletion; one commit per step:
  1. **Game files.** Done 2026-11-07 (LOG.md): games older than 3.99 get a clean error;
     `legacy version checks` 62 → 0.
  2. **Room files.** Done 2026-11-08 (LOG.md): `kRoomVersion_LowSupport = kRoomVersion_400`, a 3.6.3
     `.crm` gets "Required format version: 36315, supported 4000000 - 4000034"; the 3.x branches and
     enum values are gone (`ReadExt_363_Objects` and LZW backgrounds stay: 4.0 rooms use them); the
     editor refuses projects older than 3.99.99.01 ("open and save it with the AGS 4.0 editor first")
     and says which `.crm` files it imports; `UpgradeGameRoomsOpenFormatTask` is gone. Pre-4.0 room
     version checks 3 → 0; ctest 1166 of 1166, the auto-test game 2414 of 2414.
  3. **Savegames.** Done 2026-11-08 (LOG.md): `kSvgVersion_LowestSupported = kSvgVersion_400` (no save that
     loaded is lost: older ones failed the Game State floor already), five component floors raised to what the first
     4.0 format wrote; the pre-4.0 branches and 66 enum values are gone; pre-4.0 save version checks 82 → 10 (the
     rest are 3.6-numbered versions 4.0 engines wrote); ctest 1169 of 1169, the auto-test game 2414 of 2414.
  4. **Script API.** Done 2026-11-08 (LOG.md): the API level is a project setting (v321 to v400_33 in a 4.0
     project), so the level gate and the four runtime switches stay; four wrappers nothing registered are gone
     (`_Old` among them), the snapshot is unchanged, a test pins the gate; ctest 1170 of 1170, auto-test 2414 of 2414.
  5. Savegame-only dead fields (`gscript_timer`, `replay_hotkey_unused`, ...) go **only at the next
     savegame format bump** (C2).

  *Done when:* `legacy version checks` = 0, the C1/C2 fixture tests pass, a 3.6 game fails with
  a clean "game too old" error, a 3.6 project and a 3.6 `.crm` get the editor's clean message, and a
  4.0 `.crm` still imports.
- [x] **3.5 Unused functions** (2026-11-08): confirmed by gc-sections links (GCC, MSVC, AGS.Native) and deleted:
  283 production functions (Engine 80, Common 189, Tools 7, Compiler 6, editor native 1) and 10 test helpers;
  `dead-code candidates` 151 → 0, the 8 documented exceptions in `DEAD_CODE_EXCEPTIONS` (LOG.md).
- [ ] **3.6 Comment debris.** Delete commented-out code (83 lines, mostly `Compiler/test`). Triage 735
  `TODO` / 332 `FIXME` / 80 `CHECKME`: resolve, reclassify per STYLE.md, or delete; per directory,
  with phase 4.
  *Done when:* no `CHECKME`/`HACK` in a cleaned directory and every `FIXME` names its wrong case.
- [x] **3.7 Obsolete API stubs** (2026-11-09): `wgt2allg.*` folded into `BitmapHelper::BlitAllegroBitmap`; the
  stubs of the five built-in plugins dropped (272 → 198 lines), those of the closed-source and defunct plugins
  (Steam, Galaxy, Wadjet, shell, URL, joystick) kept with their reasons in the file (LOG.md).

## Phase 4: Names and comments

File by file, most-churned first. Each file gets a `[rename]` commit verified by 1.6, then
optionally a `[comments]` commit.

- [x] **4.1 Parameter and local names** (2026-11-12; LOG.md "4.1 + 4.5 + 3.6 per file"). The `refactor_metrics.py` watchlist to zero (4,855 today:
  `chaa` 652, `eres` 445, `chi` 368, `objj` 335, `sds` 226, `tqs` 224, `guio` 220, `butt` 187, `chin`
  126, `char1` 98, `chap` 88, `scam` 82, `texx` 68, ...). One name per concept: `ch`
  (`CharacterInfo*`), `obj` (`ScriptObject*`; `room_obj` for a `RoomObject` beside it), `gui` (`GUIMain*`), `btn` (`GUIButton*`), `dst`
  (destination bitmaps), `err` (error results). IDE or clang-based renaming, never search-and-replace.
  *Done when:* cryptic names = 0, except the globals of 5.1.
  *Result:* 909 names, all of them the 5.1 globals; 7 batches, each file set in LOG.md with the naming conventions
  it set (`eval_result` and `qualifiers` in the compiler).
- [ ] **4.2 Function names.** Engine free functions: `snake_case` 949, `PascalCase` 1,094,
  `Type_Method` 3,119 (script API). Rename snake_case to PascalCase as phase 5 restructures their
  files, not before (many will be deleted or become methods).
- [ ] **4.3 Legacy struct fields** (`GamePlayState`, `GameSetupStruct`, `CharacterInfo`, `RoomStatus`:
  `usedmode`, `disabled_user_interface`, `messagetime`) to the STYLE.md form, per struct. Safe under
  C3 (offsets); keep the script-facing name in a trailing comment when it differs. Done with 5.1a, per struct
  (its point 3). *Started 2026-11-15:* `audio_speed` → `AudioSpeed` in `RoomObject` and `CharacterExtras`
  (`632e3fec5`), ahead of the rest because the tidy gate asked for it on a changed line; a legacy field whose
  declaration line a commit changes gets its STYLE.md name in that commit or a `[rename]` beside it.
  *2026-11-16:* `CharacterDef` and `CharacterState` done (78 fields, 5.1a step 1) with
  `Script/rename_fields.py`, the tool for the structs to come (STYLE.md "Commits"); the room's structs
  (5.1a step 2). *2026-11-17:* the plain entities' definitions and `GameDef` (5.1a step 3), `GameState`
  (step 4): every struct the task names is done. Left: the GUI's structs (5.1a step 5), the constants a
  style pass would rename (`GameState::LEGACY_*`, `GameDef::MAX_OPTIONS`...).
- [ ] **4.4 File names** to `snake_case` after their main class (`gamesetupstruct.cpp` →
  `game_setup_struct.cpp`), as `[move]` commits together with 5.3 so files move once. *Part done 2026-11-14:* 5.3
  renamed 154 of its 278 moved files (`docs/refactor/moves-5.3.tsv`). Left: files in place that keep a glued name,
  for instance `Common/gui/guibutton.cpp`, `Common/util/textstreamreader.cpp`, `Common/data/assetmanager.cpp`,
  `Engine/script/scriptexecutor.cpp`, `Engine/gfx/gfxdriverbase.cpp`, `Engine/media/audio/audioplayer.cpp`,
  `Engine/platform/base/agsplatformdriver.cpp`, `Tools/agsbuild/taskmanager.cpp`: at least 65 files by a scan for
  names of ten or more lowercase letters with no underscore (shorter ones, such as `guibutton`, are missed).
- [ ] **4.5 Comments.** For each file of 4.1: remove history notes and author tags, fix comments
  describing old behaviour (DOS, palettes in 32-bit paths, removed functions, old versions), add a
  header comment to every public function. Each top-level directory gets a `README.md`: purpose,
  entry points, what must not depend on it. *Part done 2026-11-14:* `Engine/README.md` (the rings, entry points,
  one line per directory) and `Engine/game/README.md` (the subfolders, where new code goes, the rules for script
  bindings) carry the engine; the other top-level directories stay open.

## Phase 5: Structure

Each task is a series of small PRs.

- [ ] **5.1 Collect the globals.** 704 `extern` declarations in `Engine/`, 596 inline in `.cpp` files.
  Most shared: `game` (67 files), `thisroom` (31), `spriteset` (31), `gfxDriver` (28),
  `displayed_room` (20), `views` (18), `croom` (18), `playerchar` (17), `palette` (15), `platform`
  (13), `scsystem` (10), `objs` (10).
  1. [x] Every global declared once, in its module's header; `extern` in `.cpp` → 0. *Done 2026-11-15*
     (LOG.md "5.1 step 1"): 552 `extern` lines out of 107 source files (533 without the tests) by
     `Script/collect_externs.py`, 86 `extern` and 49 function declarations added to 26 headers by hand, each
     defining file includes its declaration. `Script/check_layers.py` now fails on an `extern` in an engine
     source file. Proved with `compare_objects.py` (MSVC `/O1`: no function changed) and a GCC object comparison
     (`-Os`: one libstdc++ function inlined differently; `-O3` with LTO: 33 of 14,530 functions of `ags`, none
     on a hot path); the first comparison caught `TRUE` turning into -1 in the Direct3D drivers through a new
     include, fixed. The layering baseline went from 128 to 143: the 15 dependencies on a higher ring that the
     `extern` lines hid.

  The design for steps 2 to 4, 5.1a and 5.8 to 5.12 is `RUNTIME-SPLIT.md` (2026-11-15, reviewed with the user).
  Globals are placed by when they die: `GameDef`
  (the loaded game file, never written after load), `Game` (one play-through: everything a save holds), `Room`
  (the loaded room, owned by `Game`), `EngineServices` (the process). `GameDef` replaces this plan's earlier
  `GameData`: one suffix for every definition, and the Tools already have `DataUtil::GameData`. Each context has
  one accessor that returns the current instance through a pointer, so a test or a restore can make another
  instance current: `Game::Current()`, `GameDef::Current()`, `Room::Current()`, `EngineServices::Current()`. A
  function that uses one more than once takes a local reference at its top (`Game &game = Game::Current();`),
  which step 4 turns into the parameter.

  2. [x] **`EngineServices`**: the graphics driver, platform, asset manager, sprite cache, the engine config
     (`usetup`, its class renamed `EngineConfig`), `ResPaths`, the loop flags (`want_exit`, `abort_engine`,
     `switched_away`, `game_update_suspend`, `proper_exit`), the `main.cpp` flags the game ring reads. It lives
     in the host ring and names the higher rings' types by forward declaration only, so every ring can include
     it; `EngineConfig` moves down from `main/` with it. `scriptExecutor` moves down to the `script` ring, the
     crash counters `eip_guinum` and `eip_guiobj` to `debug`. The palette is game state (a savestate holds it)
     and stays with `Game`: the three graphics drivers stop reading the global and are given the palette when
     it changes. The fields of `GamePlayState` that outlive a restore (`voice_avail`, `separate_music_lib`,
     `enable_antialiasing`, the text language) come here; those that describe the loaded game's packs and
     translation are reset by `RunAGSGame`. No name in it is in dispute, so it goes first. The pointer load of
     the accessor is measured on the draw loops before the first batch lands (STYLE.md "Performance").
     *Done when:* the layering baseline is 110 or less: 143 less the 21 includes of `main/game_setup.h` and 12
     of the 15 that step 1 exposed (`debug/debug.cpp` keeps its three until step 3: it reads the game's options
     and the room number, which are game state); these globals are reached only through
     `EngineServices::Current()`.
     *Done 2026-11-15* (LOG.md "5.1 step 2"; `b8ac51d20`..`59b5d7092`): `platform/base/engine_services.h`, a struct with
     the config (`EngineConfig`, by value), `ResPaths`, the engine version, the platform and graphics drivers,
     the asset manager, the loop flags, the two script-log flags, and the voice, music-pack and text-language
     values that were in `GamePlayState`; 656 uses of 14 globals converted by `Script/use_context.py` (148
     direct, 508 through a `services` local in 113 functions), which step 3 runs again for `Game` and `Room`.
     `scriptExecutor` is a global of the script ring, the crash marks are in `debug`, the drivers are given a
     pointer to the palette once (`IGraphicsDriver::SetIndexedPalette`). The layering baseline is 94 (143
     before). **Not done as written: the sprite cache stays a global** until step 3: it is built on a reference
     to `game.SpriteInfos` and `draw.cpp`'s texture cache binds to it during static initialization. The two
     base-ring files that read the loop flags (`util/timer.cpp`, `debug/debug.cpp`) include the host's
     `engine_services.h`: two new baseline lines, beside the ones they had for the platform driver. Measured
     (MSVC `/O2` objects before and after): `draw.cpp` +1.0% instructions, `screen.cpp` +1.3%, the per-object
     draw functions byte-identical, the instance pointer loaded once per function that has the local; two loops
     reloaded it per iteration (the GUI loop of `draw_gui_and_overlays`, `ShakeScreen`'s condition), about 0.2 ns
     each by a micro-benchmark, and were given the services from outside the loop (the user, 2026-11-15).
  3. **`GameDef`, `Game` and `Room`.** `GameSetupStruct` and its base become `GameDef`, with `views`,
     `dialog`, the GUI lists and the compiled scripts as loaded (a `[rename]`; `AGS.Native` compiles the
     struct, so with the `msbuild` stage). The member `GameInfo` (the game's descriptive texts, also the
     script type of that name) keeps its name: it is why the suffix is `Def` (5.1a). The globals of one
     play-through become members of `Game`, a batch per domain
     (`world`, `ui`, `dialog`, `audio`, `render`, the script heap: managed pool, script global data, handle
     arrays); `thisroom`, `croom`, `objs` and the room-loaded globals become `Room`; the room fields of
     `GamePlayState` go to `Room` and `RoomState`, its viewports and cameras to `Game` (RUNTIME-SPLIT.md 5).
     `game/game.h` is included by about 335 files and must not become the header that includes every entity:
     the mechanism is chosen here and judged by 2.10's numbers. Left by step 2: the sprite cache
     (`spriteset`, 165 uses) goes to `EngineServices` once the sprite table has its owner (the loaded
     `SpriteInfos` in `GameDef`, the live ones, which the cache resizes for dynamic sprites, in `Game`), and
     the texture cache of `draw.cpp` stops binding to it during static initialization.
     *Done when:* no `extern` of mutable state is left in an `Engine/` header but the contexts and a list of
     exceptions kept in `Script/check_layers.py` (constants, stateless managers); the median compile time per
     file is not higher than before the step.
     *Status 2026-11-16* (LOG.md "5.1 step 3"; `26a9122bb`..`0501021fe`, 20 commits, pushed with CI green):
     **the text above is done; the compile-time criterion is not met (the median per object is 5% higher,
     which the user accepts).** The Linux, Emscripten and MSBuild stages passed on the last six commits
     (`ec0098a2a`) the same day.
     `GameSetupStruct` and its base are `GameDef` (`Common/game/game_def.h`); `class Game : public GameDef`
     (`game/game_context.h`) and `class Room : public RoomStruct` (`game/world/room_context.h`) hold the game's
     and the room's globals, `EngineServices` the rest of the process-wide ones and the sprite cache
     (`Sprites`; `SpriteCache` takes its table and callbacks after construction); about 6,300 uses of 150
     globals converted by `Script/use_context.py`, which gained the contexts `game` and `room`, incremental
     runs and the rule that a use inside a loop takes the local; about 45 helpers of the draw and update paths
     take the context from their caller (the first use of step 4's rule). `extern` lines in engine headers:
     190 to 41 variables, each in `EXTERN_ALLOWED` of `Script/check_layers.py` with its reason (the check
     fails on any other and on a stale entry); the layering baseline 94 to 92. Where the design was decided
     here: `Game` derives from `GameDef` as a transitional shape, so each use was converted once and
     `GameDef::Current()` comes with the first kept definition (5.1a step 1, 5.11); the contexts have light
     headers of their own, chosen from a probe (RUNTIME-SPLIT.md 9). Added 2026-11-16: the room fields of
     `GamePlayState` are members of `Room` (all of them: none is kept per room, so none went to the room
     state), its viewports and cameras are `Game::Viewports` (`GameViewports`), and `GameDef` holds `Views`,
     `Dialogs`, the GUI lists and the compiled scripts, read into directly (the compiled scripts are now kept
     until the game is unloaded, about 1.6 MB for the auto-test game). The auto-test game: 2414 of 2414 on the
     four renderers. **Compile time** (BASELINE.md "After 5.1 step 3", MSVC on an idle machine): total +2.4%,
     median per object 2.59 to 2.72 s (+5.1%); the 95 engine sources that include a context header cost
     0.27 s more each. Accepted by the user (2026-11-16, "not too bad"); what lowers compile time from here
     is 2.10b, in its order (a precompiled header of stable content first; not reference members in `Game`).
     **Not verified:** the `linux`, `emscripten` and `msbuild` stages on the tidy fixes and on the three
     batches of 2026-11-16 (the full run before them passed all but `helpers` and `tidy`; `format`,
     `helpers`, `layers` and `tidy` ran on the final tree, one tidy finding, fixed); GCC compile time and the
     GCC Release comparison of the linked engine; sanitizers.
  4. New and refactored functions take their context as a parameter; phase 1 fixtures construct the
     contexts, which makes engine code unit-testable.

  *Done when:* `extern decls in Engine .cpp files` = 0 and the top 12 globals are reached only
  through the accessors.
- [ ] **5.1a Definitions apart from live objects** (the user, 2026-11-09; redesigned 2026-11-15,
  RUNTIME-SPLIT.md 2 and 3). Nearly every field the game file holds is also changed during play and saved (37 of
  `CharacterInfo`'s 40), so the split is not by field: the **definition** is kept as loaded and never written,
  and the **live object** is built from it. Three words, confirmed by the user:

  | Word | What | Lives in | Example |
  |---|---|---|---|
  | `XDef` | the definition: the record the game or room file holds; a plain struct that reads and writes itself in that file; no save code, no engine include | `Common/game`, linked by tools and engine | `CharacterDef`, `RoomObjectDef` (today `CharacterInfo`, `RoomObjectInfo`) |
  | `XState` | the fields that exist only during play; a plain struct | `Engine` | `CharacterState` (today's `CharacterExtras` and the play-only fields of `CharacterInfo`) |
  | `X` | the live object: `class Character : public CharacterDef, public CharacterState`, plus behaviour | `Engine` | `Character`, `RoomObject` |

  Fields are declared once, in a struct, never twice. The stem is the Editor's class name; room entities carry
  the `Room` prefix; the project side keeps `AGF::X` and `DataUtil::XData`. `Def` and not `Info`: `GameInfo` is
  already the script type and the member that hold the game's descriptive texts (C3), and `Info` means facts
  about a thing elsewhere too (`SpriteInfo`, `PluginInfo`, which keep the suffix); `CharacterInfo`,
  `InventoryItemInfo`, `RoomObjectInfo` and `FontInfo` are renamed. The full name table is RUNTIME-SPLIT.md 3.

  1. **`Character`**: one live list in `Game` replaces `game.chars` + `charextra` (171 uses); the `Character_*`
     functions take `Character *`; `GameDef`'s characters are not written after load. First an alias
     (`using Character = CharacterInfo`) and the signatures, a `[rename]` that `compare_objects.py` proves, then
     the class; `CharacterInfo` becomes `CharacterDef` once the engine no longer names it (about 25 uses in
     Common and 5 in the Tools are left by then). Both structs have a member `flags` with different meanings (the `CHF_` bits and the
     `kCharf_` turning bits): the second is renamed before the two become bases of one class.
     *Done 2026-11-16* (`f47b8ccb4`..`7347023cb`, 17 commits, not pushed; LOG.md "5.1a step 1";
     RUNTIME-SPLIT.md 2 "What 5.1a step 1 built"): `CharacterDef` (`Common/game/character_def.h`; it lost the thirteen play-only fields
     the game file already skipped and gained blend mode, graphic anchor and graphic offset, read into a side
     struct before), `CharacterState` and `class Character` (`Engine/game/world/character.h`), one list
     `Game::Characters` that hides `GameDef::Characters` (the definitions, read through `game.Def()`); no
     `chex`; the 78 fields under their STYLE.md names (point 6) by `Script/rename_fields.py`; the character
     header out of `game_state.h` (104 to 34 of 451 translation units see it). The three mechanical batches
     are proved by `compare_objects.py`, the two others by the auto-test game (2414 of 2414, four renderers)
     and a function-by-function comparison of the Release code (no per-character function grew but one, by an
     instruction). `GameDef::Current()` was not needed yet and is not there. Compile time (BASELINE.md "After
     5.1a step 1", MSVC, idle machine): total +0.3%, median per object +0.3%, inside the noise of the
     readings (1.7% and 3.0% between two of one side).
  2. **`RoomObject` and the room entities**, `RoomStatus` → `RoomState`, `RoomData` → `RoomDef`, `RoomObjectInfo` → `RoomObjectDef`
     (`RoomStruct`, its subclass with the Allegro bitmaps, is the bitmap half of the live `Room` and merges
     into it once `AGS.Native` no longer compiles it, 6.7e): region light and tint, walk-area scaling and the
     face ratio leave `thisroom` for the live objects; masks and backgrounds the script draws on are working
     copies in `Room`. Unlike the character, today's `RoomObject` repeats its record's fields under other names
     and types (`x`/`X` as `int`/`int32_t`, `num`/`Sprite` as `uint16_t`/`int32_t`, `baseline`/`Baseline` as
     `int16_t`/`int32_t`, four `blocking_` fields against a `Rect`): deriving from `RoomObjectInfo` removes the
     copies, and each type difference is a behaviour commit with a test. A field group that `Character` already
     has with the same meaning is declared once here, as a shared struct (RUNTIME-SPLIT.md 7: graphic
     properties, view animation, movement, blocking rectangle, frame sound); the logic stays per type until
     5.10.
     *For a later review (the user, 2026-11-16):* the blocking rectangle's shape. The object keeps the
     definition's `Rect BlockingRect` (a rectangle is one value; its four `blocking_` copies go), the
     character keeps its four fields (`BlockingX`, `BlockingY`, `BlockingWidth`, `BlockingHeight`) until the
     review. To weigh then: one shape for both types; Common's `Rect` stores left, top, right and bottom with
     inclusive edges, while the room file, the game file, the saves and the script properties have x, y,
     width and height, where a size below 1 means "from the sprite"; an x/y/width/height value type would
     be a third way.
     *Built and committed 2026-11-16, not pushed* (LOG.md "5.1a step 2"; RUNTIME-SPLIT.md 2
     "What 5.1a step 2 built"): `RoomDef` and the five entity definitions, `RoomState` with the live
     `RoomObject`, `RoomHotspot`, `RoomRegion`, `RoomWalkableArea`, `RoomWalkBehind`, the live lists of `Room`
     hiding the definition's, `BindRoomState` and `RebindDefinition` for the two lifetimes (kept by the room
     state, or given again by the room file), four shared parts in `entity_state.h` (the blocking rectangle
     and the frame offsets are not among them), the fields renamed, the tables written with the new role
     `FromDefinition` (5.9 step 5; `RoomDef` and `RoomState` themselves have none yet), the headers trimmed.
     Five defects fixed on the way, one a behaviour change the user decided (a walkable area's
     `FaceDirectionRatio` is kept). `prepush.py` passes on the finished tree. *Closed 2026-11-17:* the
     auto-test game (2414 of 2414, four renderers), the compile-time reading (total +1.2%, median -0.6%),
     and the order of `RoomObject`'s members, measured and left as it is (LOG.md "5.1a step 3": a full room's
     update is 0.3 to 0.45% of a game loop, and a hot-fields-first order moves it by a microsecond).
  3. **The plain entities**: inventory item, cursor, audio clip, audio type, view, dialog, the options and
     palette, and the sprite infos. Each gets a live copy in `Game`; none has a `State` struct. The audio clip
     never changes but scripts hold a handle to it and the engine writes its id, so it has a live object too.
     The sprite cache is constructed on a reference to `game.SpriteInfos` and writes it (dynamic sprites,
     `SPF_SURFACEACQUIRED`): the live table is `Game::SpriteInfos`, a copy the cache is pointed at, and the
     loaded one stays in `GameDef` (the user, 2026-11-16; an earlier text gave the live table to the cache,
     which would put more game state into a process-wide service: 5.11 goes the other way).
     The fix-ups the engine applies to the loaded data today (`OPT_GLOBALTALKANIMSPD`, the cursors' views in
     `engine_init_game_settings`) move into the loader or onto the live copies. After this step
     `GameDef::Current()` returns a `const GameDef &`.
     *Done 2026-11-17* (`b635a47d7`, `449e40175`..`35c6d5a8f`, not pushed; LOG.md "5.1a step 3";
     RUNTIME-SPLIT.md 2 "What 5.1a step 3 built"): the ten definitions (`InventoryItemDef`, `ViewDef`,
     `DialogDef`...) with their field names and counted tables; the live lists, options and values in `Game`,
     built by `StartFromDefinitions` and hiding the definition's by name; `Game::SpriteInfos` as the sprite
     cache's table; the fix-ups in the loader. With the members `const` in a scratch build the engine
     compiles: it writes nothing of `GameDef` after load but the GUI lists. `GameDef::Current()` was still
     not needed (`Game::Def()` is `const`). The live types were aliases of their definitions, and three
     became classes in step 4.
  4. **What is left of `GamePlayState`**: the per-object property lists go to the live objects; the rest is the
     game's own state and is renamed `GameState`, the blocking-loop base class of that name renamed in the same
     commit.
     *Done 2026-11-17* (`532891144`..`0eda178d5`, not pushed; LOG.md "5.1a step 4"; RUNTIME-SPLIT.md 2 "What
     5.1a step 4 built"): `PropertyOverrides` of the live character, inventory item, dialog and audio clip
     (`InventoryItem`, `Dialog`, `AudioClip` are classes of a definition and a state struct now); `GameState`
     and `GameLoopState`; the state's 143 fields renamed, an aggregate with a counted table of 154 rows and a
     save test from it; a fifth field role, `Transient`. The GUI's two property lists stay in `GameState`
     until step 5. Three script switches with negative names stay the script's `int` behind positive
     predicates (the user, 2026-11-17). One defect fixed (a restore kept the GUI controls' property values
     set after the save), three recorded.
  4a. **The definition is no longer the game's base** (added 2026-11-17 after a review of steps 3 and 4: a
     second `Game`, 5.11, cannot share a base, and "the engine does not write the definition" was a scratch
     build to repeat). The seven GUI lists get live copies of the same classes; `Game` holds its `GameDef` by
     pointer (`explicit Game(GameDef &)`, a `const` `Def()`, `MutableDef()` for the loader and `unload_game`,
     guarded by `Script/check_layers.py`); the reads of the definition through a `Game` are spelled
     `game.Def().X` or through a local `game_def`.
     *Done 2026-11-17* (`8d4e8e58e`..`74325a2eb`; LOG.md "5.1a step 4a"; RUNTIME-SPLIT.md 2
     "What 5.1a step 4a built"): the batches `guilive` and `defref`, with `timers` (the script timers of
     `GameState` as a class, `ScriptTimerSet`), `roles` (5.9: lists of structs by element, the roles said by
     what a restore gives), `namemap` (the renamed fields and types as `docs/refactor/fields-5.1a.tsv` and
     `types-5.1a.tsv`) and `noragame` (`RunAGSGame` an unsupported stub, the user's decision, C3 above).
     369 reads converted; MSVC `/O2` on ten hot sources +0.25% instructions, no loop reloads the pointer.
  5. **GUI**: the data of `GUIMain` and the controls as plain records (`GUIDef`, `GUIButtonDef`, one struct
     per level of the hierarchy), the drawing as functions over the records with an interface for sprites and
     fonts in place of the hooks each host implements (`draw_gui_sprite`, `wouttext_outline`), the live classes
     in the engine. The editor's C library draws previews with the same functions (6.7c). After 6.7a. Until
     this step the definition list and the live list hold the same class (the live lists exist since step 4a),
     which is enough for 5.11. The GUI's two play-value property lists leave `GameState` here.
     *Parts 1, 2 and 2b built 2026-11-22, not committed* (LOG.md "5.1a step 5 parts 1 and 2"; RUNTIME-SPLIT.md 2
     "The design of 5.1a step 5"): the classes' data as nineteen records with tables, protected bases, the
     accessors kept (the user); the save's "GUI" block as records (revision 4, which closes 5.12 and 5.8's GUI
     part); the play values of the properties on the live objects, the game file's as `Properties` of each
     definition record, for every entity (the user). **The step ends there** (the user, 2026-11-22): the rest of
     this definition (whole definitions in `GameDef`, the classes in `Engine/game/ui`, the drawing as functions
     with a host interface) is not built, because it adds types and code without a function; the classes stay in
     `Common/gui`, and the hooks' fate is 6.7c's to decide.
  6. 4.3 (struct field names) is done here, per struct, so each field is renamed once, in its final struct.
     Variables: a live object is `ch`/`obj`/`gui`, a definition `def` (STYLE.md "Reserved names").

  The script API sees the same handles (C3); plugins get the same opaque `AGSCharacter *` with a stable
  address (C4). Saves made before the split load through the legacy reader (5.8 step 1, 5.12).
  *When:* after 5.1 step 3 and 5.8 step 1; 5.9 starts after step 1.
  *Guard:* a CMake target that compiles `Common/game` with no `Engine/` on the include path, the save
  round-trip tests and the `compat_restore` fixtures, the auto-test game. *Compile time* (2.10b item 3): a
  step that splits a struct takes out of `game_def.h`, `game_state.h` and the context headers the includes
  the struct no longer needs, holds a new member of a context by the light-header rule (RUNTIME-SPLIT.md 9),
  and reports the total and the median against BASELINE.md "After 5.1 step 3", read on an idle machine.
  *Done when:* `Game` does not derive from `GameDef`, the engine reads the definition through the `const`
  `Game::Def()` and writes it only in the loader and `unload_game` (`Game::MutableDef()`, checked by
  `check_layers.py`), and nothing casts it away (met 2026-11-17, step 4a; `GameDef::Current()` was never
  needed); `charextra` is gone (met, step 1); no `Common` struct has a field the engine writes during play (open:
  the GUI classes, step 5, whose live copies are still Common's classes; `RoomStruct`'s bitmaps, 6.7e); and
  `agf2dta`/`crmbuild` link no Engine object.
- [x] **5.2 Script bindings apart from logic.** 1,598 hand-written `Sc_*` wrappers from 147 `API_*`
  macros (`script_api.h`), which sat interleaved with the logic.
  1. [x] **Each file's `Sc_*` block and `Register*API` in `Engine/game/script_api/<type>_api.cpp`** (2026-11-14,
     LOG.md "5.2 step 1 and 5.3"): 44 files split, 1,547 functions moved byte for byte by
     `Script/split_bindings.py` (`--repo`, so it can be replayed on an upstream tree), proved by
     `compare_objects.py`'s move verdict and `ScriptExports.*`. Left: `script/runtimescriptvalue.h` still
     includes `script_api.h`, so nearly every engine file gets it (`HEADER_RULES` in `check_layers.py` lets
     only `script/` and `game/script_api/` include it directly).
  2. [x] **The macros replaced by a C++17 template binder** (2026-11-14, LOG.md "5.2 step 2"):
     `Engine/script/script_binder.h` generates each wrapper from the function's signature, a row is
     `ScMethod<&Character_AddInventory>("Character::AddInventory^2")`; 1,644 of 1,645 rows converted by
     `Script/convert_bindings.py`, each generated wrapper proved identical to the macro wrapper it replaced by
     `Script/compare_bindings.py` (1,600 of 1,600 pairs, MSVC objects). `script_api.h` went from 840 to 81 lines
     and is no longer included by `runtimescriptvalue.h`. 69 rows carry a tag that keeps a contract differing
     from the signature; each is a candidate for a signature fix (listed in LOG.md).

  *Done* (2026-11-14), with two things kept on purpose: `Sc_System_Log` is hand-written (it formats without
  translating, which no row form does), and `script_api.h` keeps `ScriptSprintf` and the two macros of the plugins'
  C-variadic functions (contract C4).
- [x] **5.3 Reorganise `Engine/ac/`** (2026-11-14; LOG.md "5.2 step 1 and 5.3"; the full definition is there).
  `Engine/ac/` and `Engine/gui/` are gone and `Common/ac/` holds `def_version.h` alone: 278 files moved by
  `docs/refactor/moves-5.3.tsv` (154 renamed to `snake_case`; also the path table for ports), the thirteen `global_*` file pairs folded into
  their domain files (`docs/refactor/fold-5.3.tsv`). `Engine/` is four rings, checked by `Script/check_layers.py`
  (prepush stage `layers`, `verify.yml`; the ring table is in its docstring): host (`util`, `debug`, `platform`,
  `device`, `gfx`, `media`, `resource`), the script VM (`script`), the game module (`game`) and composition
  (`main`, `plugin`). `Engine/game/` has `world`, `navigation`, `dialog`, `ui`, `render`, `audio`, `video`,
  `input`, `save`, `lib`, `dynobj` and `script_api` beside its root files. `Engine/README.md` and
  `Engine/game/README.md` describe the layout. Tag `pre-5.3` is the last tree with the old paths.
  Left open from it:
  - `Common/ac/def_version.h` stays: CI and the packaging scripts of every platform name it (the user, 2026-11-14:
    it stays; phase 7 may move it when the packaging scripts are reworked).
  - The layering baseline, `Script/check_layers_baseline.txt`, 129 includes (128 since 5.2 step 2; 143 since 5.1
    step 1, which made 15 hidden ones visible; 94 since 5.1 step 2), only shrinks. 5.1 step 2 took
    out the ones that carried `usetup` (`main/game_setup.h`, 21); the rest (`main/game_run.h` 22,
    `plugin/plugin_engine.h` 12, the `debug` and `util` files) is for later tasks. Two small follow-ups: split `runtime_defines.h` and `asset_helper.h` into their host and game parts, and cut
    `script/script_api.h` from `script/runtimescriptvalue.h` (the cut is done, 5.2 step 2; the host's part of
    `runtime_defines.h` is `platform/base/engine_defines.h` since 5.1 step 2, and no host file includes
    `runtime_defines.h` any more; `asset_helper.h` is open: `media/audio/sound.h` and `media/video/flic_player.cpp`).
  - Per-folder READMEs (4.5) are two files for the engine, as above.
- [ ] **5.4 Flatten the deepest functions** (was "Split the longest functions"; the user, 2026-11-22: a
  function's length is not debt, and a function is not split into helpers called once; STYLE.md "Functions and
  control flow"), tests first. The work is in place: early returns, a comment per section, a scoped block for
  one section's locals; a piece is extracted only when it is reused, needs its own test or ends state shared
  across a long stretch. The first-party functions nested 6 levels or deeper (`refactor_metrics.py`,
  2026-11-22):
  - `display_speech` (548 lines, nesting 8; `Engine/game/world/character.cpp`): 365 lines without a section,
    97 lines at five levels or deeper, twelve locals alive from top to bottom.
  - `draw_gui_and_overlays` (153, nesting 6), `UpdateCharacterAnimating` (113, nesting 6).
  - `TaskManager::RunReadyTasks` and `UpdateTaskState` (`Tools/agsbuild/taskmanager.cpp`; 93 and 80, nesting 6
    and 7), `bmp_read_RLE4_compressed_image` (`Common/gfx/image_bmp.cpp`; 78, nesting 7).
  - The two in `Plugins/agspalrender` (`Raycast_Render`, `DrawStars`, nesting 8) wait for 7.2, which decides
    whether the plugin stays.

  Left as they are: `ScriptExecutor::Run` (1,143 lines, a flat switch with one case per opcode; no handlers
  per opcode family, which would be a risk on the hottest path for no gain in reading), `load_new_room` (397,
  nesting 5), `DialogOptionsState::Begin` and `Run`, and the legacy save readers (5.12).

  *Done when:* nesting ≥ 6 in first-party code outside `Plugins/`: 6 → 0. The count of long functions is
  printed by the metrics script as information and is no target.
- [ ] **5.5 Confine Allegro** (`libsrc/allegro`, ≈15k lines of C, needed only as pixel buffer and
  blitter). `Common/gfx/allegrobitmap.*` and `Common/gfx/blender.*` become the only includers of
  `allegro.h` (38 today); then decide on an own `Bitmap` backend. Guarded by 1.3's
  `bitmapdata_test`, `paletteop_test` and software-renderer screenshots.
  *With it* (D9; the user, 2026-11-22): the software renderer's blended pixel paths call Allegro's blender
  through a function pointer per pixel (`Common/gfx/allegrobitmap.cpp`, the single-pixel path read; the blit
  and sprite loops not yet). Profile the auto-test game and the corpus game on the software renderer first;
  loops per span replace the per-pixel call only where the profile shows the cost.
  *Done when:* `allegro.h includes` ≤ 3 (42 on 2026-11-22: it went up from 38).
- [ ] **5.6 Error handling.** The 179 `quit("...")` calls in subsystems become `HError` returns
  propagated to the main loop, starting with file and asset loading.
- [ ] **5.7 C leftovers.** Fixed `char[N]` buffers (123) and `sprintf`/`strcpy`/`strcat` (63) → `String`;
  `new[]`/`delete[]` (76) and `malloc`/`free` (51) → containers or smart pointers, except at
  commented C API boundaries (plugin API, SDL, OpenAL).
- [ ] **5.8 Each format described once, in its layer** (2026-11-15, RUNTIME-SPLIT.md 4). A component describes
  itself in the formats that live with it: the game file through the record's own methods, as today, and the
  new save format through its field rows (5.9, 5.12). Today's save code is the exception: it becomes the
  record of a dead format, so it is gathered in one place. No step here adds a file (a file costs about 2.4 s
  to compile, 2.10).
  1. **Common's save code into `Engine/game/save/savegame_components.cpp`**: the `...Savegame` methods of the
     six `Common/game` files (`character_info`, `inventory_item_info`, `mouse_cursor`, `dialog_topic`,
     `audio_clip_type`, `game_setup_struct`), whose fields are public. First the definitions as they are (a
     `[move]` that `compare_objects.py` proves), then as functions of the save file, their declarations out of
     the Common headers (the save round-trip tests). The tools compile this code today without using it.
     Before 5.1a: `CharacterInfo` and `CharacterExtras` both have `ReadFromSavegame` and `WriteToSavegame`,
     which one class cannot inherit twice. The eight `Common/gui` files keep theirs until 5.1a step 5 (private
     members). The engine's own structs (`GamePlayState`, `RoomStatus`, `RoomObject`, `CharacterExtras`,
     `ScreenOverlay`) keep theirs until 5.12, when what is left of them joins the legacy reader.
     *Done 2026-11-15* (LOG.md "5.8 step 1"; `c61a37714`..`970aa19cf`, not pushed): tests for the records
     the save tests did not cover (dialog options, cursors, audio types, the game setup's fields); the `[move]`;
     free functions in an anonymous namespace of `savegame_components.cpp` (`ReadCharacterInfo`...); the save
     version enums out of Common (`CharacterSvgVersion` to `character_extras.h`, `GameStateSvgVersion` to
     `game_state.h`, the inventory, dialog and cursor ones to `savegame_components.cpp`).
  2. **The game file's missing writers into Common**, beside their readers, as methods on the records (as
     characters, inventory items and cursors have them): views first, then the header, written by hand in the
     tools today. `Tools/data/data_file_writer.cpp` becomes the conversion from the project structs to a
     `GameDef`. Proved by `compare_builds.py`; a new read-then-write test in Common guards C1 without the
     engine. After 5.1 step 3; the GUI part after 5.1a step 5.
  3. Optional: layout rows for the game file (RUNTIME-SPLIT.md 6), when a record's code is touched anyway.

  *Done when:* no `Savegame` method is left in `Common/game` (in `Common/gui` after 5.1a step 5);
  `data_file_writer.cpp` writes no stream; build parity holds; the engine's and Common's file counts are not
  higher than before.
- [ ] **5.9 Field tables** (2026-11-15, "property rows" until the design; RUNTIME-SPLIT.md 6). One row per
  data member of a struct, in its source file (`Field<&CharacterDef::Baseline>("Baseline")`,
  `Common/util/field_table.h`), in the style of `xml_fields.h` and `script_binder.h`. From the rows: comparison
  and dump of two objects (tests, the check of a restore, later an inspector) and the new save format (5.12).
  **Designed with the user 2026-11-16**, against the real `CharacterDef` and `CharacterState` (the evidence is
  in RUNTIME-SPLIT.md 6): a row is a name, a member and a role (`Saved`, `Derived`, `Opaque`; `FromDefinition` since the room's tables,
  2026-11-16: the definition gives the field again at every load), with no default,
  range, script exposure or change hook in it; the compiler counts the struct's members against the rows, so a
  field without a row does not build, which makes every `XDef` and `XState` an aggregate; no schema file; the
  script properties that only read or write a member or a flag bit are bound from the member in the binder;
  the drift check of `agsdefns.sh` needs no rows.
  1. [x] **The mechanism and the character** (2026-11-16, LOG.md "5.9: the design and step 1"; `a206fefde`, `0a8a21b54`, not pushed):
     `field_table.h`, the tables of `CharacterDef`, `CharacterState`, `AnimFlowParams` and `ViewAnimateParams`,
     the tests `FieldTable.*` and `SavegameContent.EveryCharacterFieldIsRestored`.
  2. **The character whole:** `Character::_graphicSpace` into `CharacterState` (the live class declares no
     data), `GetEvents()` replaced by the member (a `[rename]`), a `FieldValue` for the two event tables so that
     they are compared, and the one function that computes the `Derived` fields again, with a test that
     compares them after a restore (five of the seven are set by the next update, not by the restore: with
     5.11).
  3. **Script properties bound from the member** (Sonnet 5.5 or Opus 5.5 subagents with a converter script,
     type by type): `FieldGetter`, `FieldSetter`, `FlagGetter`, `FlagSetter` beside the binder, each binding
     proven identical to the function it replaces by comparing the objects (5.2 step 2's method; the MSVC trap
     is in RUNTIME-SPLIT.md 6). The character first: 77 of its 142 property functions, about 500 lines; a
     function with a check, a clamp or a call after the write stays. The helpers that counted them are in
     `.compare/helpers/59`.
  4. **The drift check of `agsdefns.sh`:** the imports the compiler reads from it against
     `Engine/test/data/script_exports.txt` (every import registered, a `readonly` attribute without a setter,
     a registered name that no import declares listed with its reason).
  5. **Each struct as 5.1a splits it**, its rows written when its fields have their final names. The room's
     (5.1a step 2, 2026-11-16): the five entity definitions, `RoomObjectBase`, `RoomOptions`, `RoomEdges`,
     `RoomObjectState`, `RoomHotspotState`, `RoomRegionState` and the four shared parts have theirs. Left:
     `RoomDef` (a class that owns pixel buffers and a `UScript` with a hand-written copy: it needs those
     behind value types or as `Opaque` rows, and no user-declared special members; with 6.7e) and `RoomState`
     (private shader handles, a constructor and a destructor; its property maps move in 5.1a step 4;
     `Objects` needs `RoomObject` compared through its two parts, since both bases declare `Fields()`).
     *`RoomState`, done 2026-11-22* (with 5.12 step 4; LOG.md "5.12 steps 4 and 5"): an aggregate with a
     table, without `ObjectCount`, `ScriptDataSize` and `ContentFormat`; the entities' play property values
     are each entity state's `PropertyOverrides`; the room's live classes have a table of base rows
     ("RoomObject" {Def, State}...), so a list of them is compared and stored element by element; `MoveList`
     (fields renamed), `ScreenOverlayState` and `AnimatedOverlayState` (new, private bases of their classes)
     have theirs. `RoomDef` is left, with 6.7e.
     *Lists and roles, done 2026-11-17* (`29ea3e0ae`; RUNTIME-SPLIT.md 6): a vector or array
     of structs with tables is compared and altered element by element and never resized
     (`Loops[2].Frames[0].Delay: 3 != 4`); on a member with rows of its own `Saved` means "see its rows" and
     any other role covers the whole member; the roles are said by what a restore gives; `ViewDef::Loops`,
     `ViewLoopDef::Frames` and `DialogDef::Options` are plain rows (they were `FromDefinition` and hid the
     frames and options a save holds, which a writer walking the rows, 5.12, would have skipped);
     `AudioClipState::PropertyOverrides` is `Transient`; `EveryViewFrameFieldIsRestored` and
     `EveryDialogOptionFieldIsRestored` work through the tables. A map's value with a table still alters its
     `Saved` fields only.
     The plain entities' and the state's (5.1a steps 3 and 4, 2026-11-17): the ten definitions
     (`InventoryItemDef` to `FontDef`), `InventoryItemState`, `DialogState`, `AudioClipState` and `GameState`
     (154 rows, counted) have theirs; `QueuedAudioItem` has one without the count (its `unique_ptr`). A fifth
     role, `Transient`, came with `GameState`. A member of a class type with private data is one row
     (`GameState::ScriptTimers`, a `ScriptTimerSet`, 2026-11-17): `RoomState`'s private shader pair and its
     constructor can go the same way. Left besides the room's two: `GameDef` itself (private members
     in its middle, a `unique_ptr`, the GUI lists), the GUI's structs (5.1a step 5), `Character`'s
     `_graphicSpace` (step 2 below).
  6. The member-pointer trait is written twice (`FieldDetail::MemberPointer`, `XmlDetail::MemberPtr` in
     `Tools/data/xml_fields.h`): one of them, when the tools are next touched.

  *Done when:* every `XDef` and `XState` struct has its rows (the build fails for a field without one), and a
  test compares two `Game` objects built from the same `GameDef` as equal.
- [ ] **5.10 Shared parts, the logic** (2026-11-15, RUNTIME-SPLIT.md 7). After 5.1a step 2 has made the shared
  structs: one implementation each of the view animation tick and its start, the move along a path, the graphic
  property setters (tint, light, opacity, scaling, rotation), the blocking rectangle and the
  `Run...Interaction` dispatch, used by characters, room objects, and where they have the part animated
  buttons, overlays and GUI objects. The types differ today (scale as percent or factor, flag polarity, the
  "none" values, default anchors, which setters mark the object changed), so each part starts with tests that
  pin today's behaviour per type (ground rule 3), and each difference removed is a behaviour commit the user
  decides. The script functions stay per type (C3) and call the shared code.
  *Done when:* each operation above has one implementation; the pinned tests pass or their change is recorded.
- [x] **5.11 Restore into a second `Game`; a new game from `GameDef`** (2026-11-15, RUNTIME-SPLIT.md 8; the
  reason for the split, the user). After 5.1 step 3 and 5.1a steps 1 to 4a (since 4a a `Game` is built on a
  `GameDef` it does not own, so a second one on the same definition needs no change of that shape).
  1. `Game(const GameDef &)` builds the whole starting state: what `InitGameState`,
     `engine_init_game_settings` and the `GamePlayState` constructor do in three places today. **First batch
     done 2026-11-17** (`3386587ae`; LOG.md "5.11 step 1, first batch"): the 97 constants that
     `engine_init_game_settings` assigned to `GameState` are the members' initializers, pinned by a test that
     holds the printed state after the start, so `GameState()` is the starting state but for what the game and
     the configuration decide, and a `Transient` row's initializer is what a new game has. **Second batch
     done 2026-11-17** (`3fee80612`; LOG.md "5.11 step 1, second batch"): those values and the characters'
     are given by one function, `StartGameValues(Game &, const EngineConfig &, bool debug_mode)`, which
     writes the game alone and which `InitGameState` calls after the registration and the fonts;
     `engine_init_game_settings` is the engine's part (randomizer, palette, precaching, the room's values,
     translation); the configuration is applied once; a test starts three `Game` objects on one definition
     and compares them. **Left of step 1**, with step 2, which decides them: the palette (the hardware
     drivers draw an 8-bit game's preload image with `game.Palette` before the settings function fills it;
     filling it at the start changes that image), the character fields that `InitAndRegisterCharacters`
     writes inside the registration, the room context's starting values, and the start's two readings outside
     the game (the font module, `GUI::Context`'s colour depth).
  2. A restore reads into a second `Game`, validates, and makes it the live one; a refused
     `validate_restored_save` goes back to the first. One managed pool per `Game`. **Decided by the user,
     2026-11-17** (three ways each were shown as code; RUNTIME-SPLIT.md 8): the second `Game` becomes live by
     **exchanging the contents** member by member, so the addresses that plugins and scripts hold do not
     move (C4) and a rollback is the same exchange; the pool that was filled during the read maps handles
     to the second instance's addresses and is rebound. Not taken: switching the current pointer (every
     address moves), and one game with an in-memory snapshot for the rollback (a full save before every
     restore, no two live games to compare). **The dynamic sprites belong to the `Game`** (bitmap and info,
     by slot), the sprite cache is an asset service for the static sprites alone, one lookup in front of
     both serves the shared number space (C3), and a restore builds the second `Game`'s dynamic sprites
     without freeing the running game's; reached in two batches: first the dynamic sprites as a set that
     the cache points at (the lookup unchanged, and measured: every sprite read goes through it), then
     the set owned by the `Game`. The step starts with a design by the supervisor around these two.
     **Done 2026-11-17**, committed and not pushed (LOG.md "5.11 step 2"; the design is
     RUNTIME-SPLIT.md 8, "The design of step 2"): the play-through state that was process-level is in the
     contexts; a `Game` owns its `Room`, its pool and its `DynamicSpriteSet`; `StartGame` starts a game aside
     and `Game::ExchangeContents` makes it the running one; `RestoreGameState` reads the save into a second
     game, and a truncated save or a refused validation returns to the running game, which the new `ctest`
     game `restore_flow` shows. What a restore took from the running game because no component holds it is
     kept by one function, `KeepAcrossRestore`, for step 3 to settle. The sprite lookup was timed with MSVC
     (LOG.md: a dynamic sprite's read 22% faster, a file sprite's within 0.5 ns, 2%, either way,
     `IsSpriteLoaded` up to 1.1 ns more, off the per-frame path). Left of this step: the `linux` stage and the
     sanitizers, not run by the user's choice (GCC has not compiled the step: clang did, in the `libcxx` and
     `emscripten` stages): before a push, or CI's GCC job is the first to see it.
  3. `RetryWithClearGame`, the `IsGameClear` checks, `PreservedParams::GameOptions` and
     `DialogOption::OriginalText` go, and with the retry what is left of `RunAGSGame`'s reload
     (`ReloadGameForRestore`, `ScheduleGameReloadForRestore`, `EngineServices::ReloadGameForRestore`,
     `ePSAReloadGameForRestore`, `reload_restore_slot`, and `reload_restore_cmp`, which is set and never read:
     `RetryWithoutComponents` has never reached the second restore). `unload_game` is then shutdown only, and
     the `Transient` rows of `GameState` are settled one by one (`RoomChanges` is a counter that code up the
     stack compares across a room change, so it must not go back to 0: it is the process's, not the game's).
     `RestartGame()` without a restart point starts a new game from the `GameDef` (the user, 2026-11-17: "it
     would be nice it started from scratch without the need for a savegame file"; it fails today): a `Game`
     built and started aside, then made live, by step 2's mechanism.
     **Done 2026-11-18**, committed and not pushed (LOG.md "5.11 step 3"; RUNTIME-SPLIT.md 8, "The
     design of step 3"): the reload and what hung on it are deleted; a value that no save holds is the
     process's (six members moved to `EngineServices`: the room counter, the screen's fade state, transition
     and saved picture, the gamma, the event's claim), or game state that 5.12 will save (the options above
     39 and the buttons' image offsets, still copied by `KeepAcrossRestore`), or a new game's (everything
     else; three of those copies were defects); `RestartGame()` restores the restart point if there is one
     and otherwise starts a new game from the definition (`RestartGameFromDefinition`, `EnterNewGame`). The
     user decided the four open points (2026-11-18). `restore_flow` has nine scenarios.

  *Done when:* a test restores a truncated save and the game goes on; a test builds two `Game` objects, runs
  one, restores a save into the other and compares; nothing reloads the game file (the definition lives as
  long as the process).
- [ ] **5.12 A new save format, the current one read by a legacy routine** (the user, 2026-11-15:
  the save format need not be kept; RUNTIME-SPLIT.md 6a). After 5.9, and 5.11 step 1. Written from the field
  rows: per type the saved field names once, then the values; the reader matches names, so a field the save
  lacks keeps the definition's value and a field the engine dropped is skipped, with no version number per
  field. Only what differs from the definition is written (today each save holds every frame of every view and
  every GUI in full). What rows cannot describe keeps a writer of its own inside the new container: managed
  objects (their managers serialise them already), script global data, plugin data, bitmaps, the lists that
  grow during play (overlays, move lists, room states). The code of 5.8 step 1 and the engine structs' save
  methods become the legacy reader, never extended; the old writers are deleted. To decide here: matching lists by script name, so that a save survives a game patch that adds a
  character or a GUI.
  **Designed 2026-11-18** (RUNTIME-SPLIT.md 6a, "The design of 5.12"; the versioning decided with the user:
  one revision number for the whole save, a plain counter that goes up with every change of what a save
  holds, guarded by a snapshot of the saved schema; names inside it; no version per block or field; a save
  is promised to load from a commit on the main branch on, not from a branch's test build).
  1. **The mechanism and the blocks with tables:** field records in Common (`field_record.h`, a named
     `FieldTable`, shape, write and read per value type); the new file (signature, `SaveRevision`, block
     framing) in `savegame_blocks.cpp`; Game Info, Game State, Audio, Characters, Inventory Items, Dialogs,
     Mouse Cursors and Views written as records, every object in full; the other blocks carried (the legacy
     component's bytes at its last version); the old writers of the converted components deleted; the schema
     snapshot; a fixture written by the last engine with the old format (`compat_restore`).
     **Done 2026-11-18**, committed and not pushed (LOG.md "5.12 step 1"; RUNTIME-SPLIT.md 6a "As built"): the engine
     writes the new format only; a save with upstream's signature goes to the legacy reader, which is guarded
     by `Engine/test/data/legacy_save` (buffers of the old writers and the 1,922 field lines they must give) and
     three whole saves; a save holds every option now, so those above 39 come back from it; the same state is
     7% larger than in the old format on a private game (26,244 to 28,084 bytes: the names are a fixed 2 KB,
     the data shrank by a sixth), which step 2 turns around.
  2. **Only what differs from a new game:** an object whose saved fields equal a new game's is left out;
     size and time on the corpus game against the old format (the engine of `e22f606f3`).
     **Done 2026-11-21**, committed and not pushed (LOG.md "5.12 step 2"; RUNTIME-SPLIT.md 6a "As built", step 2): a save
     is compared with a game started aside by the function the restore starts its game with; whole objects
     are left out; the format and the revision are unchanged. On a private game's own save: 26,244 bytes in
     the old format, 28,084 after step 1, 24,682 now (1 of 84 views, 5 of 8 characters, no inventory item or
     cursor written); the write of the game data takes 2.53, 2.50 and 2.77 ms (the median of 200, five
     rounds): 0.25 ms more per save for the start of the game compared with, kept for now and logged for a
     later review (the user, 2026-11-21; L.4).
  3. **What no save held:** what `KeepAcrossRestore` copies and the list of LOG.md "Open items" of 5.11 steps 2
     and 3 (each a behaviour change with its test). To decide with the user, shown as code: matching lists by
     script name.
     **Done 2026-11-21**, committed and not pushed (LOG.md "5.12 step 3"; RUNTIME-SPLIT.md 6a "As built", step 3): revision 2.
     A restore gives back a camera's shader, the last wait's result, the location of
     `Mouse.SaveCursorUntilItLeaves` and the portrait swap's second character; its room load no longer replaces
     the entry edge, `game.anim_background_speed`, the background animation's wait and the player's region (a
     region's "walks onto" event ran again after every restore); a saved cursor out of range refuses the
     restore; the random seed, saved and never applied, is gone. **Decided by the user**, from the code of the
     options: the script names are a check, not a key (a save holds the names of its characters, inventory
     items, dialogs and mouse cursors, and a restore refuses a save whose index has another name in the game),
     and a room object's frame offset is the current view frame's at every update, so nothing is saved for it.
     Moved to where their blocks become records: the buttons' image offsets (5.1a step 5), the names of the
     GUIs and of the room's entities (step 4).
  4. **The carried blocks that rows can describe:** room states, the loaded room, move lists and overlays as
     records (with `RoomState`'s table, 5.9 step 5); the GUI's after 5.1a step 5. The writers of the blocks
     that stay bytes (pool, RTTI, script data, plugin data, bitmaps) leave `savegame_components.cpp`, which
     then only reads.
     **Done 2026-11-22**, committed and not pushed (LOG.md "5.12 steps 4 and 5"; RUNTIME-SPLIT.md 6a "As built", steps 4
     and 5): revision 3, `kSaveRev_RoomRecords`. "Room States", "Loaded Room State", "Move Lists", "Overlays"
     and "AnimatedOverlays" are records; a room state holds its entities' script names, which a restore
     checks against the room files, read without their images, before the games exchange (the supervisor's
     choice, for the user to confirm: not at the room's entry, where a refusal is no longer possible; not in
     a prescan). **Decided by the user:** revisions 1 and 2 are not read (they held these blocks as the old
     format's bytes), so the engine reads revision 3 on. The corpus game's save grew from 25,066 to about
     25,870 bytes (the room state's schema and 98 names per visited room).
  5. **The legacy reader deleted** (D8; the user, 2026-11-22). After step 4. The readers of the blocks that stay
     bytes (pool, RTTI, script data, plugin data, bitmaps) move beside their writers; a block that is still
     carried then (the GUI's, until 5.1a step 5) keeps its one reader and writer the same way. Deleted: the
     branch for upstream's signature (`SavegameSource::LegacySignature`, `format.IsLegacy`) and what only it
     reaches: the component readers of the converted blocks, the structs' `ReadFromSavegame` methods that no
     block calls, the prescan of the old format, the steps of `UpgradeRestoredGame` and the part of
     `KeepAcrossRestore` for a legacy save; the test `LegacySave.*` with `Engine/test/data/legacy_save/`, the
     `compat_restore_*` cases of the released 4.0 engines and of the fork's last old-format engine with their
     fixtures. A file with upstream's signature is refused with a message of its own ("made by another engine
     or by an earlier version of this one"), tested. The local cases of the fork's own earlier revisions
     (`.compare/save-revisions`) stay. `[delete]` commits, then one behaviour commit for the refusal.
     *Done when:* no code reads past upstream's signature; `savegame_components.cpp` is gone;
     `refactor_metrics.py` shows the `Savegame` methods of `Common/` at 0 or at the GUI's alone.
     **Done 2026-11-22**, committed and not pushed (LOG.md "5.12 steps 4 and 5"): 7,500 lines deleted in 55 files;
     `savegame_components.cpp` is gone and `savegame_blocks.cpp` writes and reads every block; the save
     methods left are the GUI's (`Common/gui`, 8 files, and `AnimatingGUIButton`); a file with upstream's
     signature is refused where the signature is read (`kSvgErr_OtherEngineFormat`). Not as written above:
     the saves of the 4.0 engines are deleted, but their cases became `compat_game_<release>`, in which this
     engine runs the 4.0 game, lets it save and restores that save (C1 in a running engine, and a whole-game
     round trip of the fork's format); the games stay, Common's tests read them. `refactor_metrics.py` has no
     such metric: counted by search. Reported and not changed: the values still narrowed to 16 bits for the
     old format's sake (LOG.md).
  6. **The codec parses from a buffer** (D9): a block is read into memory once and its numbers are taken from
     the buffer, where step 1's codec makes a virtual `Stream` call per byte. Read time and write time of the
     corpus save before and after, when the user asks for a reading (2.11).
     **Done 2026-11-22**, `e4e4f926e` (LOG.md "5.12 step 6"; RUNTIME-SPLIT.md 6a "As built", step 6): the codec
     writes into a vector and parses a byte span, the blocks of records take it in place of the stream, and the format
     is unchanged. On a block of 300 views and 200 characters (171 KB), write and read: MSVC x64 `/O2 /GL` 2.61 to
     1.46 ms and 2.72 to 2.01 ms, GCC 13 `-O3 -flto` 1.66 to 0.67 ms and 2.09 to 1.16 ms. The corpus save's
     reading (2.11) was not asked for.

  *Done when:* the engine writes and reads the fork's format only; save size and time on the corpus game are
  recorded against the old format's (steps 1 and 2).
- [x] **5.13 The save readers hardened** (the review of 2026-11-22; done 2026-11-23). After 5.12 step 5, which leaves one
  format and closes the defects of the legacy reader with it (the unchecked counts of
  `RoomStatus::ReadFromSavegame`, upstream's misread GUI saves of 3.4-3). A restore's error means that the
  game goes on, so a save is input to be checked while it is read, not after the exchange:
  1. *The known defects,* each a behaviour commit with its test; the list is checked again against the code
     that step 4 and step 5 leave: the eleven readers of the static script objects that trust a saved index;
     a restored room object whose saved view, loop, frame or sprite the game no longer has, read past a list
     in four places; `Game.SetAudioTypeVolume`'s unchecked `change_type`; `AGSDeSerializer` ending the engine
     on an unknown type. **Done 2026-11-22** (`3e299f568`..`df9840a69`; LOG.md "5.13 step 1"): the four, the pool's
     negative entry size and the base-type control reader with them, five tests that fail without the fixes; an
     index outside the game's lists registers nothing (the script reads null), the inventory's dummy item
     included. Found for step 2: a restored character's views are not checked, a pool entry's size has no bound.
     **The character's views done 2026-11-22** (LOG.md "5.13 the restored character's numbers"): a view the game
     lacks takes the definition's (the user's choice), a frame it lacks unlocks to the normal view; `Following` and
     `ActiveInventory` outside the game's lists are -1.
  2. *A fuzz target* for `ReadSaveIntoGame` (libFuzzer with ASan and UBSan in the WSL distro, on demand like
     the `sanitizers` stage; the seeds are the saves of `restore_flow` and of the unit tests). A restore reads
     into a game aside and refuses without touching the running one, so the target needs a started game and
     no engine loop. **Done 2026-11-23** (`506a5971f`..`f91c44b28`; LOG.md "5.13 step 2"): `Engine/test/save_fuzz.cpp` on the
     tests' game (`Engine/test/test_game.h`), seeds written by a unit test from that game (a save of
     `restore_flow`'s game stops at the names check), `prepush.py --only fuzz`. Found and fixed: a string's negative
     length (a heap overflow, in every file reader), a bitmap's size, counts that a block of bytes cannot hold, a
     dynamic sprite's slot, a managed handle (2^22 at most, the user's choice) and a managed entry's size, a number
     that is no value of its enum (a field's enum has a fixed type now). The last run of 30 minutes (the agreed
     time): 220,515 inputs, no finding. Listed, not fixed: a float past `int`'s range converted to `int` (the fuzz
     job leaves that check out, as GCC's sanitizer does; a saturating conversion was tried and taken back for its
     cost on the hit test), a saved enum's number is not checked against the enum's values.

  *Done when:* each listed defect has a test that fails without its fix; the fuzz target runs for an agreed
  time without a finding, and what it found is fixed or listed.
- [ ] **5.14 A test that guards `Game::ExchangeContents`** (the review of 2026-11-22). The
  `static_assert` on `sizeof(Game)` misses a member that lands in padding and exists in one build only. A
  test alters every member of one game (the field tables' `AlterFields` where a member has one, by hand for
  the rest), exchanges with a second game and compares both ways; the assert stays as the first, cheaper
  notice. *Done when:* a member left out of `ExchangeContents` in a scratch build fails the test.
- [ ] **5.15 The script VM: bytecode decoded at load** (D9; the review of 2026-11-22;
  `docs/performance/script-vm-stack-walk.md`). After 5.12 and 5.1a step 5. Today every instruction builds up
  to three 32-byte `RuntimeScriptValue` arguments, applies its fixups at run time (`FixupArgument`) and reads
  or writes memory through two type switches; `SCMD_LOADSPOFFS` walks the stack. The script is decoded once
  when it is loaded: fixups resolved, the byte offsets of locals rewritten as entry indexes, the kinds of the
  operands known. The bytecode on disk and the compiler do not change (C3). Design first, with the user:
  what the decoded form is, and what a plugin or the debugger sees of the old one. Safety net: the script VM
  tests, the auto-test game and the corpus run; the unreachable `kScValStaticArray` branches (open item of
  3.5) go in the same work. Measured before and after with the benchmark of the document above and an
  instruction count of the auto-test game, MSVC and GCC: this is a step meant to be faster, so its numbers
  are part of its definition, whatever D10 says of the others.
  *Done when:* the design is agreed; the VM's time per instruction on the benchmark and the two games is
  recorded before and after; every test and both games pass.

## Phase 6: Editor

~107k lines of C# on .NET Framework 4.7 / C# 6, plus the C++/CLI bridge `AGS.Native`
(`agsnative.cpp` 3,668 lines). Per D4, WinForms gets bug fixes only (after 6.9, the last planned UI change, so
the Avalonia port starts from a settled design); the work is a UI-free core for a
future Avalonia front end. Two blockers, removed by 6.0, 6.1, 6.3 and 6.7: `AGS.Types` and the
editor logic target .NET Framework (Avalonia needs modern .NET), and C++/CLI is Windows- and
Framework-only.

- [ ] **6.0 `AGS.Types` UI-free.** Re-scoped 2026-11-04 by the 6.0 study (counts and evidence:
  EDITOR-SPLIT.md).
  1. **Property grid out** (also U.6): attributes to their string constructors
     (`[Editor("AGS.Editor.ColorUIEditor, AGSEditor", "System.Drawing.Design.UITypeEditor, System.Drawing, Version=4.0.0.0, Culture=neutral, PublicKeyToken=b03f5f7f11d50a3a")]`:
     the editor assembly is named `AGSEditor`, and the base type name must be fully qualified or the
     grid drops the editor silently; `[PropertyTab("AGS.Editor.PropertyTabEvents, AGSEditor", PropertyTabScope.Component)]`); the 10
     editor classes, `StringListUIEditorControl`, `PropertyTabEvents` + `event.bmp` and
     `Utilities.PaintColorBlock` move to `AGS.Editor`, where the 9 static GUI delegates
     (`GUIController.cs`, `FontsComponent.cs`) become direct calls; the 5 unused usings go. A test in
     `AGS.Editor.Tests` resolves every attribute string with `Type.GetType` (a wrong string makes the
     property grid silently drop the editor). No plugin API change. On the fork this is a re-run of
     the U.6 scripts (`.compare/helpers/u6/`), not a cherry-pick: 14 of the 68 files conflict because
     the fork's Editor files differ from upstream's in every line. Do it once the #1092 PR is stable.
     *Open design note, to evaluate when step 2 is done and before 6.8, not earlier:* the string
     attributes still let the model name its WinForms editors; semantic attributes plus a host-side
     `TypeDescriptionProvider` would remove that (EDITOR-SPLIT.md §5).
  2. **Plugin-facing surface** (`EditorContentPanel : UserControl`, `ContentDocument`, `MenuCommand`'s
     `Keys`, `IDockingContainer`, `IScriptEditorControl`, `IGUIController`, `IRoomController`,
     `IAGSEditor`, the templates' `Icon`), with ags-for-mac's replacements as the template: a plain
     panel class with `View`/`HasFocus`, an `AGS.Types.Keys` with WinForms values, `IImage` and
     `IDrawingContext` abstractions. Breaks the editor plugin API (plugins recompile against the new
     `AGS.Types`; source changes are the type names): *accepted 2026-11-04*, the plugin API is no longer
     part of C5; design the interfaces for the new editor, not for the old plugins.
  3. **.NET Core differences** (shared with 6.1): `Encoding.Default` in `Utilities.cs` and
     `Translation.cs` is UTF-8 on .NET Core (Windows-1252 via the code-pages provider), the XML
     encoding name casing, `Path.GetInvalidFileNameChars()` off Windows, `Environment.NewLine`; the C5
     round-trip test covers each.

  Same `Game.agf` as before (C5). *Done when:* no reference to `System.Windows.Forms`,
  `System.Drawing.Common` or `System.Drawing.Design`, tests pass on Linux.
- [ ] **6.1 SDK-style projects** with `PackageReference` instead of `packages.config`. The WinForms app stays `net48` (Windows 7
  SP1, D6), `LangVersion` 7.3; UI-free libraries (`AGS.Types`, 6.3's core) multi-target
  `netstandard2.0` and `net8.0`. The .NET Core differences 6.0 step 3 lists (`Encoding.Default`,
  encoding-name casing, invalid path characters, line breaks) are the known traps; ags-for-mac's
  compatibility rules (EDITOR-SPLIT.md §3) are the checklist.
  *Done when:* `dotnet build` builds them, tests pass, `AGS.Types` builds for `net8.0` (after 6.0).
- [ ] **6.2 Format and analyzers.** `dotnet format` once per project (`[format]`,
  `.git-blame-ignore-revs`), `.editorconfig` severities from `suggestion` to `warning`,
  `EnforceCodeStyleInBuild`.
- [ ] **6.3 Logic out of the big UI classes** (`RoomsComponent.cs` 3,113 lines, `ScintillaWrapper.cs`
  3,040, `GUIController.cs` 2,120, `SpriteSelector.cs` 2,045, `AGSEditor.cs` 1,920) into a new
  `AGS.Editor.Core` (`netstandard2.0` + `net8.0`, no WinForms or `System.Drawing`), tested there.
  Start with project load/save/upgrade (`UpgradeGameManager`). The build does **not** move there: the
  editor runs the tools (D7, 6.7d), so `Tasks.cs` and `BuildTargets/` shrink to "save, run
  `agsbuild`, show results".
  *Done when:* load, save and upgrade work from a headless test with no WinForms loaded, and the
  dependency direction is enforced, not assumed: `AGS.Types` and `AGS.Editor.Core` reference no UI
  assembly, `AGS.Controls` references no editor assembly (upstream's rule from the U.6 review:
  controls must not know `GUIController` or editor components), checked by a test over the project
  references.
- [ ] **6.4 Constructor injection over `Factory`** (965 references); `Factory` stays as the
  composition root only.
- [ ] **6.5 Exceptions.** Triage the 122 catch-all handlers: narrow, log or rethrow (silently
  swallowed I/O errors can corrupt projects).
- [ ] **6.6 Editor tests:** load/save round trip (C5) and old-project upgrade (`UpgradeGameManager`).
- [ ] **6.7 Replace the C++/CLI bridge with C# plus a small C library.** `AGS.Native` (~6,800 lines)
  is **not** converted wholesale. Font/GUI rendering (pixel-identical previews) and room/sprite file
  I/O (shared with engine and tools, which the fork changes) stay native; compiling leaves the
  editor (`agscc`, D7); the rest goes or becomes C#.

  | Part | ~Lines | Fate |
  |---|---:|---|
  | Glue between C# and C++ types (bitmap, GUI, room, interaction, custom-property conversion, `NativeMethods`, `NativeRoom`) | 2,400 | Disappears; what's needed is rewritten in C# against the C library |
  | Old compiled-game import (`ImportOldGameFile`, `import_compiled_game_dta`, `load_dta_file_into_thisgame`, `init_game_after_import`, SCI font import) | 650 | Deleted (D1) |
  | Editor-only utilities (template extraction, ini, exe icons `agsicons.cpp`, native constants) | 550 | Ported to C# |
  | Room and sprite file I/O wrappers (over ~4k lines in `Common/`) | 1,100 | Native, behind the C library |
  | Font and GUI rendering wrappers (over ~8k lines in `Common/font`, `Common/gui`) | ~500 | Native, behind the C library |
  | View loop and sprite drawing (`doDrawViewLoop`, `drawSprite*`) | ~150 | **To the UI:** it redraws the whole loop on every paint, uncached; the UI paints cached sprite bitmaps frame by frame and scales/flips itself |
  | Script compiler glue (`ScriptCompiler.cpp`) | 300 | Gone (6.7d-12) |

  Separate PRs, the bridge working until the last:
  - [x] **6.7a Delete the old-game import** and its menu entries (2026-11-15, LOG.md): upstream had removed
    the menu entries; the code left had no caller. 920 lines out, `thisgame` in `agsnative.cpp` from 189 lines
    to 73; the SCI font import went with it.
  - [ ] **6.7b Editor-only utilities to C#.** Templates are AGS multi-file libraries: test the C#
    reader against templates the C++ code wrote. Icons via `BeginUpdateResource`/`UpdateResource`
    P/Invoke, Windows-only.
  - [ ] **6.7c The C library `ags_editor_native`.** *Decided 2026-11-04 (EDITOR-SPLIT.md §4):* reuse
    `ags-for-mac`'s `libagsnative` **conventions** (UTF-8, `int` results with a thread-local last-error
    string, opaque handles with matching free, caller-owned buffers with stride, an API version, hidden
    symbols, one process-wide recursive mutex because `Common` is not thread-safe) and its **image,
    sprite-file, font and GUI entry points** with the `agsn_` names where the semantics match, so a later
    merge on `ags4` is mechanical; say so on #3177 when the branch is cut. Not reused: its 38 room
    functions (`ags4` rooms are XML + PNG; only "Import existing room" and room templates read `.crm`,
    4.0 versions only after 3.4-2, so a read-only loader with fork-defined structs), its CMake-generated constants (6.7b ports them to C#), its templates (6.7b), its
    3.6 struct layouts (the fork's GUI model has Opacity and `ags4` fields). About 30–40 `extern "C"`
    functions in a CMake `SHARED` target linking `Common` and `Tools/data`: images (BMP/PCX/PNG with
    palettes), sprite file slot info/read **as RGBA** and a slot-by-slot writer with raw copy (the sprite
    set lives in C#, not in a native cache), `agsn_sprite_convert` from `sprite_utils` (ags-for-mac runs
    `spriteimport` as a subprocess instead), fonts (set, metrics, draw text, TTF size; the SCI import went with 6.7a), GUI
    preview from host-flattened descriptions **into RGBA** (not today's `drawGUIAt(HDC ...)` and
    `System::Drawing::Bitmap^`), `.crm` read for the upgrade. Ownership documented per function; C++
    tests in `Editor/native/test/`, plus a pixel comparison of the GUI and font output against the
    C++/CLI bridge before 6.7e switches (ags-for-mac's GUI test checks only sizes).
  - [x] **6.7d The editor builds through the tools** (2026-11-07, 13 steps; LOG.md): Build, Run,
    templates and translations run `agsbuild`, `agspak`, `crmbuild`, `po2tra`; the C# build code is
    gone; the output is byte-identical to the reference editor's (tag `pre-6.7d`) in every variant.
  - [ ] **6.7e Switch to the C library** via a C# P/Invoke wrapper in `AGS.Editor.Core` (`net48` and
    `net8.0`), one area at a time (sprites, rooms, fonts, GUI previews), each covered by 6.6 tests;
    view and sprite drawing move to the UI at the same time.
  - [ ] **6.7f Delete `AGS.Native`.**

  *Done when:* no C++/CLI left; the native dependency is one C library built by CMake for Windows,
  Linux and macOS, and `AGS.Editor.Core` loads it on Windows and Linux in CI.
- [ ] **6.8 Avalonia front end** (after 6.3, 6.7 and 6.9), on a branch over `AGS.Editor.Core`, read-only
  views first (project tree, room viewer). Planned in its own document once the core exists.
- [x] **6.9 Room editor layer tree** (the user, 2026-11-13; done and merged 2026-11-13, LOG.md).
  The last planned WinForms UI change, done before 6.8 so the Avalonia front end ports one settled design: the
  breadcrumb bar became a tree on the left of the room pane (`RoomLayerTree` without UI, `RoomLayerTreeView`), the
  unused area slots in a collapsed "Unused (n)" group (`RoomAreaUsage`), the bar and `AdressBarEx` deleted.

## Phase 7: Build tools, plugins and ports

- [ ] **7.1 Make the C++ tools the only build path** (D7). Done 2026-11-01 to 11-07 (LOG.md): 7.1a–m,
  o, p: the parity harness `Script/compare_builds.py`, AGS 4 projects in every tool, one preprocessor,
  table-driven `Game.agf` reading with a drift guard, `crmbuild`, content parity, `agsbuild --json`, the
  auto-test game built by the tools in CI, incremental room and script builds, `po2tra`. 7.1n (MO
  files) dropped 2026-11-03 unless upstream asks (#1780 keeps `.tra`).
  Open: tests for the thin format tools' options (`agscc`, `crmpak`, `spritepak`, `agspak`, `po2tra`);
  what stayed in the editor after 6.7d: the pre-build checks (`RunPreCompilationChecks`, missing event
  handlers), the lip-sync compiler (Pamela, Papagayo), `AudioCache` upkeep.
  *Done when:* games build through the tools on Windows, Linux and macOS; no C# build code remains.
- [ ] **7.2 Bundled plugins.** `agslua` (unchanged since 2013, own Lua and zlib) goes unless a shipped
  game uses it; `agspalrender`'s 745-line `Raycast_Render` only if it's kept; the rest build with
  CMake only (3.2).
- [ ] **7.3 Ports** (D2): each kept port (Android, macOS, Web, iOS, Linux packaging) CMake-driven and
  documented in its README. **iOS is ignored until the refactor is done** (no
  `project.pbxproj` on `ags4`, a DIY port with a forum guide, 2026-11-09). The macOS Xcode project
  `OSX/xcode/AGSKit` keeps its own source list, which no CI job builds (`macos.yml` uses CMake): it is
  kept in step by `Script/check_build_lists.py` (the `buildlists` stage), against the CMake targets.
  *Done when:* CI builds every kept port from CMake, iOS excepted.

---

## Later: after the planned phases

Wanted, but not before phases 3–7 are done; nothing is kept in the code to make them easier
(decided 2026-11-08: clean up first, rebuild legacy paths afterwards if still wanted).

- [ ] **L.1 Legacy project import.** Open a 3.5.0.8–3.6.3 project (or import one of its rooms) in the
  fork's editor without a detour through upstream's 4.0 editor. Design chosen 2026-11-08: a tool,
  `crmimport`, in `Tools/` (D7 pattern, run by the editor like `crmbuild`): reads a `.crm` of any
  supported version with Common's reader plus a frozen copy of the 3.x code that 3.4-2 deleted (the
  3.x format is final, so the copy never drifts), and writes `Rooms/<n>/` sources: `data.xml` (a
  C++ writer, the mirror of `Tools/data/room_xml.cpp`, table-driven), backgrounds and masks as PNG.
  The editor keeps the C# half (`Game.agf` upgrade: the 78 `[Obsolete]` shims in `AGS.Types`, the
  `UpgradeGame*Task` classes, the version-index checks; `room<n>.asc` and `.crm.user` moves). Not a
  C# port of the reader (a second implementation of the block format, with LZW, and no fixture) and
  not a copy inside the editor's native library (6.7c stays small). Safety net first: a 3.6.3 room
  fixture built with the 3.6.3 release editor as `make_fixtures.py` builds the 4.0 ones, and the
  reference conversion output taken from the pre-3.4-2 editor (tag it before deleting).
  *Done when:* the 3.6.3 fixture project opens, builds and runs; the converted sources match the
  reference output; the tool runs in the Linux CI job.
- [ ] **L.2 Script API compatibility** (2026-11-09; with the API level floor, open item 3.4-4; not
  designed yet). Two candidates, alone or together:
  - *Script shims* (the user): AGS script modules on the side. A removed or renamed API gets a drop-in
    with the old name; one whose meaning or range changed (Transparency 0-100, tint ranges) gets a new
    name and the user does a replace-all. Source projects only.
  - *A compatibility plugin* (ivan-mogilko): registers the old functions through the plugin API (C4).
    Could also serve games already compiled at an old level; native code on every port.
- [ ] **L.3 What the contract keeps out of phase 5** (2026-11-15, RUNTIME-SPLIT.md 10; recorded, not designed):
  identity by a stable id instead of the array index in the script ABI (C3), handles instead of addresses for
  plugins (C4), blocking calls as script coroutines instead of nested game loops, one schema that generates
  both the C++ field rows and the C# properties of `AGS.Types`.
- [ ] **L.4 Review: the time a save spends starting the game it is compared with** (the user, 2026-11-21:
  kept for now, logged for a later review; LOG.md "5.12 step 2"). Since 5.12 step 2 `SaveGameState` starts a
  whole game aside (`StartSaveBaseline`) to leave out the objects equal to a new game's. Measured on a private
  game's own save, the write of the game data alone (not the screenshot, not the file), MSVC Release, the
  median of 200 writes over five rounds: 2.53 ms in the old format, 2.50 ms after step 1, 2.77 ms after step 2,
  so about 0.25 ms (10%) more per save, for a save 12% smaller than step 1's. The start does more than the
  comparison needs: it copies every list and the GUIs, rebuilds the GUIs and registers every script object,
  which `ClearForRestore` then unregisters; the comparison needs the entity lists and the characters' start
  values. Ways to look at: a start of the entity lists alone, shared by `StartGame` so that the reader's game
  and the baseline cannot differ; a baseline kept between saves (it depends only on the definition, the
  configuration and the translation in use); the cost on a game with many more views and GUIs than the one
  measured. The timer and the runner are local (`.compare/helpers/512/apply_timer.py`, `time_save.py`).

---

## Upstream contributions

Work upstream (`ags4`) can use goes back as PRs on branches off `upstream/ags4`, in upstream's style
and without fork-only features, built in the worktree `E:\Projects\ags\ags4-upstream` with
`.compare/helpers/upstream_build.py` into `.compare/up-build`, recorded in `docs/UPSTREAM.md`.

- [ ] **U.3 Pieces for #2316**: the 7.1 tools as PRs of reviewable size, along #2316's open items (4.0 room
  compiler, PO translation compiler). Upstream's `trac` stays unless the maintainers agree to remove it.
  `agsbuild`'s diagnostics move onto the Common log system (`debug::out`, #2530, ivan-mogilko's preference), so
  `--json` is a log sink. Follow-ups for the same milestone: `--version` (#3068), `agscc -I` (#3070).
  *Done when:* the pieces have no open review comments about structure.
  *Status:* #3187 merged 2026-11-12 (`140b7d7de`); #3188, #3189 open, review round 3 answered and force-pushed
  2026-11-12 (`docs/UPSTREAM.md`); rebased on `140b7d7de` and pushed again 2026-11-13 (`d8cf4ef42`, `b75cf43e4`):
  `agfexport` writes `acsetup.cfg` with `IniUtil::WriteToString` again (ivan-mogilko's review: `Merge` on a deleted file
  merges nothing), the game info texts unescaped as upstream's tool has them, the dialog option texts too;
  `--json`, cancel and the stage split wait for #2530.
  *Later (the user, 2026-11-13; agreed with ivan-mogilko on #3188):* one line format in `IniUtil`, a separate change off
  `master`: `IniUtil::Write` and `WriteToString` give `key = value` (`WriteToString` with `\n`), `IniFile`, which `Merge`
  and so the Editor's `acsetup.cfg` go through, gives `key=value` with the platform's line break. Until then the tools'
  `acsetup.cfg` differs from the Editor's in spaces and line breaks only.
- [x] **U.4 Agent docs upstream** (PR #3185, base `master`). Review changes are made in the
  worktree first and carried over here; the fork's copy leaves out AGS 3 (`master`, 3.x).
- [ ] **U.6 `AGS.Types` property grid out (#1092, part 1).** 6.0 step 1 on `upstream/ags4`, in C# 7.3
  / .NET Framework 4.7 as upstream builds: string-form `[Editor]`/`[PropertyTab]` attributes, the UI
  editor classes and `PropertyTabEvents` into `AGS.Editor`, direct calls instead of the static GUI
  delegates, unused usings removed, the attribute-resolution guard test. No behaviour change in the
  editor and no plugin API change, which is what ericoporto asked for in #1092 and ivan-mogilko
  confirmed in #3177. Step 2 (the plugin-facing interfaces) is posted on #1092 as a design question,
  not as a PR. *Decided 2026-11-04 (EDITOR-SPLIT.md §5).* *Status:* #3192 open (editors in
  `AGS.Controls`, static delegates kept).

---

## Progress targets

`python Script/refactor_metrics.py` after each phase; update with actual values.

| Metric (BASELINE.md) | Baseline | After P2 | After P3 | After P4 | After P5 |
|---|---:|---:|---:|---:|---:|
| `NULL` | 276 | 0 | | | |
| old-style include guards | 372 | 0 | | | |
| using namespace in headers | 54 | 0 | | | |
| tab-indented lines | 5,511 | 0 | | | |
| AGS_PLATFORM_OS_PSP refs | 8 | | 0 (done, 3.1) | | |
| legacy version checks (pre-3.99) | 62 | | 0 | | |
| dead-code candidates | 154 | | < 20 | | |
| TODO + FIXME + CHECKME | 1,147 | | no CHECKME / HACK | | |
| commented-out code lines | 83 | | 0 | | |
| cryptic names (total) | 4,855 | | | ~0 (globals excluded) | 0 |
| extern decls in Engine .cpp files | 596 | | | | 0 |
| extern decls in Engine headers (5.1 step 3) | 203 (2026-11-15) | | | | the contexts and the listed exceptions: 41 variables, all in `EXTERN_ALLOWED` (2026-11-15) |
| layering baseline includes (5.1 step 2) | 143 (2026-11-15) | | | | 94 (2026-11-15, step 2 done; the target was ≤ 110); 92 since 5.1 step 3 |
| `Savegame` methods in `Common/` (5.8) | 14 files | | | | 0 (8 since 5.8 step 1, 2026-11-15: the `Common/gui` classes, until 5.1a step 5); **0 since 2026-11-22** (5.1a step 5 part 2) |
| compile time, total and median per file (2.10) | MSVC 1676 to 1731 s, 2.6 to 2.7 s; GCC 1585 to 1604 s, 2.4 s (2026-11-15, two readings each) | | | | not higher; after 5.1 step 3 (2026-11-16, MSVC, idle machine): 1754 to 1773 s, 2.68 to 2.76 s, against 1717 to 1728 s and 2.57 to 2.61 s before it the same night: +2.4% and +5%, accepted; the reference for 5.1a and 2.10b; after 5.1a step 1 (2026-11-16, a run of its own: 1659 to 1688 s before, 1653 to 1703 s after, median 2.58 to 2.59 against 2.56 to 2.63 s): unchanged within the noise |
| functions > 200 lines | 19 | | | | no target (2026-11-22: length is not debt; 14 now) |
| nesting depth ≥ 6 | 10 | | | | 0 outside `Plugins/` (2026-11-22: 8, of which 2 in `Plugins/agspalrender`) |
| script API wrappers (Sc_*) | 1,598 | | | | 0 |
| allegro.h includes | 38 | | | | ≤ 3 |
| Engine C++ test files | 3 | ≥ 15 (P1) | | | |
| C# catch-all handlers | 122 | | | | (P6) < 20 |
| C++/CLI lines (`Editor/AGS.Native`) | ~6,800 | | | | (P6) 0 |
| Build parity, `agsbuild` vs editor (7.1a) | 17 of 17 (scripts as separate files matched to the editor's embedded ones); auto-test 2414 of 2414 (7.1f) | | | | (7.1) all |

## Definition of done for any refactor PR

- One kind of change per commit, labelled (`[format]`, `[rename]`, `[move]`, `[delete]`, or a
  behaviour title); mechanical commits verified by 1.6 or the message says why not.
- Builds on all CI platforms; unit tests and the auto-test game pass.
- No contract snapshot changed, unless intentional and called out; no BASELINE metric worse.
- Comments in the touched code match the code.
