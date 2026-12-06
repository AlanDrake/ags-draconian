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
Reason: it was the only thing that gave the loaded game file a shorter life than the process, it was untested and
it refused to run under the editor's debugger. `agsdefns.sh` is not edited (an Editor compiles its text); its
comment for the function should say "not supported" when the header is next touched. A relaunch of the engine on
the other game file would be the way back, "Later" (LOG.md "Decisions and contract: history").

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
| D11 | How the script VM tells instructions apart | **The most executed ones by compares, before a `switch` for the rest** (the user, 2026-11-27, after 5.15) | On the i7-4790K measured, under Windows with Hyper-V, the `switch`'s one indirect jump was mispredicted at nearly every instruction (4.4–6.9 ns per dispatch, MSVC and clang-cl); the compares took 1.1–2.9 ns, and with GCC they cost nothing measurable against the `switch` (−2% to +6%). The order of the 14 compares comes from the instruction counts of two games: a new decoded instruction that becomes frequent goes into it, measured. No computed `goto` (MSVC lacks it, STYLE.md forbids new `goto`). The cause on Windows is not established (docs/performance/script-vm-decoded.md). A second machine (i7-9750H, Windows 10, hypervisor running) predicts the `switch` (1.2–1.5 ns): it is not the hypervisor alone; the i7-4790K with its hypervisor off is not tested. **More compares are not free with MSVC:** five more made every instruction about 0.6 ns slower (5.16, docs/performance/script-vm-engine-calls.md); the loop's generated code is looked at first (`.compare/helpers/516/back_edge.py`) | — |

## Next up

