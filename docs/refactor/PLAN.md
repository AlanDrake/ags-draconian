# AGS Draconian refactor plan

A staged plan for making a codebase that grew from a 1990s DOS program consistent, testable and
easy to navigate, **without breaking the games built on it**. Style: [STYLE.md](STYLE.md). Starting
numbers: [BASELINE.md](BASELINE.md) (`python Script/refactor_metrics.py`). **This file holds what is left to
do.** What it said of finished tasks and steps: [DONE.md](DONE.md); how they went: [LOG.md](LOG.md).

## How to use this plan

Phases 0–2 come first, in order (safety net and tooling); phases 3–7 then overlap **module by
module** (`Engine/game/render/overlay.cpp` can be in phase 4 while the Editor is in phase 6). Phase 5 needs
3 and 4; 7.1 (the C++ build tools, D7) needs only phase 2, and 6.7d waits for it. Every task has a
**done when** line a machine can check. Each phase is useful on its own.

This fork is a testbed for **AI-assisted refactoring**: a task fits one session and is backed by an
automatic verifier (tests, the 1.2 contract snapshots, 1.6's object comparison, the metrics
script). A session reads `AGENTS.md`, "Next up" and the task's section (not this whole file),
STYLE.md. It ends a task or a step by moving its text from here to DONE.md, writing how it went into
LOG.md, and updating "Next up"; an open task says only what is left. Commits and PRs name the task ID (`3.2`). Upstream's intent is in
`docs/context/` (on par with upstream PR #3185, AGS 4 only); the fork's plan against it is
`ALIGNMENT.md`; the evidence behind the editor split (6.0, 6.7c, U.6) is `EDITOR-SPLIT.md`; the design of the
engine's contexts, definitions and live objects (5.1, 5.1a, 5.8 to 5.12) is `RUNTIME-SPLIT.md`; the rules of the
editor's core and its MCP server (6.3) are `EDITOR.md`.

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
| C2 | Savegames written by **this fork's engine in its own format** (5.12), from `kSaveRev_LowestSupported` on; saves of other engines are not loaded (D8) | `Engine/game/save/*` | Players' saves |
| C3 | Script ABI: exported API names and signatures, `game.*`/`system.*` field offsets, bytecode | `Register*API()` in `Engine/game/script_api/`, `Engine/game/dynobj/script_game.cpp` and friends, `Engine/script/scriptexecutor.cpp`, `Editor/AGS.Editor/Resources/agsdefns.sh` | Compiled scripts link by name and offset |
| C4 | Plugin API: `IAGSEngine` vtable order, `AGS_Engine*` exports | `Engine/plugin/agsplugin.h` | Binary plugins |
| C5 | Editor project format (`Game.agf`, `.user`, room sources) | `Editor/AGS.Types` | Existing projects. *The editor plugin API is not on this row:* the plugin surface (`EditorContentPanel`, `MenuCommand`, `IGUIController`, `IRoomController`, `IAGSEditor`) follows the better design of the new editor; plugins recompile against the new `AGS.Types` (6.0 step 2, EDITOR-SPLIT.md §3) |
| C6 | Engine command line and `acsetup.cfg` keys | `Engine/main/main.cpp`, `Engine/main/config.cpp` | Launchers, store builds, players' configs |

C3 is defined by offsets and names, **not** C++ layout: `GamePlayState` fields are read through the
offset switch in `CCScriptGame::ReadInt32`, so renaming or reordering them is safe while that table
stays correct.

*One exception to C3:* **`RunAGSGame` is not supported.** The import stays registered, so that a compiled game
links; a call ends the game with a game error; `game.previous_game_data` keeps its offset as a plain script
variable that the engine never sets; a save made by another game file is refused (`kSvgErr_GameGuidMismatch`).
`agsdefns.sh`'s comment for the function should say "not supported" when the header is next touched.

C2 is the fork's own save format (D8). The saves of upstream's engines, of any version, and of this fork before
5.12 are not loaded: the fork is mature enough not to need them.

## Decisions

| ID | Question | Decision | Consequences | Unblocks |
|---|---|---|---|---|
| D1 | Oldest game version loaded (C1) | **3.99 and later** (`kGameVersion_399`) | All 3.x upgrade paths can go; room versions need care (3.4). The editor follows: the one `.crm` reader is Common's, so it opens and imports **AGS 4.0 projects and rooms only**; a 3.x project is upgraded with upstream's 4.0 editor first. Legacy importers are rebuilt, if wanted, after the planned phases (L.1) | 3.4 |
| D2 | Platforms | **Windows, Linux, macOS, Android, Web, iOS.** PSP goes; FreeBSD stays for now (shares the POSIX code) | iOS has no CI, no Mac and no project file on `ags4`: ignored until the refactor is done (7.3) | 3.1, 7.3 |
| D3 | Legacy script compiler | **Removed**; `script2` is the only compiler | 3.3 | 3.3 |
| D4 | Editor UI | **Avalonia is the main candidate**; WinForms goes into maintenance. Upstream plans no cross-platform editor but welcomes the core split (#1092, #3177); a-riddle-fan's `ags-for-mac` (.NET 10 + Avalonia, `AGS.Native` replaced by a CMake C library) is studied before 6.7c. The room layer tree (6.9, done) was the last WinForms UI change, so the room pane is designed once (6.8) | Work goes into a UI-free core and replacing the C++/CLI bridge, which Avalonia can't use (phase 6) | 6.x |
| D5 | Native build system | **CMake**; MSBuild for the C# projects and the hand-written Windows solutions, which stay (3.2c) | Makefiles go; the `Solutions/*.vcxproj` are checked against the CMake targets (3.2c) | 3.2 |
| D6 | Minimum Windows | **Windows 7+** | No `v141_xp`; `AGS.Native` targets `0x0601`; no newer APIs without a runtime check | 0.4, 3.1 |
| D7 | How games are built | **One implementation, in C++: the tools in `Tools/`** (`agsbuild` running `agf2dta`, `agscc`, `crmbuild`, `po2tra`, `agspak`, ...). The editor saves and runs `agsbuild` or single tools. The C# build code (`DataFileWriter.cs`, `DialogScriptConverter.cs`, script-header generation, translation writer, C# preprocessor) is deleted at parity | Builds need only a C++ toolchain (Linux i386, FreeBSD, CI without the editor); the data writer sits next to the engine's reader. Cost: `Game.agf` has a C# and a C++ reader, so a new property needs both; 7.1g makes a missed one fail tests | 1.7, 3.3, 6.3, 6.7d, 7.1 |
| D8 | Saves of other engines (C2) | **Not loaded**: the engine reads the fork's save format only | The legacy reader, its fixtures and its tests are deleted (5.12 step 5); the defects known in it close with it; a save with upstream's signature is refused with a message that says why. A later upstream save version is no concern | 5.12 step 5, 5.13 |
| D9 | A data-oriented redesign of the engine | **The entity layout stays; the per-element paths are what changes** | No structure of arrays for characters or objects: about 0.1% of a frame to gain (LOG.md "5.1a step 3", the layout benchmark), and scripts and plugins hold their addresses (C3, C4). Where one dispatch, type test or virtual call per element is paid: the script VM (5.15), the software renderer's pixel loops (5.5, after a profile), the save codec (5.12 step 6) | 5.15 |
| D10 | When performance is measured | **On the user's demand, at milestones:** no benchmark target kept in step with every change, no ledger per step | One task that is run when asked (2.11). **The hot paths keep their check** (they are critical): a change in the script VM, the pixel loops, `Common/util`, the sprite cache or the audio mixing compares the generated code or benchmarks, before and after, as STYLE.md "Performance" says. What is dropped is measuring everything at every commit: a change outside the hot paths says what it could cost and is not timed | 2.11 |
| D11 | How the script VM tells instructions apart | **The most executed ones by compares, before a `switch` for the rest** (the user, 2026-11-27, after 5.15) | A new decoded instruction that becomes frequent goes into the order of the compares, measured; no computed `goto`; more compares are not free with MSVC, so the loop's generated code is looked at first (docs/performance/script-vm-decoded.md, script-vm-engine-calls.md) | — |

## Next up

Kept current as tasks land. The open items of finished tasks are in [OPEN.md](OPEN.md). Phase 6 is local (not pushed: its history may still be rewritten); everything before it is pushed (tag `pre-phase-6`). The redesign of the engine is closed: 5.4 to 5.7 are open beside phase 6. The fork does not wait for upstream review.

| # | Task | Why now | Model / effort |
|---|---|---|---|
| 0 | **Phase 6, the editor: the user chooses what follows the MCP server's `create` and `delete`** (6.3's note lists what the server lacks, 6.4 is the next task). Decisions waiting, each written out where named: 6.0 step 2 (abstract or move the plugin surface); the unreachable upgrade steps (OPEN.md "3.4-2"); 6.1's `net48`, the laptop's .NET SDK component and a probe branch; what the editor does with a file it cannot read (6.5); the rooms' optional upgrade step (OPEN.md "6.6"). By the user: a run of the editor by hand | The load and the save are in the core | Fable designs and reviews; Opus, `high`, builds in a worktree (`.compare/helpers/60/`) |
| 1 | **4.5 + 3.6**: left `Plugins/agspalrender` (after 7.2), `Engine/gfx/ogl_headers.h`, and the compiler (`Compiler/`), which waits for a plan by function groups | Comments that say what a signature does not (STYLE.md "Comments") | Sonnet, `medium`, parallel subagents; the compiler's plan Fable |
| 1a | **F.4 Directional walking**: a run in a game, the auto-test case with the test game's next release | A game played with a stick; the design is done (WALK-DIRECTION.md) | Opus 5.5, `high` |
| 2 | **Upstream, when convenient:** U.10 (sprite renumbering, `SaveDIB`: a PR off `master`), U.11 (the dialogs' separate files, the speech numbering that never returns), U.8; under review: U.3 (#3188, #3189), U.4 (#3185), U.6 (#3192); `ags4-41-fixes` (#3227) is merged | Real defects, small | Sonnet 5.5, `medium` (U.6: the user first) |

---

## Phase 2: Mechanical normalisation

Configs: `/.clang-format`, `/.clang-tidy`, `/.editorconfig`, `DisableFormat` stubs in third-party
folders.

- [ ] **2.9 CI and pre-push time.** Left: upstream's workflows fail on the port branches; the laptop for the WSL stages; to decide, the
  `AGS_IPO` option for `prepush.py`'s own `build` tree (its links are most of the 225 s median).
  *Done when:* CI confirms a push that changes a few files in under 10 minutes.
- [ ] **2.10 Compile time as a metric, then the cost per file** (RUNTIME-SPLIT.md 9). A file of `Engine/game`
  costs about 2.4 s plus 1.1 ms per line, so the 46 small files of `script_api/` take about 122 s of the
  directory's 440 s (BASELINE.md "compile time").
  b. Lower the fixed cost (about 2.4 s of a file's 2.7 s), measured both ways, the user decides. Not pursued: C++20
     modules (the Debian 10 image's GCC 8, the hand-written projects, include-based tools and ports), ThinLTO,
     a precompiled header for the vendored libraries (LOG.md "2.10: decisions"). The order:
     1. *Any time, small* (Sonnet 5.5, `medium`): `tools_test` stops compiling Common sources of its own and
        links the `common` library (`main_game_file.cpp` alone is 6 s of the 40 s step 3 added; count the
        others). The `buildlists` stage and `Tests.App` follow. Done when the object count and the total drop
        and `tools_test` passes.
     3. *With each step of 5.1a, not as a task of its own:* the two big headers lose what they no longer
        need when their structs are split (`game_def.h` still includes `main_game_file.h`, with its own TODO,
        and through it `guimain.h` and `cc_script.h`; `game_state.h` still includes `roomstruct.h` and
        `graphicsdriver.h`, which the room fields and the viewports needed), and the game headers are looked
        at again for the precompiled header once 5.1a has settled them.
     4. *After phase 5:* the unity build of `script_api/` (46 files, about 125 s), against the precompiled
        header's result.

  *Done when:* the two numbers are in BASELINE.md and in `refactor_metrics.py`; (b) is decided with its
  measurements.
- [ ] **2.11 Runtime readings, on the user's demand** (D10: not at every step, at the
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
    before it (from LOG.md: about +0.03% of the engine's instructions each for 5.1 step 2 and
    5.1a step 4a with GCC, 0.5 ns on a file sprite's read, 0.25 ms on a save).

  *Done when:* never, as a task; a reading is done when its section is in BASELINE.md.

## Phase 3: Dead code removal

Delete first, restructure after. Each removal is a `[delete]` commit verified by the test suite and
the corpus run (1.4).

- [ ] **3.4 Legacy data-version paths** (D1). The largest deletion; one commit per step:
  5. Savegame-only dead fields (`gscript_timer`, `replay_hotkey_unused`, ...) go **only at the next
     savegame format bump** (C2).

  *Done when:* `legacy version checks` = 0, the C1/C2 fixture tests pass, a 3.6 game fails with
  a clean "game too old" error, a 3.6 project and a 3.6 `.crm` get the editor's clean message, and a
  4.0 `.crm` still imports.
- [ ] **3.6 Comment debris.** Delete commented-out code (83 lines, mostly `Compiler/test`). Triage 735
  `TODO` / 332 `FIXME` / 80 `CHECKME`: resolve, reclassify per STYLE.md, or delete; per directory,
  with phase 4.
  *Done when:* no `CHECKME`/`HACK` in a cleaned directory and every `FIXME` names its wrong case.

## Phase 4: Names and comments

File by file, most-churned first. Each file gets a `[rename]` commit verified by 1.6, then
optionally a `[comments]` commit.

- [ ] **4.2 Function names.** Engine free functions: `snake_case` 949, `PascalCase` 1,094,
  `Type_Method` 3,119 (script API). Rename snake_case to PascalCase as phase 5 restructures their
  files, not before (many will be deleted or become methods).
- [ ] **4.3 Legacy struct fields** (`GamePlayState`, `GameSetupStruct`, `CharacterInfo`, `RoomStatus`:
  `usedmode`, `disabled_user_interface`, `messagetime`) to the STYLE.md form, per struct. Safe under
  C3 (offsets); keep the script-facing name in a trailing comment when it differs. Left: the GUI's structs (5.1a step 5), the
  constants a style pass would rename (`GameState::LEGACY_*`, `GameDef::MAX_OPTIONS`...).
- [ ] **4.4 File names** to `snake_case` after their main class (`gamesetupstruct.cpp` →
  `game_setup_struct.cpp`), as `[move]` commits together with 5.3 so files move once. Left: files in place that keep a glued name,
  for instance `Common/gui/guibutton.cpp`, `Common/util/textstreamreader.cpp`, `Common/data/assetmanager.cpp`,
  `Engine/script/scriptexecutor.cpp`, `Engine/gfx/gfxdriverbase.cpp`, `Engine/media/audio/audioplayer.cpp`,
  `Engine/platform/base/agsplatformdriver.cpp`, `Tools/agsbuild/taskmanager.cpp`: at least 65 files by a scan for
  names of ten or more lowercase letters with no underscore (shorter ones, such as `guibutton`, are missed).
  A rename adds its rows to `docs/refactor/moves-4.4.tsv`.
- [ ] **4.5 Comments.** For each file of 4.1: remove history notes and author tags, fix comments
  describing old behaviour (DOS, palettes in 32-bit paths, removed functions, old versions), comment a
  declaration whose contract its signature does not show and delete the comments that repeat a name or the code
  (STYLE.md "Comments"; the user, 2026-12-02: no comment for the obvious). Each top-level directory gets a `README.md`: purpose,
  entry points, what must not depend on it. Done for the engine (`Engine/README.md`, `Engine/game/README.md`); the other top-level directories stay open. The tests have no pass of their own: their
  comments follow STYLE.md "Tests" and are fixed when a test is edited.

## Phase 5: Structure

Each task is a series of small PRs.

- [ ] **5.1 Collect the globals.** The design is `RUNTIME-SPLIT.md` 2; steps 1 to 3 are done. Left:
  4. New and refactored functions take their context as a parameter; phase 1 fixtures construct the
     contexts, which makes engine code unit-testable.

  *Done when:* `extern decls in Engine .cpp files` = 0 and the top 12 globals are reached only
  through the accessors.
- [ ] **5.4 Flatten the deepest functions** (a function's length is not debt, and a function is not split into
  helpers called once; STYLE.md "Functions and control flow"), tests first. The work is in place: early returns,
  a comment per section, a scoped block for one section's locals; a piece is extracted only when it is reused,
  needs its own test or ends state shared across a long stretch. The first-party functions nested 6 levels or
  deeper (`refactor_metrics.py`):
  - `display_speech` (548 lines, nesting 8; `Engine/game/world/character.cpp`): 365 lines without a section,
    97 lines at five levels or deeper, twelve locals alive from top to bottom.
  - `draw_gui_and_overlays` (153, nesting 6), `UpdateCharacterAnimating` (113, nesting 6).
  - `TaskManager::RunReadyTasks` and `UpdateTaskState` (`Tools/agsbuild/taskmanager.cpp`; 93 and 80, nesting 6
    and 7), `bmp_read_RLE4_compressed_image` (`Common/gfx/image_bmp.cpp`; 78, nesting 7).
  - The two in `Plugins/agspalrender` (`Raycast_Render`, `DrawStars`, nesting 8) wait for 7.2, which decides
    whether the plugin stays.

  Left as they are: `ScriptExecutor::Run` (1,143 lines, a flat switch with one case per opcode; no handlers
  per opcode family, which would be a risk on the hottest path for no gain in reading), `load_new_room` (397,
  nesting 5) and `DialogOptionsState::Begin` and `Run`.

  *Done when:* nesting ≥ 6 in first-party code outside `Plugins/`: 6 → 0. The count of long functions is
  printed by the metrics script as information and is no target.
- [ ] **5.5 Confine Allegro** (`libsrc/allegro`, ≈15k lines of C, needed only as pixel buffer and
  blitter). Steps 1 to 4 are done (AGENTS.md "Allegro is behind `Common/gfx`"). Left:
  5. [ ] **Postponed by the user** (not in "Next up"): whether `gfx/bitmap.h` stops showing `allegro.h` to the 60 files that use
     `RGB`, `BITMAP`, the global palette, the color makers, `PACKFILE` and the FLIC decoder through it (the own
     backend: `Bitmap` would hold its size and lines itself, the types get fork names); the
     library's sources that nothing reaches any more (`unicode.c`, 3,221 lines, and the path half of `file.c`
     are held only by `install_allegro`'s one `usetc` and by unreached functions).
  *Done when:* `allegro.h includes` ≤ 3.
- [ ] **5.6 Error handling.** The 179 `quit("...")` calls in subsystems become `HError` returns
  propagated to the main loop, starting with file and asset loading.
- [ ] **5.7 C leftovers.** Fixed `char[N]` buffers (123) and `sprintf`/`strcpy`/`strcat` (63) → `String`;
  `new[]`/`delete[]` (76) and `malloc`/`free` (51) → containers or smart pointers, except at
  commented C API boundaries (plugin API, SDL, OpenAL).
- [ ] **5.9 Field tables** (RUNTIME-SPLIT.md 6). Steps 1 to 4 and 6 are done. Left of step 5:
     `RoomDef` (a class that owns pixel buffers and a `UScript` with a hand-written copy: it needs those
     behind value types or as `Opaque` rows, and no user-declared special members; with 6.7e) and `GameDef` itself
     (private members in its middle, a `unique_ptr`, the GUI lists).

  *Done when:* every `XDef` and `XState` struct has its rows (the build fails for a field without one), and a
  test compares two `Game` objects built from the same `GameDef` as equal.

## Phase 6: Editor

~107k lines of C# on .NET Framework 4.7 / C# 6, plus the C++/CLI bridge `AGS.Native`
(`agsnative.cpp` 3,668 lines). Per D4, WinForms gets bug fixes only (after 6.9, the last planned UI change, so
the Avalonia port starts from a settled design); the work is a UI-free core for a
future Avalonia front end. Two blockers, removed by 6.0, 6.1, 6.3 and 6.7: `AGS.Types` and the
editor logic target .NET Framework (Avalonia needs modern .NET), and C++/CLI is Windows- and
Framework-only.

- [ ] **6.0 `AGS.Types` UI-free** (counts and evidence: EDITOR-SPLIT.md).
  2. **Plugin-facing surface** (`EditorContentPanel : UserControl`, `ContentDocument`, `MenuCommand`'s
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
  *Probe (LOG.md "6.1 probe"; its commits are the local branch `wip/6.1-probe`, not to be merged as
  they are):* the four C# projects build as SDK-style projects with MSBuild and, without `AGS.Native`, with
  `dotnet build`; identity, public API and resources of the four assemblies come out the same once two things
  are set, which no test noticed: `EmbeddedResourceUseDependentUponConvention=true` (or 77 form resources get
  their folder in the name and the forms throw at run time) and a direct package reference for Magick.NET in the
  tests. Steps, each buildable:
  2. `Editor/Directory.Build.props` (output paths, `GenerateAssemblyInfo=false`) and `AGS.Types` SDK-style at
     `net47`; `/restore` in `prepush.py`'s MSBuild call. Proof: the API and resource comparison of the probe
     (`.compare/helpers/60/s61/`).
  3. `AGS.Controls` and `AGSEditor` with `PackageReference`; proof: the resource names.
  4. The tests; the NUnit runner without `Solutions/packages` (`dotnet test` on the built DLL gave the same
     totals) in `prepush.py` and `ci.yml` (cache key, restore, the runner and the JUnit transform: **CI steps
     that no local run tries**, so a probe branch).
  5. `net48` and `LangVersion` 7.3: `AGS.Native`'s `.vcxproj` must go to v4.8 with them (MSBuild refuses a
     net47 project that references a net48 one), `app.config`'s `sku` too.
  6. Optional, `dotnet build` of the editor itself: needs preserialized resources, which add five DLLs that
     the installer's explicit file list must name. Or the editor stays an MSBuild-only project and
     `dotnet build` is for the UI-free libraries.
  7. `AGS.Types` for `netstandard2.0` and `net8.0`: 59 errors per target, all in the 13 files of 6.0 step 2.
  *To decide or set up before step 2:* the laptop's Build Tools lack the .NET SDK component
  (`Microsoft.NetCore.Component.SDK`), so its `msbuild` stage would fail; `net48` on the user's machines;
  Magick.NET 7.10.0 shows 165 advisories under NuGet's audit (upgrade or silence); the probe branch for
  step 4.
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
  *The first step* (load, save and upgrade in the core, cuts 1 to 4) is done; `InitSpritesAfterGameLoad` and
  the sprite file stay in the UI until 6.7.
  *The MCP server* (EDITOR.md): built are `get_state`, `list`, `describe`, `get`, `set`, `undo`, `redo`,
  `save_all`, `build`, `compile`, `picture`, `import_sprites`, `replace_sprites`, `create`, `delete` (characters,
  inventory items, GUIs and their controls, views with loops and frames, a room's objects). Left: `create` and
  `delete` of the other kinds (OPEN.md "6.3 MCP, `create` and `delete`"), `find_usages`, `render` of a GUI (after 6.7), `show`, `run`, a reload of the project (OPEN.md "6.3 MCP"). Still refused by `set`, each with where it is changed: a room's number and mask resolution,
  the custom property schema, the build targets, a font's file, color depth, resolution, text format, a
  script's module information.
- [ ] **6.4 Constructor injection over `Factory`** (965 references); `Factory` stays as the
  composition root only.
- [ ] **6.5 Exceptions.** Triage the 122 catch-all handlers: narrow, log or rethrow (silently
  swallowed I/O errors can corrupt projects).
  *Triage (LOG.md "6.5 triage"; one row per handler in the local
  `.compare/helpers/60/65-triage.tsv`):* 140 handlers today (134 in `AGS.Editor`, the rest in `AGS.Types`;
  about 117 at the fork point, the fork added about 20). 83 are deliberate boundaries that report to the user
  or the caller, 47 should catch specific types, 10 swallow what the user must hear. Order of work:
  1. **The four that lose data** (OPEN.md "6.5"): a sprite file that fails to load is replaced by a new empty
     one (`Tasks.cs:359`); a script, a dialog script or a translation that fails to read is empty in memory,
     and the next save writes that over the file (`Script.cs:210`, `DialogScript.cs:121`,
     `Translation.cs:79`). What the editor should do instead is the user's decision (refuse to open, or open
     with the item marked unreadable and never written).
  2. The six that hide a failed step from the user (a copy in `SafeCopyFileOverwrite`, the backup's file
     pattern, two build target copies, a component's state at shutdown, a tool start).
  3. By pattern, one decision each: wrap-and-rethrow keeps the inner exception (5); empty `catch` around a
     delete or copy narrows to the I/O types (about 14); a text-to-value default narrows to the format types
     (about 14); the color theme's setters narrow to `KeyNotFoundException` (8); `throw ex;` becomes `throw;`.
  The editor has no log of its own (no file, no `Trace`): "log" today can only mean the output panel
  (`CompileMessages`) or `ShowError`; a log file is a decision of this task.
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
  - [ ] **6.7b Editor-only utilities to C#.** Templates are AGS multi-file libraries: test the C#
    reader against templates the C++ code wrote. Icons via `BeginUpdateResource`/`UpdateResource`
    P/Invoke, Windows-only.
  - [ ] **6.7c The C library `ags_editor_native`.** *Decided (EDITOR-SPLIT.md §4):* reuse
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
  - [ ] **6.7e Switch to the C library** via a C# P/Invoke wrapper in `AGS.Editor.Core` (`net48` and
    `net8.0`), one area at a time (sprites, rooms, fonts, GUI previews), each covered by 6.6 tests;
    view and sprite drawing move to the UI at the same time.
  - [ ] **6.7f Delete `AGS.Native`.**

  *Done when:* no C++/CLI left; the native dependency is one C library built by CMake for Windows,
  Linux and macOS, and `AGS.Editor.Core` loads it on Windows and Linux in CI.
- [ ] **6.8 Avalonia front end** (after 6.3, 6.7 and 6.9), on a branch over `AGS.Editor.Core`, read-only
  views first (project tree, room viewer). Planned in its own document once the core exists.

## Phase 7: Build tools, plugins and ports

- [ ] **7.1 Make the C++ tools the only build path** (D7). 7.1a to p are done but 7.1n (MO files), dropped unless upstream asks.
  Open: tests for the thin format tools' options (`agscc`, `crmpak`, `spritepak`, `agspak`, `po2tra`);
  what stayed in the editor after 6.7d: the pre-build checks (`RunPreCompilationChecks`, missing event
  handlers), the lip-sync compiler (Pamela, Papagayo), `AudioCache` upkeep.
  *Done when:* games build through the tools on Windows, Linux and macOS; no C# build code remains.
- [ ] **7.2 Bundled plugins.** `agslua` (unchanged since 2013, own Lua and zlib) goes unless a shipped
  game uses it; `agspalrender`'s 745-line `Raycast_Render` only if it's kept; the rest build with
  CMake only (3.2).
- [ ] **7.3 Ports** (D2): each kept port (Android, macOS, Web, iOS, Linux packaging) CMake-driven and
  documented in its README. **iOS is ignored until the refactor is done** (no
  `project.pbxproj` on `ags4`, a DIY port with a forum guide). The macOS Xcode project
  `OSX/xcode/AGSKit` keeps its own source list, which no CI job builds (`macos.yml` uses CMake): it is
  kept in step by `Script/check_build_lists.py` (the `buildlists` stage), against the CMake targets.
  *Done when:* CI builds every kept port from CMake, iOS excepted.

---

## Features

New behaviour of the fork, asked for by the user; not part of the refactor and not a redesign of the engine.

- [ ] **F.2 Positions and scale with a fraction** (the user, 2026-12-01; planned, not designed). The scale of
  characters and objects is a float factor since 5.10 step 3, used as a whole percent everywhere. What is wanted,
  for a walk that moves and scales smoothly: the positions of characters and objects as floats inside the engine
  (the script's `x`, `y` stay `int`, C3), a switch per entity for rounding to whole pixels, the area scaling on
  the exact line between an area's two edges, and what a scale of 0 or below means (a manual scale is clamped to
  1 to 32767 percent today). Facts for the design: `.compare/n1/zoom-float-inventory.md` (the consumers of the
  scale, what each would do with a fraction, the hardware renderers' integer ratio, the `int16` scaled size) and
  OPEN.md "Sprite placement".
- [ ] **F.3 Exact blend modes on OpenGL** (the user, 2026-12-02; after 5.17). Done on the desktop: OpenGL's nine modes are identical to D3D11's. Left: the run on GLES2 (Web), where the cost of a copy per blended sprite and `mediump` precision in Burn and Dodge are measured (OPEN.md).
- [ ] **F.4 Directional walking** (the user, 2026-12-04; design: [WALK-DIRECTION.md](WALK-DIRECTION.md)). Steps 1 and 2 are built (`Character.PathFinder`, `Character.WalkDirection`, script API level `v400_34`).
  Left: the auto-test case (`test-walkdirection.asc`, with the test game's next release), a run in a game, the
  manual. Before F.2, which would replace the steering's own sub-pixel remainder with the position's.
- [ ] **F.7 Alpha shades in 4-bit WFN fonts** (the user, 2026-12-05; planned). A 4-bit WFN font (#3184, taken
  in `ae9dc935d`) stores a shade 0 to 15 per pixel: 0 is not drawn, 1 to 15 are drawn opaque, darker below the
  base shade and brighter above it (32-bit: R, G and B each moved by 17 per shade; 8-bit: palette entries of
  the text color's hue, `BuildPaletteShadeColors`). Nothing lets a pixel be partly transparent, so an
  anti-aliased edge only looks right on the background it was drawn for. What is wanted: a font whose shades
  are coverage, mixed with what is under the text.
  **Decided** (the user, 2026-12-05, after a proposal): **the font file says it**, not a project setting: the
  meaning of the shades is how the glyphs were drawn, so it travels with them; the extended header's `flags`
  (reserved, must be 0) gets a bit, and the reader already refuses a font with a flag it does not know
  (`kWFNErr_UnsupportedFlags`), so an engine without this step fails at load instead of drawing brightness
  shades. A setting would have taken the Editor's `Font`, a `Game.agf` element, `xml_fields.h`, the game file's
  `FFLG_` bits and the renderer, and an engine that ignores the bit draws the font wrong without a word.
  ags4 has no 16-bit games: the modes are 32-bit and 8-bit only.
  **Open, for the user:** what an alpha-shaded font does in an 8-bit game, where nothing blends. (A) a
  threshold: a shade of 8 or more draws the text color, below it nothing (a few lines, no cost; the artist of
  an 8-bit game draws a brightness font anyway); (B) per pixel the palette entry nearest to the mix of the text
  color and the pixel under it (a search of 256 entries per edge pixel, or a cache per destination index and
  shade). Proposed: (A).
  1. **The shades under a blend** (a defect upstream has too, `docs/UPSTREAM.md` line of #3184). `RenderChar`'s
     `alpha_blend` branch (scale 1) draws `BlendPixel(x, y, text_color)`, not the shaded `pixel_color`, so text
     whose color has an alpha below 255 or that has a blend mode loses its shades; at scale 2 or more `FillRect`
     gets `pixel_color` and keeps them. Fix: `pixel_color` in that branch. Test in `wfnfont_test.cpp`
     (`WFNFontText`, which builds fonts from bytes): a 4-bit glyph of two shades drawn on 32-bit with an alpha of
     128 gives two different colors. Offered upstream as a small PR (a `U.x` line).
  2. **The format.** `kWFNFlag_ShadesAreAlpha = 0x1` in `wfnfont.h`, documented in the header's format comment
     (with it the base shade index is not read: 15 is the full text color, 1 to 14 are 1/15 to 14/15 of it);
     `ReadExtendedFromFile` accepts the known bits and refuses any other; `WFNFont::ShadesAreAlpha()`. A classic
     (1-bit) font has no header flags. Tests: the flag read; bit `0x2` still refused
     (`ExtendedFontRejectsUnknownFlags` gets the new known bit beside it).
     **The bit's value is agreed with upstream first** (the format is theirs): an issue or PR on `ags4` proposing
     it, before the fork commits step 2; if upstream declines, the bit is the fork's, and AGENTS.md "Facts that
     differ from upstream" says so (a font with it fails to load in upstream's engine, by design).
  3. **The renderer.** 32-bit: a shade *s* below 15 is the text color with alpha `geta32(text_color) * s / 15`
     (rounded), drawn through the blender (`BlendPixel`, `FillRect` at a scale), so `RenderTextInternal` sets
     `DRAW_MODE_TRANS` for an alpha-shaded font even when the text is opaque and the blend mode Normal; 15 is
     drawn as today. 8-bit: the user's choice above. The stencil (`silhouette`, the automatic outline) draws
     every shade above 0, as today: an outline around a faint edge pixel is to be looked at in the run, not
     designed now. The mode is chosen once per glyph, as the depth is (`RenderChar<4>` gets a second template
     parameter or a sibling instance), never tested per pixel. The Editor's font preview (`agsnative.cpp`,
     WFN drawn in 32-bit) is checked: a mixed pixel needs the background filled before the text.
     Tests: an alpha-shaded glyph on an opaque 32-bit background gives the expected mixes for shades 1, 8 and
     15; the same at scale 2; 8-bit per the chosen behavior.
  **Not done:** a tool that writes 4-bit WFN files (none in the repository reads anything but the engine's and
  the tests' bytes); the user's fonts get the flag from the tool that makes them. No game data, project
  format, script API or save change (C1: a font without the bit reads as before).
  **Verify:** per batch `ctest --test-dir .tidy/dev -R WFNFont` (`common_test`); `RenderChar` is a pixel loop,
  so its generated code before and after, MSVC Release and GCC `-O3` (`.compare/helpers/perf`), the 1-bit
  instance unchanged and the cost of the 4-bit one in the commit message (STYLE.md "Performance"); a run in a
  32-bit game and in an 8-bit game with an alpha-shaded font, by the user (text over a picture, a semi-transparent
  text color, a blend mode, an outline, a scaled font); `prepush.py --auto --quick`. One commit per step (step 1
  stands alone), the docs (LOG.md "F.7", `docs/UPSTREAM.md` for the proposal) with the last.

---

## Later: after the planned phases

Wanted, but not before phases 3–7 are done; nothing is kept in the code to make them easier
(clean up first, rebuild legacy paths afterwards if still wanted).

- [ ] **L.1 Legacy project import.** Open a 3.5.0.8–3.6.3 project (or import one of its rooms) in the
  fork's editor without a detour through upstream's 4.0 editor. Design: a tool,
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
- [ ] **L.2 Script API compatibility** (a project is built at the level v399 or higher since 2026-12-01, LOG.md
  "The script API level floor"; this is the way up for an older script; not designed yet). Two
  candidates, alone or together:
  - *Script shims:* AGS script modules on the side. A removed or renamed API gets a drop-in
    with the old name; one whose meaning or range changed (Transparency 0-100, tint ranges) gets a new
    name and the user does a replace-all. Source projects only.
  - *A compatibility plugin* (ivan-mogilko): registers the old functions through the plugin API (C4).
    Could also serve games already compiled at an old level; native code on every port.
- [ ] **L.3 What the contract keeps out of phase 5** (RUNTIME-SPLIT.md 10; recorded, not designed):
  identity by a stable id instead of the array index in the script ABI (C3), handles instead of addresses for
  plugins (C4), blocking calls as script coroutines instead of nested game loops, one schema that generates
  both the C++ field rows and the C# properties of `AGS.Types`.
- [ ] **L.4 Review: the time a save spends starting the game it is compared with** (kept for now; LOG.md
  "5.12 step 2"). `SaveGameState` starts a whole game aside (`StartSaveBaseline`) to leave out the objects equal
  to a new game's. Measured on a private game's own save (MSVC Release, the write of the game data alone): 2.50 ms
  before it, 2.77 ms after, about 0.25 ms (10%) more per save, for a save 12% smaller. The start does more than the
  comparison needs: it copies every list and the GUIs, rebuilds the GUIs and registers every script object,
  which `ClearForRestore` then unregisters; the comparison needs the entity lists and the characters' start
  values. Ways to look at: a start of the entity lists alone, shared by `StartGame` so that the reader's game
  and the baseline cannot differ; a baseline kept between saves (it depends only on the definition, the
  configuration and the translation in use); the cost on a game with many more views and GUIs than the one
  measured. The timer and the runner are local (`.compare/helpers/512/apply_timer.py`, `time_save.py`).
- [ ] **L.5 A `GameDef` that is data only, and with it one writer of the game file** (the user, 2026-12-01: noted
  for the future; not designed). `GameDef` holds the GUI classes by value (`Guis`, `GuiButtons` and the five other
  control lists), the one place where a definition's list holds the live class: so a tool cannot make a
  `GameDef` without the GUI classes' drawing code, fonts and bitmaps (`tools_test` links about 20 more Common
  sources and `common_stubs.cpp` to read back what the tools wrote), and the header, the GUIs and the
  extension blocks, about 950 of `Tools/data/data_file_writer.cpp`'s 1,590 lines, are written by hand
  beside readers that live in Common (5.8 step 2). The way: `GameDef` holds the GUI's definition records (plain
  data since 5.1a step 5) and the engine builds the live GUI classes from them, as it does for every other
  entity; then `WriteGameData` mirrors `ReadGameData` in `main_game_file.cpp`, `GameDef::WriteToFile` writes the
  header, and the tools convert the project structs to a `GameDef`. Not sized: the form that leaves the GUI
  classes and their drawing in Common, built from the records (5.1a step 5 priced the larger one, the classes
  moved into the engine, at about 25 types and 600 to 1,000 lines, and the user stopped there). **When it pays:**
  with 6.7c, when the editor's native bridge, which draws GUI previews from these classes, is replaced; or when
  the GUI's or the extension blocks' format changes often. A separate header record that `GameDef` derives from
  (considered and not taken) would be made pointless by this.

---

## Upstream contributions

Work upstream (`ags4`) can use goes back as PRs on branches off `upstream/ags4`, in upstream's style
and without fork-only features, built in the worktree `../ags4-upstream` with
`.compare/helpers/upstream_build.py` into `.compare/up-build`, recorded in `docs/UPSTREAM.md`.

- [ ] **U.3 Pieces for #2316**: the 7.1 tools as PRs of reviewable size, along #2316's open items (4.0 room
  compiler, PO translation compiler). Upstream's `trac` stays unless the maintainers agree to remove it.
  `agsbuild`'s diagnostics move onto the Common log system (`debug::out`, #2530, ivan-mogilko's preference), so
  `--json` is a log sink. Follow-ups for the same milestone: `--version` (#3068), `agscc -I` (#3070).
  *Done when:* the pieces have no open review comments about structure.
  *Status:* #3187 and #3188 merged; #3189 open, the review of 2026-12-03 answered and pushed (`a6fc9ebd8`), its
  changes taken into the fork the same day (LOG.md U.3); `--json`, cancel and the stage split wait for #2530.
  *Later (agreed with ivan-mogilko on #3188):* one line format in `IniUtil`, a separate change off
  `master`: `IniUtil::Write` and `WriteToString` give `key = value` (`WriteToString` with `\n`), `IniFile`, which `Merge`
  and so the Editor's `acsetup.cfg` go through, gives `key=value` with the platform's line break. Until then the tools'
  `acsetup.cfg` differs from the Editor's in spaces and line breaks only.
- [ ] **U.6 `AGS.Types` property grid out (#1092, part 1).** 6.0 step 1 on `upstream/ags4`, in C# 7.3
  / .NET Framework 4.7 as upstream builds: string-form `[Editor]`/`[PropertyTab]` attributes, the UI
  editor classes and `PropertyTabEvents` into `AGS.Editor`, direct calls instead of the static GUI
  delegates, unused usings removed, the attribute-resolution guard test. No behaviour change in the
  editor and no plugin API change, which is what ericoporto asked for in #1092 and ivan-mogilko
  confirmed in #3177. Step 2 (the plugin-facing interfaces) is posted on #1092 as a design question,
  not as a PR (EDITOR-SPLIT.md §5). *Status:* #3192 open (editors in
  `AGS.Controls`, static delegates kept).
- [ ] **U.10 Sprite renumbering and the clipboard's 8-bit image** (the user, 2026-12-04; found in F.6's run,
  fixed in the fork: LOG.md "F.6", "Found in the user's run"). Four defects with the same code in `upstream/ags4`
  (`165b08e78`) and `upstream/master`; no upstream issue names them (searched 2026-12-04):
  `SpriteCache::RemoveSprite` (`Common/ac/spritecache.cpp` there) gives no image for a sprite of the sprite file
  that is not in memory, so "Change sprite number" empties the slot and the next save keeps it empty (load it
  first, as the fork does; upstream's has no dynamic sprites' branch, so the change is two lines);
  `change_sprite_number` and `change_sprite_numbers` (`agsnative.cpp`) read the flags after `RemoveSprite` cleared
  them (the alpha channel is lost); `change_sprite_numbers` never sets `spritesModified`; `BitmapHelper.SaveDIB`
  throws on an 8-bit image ("Memory stream is not expandable": no room for the palette, a BITFIELDS header
  counted). One PR off `master` (upstream merges it into `ags4`), in C++11 and upstream's style, with the fork's
  two tests (`SpriteCache.RemoveSpriteLoadsAnAssetNotInMemory` on upstream's sprite cache test, `BitmapHelperTests`
  if upstream's Editor test project builds there), recorded in `docs/UPSTREAM.md`. Not in it: `LoadDIB`'s palette
  (OPEN.md), which is read, not run. *Status:* not started.
- [ ] **U.11 The dialogs' separate files and the speech numbering** (the user, 2026-12-05; run in upstream's
  editor at `165b08e78`, LOG.md "The dialog defects of the 6.10 inventory"). Four defects with the same
  code in `upstream/ags4`; none is in `master` but the last (check `GameSpeechProcessor.ProcessScript` there):
  (a) a pass over every dialog (the speech numbering, the translation update, the voice acting script, replace
  with translation, a change of the dialog say or narrate function) sets `Modified` on dialog scripts that
  were never read from their `.dasc`, so the pane opened next shows the placeholder and a save writes it over
  the file, and the passes do not see those scripts' lines (upstream: unless a build ran before, since
  `DialogScriptConverter` loads them); (b) the numbering's changes to the dialogs' options and to a loaded
  dialog script are written by no save, since the refresh closes the dialog documents; (c) `Dialog.Properties`
  is written and read by nothing, while upstream's `Tools/data/agfreader.cpp` reads the element from the
  dialog's `.xml`; and the numbering never returns once it numbers a line of an ordinary script
  (`GameSpeechProcessor.ProcessScript` reads the original script while it writes into a grown copy: the
  fork's `b208d98ab` of 2026-11-13 with its test `ReplaceScriptStringsOfOtherLengths_Test`, to send first,
  since nobody reaches (a) or (b) through the numbering before it). Off `upstream/ags4`, in upstream's style
  and C++11's counterpart for C# (upstream's Editor is C# 6), from the fork's fixes of 2026-12-05 where the
  code is the same (upstream compiles dialogs in the editor, the fork with tools: the load of the scripts
  before a pass is the part that differs). Steps to reproduce by hand: `.compare/dlg610/by-hand.md`; the
  window driver and upstream's editor build: `.compare/dlg610/`. Not offered: upstream's numbering throwing in
  `RoomsComponent.SaveCrm` on the fork's test game (not examined). *Status:* not started.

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
| extern decls in Engine headers (5.1 step 3) | 203 | | | | the contexts and the listed exceptions: 41 variables, all in `EXTERN_ALLOWED` (met) |
| layering baseline includes (5.1 step 2) | 143 | | | | 92 now (the target of step 2 was ≤ 110) |
| `Savegame` methods in `Common/` (5.8) | 14 files | | | | 0 (met) |
| compile time, total and median per file (2.10) | MSVC 1676 to 1731 s, 2.6 to 2.7 s; GCC 1585 to 1604 s, 2.4 s | | | | not higher; latest reading, after 5.1 step 3 (MSVC, idle machine): 1754 to 1773 s, 2.68 to 2.76 s, +2.4% and +5%, accepted; the earlier ones are in BASELINE.md "compile time" |
| functions > 200 lines | 19 | | | | no target (length is not debt; 14 at the last count) |
| nesting depth ≥ 6 | 10 | | | | 0 outside `Plugins/` (8 at the last count, 2 of them in `Plugins/agspalrender`) |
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