Kept current as tasks land. Model and effort are recommendations for an AI session. The open items of finished
tasks are in [OPEN.md](OPEN.md). Done (dates, measurements and bugs found on the way: [LOG.md](LOG.md)): phases
0–2, 3.1, 3.2 (with 3.2c), 3.3, 3.4-1 to 3.4-4, 3.5, 3.7, 4.1, 5.1 steps 1 to 3, 5.1a, 5.2, 5.3,
5.5 steps 1 to 4, 5.8, 5.9 steps 1 to 4 (step 3: the character, where it stops), 5.10 (closed with three operations left as copies), 5.11, 5.12, 5.13, 5.14, 5.15, 5.16, 2.10a, 2.10b item 2, 6.7a, 6.7d, 6.9, 7.1 (but 7.1n), F.1 (gamepad vibration, a feature), 5.17, F.3 (but its run on GLES2), F.5 (the player's preferred languages, a feature), F.6 (script names for sprites, a feature), 4.4 for the graphics drivers, 6.0 step 1, 6.6, 6.3's first step (the cuts 1 to 4), and 6.10. The commits of 2026-12-01 (5.9 step 4, 5.8 step 2, 5.10, the script API level floor): LOG.md "The commits of 2026-12-01", "The script API level floor". Left of 5.9: step 5 (`RoomDef`, with 6.7e, and `GameDef`). The fork does not
wait for upstream review: a fork-only move that would conflict with an open offer is preceded by a tag of the
pre-move tree for `port.py`. The redesign of the engine is closed, and everything up to F.6 is pushed (`770dfa6f3`, 2026-12-05, tag `pre-phase-6`, with a full CI run and a
macOS run, both green: LOG.md "The push of 2026-12-05"; the commits of phase 6 after it are local); 5.15 (the script VM
decoded at load, the one step meant to make the engine faster than upstream's) and 5.16 (a call into the engine
as one instruction) are done; phase 6 is started (2026-12-05), 5.4 to 5.7 are open beside it, and
no new redesign of the engine is opened before those. 5.17 (the graphics drivers) comes first: a cleanup of the
host ring, not a redesign. 5.5 step 5 is postponed by the user (2026-12-01), not waiting on a decision.

| # | Task | Why now | Model / effort |
|---|---|---|---|
| 0 | **Phase 6, the editor.** Done 2026-12-05: 6.0 step 1, 6.6 (the tests, `/resave`, `compare_projects.py`), 6.3 cuts 1 to 4 (`AGS.Editor.Core`: the upgrade, the load and the save run in the core, 908 editor tests, parity with the editor of `pre-6.3` on the test games and the private corpus). **By the user:** a run of the editor by hand (open, the upgrade wizard on an old project, a save). **No push yet** (the user, 2026-12-05): phase 6 goes further first, since its local history may still be rewritten; `6f1d21cdf`, the tidy fix for the red Verify run, is the first of the local commits. **Decisions waiting** (each written out where named): 6.0 step 2, abstract or move the plugin surface (PLAN.md 6.0); the unreachable upgrade steps, delete or move (OPEN.md "3.4-2"); 6.1's `net48`, the laptop's .NET SDK component and a probe branch for the CI steps (PLAN.md 6.1); what the editor does with a file it cannot read (PLAN.md 6.5); the rooms' optional upgrade step (OPEN.md "6.6"). 6.10 (the save question only when a save would change something). **The three dialog defects of OPEN.md "6.10 inventory" were run (2026-12-05): all confirmed, in the fork and in upstream's editor, and fixed here the same day by the user's decision (LOG.md "The dialog defects of the 6.10 inventory"; `b21ca22b9`, `7f4efbe20`, `5dd8d4e91`); upstream is U.11; a speech numbering that ends with an error stays as it is.** **Done 2026-12-05: the first slice of the MCP server** (PLAN.md 6.3's note, LOG.md "6.3: the MCP server's first slice"): the pipe and the stdio bridge (`AGSEditor.exe /mcp <project folder>`), `get_state`, `list`, `describe`, `get`, `set`, `undo`, `redo`, `save_all`, `build`, a command stack that a save marks, the scripts read again from disk. Two sessions of a real client (Claude Code in VS Code, on a private AGS 4 game) were run the same day and what they found is fixed. **Built 2026-12-06: F.8** (the editor links event handlers by their default names at a build, PLAN.md F.8) **and the server's second slice** (PLAN.md 6.3's note, LOG.md "6.3: the MCP server's second slice"): rooms as documents, events and custom properties, a button's image, a dialog's script name, hidden properties, undo and redo in the File menu. The user's own client ran on the real game (2026-12-06, with the first slice's texts in its conversation); its findings and the user's notes on token cost are fixed (round 3, LOG.md). Two reruns of the client in new conversations confirmed them. A cost round followed (`list` is a table, the texts are about a third shorter), and the commits. **Decided by the user (2026-12-06):** a Build EXE that fails behaves as the editor's does. **Next:** the server's third slice, design first: pictures and sprites (a sprite and a contact sheet of sprites as pictures, an import from a file or from a sheet's rectangles, a replace from a file: OPEN.md "6.3 MCP, the second slice"), then `create` and `delete`. The tool `compile` followed the same day (what Run builds before it starts the game, without the build targets: LOG.md "6.3: the MCP server's tool `compile`") | The safety net exists and the first moves hold; the load and the save are in the core | Fable 5.2 designs and reviews; Opus 5.5, `high`, builds in a worktree (`.compare/helpers/60/` has the build, parity and smoke helpers) |
| 1 | **4.5 + 3.6 on what had no comment pass**: batches 9 and 10 are done (2026-12-02 and 2026-12-03, LOG.md "Batch 9", "Batch 10": every file outside the compiler, the tests and `Plugins/agspalrender`, under the new comment rules; findings OPEN.md "4.5 batch 10"). The tests get no pass of their own (STYLE.md "Tests", 2026-12-03: their comments are fixed when a test is edited; their TODO/FIXMEs, stale names and camelCase locals were cleaned the same day). Left: `Plugins/agspalrender` (after 7.2), `Engine/gfx/ogl_headers.h` (50 lines), and the compiler (`Compiler/`), which waits for a plan by function groups. Files without a pass: `.compare/helpers/b10/untouched.py`; brief `.compare/briefs/brief-45-batch10.md` (agents never run `prepush.py`) | Comments that say what a declaration's signature does not, nothing for the obvious (STYLE.md "Comments", 2026-12-02) | Sonnet 5.5, `medium`, parallel subagents, Opus 5.5 supervises; the compiler's plan Fable 5.2 |
| 1a | **F.4 Directional walking** (the user, 2026-12-04): steps 1 and 2 done and committed 2026-12-04 (not pushed); left: a run in a game, the auto-test case with the test game's next release | A game played with a stick; the design is done (WALK-DIRECTION.md) | Opus 5.5, `high` |
| 2 | **Upstream, when convenient:** U.10 (sprite renumbering, `SaveDIB`: a PR off `master`), U.11 (the dialogs' separate files, the speech numbering that never returns), U.8; under review: U.3 (#3188, #3189), U.4 (#3185), U.6 (#3192); `ags4-41-fixes` (#3227) is merged | Real defects, small | Sonnet 5.5, `medium` (U.6: the user first) |

---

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
- [x] **0.8 The docs trimmed again** (2026-11-23; LOG.md): `AGENTS.md` 46.8 → 19.9 KB, this file 139 → 68 KB,
  `RUNTIME-SPLIT.md` 122 → 85 KB. `AGENTS.md` holds rules and the map of where things are; `RUNTIME-SPLIT.md` the
  design as built; this file what is left to do; [OPEN.md](OPEN.md) every open item, one line each, deleted when
  a later task closes it; LOG.md the dates, the measurements and the history of all of them.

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

Configs: `/.clang-format`, `/.clang-tidy`, `/.editorconfig`, `DisableFormat` stubs in third-party
folders.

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
- [ ] **2.9 CI and pre-push time.** Done: 2.9a to c (ccache, light runs, `prepush.py --auto`); 2.9d, every Windows
  build is x64 and the Linux i386 packages stay in full runs (LOG.md "2.9"); 2.9f, the time of the work itself:
  `prepush.py` runs its checks first, `--quick`, `--rerun-failed`, the `msbuild` stage builds what the paths need,
  the CMake option `AGS_IPO` for a tree of the work without whole-program optimisation, `ags_register_tests`
  (LOG.md "2.9f"). LTO stays in the verification builds (2.9e), and the auto-test game stays in the Windows
  CMake job. Left: upstream's workflows fail on the port branches; the laptop for the WSL stages; to decide, the
  `AGS_IPO` option for `prepush.py`'s own `build` tree (its links are most of the 225 s median).
  *Done when:* CI confirms a push that changes a few files in under 10 minutes. The first push measured
  12 min 15 s on a fast runner, the usual one gives about 13 (LOG.md "2.9"); with LTO and the game where they
  are, the 10 minutes need another saving or a new target.
- [ ] **2.10 Compile time as a metric, then the cost per file** (RUNTIME-SPLIT.md 9). A file of `Engine/game`
  costs about 2.4 s plus 1.1 ms per line, so the 46 small files of `script_api/` take about 122 s of the
  directory's 440 s (BASELINE.md "compile time").
  a. [x] `Script/refactor_metrics.py` reads a ninja log; the total and the median per first-party file are in
     BASELINE.md (MSVC and GCC), and each batch of phase 5 reports them before and after: 558 objects take 1676 to
     1731 s with MSVC and 1585 to 1604 s with GCC (LOG.md "2.10a").
  b. Lower the fixed cost (about 2.4 s of a file's 2.7 s), measured both ways, the user decides. Not pursued: C++20
     modules (the Debian 10 image's GCC 8, the hand-written projects, include-based tools and ports), ThinLTO,
     a precompiled header for the vendored libraries (LOG.md "2.10: decisions"). The order:
     1. *Any time, small* (Sonnet 5.5, `medium`): `tools_test` stops compiling Common sources of its own and
        links the `common` library (`main_game_file.cpp` alone is 6 s of the 40 s step 3 added; count the
        others). The `buildlists` stage and `Tests.App` follow. Done when the object count and the total drop
        and `tools_test` passes.
     2. [x] A precompiled header of stable content, kept local: `CMake/PrecompiledHeaders.cmake`,
        `ags_precompile_headers`, nine targets; first-party compile time -17%, the median per object 2.69 to
        2.08 s. On for MSVC and GCC 11+ or Clang on Linux without a compiler launcher; the verifying builds
        pass `-DCMAKE_DISABLE_PRECOMPILE_HEADERS=ON` (LOG.md "2.10b item 2", BASELINE.md "With the precompiled
        header").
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

- [x] **3.1 Dead platforms:** PSP port, plugin PSP builds and branches, `AGS_PLATFORM_OS_PSP`, pre-Windows 7
  checks in the Editor, engine and installer; the script enum value and config name stay (LOG.md).
- [x] **3.2 Duplicate build systems** (D5): the Makefiles are gone, CMake builds the engine, tools, plugins and
  `debian/` (`Plugins/agslua/Makefile*` stays until the user decides). The hand-written `Solutions/*.vcxproj` stay,
  so `Script/check_build_lists.py` (the `buildlists` stage and a step of CI's Windows build job) compares each
  `.vcxproj`'s sources with its CMake target: 26 projects, 15 deliberate differences; the editor builds without
  `Compiler.Lib`; SDL2 stays dynamically linked in the release builds (LOG.md).
- [x] **3.3 Legacy compiler** (D3): one compiler, one preprocessor (C++), no `AGS.CScript.Compiler`; `FastString`
  lives in `Editor/AGS.Editor/Utils/` (LOG.md).
- [ ] **3.4 Legacy data-version paths** (D1). The largest deletion; one commit per step:
  1. [x] **Game files:** games older than 3.99 get a clean error; `legacy version checks` 62 → 0 (LOG.md).
  2. [x] **Room files:** `kRoomVersion_LowSupport = kRoomVersion_400`; the editor refuses projects older than
     3.99.99.01 ("open and save it with the AGS 4.0 editor first"); `ReadExt_363_Objects` and LZW backgrounds
     stay, 4.0 rooms use them; pre-4.0 room version checks 3 → 0 (LOG.md).
  3. [x] **Savegames:** the pre-4.0 branches and 66 enum values are gone; pre-4.0 save version checks 82 → 10
     (LOG.md). The format itself was replaced by 5.12.
  4. [x] **Script API:** the API level is a project setting (v321 to v400_33 in a 4.0 project), so the level gate
     and the four runtime switches stay; four wrappers nothing registered are gone, a test pins the gate (LOG.md).
  5. Savegame-only dead fields (`gscript_timer`, `replay_hotkey_unused`, ...) go **only at the next
     savegame format bump** (C2).

  *Done when:* `legacy version checks` = 0, the C1/C2 fixture tests pass, a 3.6 game fails with
  a clean "game too old" error, a 3.6 project and a 3.6 `.crm` get the editor's clean message, and a
  4.0 `.crm` still imports.
- [x] **3.5 Unused functions:** confirmed by gc-sections links (GCC, MSVC, AGS.Native) and deleted: 283
  production functions and 10 test helpers; `dead-code candidates` 151 → 0, the 8 documented exceptions in
  `DEAD_CODE_EXCEPTIONS` (LOG.md).
- [ ] **3.6 Comment debris.** Delete commented-out code (83 lines, mostly `Compiler/test`). Triage 735
  `TODO` / 332 `FIXME` / 80 `CHECKME`: resolve, reclassify per STYLE.md, or delete; per directory,
  with phase 4.
  *Done when:* no `CHECKME`/`HACK` in a cleaned directory and every `FIXME` names its wrong case.
- [x] **3.7 Obsolete API stubs:** `wgt2allg.*` folded into `BitmapHelper::BlitAllegroBitmap`; the stubs of the
  five built-in plugins dropped (272 → 198 lines), those of the closed-source and defunct plugins kept with their
  reasons in the file (LOG.md).

## Phase 4: Names and comments

File by file, most-churned first. Each file gets a `[rename]` commit verified by 1.6, then
optionally a `[comments]` commit.

- [x] **4.1 Parameter and local names:** the `refactor_metrics.py` watchlist from 4,855 names to the 909 that are
  the globals of 5.1; one name per concept (`ch`, `obj`, `room_obj`, `gui`, `btn`, `dst`, `err`); 7 batches, each
  file set in LOG.md "4.1 + 4.5 + 3.6 per file" with the conventions it set.
- [ ] **4.2 Function names.** Engine free functions: `snake_case` 949, `PascalCase` 1,094,
  `Type_Method` 3,119 (script API). Rename snake_case to PascalCase as phase 5 restructures their
  files, not before (many will be deleted or become methods).
- [ ] **4.3 Legacy struct fields** (`GamePlayState`, `GameSetupStruct`, `CharacterInfo`, `RoomStatus`:
  `usedmode`, `disabled_user_interface`, `messagetime`) to the STYLE.md form, per struct. Safe under
  C3 (offsets); keep the script-facing name in a trailing comment when it differs. Done with 5.1a, per struct,
  with `Script/rename_fields.py` (STYLE.md "Commits"); a legacy field whose declaration line a commit changes gets
  its STYLE.md name in that commit or a `[rename]` beside it. Done: every struct the task names (the characters,
  the room's entities, the plain entities, `GameDef`, `GameState`). Left: the GUI's structs (5.1a step 5), the
  constants a style pass would rename (`GameState::LEGACY_*`, `GameDef::MAX_OPTIONS`...).
- [ ] **4.4 File names** to `snake_case` after their main class (`gamesetupstruct.cpp` →
  `game_setup_struct.cpp`), as `[move]` commits together with 5.3 so files move once. 5.3 renamed 154 of its 278
  moved files (`docs/refactor/moves-5.3.tsv`). Left: files in place that keep a glued name,
  for instance `Common/gui/guibutton.cpp`, `Common/util/textstreamreader.cpp`, `Common/data/assetmanager.cpp`,
  `Engine/script/scriptexecutor.cpp`, `Engine/gfx/gfxdriverbase.cpp`, `Engine/media/audio/audioplayer.cpp`,
  `Engine/platform/base/agsplatformdriver.cpp`, `Tools/agsbuild/taskmanager.cpp`: at least 65 files by a scan for
  names of ten or more lowercase letters with no underscore (shorter ones, such as `guibutton`, are missed).
  *Done for the graphics drivers* (2026-12-03, LOG.md "4.4: the graphics driver files renamed"): `Engine/gfx` and
  `Engine/platform/windows/gfx`, map `docs/refactor/moves-4.4.tsv`; a later rename adds its rows there.
- [ ] **4.5 Comments.** For each file of 4.1: remove history notes and author tags, fix comments
  describing old behaviour (DOS, palettes in 32-bit paths, removed functions, old versions), comment a
  declaration whose contract its signature does not show and delete the comments that repeat a name or the code
  (STYLE.md "Comments"; the user, 2026-12-02: no comment for the obvious). Each top-level directory gets a `README.md`: purpose,
  entry points, what must not depend on it. *Part done:* `Engine/README.md` (the rings, entry points,
  one line per directory) and `Engine/game/README.md` (the subfolders, where new code goes, the rules for script
  bindings) carry the engine; the other top-level directories stay open. The tests have no pass of their own: their
  comments follow STYLE.md "Tests" and are fixed when a test is edited.

## Phase 5: Structure

Each task is a series of small PRs.

- [ ] **5.1 Collect the globals.** 704 `extern` declarations in `Engine/`, 596 inline in `.cpp` files.
  Most shared: `game` (67 files), `thisroom` (31), `spriteset` (31), `gfxDriver` (28),
  `displayed_room` (20), `views` (18), `croom` (18), `playerchar` (17), `palette` (15), `platform`
  (13), `scsystem` (10), `objs` (10).
  The design is `RUNTIME-SPLIT.md`. A global is placed by when it dies: `GameDef` (the loaded game file, never
  written after load), `Game` (one play-through: everything a save holds), `Room` (the loaded room, owned by
  `Game`), `EngineServices` (the process). Each context has one accessor that returns the current instance
  (`Game::Current()`, `Room::Current()`, `EngineServices::Current()`), so a test or a restore can make another
  instance current; a function that uses one more than once takes a local reference at its top, which step 4
  turns into the parameter.
  1. [x] Every global declared once, in its module's header; `extern` in `.cpp` → 0, by
     `Script/collect_externs.py`; `Script/check_layers.py` fails on a new one (LOG.md "5.1 step 1").
  2. [x] **`EngineServices`** (`platform/base/engine_services.h`, host ring): the configuration, `ResPaths`, the
     platform and graphics drivers, the asset manager, the loop flags and the process-wide play values; 656 uses
     of 14 globals converted by `Script/use_context.py`; layering baseline 143 → 94 (LOG.md "5.1 step 2").
  3. [x] **`GameDef`, `Game` and `Room`:** about 6,300 uses of 150 globals converted; `extern` variables in engine
     headers 190 → 41, each in `EXTERN_ALLOWED` of `Script/check_layers.py` with its reason; the sprite cache is
     `EngineServices::Sprites`. The criterion "the median compile time per file is not higher" is not met (+5.1%
     per object, +2.4% total; the user accepts it; BASELINE.md "After 5.1 step 3", LOG.md "5.1 step 3").
  4. New and refactored functions take their context as a parameter; phase 1 fixtures construct the
     contexts, which makes engine code unit-testable.

  *Done when:* `extern decls in Engine .cpp files` = 0 and the top 12 globals are reached only
  through the accessors.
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
     `Common/gui`, and the hooks' fate is 6.7c's to decide.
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
  blitter). `Common/gfx/allegrobitmap.*` and `Common/gfx/blender.*` become the only includers of
  `allegro.h` (38 today); then decide on an own `Bitmap` backend. Guarded by 1.3's
  `bitmapdata_test`, `paletteop_test` and software-renderer screenshots.
  *With it* (D9): the software renderer's blended pixel paths call Allegro's blender
  through a function pointer per pixel (`Common/gfx/allegrobitmap.cpp`, the single-pixel path read; the blit
  and sprite loops not yet). Profile the auto-test game and the corpus game on the software renderer first;
  loops per span replace the per-pixel call only where the profile shows the cost.
  1. [x] **Includes, text, paths, blender setup, start-up** (2026-12-01; LOG.md "5.5 step 1"). The
     count of includes understated the use: 44 files included an Allegro header, 74 used its identifiers, most
     through `gfx/bitmap.h`. Now 5 files include one: `Common/gfx/bitmapdata.h` (`RGB`, `PALETTE`, the
     constants), `allegrobitmap.h` (`BITMAP`), `blender.cpp`, and two that step 4 took off the list. No first-party
     code calls Allegro's text or file-name functions: text is read by `Utf8` (the `...Lenient` functions give
     what Allegro's decoder gave, proven over every sequence), paths by `Path`; a blender is set through
     `gfx/blender.h`, the library started and the pixel formats set through `BitmapHelper`. No new class.
  2. [x] **The profile** (same entry): in a private AGS 4 game on the software renderer 56 to 58% of the main
     thread's busy samples are in blenders called per pixel, all through one path (`TransBlendBlt`,
     `_linear_draw_trans_sprite32`); nothing in the auto-test game or an 8-bit game. The condition for a loop per
     span is met for that path.
  3. [x] **The blenders' divisions; the loop per span measured and not taken** (2026-12-01; LOG.md
     "5.5 step 3"). The cost of that path is not the call per pixel (about 1 ns of 6 to 34) but the divisions by
     an alpha inside the blenders. They are multiplications by a table entry now, with the same result for every
     input: 1.4 to 2.1 times faster per pixel with MSVC and GCC, and the private game's engine CPU time on the
     software renderer 29% lower. A loop per span on top of it changed that time by less than the difference
     between two takes, so `TransBlendBlt` keeps Allegro's loop.
  4. [x] **The Editor's GDI drawing and the tools' inline glue** (2026-12-01; LOG.md "5.5 step 4"). The
     Editor draws its previews through four Windows-only functions of `BitmapHelper` (`CreateGdiPalette`,
     `SelectPaletteIntoGdi`, `DrawToGdi`, `StretchToGdi`), each holding the library call the Editor made;
     the glue file of the tools' partial build of the library lies beside the library. Three files include
     `allegro.h` or a header under it, all in `Common/gfx`; `allegrobitmap.cpp` includes `winalleg.h` on
     Windows for the four functions.
  5. [ ] **Postponed by the user** (2026-12-01, after steps 1 to 4; not in "Next up"): whether `gfx/bitmap.h` stops showing `allegro.h` to the 60 files that use
     `RGB`, `BITMAP`, the global palette, the color makers, `PACKFILE` and the FLIC decoder through it (the own
     backend: `Bitmap` would hold its size and lines itself, the types get fork names); the
     library's sources that nothing reaches any more (`unicode.c`, 3,221 lines, and the path half of `file.c`
     are held only by `install_allegro`'s one `usetc` and by unreached functions).
  *Done when:* `allegro.h includes` ≤ 3 (42 before step 1, 6 after it, 4 after step 4: three files, and the
  metric counts lines; `blender.cpp` has two, its second being the library's internal header, which
  refuses to come before `allegro.h`).
- [ ] **5.6 Error handling.** The 179 `quit("...")` calls in subsystems become `HError` returns
  propagated to the main loop, starting with file and asset loading.
- [ ] **5.7 C leftovers.** Fixed `char[N]` buffers (123) and `sprintf`/`strcpy`/`strcat` (63) → `String`;
  `new[]`/`delete[]` (76) and `malloc`/`free` (51) → containers or smart pointers, except at
  commented C API boundaries (plugin API, SDL, OpenAL).
- [x] **5.8 Each format described once, in its layer** (RUNTIME-SPLIT.md 4). A component describes itself in
  the formats that live with it: the game file through the record's own methods, and the save format through its
  field rows (5.9, 5.12). No step here adds a file (a file costs about 2.4 s to compile, 2.10).
  1. [x] Common's save code gathered into the engine's save directory (LOG.md "5.8 step 1"); the file
     `savegame_components.cpp` it went to is gone since 5.12 step 5, and no `Savegame` method is left in
     `Common/`: the GUI's went when the "GUI" block became records (5.1a step 5 part 2).
  2. [x] **The game file's writers in Common, for the records the tools can link:** characters, inventory items,
     cursors, views, audio clip types and audio clips write themselves (`WriteToFile` beside each reader; the
     tools convert their project struct and call it; every `game28.dta` of eight projects byte for byte as
     before; `GameCompatRecord.*` and `GameCompat.RecordsAreWrittenAsTheyWereRead` guard C1 without the engine;
     LOG.md "5.8 step 2"). **The header, the GUIs and the extension blocks stay written by hand in
     `Tools/data/data_file_writer.cpp`** (the user, 2026-12-01): their writers would be methods of `GameDef` and
     of the GUI classes, and the tools cannot link a `GameDef`, which holds the GUI classes by value; the
     tools' round-trip tests and the build parity guard the two sides. The way to the rest is L.5.
  3. Optional: layout rows for the game file (RUNTIME-SPLIT.md 6), when a record's code is touched anyway.

  *Done when:* no `Savegame` method is left in `Common/`; every record of the game file that the tools can link
  has its writer beside its reader; build parity holds; the engine's and Common's file counts are not higher
  than before. (Until 2026-12-01 it asked that `data_file_writer.cpp` write no stream: L.5.)
- [ ] **5.9 Field tables** (RUNTIME-SPLIT.md 6). One row per data member of a struct, in its source file
  (`Field<&CharacterDef::Baseline>("Baseline")`, `Common/util/field_table.h`), in the style of `xml_fields.h` and
  `script_binder.h`. From the rows: comparison and dump of two objects (tests, the check of a restore, later an
  inspector) and the save format (5.12). A row is a name, a member and a role (`Saved`, `FromDefinition`,
  `Derived`, `Transient`, `Opaque`), with no default, range, script exposure or change hook in it; the compiler
  counts the struct's members against the rows, so a field without a row does not build, which makes every
  `XDef` and `XState` an aggregate; no schema file; the script properties that only read or write a member or a
  flag bit are bound from the member in the binder; the drift check of `agsdefns.sh` needs no rows.
  1. [x] **The mechanism and the character:** `field_table.h`, the tables of `CharacterDef`, `CharacterState`,
     `AnimFlowParams` and `ViewAnimateParams`, the tests `FieldTable.*` (LOG.md "5.9: the design and step 1").
  2. [x] **The character whole:** the graphic space is a member of the state (`CharacterState::Space`, and
     `RoomObjectState::Space`; the live classes declare no data), the definitions' event tables are compared
     (`game/script_event_fields.h`, eleven rows `FromDefinition`), and `Character::UpdateDerivedValues` computes
     the seven `Derived` fields and the graphic space for the update and for a restore, with a test that compares
     them after a restore. `GetEvents()` stays: the game file's reader is one template over the definitions and
     the GUI classes, whose `Events` is behind that accessor (LOG.md "5.9 step 2").
  3. [x] **Script properties bound from the member, the character:** `FieldGetter`, `FieldSetter`, `FlagGetter`
     and `FlagSetter` in `script_binder.h`; `Script/bind_fields.py` converts a type's rows and converts a
     function only when the template's code is identical to it; 74 of the character's 139 property functions
     are rows without a function (`character.cpp` and `character.h` 570 lines shorter), each proven in the
     objects and in the Release executable by `Script/compare_bindings.py` (LOG.md "5.9 step 3"). **It stops at the
     character** (the user, 2026-12-01): the tool as it is would convert 6 more functions (`AudioClip`) of 855,
     since the other properties resolve a handle, call an accessor or read a context, which would need other
     templates; the 6 stay functions.
  4. [x] **The drift check of `agsdefns.sh`:** `ScriptApiHeader.*` in `compiler_test` compiles the header in
     every configuration a project can choose and compares its imports with
     `Engine/test/data/script_exports.txt` (every import registered, a `readonly` attribute without a setter,
     every registered name declared); the names that fail are in
     `Engine/test/data/script_api_drift.txt`, each under its reason, and the list is exact. Five defects of the
     header and the registrations found (LOG.md "5.9 step 4"), decided by the user and fixed on 2026-12-01: a
     project is built at the level v399 or higher and the header has no gate below it, `Dialog`'s property
     functions are its methods, `Game.UseNativeCoordinates` is gone, `Object.LightLevel` stays readonly (LOG.md
     "The script API level floor").
  5. **Each struct as 5.1a splits it**, its rows written when its fields have their final names. Done: the
     room's entities and shared parts, `RoomState`, `MoveList`, the overlays' states, the ten plain definitions,
     their states, `GameState` (154 rows), the GUI's records, lists of structs compared element by element
     (LOG.md "5.9: the design and step 1", "5.12 steps 4 and 5", "5.1a step 4"; RUNTIME-SPLIT.md 6). Left:
     `RoomDef` (a class that owns pixel buffers and a `UScript` with a hand-written copy: it needs those
     behind value types or as `Opaque` rows, and no user-declared special members; with 6.7e) and `GameDef` itself
     (private members in its middle, a `unique_ptr`, the GUI lists).
  6. [x] The member-pointer trait is written once, `Common/util/member_pointer.h`, for the field tables, the
     tools' XML rows and the binder (with step 3).

  *Done when:* every `XDef` and `XState` struct has its rows (the build fails for a field without one), and a
  test compares two `Game` objects built from the same `GameDef` as equal.
- [x] **5.10 Shared parts, the logic** (RUNTIME-SPLIT.md 7). The shared structs exist (5.1a step 2); what
  follows is the logic over them: one implementation each of the view animation tick and its start, the move along a path, the graphic
  property setters (tint, light, opacity, scaling, rotation), the blocking rectangle and the
  `Run...Interaction` dispatch, used by characters, room objects, and where they have the part animated
  buttons, overlays and GUI objects. The types differ today (scale as percent or factor, flag polarity, the
  "none" values, default anchors, which setters mark the object changed), so each part starts with tests that
  pin today's behaviour per type (ground rule 3), and each difference removed is a behaviour commit the user
  decides. The script functions stay per type (C3) and call the shared code.
  1. [x] **Today's behaviour pinned per type** (74 tests: `GameInteractions.*`, `GameAnimations.*`,
     `ObjectAnimation.*`, `OverlayAnimation.*` and new ones in `LoadedRoom.*` and `OverlayLayout.*`; a script
     fixture whose functions record that they ran, `RecordingScripts`), from an inventory of the five operations
     read in the code (LOG.md "5.10 step 1"). Not pinned: every `quit`, the cursor's animation, frame sounds,
     what needs the pathfinder or the masks.
  2. [x] **The `Run...Interaction` dispatch once** (`RememberUsedInventory`, `RunModeInteraction`,
     `IsInteractionAvailableFor` in `game/event.cpp`; the four callers 116 lines before, 17 and 61 shared after);
     `RunRegionInteraction` is no cursor dispatch and stays, the global `IsInteractionAvailable(x, y, mode)` keeps
     its copy (not pinned: it needs masks).
  3. [x] **The differences between the types, decided by the user (2026-12-01)**, each a behaviour change with its
     pinned test (the numbers are the tests' `D<n>`; LOG.md "5.10 step 2"):

     | # | The difference that was | Now, for every type |
     |---|---|---|
     | D1 | after `OnceAndReset` a button and an overlay stayed on the last frame | the frame where the animation stopped is shown: the loop's first one (the getters after the end, and the button's lost mouse-over and pushed graphics, are as they were) |
     | D2 | an object, a button and an overlay ran a frame's sound and event at every step | only when the step changed the frame number, as a character (a step into the next loop on the same number runs nothing) |
     | D6 | a disabled character with a bad loop quit; a character without a view quit | a refused `Character.Animate` warns and changes nothing, as an object's (a button's and an overlay's view is an argument: an invalid one quits as before) |
     | D7 | `Object.AudioSpeed` kept a negative value | clamped to 0 |
     | D9 | the animation wait was 16 bits on objects and buttons | an `int` |
     | D12 | `Object.MovePath(eBackwards)` put the object on the path's first point | on its last, where the move starts |
     | D13 | a request that goes nowhere (a null array, a path of one point or of two equal ones, a destination where it stands) left an object's move going | it stops the move in progress, as a character's |
     | D14 | a second `Object.Move` left the first move list allocated and `Object.MotionPath` on it | the move in progress is released when the new one starts |
     | D15 | `Object.SetLightLevel` was not clamped | clamped to ±255 |
     | D19 | `Button.GraphicFlip` kept the low bits of any number | validated, as `Overlay.Flip` |
     | D20, D21 | an object's blocking rectangle was one row shorter by default and for an odd height, and -4 wide before its first scaling | the character's rows (Y-2..Y+3 by default, the set height exactly); the sprite's width as the fallback |

     Kept as they are: D16 (the overlay's zeroed tint values), D17 for overlays and GUIs (any scale factor,
     negatives too). By type, no decision: D3, D4, D5, D10, D22, D23. Not seen by a script or a player: D8, D11,
     D18.
  4. [x] **One implementation where the decisions allow it:** the view animation's tick of objects, buttons and
     overlays (`StepViewAnim` beside `CycleViewAnim`; the character keeps its own: speech, idle and its wait at the
     end sit inside it) and the blocking rectangle (`BlockingRectAt`, `walkable_area.cpp`;
     `Character::get_blocking_top` and `get_blocking_bottom` are gone).
  5. [x] **D17, the scale of characters and objects as a float factor** (the user, 2026-12-01: "all scales in
     float, 1.0 is 100%"; LOG.md "5.10 step 3"): `GraphicState::Scale` and the character's `OffsetScale` (were
     `Zoom`, `OffsetZoom`, a percent). **The base only:** every consumer keeps its integer arithmetic on the
     nearest whole percent (`ScalePercent`, `ScaleFromPercent`, `entity_state.h`), the area scaling and the
     script's `Scaling` stay whole percents, a manual scale stays 1 to 32767 percent, so nothing a player or a
     script sees changed. Save revision 5; revision 4 is refused. What uses the fraction is F.2.
  6. **Left as copies, by the code's measure, and 5.10 closed with them** (the user, 2026-12-01): the tint family
     (one implementation was longer than the copies), the two move starts (too different), the animation's start
     (no line saved). "5.10 defect 3" is in OPEN.md.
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
  deleted (D8) and a file with upstream's signature is refused (`kSvgErr_OtherEngineFormat`). The corpus game's
  save: 26,244 bytes in the old format, about 25,870 now. The codec parses from a buffer (block of 300 views and
  200 characters: write 2.61 to 1.46 ms and read 2.72 to 2.01 ms, MSVC). The steps: 1 the mechanism and the
  blocks with tables, 2 only what differs, 3 what no save held and the lists' script names, 4 the room blocks as
  records, 5 the legacy reader deleted, 6 the codec (LOG.md "5.12 step 1", "step 2", "step 3", "steps 4 and 5",
  "step 6"). The values still narrowed to 16 bits for the old format's sake are in OPEN.md.
- [x] **5.13 The save readers hardened:** a restore's error means that the game goes on, so a save is checked
  while it is read: the readers that trusted a saved index, a restored room object's and character's view
  numbers, `Game.SetAudioTypeVolume`, `AGSDeSerializer` (LOG.md "5.13 step 1", "5.13 the restored character's
  numbers"); a fuzz target for `ReadSaveIntoGame` (`Engine/test/save_fuzz.cpp`, `prepush.py --only fuzz`) that
  found a heap overflow in every file reader (a string's negative length) and unbounded sizes, counts and handles, all fixed; 30 minutes, 220,515 inputs, no finding
  (LOG.md "5.13 step 2"). Not fixed: a float past `int`'s range converted to `int` (no fix: a saturating
  conversion cost too much on the hit test; LOG.md); a saved enum's number kept whatever it is (OPEN.md).
- [x] **5.14 A test that guards `Game::ExchangeContents`:** `GameEntities.ExchangedGamesHoldEachOthersContents`
  changes every exchanged member of two games, exchanges and compares both ways; each of the 101 statements of
  `ExchangeContents` that exchange, rebind or fix up something fails a test when taken out (19 did not before). The
  test guards the members it changes: a member added later is changed there by hand, and the `static_assert` on the
  size stays the only notice of one (LOG.md "5.14").
- [x] **5.15 The script VM: bytecode decoded at load** (D9;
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
  *Status (2026-11-27):* done and committed, not pushed (`docs/performance/script-vm-decoded.md`, LOG.md "5.15").
  The games' VM time per instruction: −47% (the auto-test game) and −44% (the private game), MSVC; the benchmark
  2.0× to 5.6× faster with GCC. The compares before the `switch` stay (D11); calls into the engine are 5.16.
- [x] **5.16 The script VM: calls into the engine** (D9; `docs/performance/script-vm-decoded.md` "Not done").
  After 5.15. A call into the engine is the push of each argument onto the call stack (`SCMD_PUSHREAL`), the
  count (`SCMD_NUMFUNCARGS`), the import loaded (`kScmd_LitToRegImport`, a lookup of the import table), the object
  for a method (`SCMD_CALLOBJ`), the call (`SCMD_CALLEXT`) and the drop (`SCMD_SUBREALSTACK`). These instructions
  are 12–18% of what the two games execute. The call itself still converts every argument to a plain pointer
  (`DirectPtr`), calls through a function pointer with an array of 32-byte `RuntimeScriptValue`s that the binder
  unpacks (`script_binder.h`), returns a 32-byte value and tests the error state. 5.15's timing build stops its
  clock around the call, so its numbers hold none of this.
  1. **Measure first:** a timing build in the harness of 5.15 (`.compare/helpers/515`) that times the call path
     apart from the engine function's own body, from `SCMD_CALLEXT` to the function's entry and back, with the
     instructions that prepare it. Counted by kind: static function, method, plugin function, and the number of
     arguments. Run on the benchmark (`call-engine`, with a case per kind) and the two games, MSVC. Result: ns
     per call, and the share of a game's script time spent on the way into the engine and back.
  2. **Design, with the user, if step 1 shows a share worth it.** What can be decided at load: whether the
     import is a static function, a method or a plugin function, and its address, written into the code in place
     of the import's index. The arguments are pushed with other instructions in between, each computed first, so
     the sequence is not one instruction as `kScmd_LocalRead` is. What can go from each call: the import table's
     lookup, the type tests of `SCMD_CALLEXT`, the conversion of arguments that are already plain values, copies
     of 32-byte values. What must not change: the script API's names and signatures (C3); a plugin function is
     still called with `intptr_t` arguments through `CallPluginFunction` (C4). A change of the binder's
     signature is free (internal), but it touches every generated wrapper: its compile time and code size are
     part of the design.
  3. **Build and measure** as 5.15 was: before and after, the benchmark and both games, MSVC and GCC.
  *Done when:* step 1's numbers are recorded and the user has decided on step 2; if it is done, its design is
  agreed, its time per call and the games' script time are recorded before and after, and every test and both
  games pass.
  *Status (2026-11-27):* step 1 is done (`docs/performance/script-vm-engine-calls.md`, LOG.md "5.16"): a call
  costs 27–122 ns with MSVC on the i7-4790K, 18–69 ns on a second machine and 7–29 ns with GCC there; the way into
  the engine and back is about 20–25% of the auto-test game's script time and 11–14% of the private game's, most
  of it the preparing instructions, not `SCMD_CALLEXT`. A first change (those instructions in the compare chain)
  is rejected: calls 30–43% cheaper on the i7-4790K only, every other instruction 15–25% slower with MSVC, because
  the loop's registers were allocated differently. **Step 2 waits for the user's decision.** What step 1 says for
  its design: remove instructions from a call (the count, the import load and the drop folded into the call
  instruction) and do not grow the loop; any change of the loop is looked at with
  `.compare/helpers/516/back_edge.py` before it is timed; the timing build must count per call, not per
  instruction, and game timings on the second machine are not trusted yet.
  *Status of step 2 (2026-11-27): done and committed, not pushed; the user kept it after its numbers.* A call of
  a function of the engine or of a plugin is one instruction, decided when the imports are resolved (`kScmd_CallStatic`,
  `kScmd_CallMethod`, `kScmd_CallPlugin`, and `kScmd_CallObjMethod` with the object's instruction; the function's
  address in the code; `RuntimeScript::DecodeEngineCall`): a method's call is one instruction where it was five.
  Its code is a function of its own (`ScriptExecutor::CallDecoded`, `NOINLINE`, given the position): in the loop
  it cost every instruction, as in step 1. With MSVC a call is 16–51% cheaper in the benchmark on the i7-4790K
  (20–33 ns) and 13–35% on the second machine, and the auto-test game's script time 3–5% lower on both; **every
  other instruction is 1–5% slower on the i7-4790K** in this build, and 1.5–2% with GCC (where the loop's code
  lies, with the same instructions in it). The binder is not touched. Tests, both games and `prepush.py --auto`
  pass. Open (OPEN.md): that cost.
- [x] **5.17 The graphics drivers: the filters as data, D3D9 retired, the shared code once** (the user,
  2026-12-02). Measured (2026-12-02, function bodies compared by name): the three hardware drivers share 74
  member functions, about 5,850 lines in the three copies; 21 are identical in all three (about 390 lines), 616
  lines are at least 0.85 alike in all three and 1,585 at least 0.70; D3D9 and D3D11 alone share 1,264 lines at
  0.85; `RenderTexture` (about 300 lines in each) is 0.40 to 0.55 alike. The filters are 15 files, 749 lines: a
  nearest and a linear class per renderer (D3D11 uses D3D9's) whose only content is an id, a name and whether the
  sampling is linear. `SetFilteringForStandardSprite` and `SetSamplerStateForStandardSprite` have no caller,
  `UseLinearFiltering` and `NeedToColorEdgeLines` ask the same thing, `SetTranslation` returns its argument
  (`_filterRect` is written and never read), and `Initialize`, `UnInitialize`, `MinScale`, `MaxScale` and
  `ScalingGfxFilter::_scaling` do nothing; the four factories repeat the filter list.
  1. [x] **The screenshot comparison first** (ground rule 3; done 2026-12-02, LOG.md "5.17 steps 1 to 3a"). The auto-test game's 70 or so screenshot checks cover
     texture updates, GUI, text and overlays, not tint, light level, blend modes, rotation, shaders, fades, gamma
     or render targets. A local scene matrix (`.compare/render-matrix`): every blend mode; tint at saturation 0,
     128 and 255 with luminance; light levels from -255 to 255; the four flips; rotation about a pivot; nearest
     and linear filter with smooth scaling on and off; opacity; a custom shader with constants and a second
     sampler; render to texture; `FadeOut`, `TintScreen`; gamma below and above 100 in a window; camera zoom; the
     screen read back at native and window size. Each case is saved per renderer (`--windowed --background`, an
     absolute `--user-data-dir`) and compared byte for byte with the baseline engine's; a case that differs
     between two baseline runs is left out. The references stay in `.compare/render-refs/`, never in the
     repository (they depend on the GPU and its driver). D3D11's exact blend modes are compared with Software's.
     Brief: `.compare/briefs/brief-517-1-matrix.md`; the laptop (`ssh ags-laptop`, Intel UHD 630) gives a second set.
  2. [x] **The filters as data** (the user's choice; `1a613cae1`, 2026-12-02): `GfxFilterInfo` gains `Linear`; the two infos (`StdScale`,
     `Linear`: config values, C6) are one table in `gfxfilter.cpp`; no filter classes; the factory's filter
     functions once, in `GfxDriverFactoryBase`; each driver turns `Linear` into its API's value in one place
     (D3D11 no longer tests D3D9's constants). 15 files to 2; the build lists (CMake, `Solutions`,
     `OSX/xcode/AGSKit`). Checked: the matrix with both filters, the setup dialog's list, `gfx_filter=Linear`
     from the config, the `emscripten` and `linux` stages (GLES2). Brief: `.compare/briefs/brief-517-2-filters.md`.
  3. [x] **D3D11 does what D3D9 does** (upstream #3115 and the code, 2026-12-02). *3a done* (`f43e5efdf`): the
     gamma below; the gamma is, by the user's choice, a display adjustment in D3D11 and OpenGL,
     drawn on the screen frame only (not in render textures, screenshots or the fade's snapshot). *3b done*
     (2026-12-03, LOG.md "5.17 step 3b"): the recovery below, and the return to exclusive fullscreen after alt-tab,
     which the user's checks found missing (with the window minimized on Alt+Tab and its border kept across
     Alt+Enter); a real TDR and a disabled adapter recover on the laptop. Remote Desktop skipped (the user: not a
     real scenario).
     - *The fake gamma* (`RenderSoftwareGamma`, as D3D9 and OpenGL have it; the user): the hardware gamma ramp,
       which works in exclusive fullscreen only, goes.
     - *Recovery after the device is removed* (the user: as D3D9 recovers). What D3D9's reset handles (leaving
       exclusive fullscreen, a locked screen, another program's mode change) does not lose a D3D11 device: the
       swap chain leaves fullscreen and must return to it, which is tested, not coded. What removes a D3D11
       device (a GPU hang, a driver update or crash, a disabled adapter) loses every resource, and D3D11 has no
       managed pool that keeps a copy as D3D9's does; today it throws and the game ends. Recovery: the device,
       the swap chain and the device objects made again; the driver's own textures (screen, render targets,
       effects) made again in place, empty, as D3D9 makes its render targets; the render loop catches the
       driver's exception, as it does `Ali3DFullscreenLostException`, drops the draw caches as a restore does
       (`clear_drawobj_cache(false)`, `texturecache_clear()`), so every sprite's texture is made again from its
       bitmap, and retries the frame. Tested with `dxcap -forcetdr` and an adapter disabled and enabled while a
       game runs.
     - *Tested*, as #3115 asks: render targets across a window resize, a fullscreen toggle and a DPI change;
       alt-tab, a locked screen and Remote Desktop in exclusive fullscreen.
     - Kept: feature level 10.0 as the floor (a DX9-class GPU falls back to OpenGL or Software); a partial
       `ClearRectangle` skipped without D3D 11.1 (every frame is redrawn).
     Briefs: `.compare/briefs/brief-517-3a-gamma-shaders.md` (the gamma), `brief-517-3b-recovery.md`.
     *3c done* (2026-12-03, LOG.md "5.17 step 3c"), *found by step 1's comparison* (the renderers' own defects,
     before D3D9 goes): D3D11's tint is its own (object tint 95 from Software, D3D9 and OpenGL 2) and must match
     D3D9's; OpenGL takes the filter only in
     `SetupViewport`, so the Linear filter does nothing at screen resolution (it is set after the viewport); OpenGL's
     screen read-back at screen resolution reads the front buffer (black while the session is locked or the display
     off: re-render and read the back buffer, as for the gamma); the UI-layer read-back (`eRenderLayerUI`) is black
     on the hardware renderers. With them: a layer read-back left its partial frame for the next read-back, and
     OpenGL's copy of the screen took the screen's junk alpha (the laptop's Intel driver).
  4. [x] **D3D9 deleted** (`[delete]`, about 3,240 lines with `tintshader.*` and its setup entry), so step 5 shares
     between two drivers and nothing between D3D9 and D3D11. With it, not before (while D3D9 exists, `D3D9` means
     D3D9): the default on Windows becomes D3D11 (`config_defaults`, the order of `GetGfxDriverFactoryNames`);
     `D3D9` in an `acsetup.cfg` or a project is read as D3D11 (C5, C6); CI's Windows jobs run D3D11 (a probe
     branch, then one full run). Upstream's D3D9 commits become "not taken" in `docs/UPSTREAM.md`.
     *Done* (2026-12-03, LOG.md "5.17 step 4"): with the driver went what only it used
     (`D3DCompiler.lib`, `AGS_HAS_DIRECT3D`, `Ali3DFullscreenLostException`, `ShouldReleaseRenderTargets` and
     `release_drawobj_rendertargets`); `D3D9` is read as D3D11 by the engine's
     `load_common_config`, the Editor's `GraphicsDriver` conversion and the tools' `MakeGfxDriverConfig`. CI's
     Windows jobs ran Direct3D 11 on the probe branch `probe-5.17-4`, every job green.
  5. [x] **The shared code of D3D11 and OpenGL:** a class template between `VideoMemoryGraphicsDriver` and the
     drivers (`VideoMemoryDriverT<TDriver, TBitmap, TBatch>`) holds the draw lists, their backups and the
     functions alike in both; a per-sprite hook reaches the driver through the template parameter, not a new
     virtual call; the `Bitmap` classes' common members go to `BaseDDB`. Then `RenderTexture`: what to draw (the
     shader, the tint and light constants, the alpha, each tile's quad, flip and transform, the area under the
     quad that a blend mode reads) is computed once; each driver issues its own calls and keeps its blend states.
     Before it: upstream's pending renderer fixes taken, the tree before the moves tagged for `port.py`, the moves
     in a `.tsv`. Proof: the matrix and a per-function compare of the Release `ags.exe` (`.compare/55`), MSVC and
     GCC; `RenderTexture` runs per sprite and frame (STYLE.md "Performance"), so its generated code or a frame
     time on a scene with many sprites is compared before and after.
     *Done* (2026-12-03, LOG.md "5.17 step 5"; the user chose the bitmaps' common members in a template
     `VideoMemoryDDB<TTexture>` between `BaseDDB` and the two hardware bitmaps, so the software bitmap keeps its
     layout, and `RenderTexture`'s shared part as data the drivers read, the blend modes as one table
     `kBlendModeDraws`): `Engine/gfx/videomemorydriver.h`; upstream had no renderer fix pending; the moves in
     `docs/refactor/moves-5.17.tsv`, read by `port.py where`; the tree before them is the tag `pre-5.17-5`.
  6. [x] The software renderer shares only the draw-list bookkeeping: looked at last, taken only where it is the
     same code. *Done* (2026-12-03, LOG.md "5.17 step 6"): nothing taken, by the user's choice. The base already
     holds the batch descriptions and their ranges; what is the same code is three one-line functions over a
     list whose element type differs per driver.
  Then F.3, then 4.4's renames of the `Engine/gfx` files, so that they move once.
  *Done when:* one filter table; no D3D9; D3D11 has the fake gamma and recovers from a removed device; what the
  two drivers share exists once; the matrix and the auto-test game pass on Software, D3D11 and OpenGL.
  *Status (2026-12-03):* done, steps 1 to 6 (LOG.md "5.17 steps 1 to 3a", "5.17 step 3b", "5.17 step 3c",
  "5.17 step 4", "5.17 step 5", "5.17 step 6"); F.3 followed (LOG.md "F.3").

## Phase 6: Editor

~107k lines of C# on .NET Framework 4.7 / C# 6, plus the C++/CLI bridge `AGS.Native`
(`agsnative.cpp` 3,668 lines). Per D4, WinForms gets bug fixes only (after 6.9, the last planned UI change, so
the Avalonia port starts from a settled design); the work is a UI-free core for a
future Avalonia front end. Two blockers, removed by 6.0, 6.1, 6.3 and 6.7: `AGS.Types` and the
editor logic target .NET Framework (Avalonia needs modern .NET), and C++/CLI is Windows- and
Framework-only.

- [ ] **6.0 `AGS.Types` UI-free** (counts and evidence: EDITOR-SPLIT.md).
  1. [x] **Property grid out** (also U.6; done 2026-12-05 in the shape of upstream's #3192, LOG.md "6.0 step 1"):
     the UI editor classes, `StringListUIEditorControl`, `PropertyTabEvents` and `event.bmp` are in
     `AGS.Controls` (which `AGS.Types` does not reference), and the 112 `[Editor]` and 11 `[PropertyTab]`
     attributes name them by string through `EditorTypeNames` (`AGS.Types/PropertyGridExtras`); the base type's
     name is fully qualified, or the grid drops the editor silently. The static GUI delegates stay, as
     upstream's review asked (controls must not know `GUIController`); `Utilities.PaintColorBlock` stays in
     `AGS.Types` until step 2. `PropertyGridAttributesTests` resolves every attribute string with
     `Type.GetType` and fails on a `UITypeEditor` or `PropertyTab` left in `AGS.Types`. No plugin API change
     but for a plugin that names the editor types.
     *Open design note, to evaluate when step 2 is done and before 6.8, not earlier:* the string
     attributes still let the model name its WinForms editors; semantic attributes plus a host-side
     `TypeDescriptionProvider` would remove that (EDITOR-SPLIT.md §5).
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
  *Probe (2026-12-05, LOG.md "6.1 probe"; its commits are the local branch `wip/6.1-probe`, not to be merged as
  they are):* the four C# projects build as SDK-style projects with MSBuild and, without `AGS.Native`, with
  `dotnet build`; identity, public API and resources of the four assemblies come out the same once two things
  are set, which no test noticed: `EmbeddedResourceUseDependentUponConvention=true` (or 77 form resources get
  their folder in the name and the forms throw at run time) and a direct package reference for Magick.NET in the
  tests. Steps, each buildable:
  1. [x] The four source files no project compiled are deleted (`[delete]`, done).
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
  *Plan of the first step, project load, save and upgrade (2026-12-05, from an inventory: LOG.md "6.3
  inventory"):* `AGS.Editor.Core` is for now an old-style .NET Framework 4.7 library like its neighbors (6.1
  converts it with them; 6.0 step 2 and 6.1 step 7 let it target `netstandard2.0`), strong-named, its types
  public and in `namespace AGS.Editor`, so no `using` changes. It references `AGS.Types` and never WinForms,
  `AGS.Controls`, the editor or the native bridge (`CoreAssemblyTests`). Each cut is proved by the editor's
  tests and by `compare_projects.py` against the editor of `pre-6.3`, on the test games' history and the
  private corpus.
  1. [x] **The project and the pure pieces** (2026-12-05, LOG.md "6.3 cut 1"): `IWorkProgress`, the format
     constants (`ProjectFormat`; `AGSEditor` keeps `GAME_FILE_NAME` and `LATEST_XML_VERSION` as aliases, the
     two names with the most users), `ProjectVersion`, the user data reader (`ProjectFile.ReadUserData`), the
     script-name search (`ScriptNames`), the object ID repair (`ObjectIDRepair`).
  2. [x] **The upgrade** (2026-12-05, LOG.md "6.3 cut 2"): `IUpgradeGameTask` without wizard pages (the six
     tasks that have pages implement the editor's `IUpgradeGameWizardPages`), the task types and the common
     task with the color remaps it uses (`GameColors`; the core references `System.Drawing` for `Color` only,
     which `CoreAssemblyTests` checks in the sources), the selection and order
     (`UpgradeGameTasks.SelectForGame(game, allTasks, backupTask)`) and the run
     (`UpgradeGameTasks.Run`, behind `IUserMessages`: `ShowMessage` and `Confirm`, which `GUIController`
     implements). In the editor still: the wizard, the busy dialog, the output panel, and the six tasks whose
     bodies sit in components (dialogs, fonts, rooms, voice clips, text encoding, backup), handed in as a
     list until cuts 3 and 4 move that logic.
  3. [x] **Load** (2026-12-05, LOG.md "6.3 cut 3, prepared", "6.3 cut 3"): `ProjectFile.Load(gameFile, game,
     host, errors, out needToSave)` runs the load in the core, and `Tasks.LoadGameFromDisk` calls it: the
     current directory and `Game.DirectoryPath` together (the folder was assigned after the load's events
     before), the lock check, the user data, the game file (`CheckNotOpenInAnotherEditor`, `LoadUserData`,
     `ReadGameFile`; `TakeLock` for the editor's lock), the ID repair, the standard folders, and the model
     work that components did in `GamePostLoad` (relative source paths, the dialogs' files, the fonts with
     the default font, now a resource of the core, the rooms' rebuild flag, the conversion to PO). The host
     (`IProjectLoadHost`, five members over `IUserMessages`) has what stays with the editor: the components'
     sections of both files, the upgrade (the wizard, the busy dialog, the six tasks with pages), the sprite
     file, and `GameLoaded`, which raises `GamePostLoad` for the handlers that are user interface. A test
     loads a project with a recording host and no editor type (`ProjectLoadTests`). **Left for later:** the
     six upgrade tasks stay editor classes because they make their wizard pages, so a load outside the editor
     upgrades with the common task only; the load fills the editor's one `Game`. **Decided (the user, 2026-12-05):** a load reads into a fresh
     `Game` that becomes the editor's only when the load succeeded, once the `CurrentGame` readers are
     fixed; that is also the fix for a load that fails over an open game (OPEN.md "6.3 cut 3"), which
     gets no guard of its own before.
  4. [x] **Save** (2026-12-05, LOG.md "6.3 cut 4"): `ProjectFile.Save(game, host)` runs the save in the
     core, and `AGSEditor.SaveGameFiles` calls it after `TestIfCanSaveNow`: the host's `BeforeSave` (the
     editor's `PreSaveGame`), the custom properties' sync with the schema, the modified scripts, the write
     access checks (`FileOperations.CanWriteFiles`), then the writing of `Game.agf.user`, `Game.agf` and the
     sprite file (`SaveUserData`, `SaveGameFile`, the host's `SaveSpriteFile`), which the host runs (the
     editor: on the busy dialog's thread, after the recent games). The `<Component>` sections of both files
     are ordered lists of `ProjectFileSection` that `ComponentController` gives (26 for `Game.agf`, in the
     order the components are created; only the speech component's has content). The host
     (`IProjectSaveHost`, six members over `IUserMessages`) keeps what stays with the editor: the panes,
     the plugins' data and the loaded room before the save, the sprite file, the recent games, the busy
     dialog. A test saves a project with a recording host and no editor type (`ProjectSaveTests`).
     **Left for later:** a save outside the editor needs the build targets registered and has no
     component's section to write (OPEN.md "6.3 cut 4").

  Stays in the UI: the sprite file and `InitSpritesAfterGameLoad` (native, until 6.7),
  `RefreshEditorAfterGameLoad`, the wizard, the recent games, the panes' `BeforeSaveGame`. Decided for this
  step: component-owned model logic moves with cuts 3 and 4 (about 700 lines), since a load without it has no
  dialogs and a save no sections; a load keeps filling the editor's one `Game` until the `CurrentGame` readers
  are fixed; the core takes a runner from the host for the work that `BusyDialog` puts on a thread, and
  `UpgradeAllRoomsOptional` stays `async void` until its defect is decided (OPEN.md "6.6"). When cut 4 is
  done the MCP server of the note below has what its first slice needs (the read tools, `set`, `save_all`,
  `build`).
  *Open design note, to evaluate when 6.3 is planned:* an MCP server, so that an agent edits the game that is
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
  the game). Both points that were not verified were run before the design (LOG.md "6.3: the MCP server's
  first slice"): redirected stdio of the GUI-subsystem `AGSEditor.exe` works; a script that is not open in a
  pane was never read again, which the slice changed.
  *First slice, built 2026-12-05* (LOG.md "6.3: the MCP server's first slice"; decided by the user that day):
  the server is in the running editor, behind the preference "MCP server" (off by default), on a named pipe
  of the project's folder for the current user; `AGSEditor.exe /mcp <project folder>` is the bridge a client
  starts, which answers the protocol itself (the handshake revisions up to `2025-11-25` and the revision
  `2026-07-28`) and passes each tool call to the pipe. Tools: `get_state`, `list`, `describe`, `get`, `set`,
  `undo`, `redo`, `save_all`, `build`, over `AGS.Editor.Core` (`Changes/`, `Model/`, `Mcp/`). A change is an
  `IProjectCommand` on `AGSEditor.Changes` (`CommandStack`), which `ProjectFile.Save` marks saved; the model
  part of the editor's property handlers is `EditRules`, which the handlers and `set` both call; a value is
  what the property grid shows and takes. `set` refuses what asks a question, renames files or needs native
  code (color depth, resolution, text format, a dialog's script name, a font's file, a button's image, the
  build targets, rooms, the events tab, custom properties), and `describe` says so; `set` and the grid alike
  refuse a view or sprite number the game does not have and a color text that cannot be read; `set` takes
  `null` to put a text back to never set. A script unmodified in
  memory and changed on disk is read again before a save, a build, a pass over all scripts and each call; one
  changed on both sides is a conflict that `save_all` refuses, as it refuses when `Game.agf` or a dialog's
  `.xml` changed on disk. Left for the next slices: `create`, `delete`, `find_usages`, `render`, `show`, `run`,
  and what `set` refuses.
  *Second slice, built 2026-12-06* (LOG.md "6.3: the MCP server's second slice"; the user's choices of that
  day, after a design report with eight choices shown as code): what `set` refused. **Rooms
  are documents:** `Rooms/<n>` is the whole room with its lists `Objects`, `Hotspots`, `Regions`,
  `WalkableAreas`, `WalkBehinds`, in its pane or not; a room read by the server is held in memory, one
  instance per number (`ProjectRooms.Open`, `Game.HeldRooms`), and the pane adopts that instance; `Room.Modified`
  is the one mark that memory may differ from the file (a command and a pane edit set it, a read never does),
  a save writes the held rooms that carry it; a room dropped without a save cuts the stack's history
  (`CommandStack.ForgetHistory`). The watcher's reload reads the whole room; the server reads an unmodified
  room again when its file changed and reports a modified one as a conflict that `save_all` and `build`
  refuse; a file put back to what a save would write is not changed. **Events** are properties of the object
  (`describe` gives the signature, the default name, the script and whether it has the function; `set` links
  by hand, the build links by name: F.8), **custom properties** the child `<entity>/Properties`. A button's
  image, the properties hidden by an object's state, a dialog's script name (its files move at once, as in the
  grid) are taken; `list` gives folders and, on request, values; a `set`'s result names what else changed on
  the object. **Undo and Redo are in the File menu**; an undo is refused when the object no longer holds what
  the command wrote. Still refused, each with where it is changed: a room's number and mask resolution, the
  custom property schema, the build targets, a font's file, color depth, resolution, text format, a script's
  module information. Left for the next slices: `create`, `delete`, `find_usages`, `render` (a sprite or a
  GUI as a picture), `show`, `run`, a reload of the project (OPEN.md "6.3 MCP, the second slice").
  *`compile`, 2026-12-06* (LOG.md "6.3: the MCP server's tool `compile`"): a tenth tool over
  `AGSEditor.BuildGameForRun`, the build that Run does before it starts the game: the changed scripts and
  rooms into `_Debug`, nothing packed, no build target touched; `build` stays the Build EXE.
- [ ] **6.4 Constructor injection over `Factory`** (965 references); `Factory` stays as the
  composition root only.
- [ ] **6.5 Exceptions.** Triage the 122 catch-all handlers: narrow, log or rethrow (silently
  swallowed I/O errors can corrupt projects).
  *Triage (2026-12-05, LOG.md "6.5 triage"; one row per handler in the local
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
- [x] **6.6 Editor tests:** load/save round trip (C5) and old-project upgrade (`UpgradeGameManager`). Done
  2026-12-05 (LOG.md "6.6"), in the two forms today's code allows, since the components, `GUIController`, the
  busy dialogs and the upgrade wizard keep `LoadGameFile`, `SaveGameFiles` and `UpgradeGameManager` out of a
  test process:
  1. **In the test process** (`AGS.Editor.Tests`): every step of `UpgradeGameCommonTask` that an openable
     project reaches (`UpgradeGameCommonTaskTests`), a sample room beside the sample game
     (`Tools/test/data/Rooms/1/data.xml`, `RoomXmlRoundTripTests`; the tools' reader reads it too,
     `RoomXmlSample`), and the game's round trip that 1.2 gave.
  2. **Through the editor itself:** `AGSEditor.exe /resave <Game.agf>` opens a project, upgrades it without
     the wizard (every task that applies, the wizard's default choices, no backup), saves it always and exits;
     `/compile` and `/maketemplate` refuse a project whose upgrade would show the wizard, with a message that
     names `/resave`, and leave it as it is (exit code 1);
     `python Script/compare_projects.py --reference <editor> --editor <editor> <project>...` has two editors
     resave copies of the same projects (a directory, or `<checkout>@<revision>:<subdirectory>` for an older
     format out of a repository's history) and compares the saved folders byte for byte. **This is the proof
     that 6.0 steps 2 and 3, 6.1 and 6.3 owe:** the reference editor is the build of the tag `pre-6.3`
     (the first commit with `/resave`; it moves only with an intended change of what a save writes), run
     locally like `compare_builds.py`, over the test games' history and the private corpus. Both editors need
     the same engine files beside them (a build target without its files is dropped on load, OPEN.md).
  Not reachable either way until 6.3 moves the code: the selection and order of the upgrade tasks as a unit,
  and each component's task alone (they are covered only through `/resave` on a project that needs them).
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
  - [x] **6.7a Delete the old-game import** and its menu entries: 920 lines out, `thisgame` in `agsnative.cpp`
    from 189 lines to 73; the SCI font import went with it (LOG.md).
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
  - [x] **6.7d The editor builds through the tools:** Build, Run, templates and translations run `agsbuild`,
    `agspak`, `crmbuild`, `po2tra`; the C# build code is gone; the output is byte-identical to the reference
    editor's (tag `pre-6.7d`) in every variant (LOG.md).
  - [ ] **6.7e Switch to the C library** via a C# P/Invoke wrapper in `AGS.Editor.Core` (`net48` and
    `net8.0`), one area at a time (sprites, rooms, fonts, GUI previews), each covered by 6.6 tests;
    view and sprite drawing move to the UI at the same time.
  - [ ] **6.7f Delete `AGS.Native`.**

  *Done when:* no C++/CLI left; the native dependency is one C library built by CMake for Windows,
  Linux and macOS, and `AGS.Editor.Core` loads it on Windows and Linux in CI.
- [ ] **6.8 Avalonia front end** (after 6.3, 6.7 and 6.9), on a branch over `AGS.Editor.Core`, read-only
  views first (project tree, room viewer). Planned in its own document once the core exists.
- [x] **6.9 Room editor layer tree:** the last planned WinForms UI change, done before 6.8 so the Avalonia front
  end ports one settled design: the breadcrumb bar became a tree on the left of the room pane (`RoomLayerTree`
  without UI, `RoomLayerTreeView`), the unused area slots in a collapsed "Unused (n)" group (`RoomAreaUsage`), the
  bar and `AdressBarEx` deleted (LOG.md).
- [x] **6.10 The save question only when a save would change something** (the user, 2026-12-05; a defect fix
  of the WinForms editor, D4; done the same day, LOG.md "6.10"). The editor asked "Do you want to save the
  game before exiting?" (and the same before another game is loaded) every time, also right after a save.
  `GUIController.QueryWhetherToSaveGameBeforeContinuing` now asks only when `AGSEditor.FindUnsavedChange()`
  gives a reason, which is shown under the question: no flag that every edit would have to set; the question is asked when **a file the save
  writes always would get other content, or an object with a modified flag of its own has it set**:
  `Game.FilesAddedOrRemoved`; the components (`BaseComponent.FindUnsavedChange`, beside `BeforeSaveGame`:
  the text in the open script, dialog and room script panes, the loaded room and its design); a modified
  script; every dialog's script flag and its `.xml` against what a save would write
  (`ProjectDialogs.FindUnsavedChange`, since the dialogs' fix of 2026-12-05); the sprite file's flag; then the bytes of `Game.agf` (`ProjectFile.GameFileIsCurrent`, with the components' sections,
  after the schema sync and the plugins' list are brought up to date in memory as a save does). A check that
  throws counts as unsaved; the text still in a property grid's cell is committed first
  (`GUIController.CommitPropertyGridEdit`). Not checked, since no save writes them: `Game.agf.user`, the
  translations, the fonts. **A question with no edit of the user's stays** where
  a save would change a file: after a build that rebuilt lip-sync data (the speech section's file times),
  after a click on a room layer (`DesignModified`), on a machine that lacks a project's build targets, on a
  project the load changed in memory (an older format, fillers, an uninstalled plugin).
  *Not the usual design, on purpose:* an editor normally knows it is unsaved because every edit passes
  through one command or undo layer, and "unsaved" is "the undo position is not the one of the last save".
  This editor has no such layer (the property grid, the panes and plugins write into the model directly), so
  a flag would need a hook at every edit and one missed hook loses work silently. The comparison is the fix
  for the WinForms editor; the lasting design is the core's commands (the MCP note of 6.3: each change is a
  core command), which give the unsaved state, a mark in the title and undo to the front end of 6.8; the
  comparison then stays as a test that the stack says "unsaved" whenever the bytes differ (since the MCP
  server's first slice: `ChangesAgainstFilesTests`).

## Phase 7: Build tools, plugins and ports

- [ ] **7.1 Make the C++ tools the only build path** (D7). Done (LOG.md): 7.1a–m,
  o, p: the parity harness `Script/compare_builds.py`, AGS 4 projects in every tool, one preprocessor,
  table-driven `Game.agf` reading with a drift guard, `crmbuild`, content parity, `agsbuild --json`, the
  auto-test game built by the tools in CI, incremental room and script builds, `po2tra`. 7.1n (MO
  files) is dropped unless upstream asks (#1780 keeps `.tra`).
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

- [x] **F.1 Gamepad vibration** (2026-11-28; LOG.md). `Joystick.HasRumble`, `Rumble(low_frequency,
  high_frequency, duration_ms)` and `StopRumble` at the script API level `v400_34`, the fork's own. The request is
  kept per joystick and given to the motors while the game has the focus and no cutscene is skipped; a keep-alive
  every 100 ms sustains it on pads that hold a strength only for a moment; a DualShock 4 or DualSense on Bluetooth
  is switched to the report mode that can rumble when a script first asks. Tried by the user in a game.
- [ ] **F.2 Positions and scale with a fraction** (the user, 2026-12-01; planned, not designed). The scale of
  characters and objects is a float factor since 5.10 step 3, used as a whole percent everywhere. What is wanted,
  for a walk that moves and scales smoothly: the positions of characters and objects as floats inside the engine
  (the script's `x`, `y` stay `int`, C3), a switch per entity for rounding to whole pixels, the area scaling on
  the exact line between an area's two edges, and what a scale of 0 or below means (a manual scale is clamped to
  1 to 32767 percent today). Facts for the design: `.compare/n1/zoom-float-inventory.md` (the consumers of the
  scale, what each would do with a fraction, the hardware renderers' integer ratio, the `int16` scaled size) and
  OPEN.md "Sprite placement".
- [ ] **F.3 Exact blend modes on OpenGL** (the user, 2026-12-02; after 5.17). OpenGL draws the blend modes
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
- [ ] **F.4 Directional walking** (the user, 2026-12-04; design: [WALK-DIRECTION.md](WALK-DIRECTION.md)). For a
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
- [x] **F.5 The player's preferred languages** (2026-12-04; LOG.md "F.5"). For a game that picks its
  translation at the start: `static String[] System.GetPreferredLanguages()` at the script API level `v400_34` (no new
  level, as F.4), a list chosen by the user over a single value: the player's languages, most preferred first (the
  user: "in order of priority"), each once, as `de_CH` or `fr`; empty when the system gives none. From
  `SDL_GetPreferredLocales`, but on Linux and FreeBSD from the environment in gettext's order, which SDL does not keep.
  Tried by the user in a game; `prepush.py --auto` passed on the laptop. Left: the auto-test case with the test
  game's next release, the manual.
- [x] **F.6 Script names for sprites** (the user, 2026-12-04; built, LOG.md "F.6"). A sprite may have a script
  name, typed in the sprite manager's property grid; a named sprite becomes `#define GFX_OPTIONS_BG 83` in
  `_AutoGenerated.ash`, where a game's own header had the line by hand. Editor and tools only: the name is a
  compile-time constant, so no engine change, no game data, no script API level, no save revision.
  **Decided** (the user, unless marked): names are optional and empty by default, and only named sprites are
  declared (a game with 1062 sprites gets as many lines as it has names); a plain `#define`, not an enum
  (`NormalGraphic` and the like take an `int`); the Editor checks the name as it does a view's; **the name is
  upper-cased** ("auto uppercase", the user, 2026-12-04, against a proposal to declare it as typed): the
  property's setter does it, so the grid shows at once what a script writes, and the stored name is the declared
  one; deleting a named sprite is not refused (the name is no "use" in `GetSpriteUsageReport`, which also guards
  renumbering; a script that still has the name fails to compile with the name in the message); the name is
  shown in the sprite list (step 4). *Proposed and not objected to:* **the Editor adds no prefix**: the name is
  the whole identifier, as a view's is, so `GFX_` or `SPR_` is the project's habit and no code.
  **The project format** (C5): a child element `<ScriptName>` of `<Sprite>`, before `<Source>`, **written only
  when set**: a project without names saves byte for byte as before, and upstream's editor opens a project with
  names and drops them when it saves. An element, not an attribute beside `Slot`: `agf_elements.txt` lists
  elements only, so the tools fail their test until they read it. No format version change (as `DebugOnly` of
  a room).
  1. **`AGS.Types`.** `Sprite.ScriptName` (`Sprite.cs`): `[Category("Design")]`, `[BrowsableMultiedit(false)]`
     as `Number` has, `[RefreshProperties(RefreshProperties.All)]` so that the grid shows the upper-cased name,
     the setter through `Utilities.ValidateScriptName` (a digit first or another character than a letter, digit
     or `_` throws, which the property grid shows, as for every script name) and `ToUpperInvariant`; read in
     `Sprite(XmlNode)` when the element is there, written in `ToXml` when not empty.
     `Game.IsScriptNameAlreadyUsed` (`Game.cs`) gets the sprites, by a recursive `IsNameUsedBySprite` beside
     `IsNameUsedByView` (no list of every sprite per call: `GetFirstAvailableScriptName` calls it in a loop), so
     that a view, character, GUI or variable cannot take a sprite's name either (a sprite's name is compared as
     stored, being upper case already). Tests: `SpriteTests` (the property, `gfx_bg` read back as `GFX_BG`, a bad
     name, both XML directions, no element for an empty name), a new `GameTests` fixture (there is none) for the
     uniqueness in both directions (a view `VWalk` against a sprite `VWALK`); `AgfElementsTests`' sample sprite
     gets a name (as `UnloadedRoom`'s `DebugOnly`) and `Tools/data/agf_elements.txt` is regenerated
     (`AGS_UPDATE_AGF_ELEMENTS=1`): `Sprite: ScriptName Source`.
  2. **The tools.** `SpriteData::ScriptName` and its row in `kSpriteFields` (`agfreader.cpp`);
     `GameRef::NamedSprites` (`std::vector<EntityRef>`, ID the slot, by slot, the named ones only), filled in
     `ReadGameRef` from `GetAllSprites`, the one reader of a `<Sprite>`; `MakeGameAutoScriptHeader`
     (`scriptgen.cpp`) declares them after the views, upper-cased as the views are: the Editor stores the name
     in upper case, and a `Game.agf` edited by hand must give the same header from both. Tests
     (`agfreader_test.cpp`): the name in `AGFReaderBlocks.Sprites`; a new test of the header from `ReadGameRef`
     (a named sprite's line, a lower-case name declared in upper case, none for an unnamed one: the first test of `MakeGameAutoScriptHeader`, which has none today). One sprite of the
     sample `Tools/test/data/Game.agf` gets a name by hand, so that `GameXmlRoundTripTests` proves the Editor
     writes it where it reads it and `AGFReaderSample` that the tools know it.
  3. **The Editor.** `Tasks.RegenerateScriptHeader` gets `AppendSpritesToHeader` after the views (its header
     is the one autocomplete reads; `ScriptEditor.OnWindowActivated` regenerates it, so a rename needs no
     notification); `AgfexportHeaderTests` compares it with `agfexport`'s (it sorts a run of `#define` lines, so
     folder order against slot order is no difference), run on the sample with the named sprite.
     `SpriteManager.OnPropertyChanged`: on `ScriptName` with one sprite selected, a name
     `IsScriptNameAlreadyUsed` reports is refused with the views' message and the old value put back
     (`ViewsComponent.PropertyChanged` is the model).
  4. **The name in the sprite list** (the user, 2026-12-04; about 10 lines). `SpriteSelector`'s
     item text (`GetTextForItem`) gets a named sprite's name on a line of its own, refreshed after a rename;
     without it a name is seen only by selecting its sprite. The sprite chooser dialog uses the same control.
  **Already true, to confirm in a run, not to build:** "Change sprite number", "Assign sequential numbers" and
  "Replace from source" keep the `Sprite` object (`NativeMethods::ChangeSpriteNumber` assigns `Number`), so the
  name follows the sprite and the next build declares the new number: what the hand-written line could not do.
  An imported sprite is a new object without a name.
  **Not done:** no check in the tools (a `Game.agf` edited by hand with a name twice fails at "Macro ... is
  already defined" in `_AutoGenerated.ash`, as two views would); no rename across scripts; no import of
  existing `#define` lines (for the user's game a one-off script outside the repository sets `<ScriptName>`
  from them; the hand-written lines are deleted in the same step, or every name is defined twice).
  **Verify:** per batch the tools' tests by name in `.tidy/dev` (`ctest -R "AGFReader|AgfElements"`) and the
  Editor's NUnit fixtures named above; `Script/compare_builds.py` on a scratch copy of the test game with one
  sprite named and one script line using the name (the Editor's build and `agsbuild` byte for byte); then
  `prepush.py --auto --quick`. The reference editor of `pre-6.7d` cannot build a project that uses a sprite's
  name (as one that calls `Joystick.Rumble`): AGENTS.md's sentence on `compare_builds.py` and OPEN.md say so.
  A run in the Editor by the user: name a sprite, see it in autocomplete, build, renumber the sprite, build
  again. Docs with it: AGENTS.md ("Facts that differ from upstream": the element, and that upstream's editor
  drops it), LOG.md "F.6". One behavior commit (`Editor, Tools: script names for sprites (F.6)`) and one for
  the docs, as F.5.
  *Status (2026-12-04):* steps 1 to 4 built as planned and committed (not pushed); the tools' tests, the Editor's
  NUnit suite, `AgfexportHeaderTests` on the sample, `compare_builds.py` (parity) and `prepush.py --auto --quick`
  passed (LOG.md "F.6"). *Status (2026-12-05):* done; the user ran it in the Editor (completed and tested), and
  `libcxx` and `linux` ran with the `prepush.py --auto` before the push of that day.
- [x] **F.8 Event handlers linked at a build** (the user, 2026-12-05; built 2026-12-06, LOG.md "F.8").
  The editor's build warned about a function with an event's default name on an empty event
  ("looks like an event handler, but is not linked"); it now writes the function's name into the event, in the
  model and so in the Events tab, `Game.agf` and the room's `data.xml`. **Decided:** the link is made by the
  editor at a build and stored, not resolved by a convention when the game data is written: a stored name
  survives a rename of the object, the Events tab shows what runs, and the project stays one that upstream's
  editor builds alike; the C++ tools are not touched, so a game built by `agsbuild` alone links nothing ("this
  is editor work"). A name set by hand stays (one function for several events); an event whose default-named
  function already is another event's handler of the same object stays empty; an object without a script
  name has no default name.
  **The default name has one definition** (`GameObjectEvents.HandlerPrefix`, `HandlerScriptFile`,
  `DefaultHandlerName` in `AGS.Types`): `<prefix>_<suffix>`, the prefix a character's, inventory item's,
  control's, room object's or hotspot's script name, a GUI's name, `room` for a room, a region's script name or
  `region<ID>`; the suffix the event's (`ScriptFunctionAttribute`), a cursor event's the cursor's event function
  name or event name; the script the object's `ScriptModule`, a control's GUI's, the room's script. The "..."
  button of the Events tab, the GUI editor's double-click, the build's scan and the linking use it.
  **Where it runs:** `AGSEditor.BuildGame`, before the save that the tools read (Build EXE, Run, `/compile`, the
  MCP server's `build`): the panes' text and the files changed on disk go into the scripts, the function lists
  that are missing or stale are made again, then the game's objects and the room loaded in its pane are linked
  by one `LinkHandlersCommand` on `AGSEditor.Changes` (an undo takes the names out again, a cursor event's
  entry included); every other room is linked when the build's room pass loads it (once per build, as before)
  and only its `data.xml` is written, at once. One information line per link in the build's messages.
  **Not done:** a warning for a function that looks like a handler of an object that does not exist; the
  convention in the tools.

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
- [x] **U.4 Agent docs upstream** (PR #3185, base `master`). Review changes are made in the
  worktree first and carried over here; the fork's copy leaves out AGS 3 (`master`, 3.x).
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
