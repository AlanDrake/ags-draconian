# Refactor log

How each task of [PLAN.md](PLAN.md) went: its definition, the result with dates, commits and numbers, the bugs found
on the way, the decisions taken and what was left open. Read it to look up how a task went, not to start one. One
section per task, in the plan's order; a task that is still open (4.1) gets one entry per step.

Compressed on 2026-11-12 (393 KB to about 125 KB): step-by-step narration, repeated verification lists and the
tracking of upstream PRs that were merged or closed were removed; every bug, measurement and decision was kept. The
full text before that is `docs/refactor/LOG.md` at `84eec2e56`; the sections of the merged upstream offers (U.1, U.2,
U.5, U.7, U.9) are only there.

### 0.1 Tag the fork point

- **Definition:** tag `fork-point` at `4cd88beba` (merge base with `upstream/ags4`); `upstream` remote for reference
  only. *Done when:* the tag exists and the README states the project is a hard fork.

### 0.2 Cherry-pick ledger

- **Definition:** `docs/UPSTREAM.md`, a line for every upstream commit picked, adapted or skipped. *Done when:* the
  file exists and CONTRIBUTING.md describes the process.

### 0.3 Record decisions D1–D6

- **Definition:** record D1–D6 in PLAN.md's table.

### 0.4 Raise the toolchain floor

- **Definition:** C++17 in all `CMakeLists.txt` and `.vcxproj`, CMake 3.16+; for D6 `v143` instead of `v141_xp`,
  `WINVER`/`_WIN32_WINNT` `0x0601`, the Vista check in `acplwin.cpp` gone. *Done when:* CI green everywhere, no XP
  toolset or define left.
- **Result (2026-11-01):** ctest 739/739; `Debug_XP`/`Release_XP` and `WIN_XP_COMPAT` (which disabled D3D11 and the
  D3D shader compiler) removed. CI run 41291607424 (`8771bfdcb`) green on every platform.
- **Found:**
  - Fake gamma (`f6119c4bb`) called `glColor4f`, absent from OpenGL ES2: Android and Emscripten failed. Fixed in
    `e19bc3310`.
  - Windows Packaging: `ags.iss` installs `ikpFlac.dll`, which `AGSEditor.csproj` copied only for `Platform` x86
    while the editor builds as AnyCPU (upstream has the same condition). Fixed 2026-11-02.
- **Not verified / left open:** CodeQL default setup fails to autobuild C/C++ (set build mode "none" or disable).
  Standalone plugin projects (`Plugins/*/msvc`, `agspalrender/Makefile`) stay C++11 until phase 7. The engine
  imports `D3DCOMPILER_47.dll` directly, so Windows 7 without KB4019990 needs the DLL shipped (or lazy loading with
  the precompiled shaders as fallback). `CMAKE_OSX_DEPLOYMENT_TARGET` is 10.9: raise it before using
  `std::variant`/`std::any`/`std::optional::value()` (10.13) or `std::filesystem` (10.15).

### 0.5 Repository hygiene

- **Definition:** ignore or commit the stray artefacts (`Engine/resource/fxc*.exe`, `fxc.zip`,
  `Editor/References/x64/`); `.gitattributes` with `* text=auto`, `eol=crlf` only for `*.sln`, `*.bat`, `*.cmd`,
  `*.vcxproj*`, `*.csproj`. *Done when:* `git status` is clean after a full Windows build.

### 0.6 Agent context docs

- **Definition:** `AGENTS.md` (fork rules, facts) and `docs/context/` (upstream knowledge, every claim dated and
  sourced, ≤3k tokens per file), kept identical to the upstream offer (PR #3185); fork-specific knowledge goes to
  `AGENTS.md` and `ALIGNMENT.md` only. *Done when:* a session can answer "what does upstream intend here" without
  searching issues. *Refresh:* `roadmap.md` at upstream milestone changes, `decisions.md` when a maintainer settles
  something.

### 0.7 Move status logs out of this file

- **Definition:** move finished tasks' status paragraphs from PLAN.md to `LOG.md`. *Done when:* PLAN.md < 8k tokens.
- **Result (2026-11-03):** 1372 lines, 114240 bytes (~28.6k tokens) -> 910 lines, 72.1k bytes (~18.0k tokens).

### 0.8 The docs trimmed again

- **Definition** (the review of 2026-11-22): `AGENTS.md` keeps the rules a session must follow and the map of
  where things are; the account of how the save format, a restore and a restart work moves to
  `RUNTIME-SPLIT.md`, with a pointer; it takes D8 to D10 and the length of a function. The open items leave
  "Next up" for `OPEN.md`, one line each, in four groups (for the user to decide, to fix, candidate for
  upstream, not covered by a test); an item that a later task closed is deleted. The sizes the docs claim are
  corrected. *Done when:* `AGENTS.md` is under 20 KB and "Next up" under 40 lines; no rule was lost.
- **Result (2026-11-23), first pass:** `AGENTS.md` 46,780 → 19,951 bytes (474 → 220 lines), without the dates,
  task ids and "the user, <date>" that no reader acts on. PLAN.md's "Next up" 184 → 22 lines. `OPEN.md` is new.
- **Second pass, the same day** (the user: "finish the job"), one agent per file:
  - *PLAN.md* 139.3 → 68.3 KB, 172 dates → 1: a finished task or step is one or two lines with its LOG.md
    heading; the contract and the decisions state what holds now; a task that is left keeps its definition and
    "done when". 5.12 ticked. Moved here: "Decisions and contract: history" (below), "2.10: decisions, the order
    and the definition of item 2", the blocking rectangle's review (under "5.1a step 2"), U.3's status.
  - *RUNTIME-SPLIT.md* 121.8 → 84.5 KB, 60 dates → 0: each section states the design as the code has it, the
    rules and the reasons; what is planned is marked "Not built" with its task; the section numbers and the
    subsection names that code comments cite are kept. What left it and no task entry held is in
    "RUNTIME-SPLIT.md: the design history that 0.8 took out of it" (near the end of this file).
  - *OPEN.md* 72 lines of items (17.6 KB): the items of "Next up", those of this file's section "Open items from
    finished tasks" (its body is now a pointer) and of the tasks' "Left open" and "Found, not fixed" notes, each
    looked up in the code; "not re-checked" marks the 15 or so that were not. About 45 items of that section
    were closed already; where the task's entry lacked the record of the fix it got a "Closed since" line.
  - This file 393.6 → 411.6 KB: it took the history of the other two.
- **False against the code, corrected** (found by the second pass): RUNTIME-SPLIT.md said that `Game` derives
  from `GameDef`, that regions and walkable areas have no state struct, that `EngineServices` holds the audio
  device, the script executor and the plugins, that a restore copies options 40 to 98 and the buttons' offsets,
  that "Game State" holds every saved row but three (one: `DefaultAudioTypeVolumes`), and that a dynamic sprite's
  slot is bounded at 2^22 (65,536 above the game's sprites; 2^22 is the managed handle's bound: the first pass
  had copied it from the old `AGENTS.md`). PLAN.md said that `Common/gui` still has `Savegame` methods (none in
  `Common/`) and that revision 3 is the lowest read (4). STYLE.md said that only the character's structs have
  field tables.
- **Review** (`AGENTS.md` against the old text, rule by rule): eight rules had been cut and were put back in a
  line each (a tool on an upstream branch mirrors upstream's Editor; the third kind of value no save holds,
  `KeepAcrossRestore`; the outgoing revision's save written before the revision goes up; a saved value outside
  a table through a small struct; a byte block's layout change as a branch on the revision; every stage
  without `--auto` for a repository-wide change; x64 only; the local's name `services`). Left out on purpose,
  each found elsewhere: the upstream-to-fork type table (`types-5.1a.tsv`), the members of the contexts (the
  headers, RUNTIME-SPLIT.md 2 and 5), the stage list of `prepush.py` (`--list`), the workflows' job lists.
- **Open items closed on the way**, with what shows it: the readers that trusted a saved index, the room
  object's view frame read past a list, the deserializer ending the engine, `SetAudioTypeVolume` (5.13 step 1);
  the legacy readers' defects (deleted, 5.12 step 5); `ApplyBehaviorOptions`' unused parameter and the
  `StaticAudioClipArray` global (not in the code); the auto-test game's tag `draconian-auto-test-3` (on the
  remote). Stale in "Next up" and corrected: `docs/performance/` is committed, and the commits not pushed are
  5.1a step 5 and 5.13, not 5.11 and 5.12.
- **Wrongly deleted by the first pass, restored by the second:** the stale googletest comment (the first pass
  grepped a path that does not exist), `GameDef`'s private members in the middle of the struct.
- **Not verified:** nothing was built or run, so "still open" is by reading the code. RUNTIME-SPLIT.md was
  written anew in one piece and read once by the reviewer against its ledger, not compared line by line with
  the old text; its behaviour claims in section 8 ("The restore, in order", the visible differences) were
  checked for the order of the main calls only, and section 7's overlap table and the compiler list of
  `FieldsCoverStruct` are as the old text had them. This file was not trimmed: it is the dated record.

*PLAN.md's text of this task, moved here when the docs were trimmed (2026-12-06):*

- [x] **0.8 The docs trimmed again** (2026-11-23; LOG.md): `AGENTS.md` 46.8 → 19.9 KB, this file 139 → 68 KB,
  `RUNTIME-SPLIT.md` 122 → 85 KB. `AGENTS.md` holds rules and the map of where things are; `RUNTIME-SPLIT.md` the
  design as built; this file what is left to do; [OPEN.md](OPEN.md) every open item, one line each, deleted when
  a later task closes it; LOG.md the dates, the measurements and the history of all of them.

### Decisions and contract: history

Dated notes that PLAN.md's "Compatibility contract" and "Decisions" carried (moved out 2026-11-23; PLAN.md states what holds now).

- **Decisions recorded 2026-10-31** (D1 to D6); D7 onward added later.
- **C2, savegames.** Until 2026-11-22 the row said: savegames written by 3.99+ engines. The user dropped them (D8,
  2026-11-22). The decision of 2026-11-15 had been a new format written and the old one read by a legacy routine; 5.12
  step 5 deleted the reader. Revisions 1 and 2 of the fork's format were written only by development builds of
  2026-11-18 to 22 and were dropped with the old format (the user, 2026-11-22); PLAN.md's row then said
  `kSaveRev_LowestSupported` was 3; AGENTS.md says 4 now (the GUI block, revision 4).
- **C5, editor plugin API.** Left the row on 2026-11-04: a new editor is a big step and the plugin surface
  (`EditorContentPanel`, `MenuCommand`, `IGUIController`, `IRoomController`, `IAGSEditor`) follows the better design;
  plugins recompile against the new `AGS.Types` (6.0 step 2, EDITOR-SPLIT.md 3).
- **`RunAGSGame` (the user, 2026-11-17), the full reasons.** It was the only reason the loaded game file had a shorter
  life than the process, it was not tested, it refused to run under the editor's debugger, and the value it passed to
  the next game was lost on the way (upstream `ags4` has the same order of the assignment and the reset; read in the
  code, not run). The rule as it stands: the import stays registered, a call ends the game with a game error
  ("running another game file is not supported by this engine"), `game.previous_game_data` is a plain script variable
  the engine never sets, a save made by another game file is refused (`kSvgErr_GameGuidMismatch`). `agsdefns.sh` is
  not edited (its text is what an Editor compiles): its comment for the function should say "not supported" when the
  header is next touched. A relaunch of the engine on the other game file would keep the feature without the
  in-process reload: "Later", if a game wants it.
- **D1, 2026-11-08.** The editor follows the engine: the one `.crm` reader is Common's, so after 3.4-2 the editor opens
  and imports AGS 4.0 projects and rooms only; a 3.x project is upgraded with upstream's 4.0 editor first. Legacy
  importers are rebuilt, if wanted, after the planned phases (L.1).
- **D2, 2026-11-09.** iOS has no CI, no Mac and no project file on `ags4`: ignored until the refactor is done (7.3).
- **D4.** 2026-11-03: upstream plans no cross-platform editor but welcomes the core split (#1092, #3177);
  a-riddle-fan's `ags-for-mac` (3.6.x, .NET 10 + Avalonia, `AGS.Native` replaced by a CMake C library) is studied
  before 6.7c. 2026-11-13: the room layer tree (6.9) is the last WinForms UI change, done before 6.8 to avoid
  designing the room pane twice.
- **D5, re-decided 2026-11-07 (3.2c):** the hand-written `Solutions/*.vcxproj` stay beside CMake.
- **D7, revised 2026-11-01 after maintainer review:** it replaced a C# build core that was argued from commit counts.

### 1.1 Own the auto-test game

- **Definition:** fork `ags-test-games`, pin it in CI, test every Draconian-only feature.
- **Result (2026-11-01):** `AlanDrake/ags-test-games` branch `ags4-draconian`, release `draconian-auto-test-1`
  (later built in CI, 1.7). Covers Opacity/Tint ranges (34 checks), DrawingSurface primitives (32),
  void-returns-void (2); 2414/2414 locally; CI run 41286020888 green on all six platform jobs.
- **Lessons:** headless build `AGSEditor.exe /compile <absolute path>\Game.agf`, with `MSYS_NO_PATHCONV=1` in Git Bash.
- **Not verified / left open:** fake gamma, D3D11 pixel-shader blenders, slider focus outside GUI bounds (need
  rendering or input checks), PO translations (editor tests, 6.6).

### 1.2 Contract guard tests

- **Definition:** a test per contract that fails if it breaks: C1 fixture games and rooms from old editors, C2 save
  round trip plus released engines' saves, C3 export snapshot, C4 plugin API, C5 `Game.agf` round trip in the Editor
  and `agfreader`.
- **Result (2026-11-04):**
  - C1: `Common/test/data/compat/<release>/` (`game.ags`, `agssave.001`) for 4.0.0.27 (Alpha 31) and 4.0.0.30,
    built by `make_fixtures.py` with each release's editor and engine; `Common/test/game_compat_test.cpp`; ctest
    `compat_restore_<release>` (`Engine/test/compat_restore.cmake`) restores each save in the fork's engine and
    needs `PASS` in `c1result.txt`. Room format `kRoomVersion_400_26`, game data `kGameVersion_400_27`/`_400_29`.
  - C2: `Engine/test/savegame_test.cpp` (target `engine_full_test`): byte-identical rewrite, each of 14 components
    alone, truncated save refused (upstream-first `196a0fadb`, #2814).
  - C3: `Engine/test/data/script_exports.txt` (1635 lines); `ScriptExports.ReleaseExportsResolve` checks the 1552
    names exported at tag v4.0.0.30. C4: `Engine/test/plugin_api_test.cpp` against `plugin_api.txt` (324 lines).
    Snapshots regenerate with `AGS_UPDATE_SNAPSHOTS=1`.
  - C5: `GameXmlRoundTripTests.cs` on `Tools/test/data/Game.agf` (`AGS_UPDATE_GAME_SAMPLE=1`), read by
    `AGFReaderSample.*` with no problems. AGFReader per-block tests (#3147, 47 upstream-first, `26db161ed`) ported
    to `Tools/test/agfreader_test.cpp`; they found the upstream reader's drift from the editor (`Name`/`ScriptName`,
    `Description`/`DisplayName`, `RealName`, `Flipped`/`Flip`, `ScriptModule`, audio folder defaults,
    `LATEST_XML_VERSION` 3.0.3.2), fixed on `ags4-tools-2-agfreader`.
  - ctest 881/881; MSBuild Common 103, Tools 167, Compiler 594, Engine 3.
- **Found:**
  - `CharacterExtras::ReadFromSavegame` read every 4.x save's inventory in the new format; saves before
    `kCharSvgVersion_400_28` use the legacy one, so no 4.0.0.27 or older save loaded ("Expected: 1894, actual:
    46235"). Cause: upstream `6ec11f244` gates on `kCharSvgVersion_36310` only. Fixed; upstream ags4 has it too.
  - The fork's Opacity left 10 exports of compiled 4.0 games unresolved (`get_/set_Transparency` of Character, GUI,
    GUIControl, Object, Overlay). Restored as `[OBSOLETE]` engine exports (user's choice over script shims) with
    4.0's checks; `GfxDef::Trans100ToOpacity`/`OpacityToTrans100` reproduce 4.0's values and drift (37 reads back as
    38; opacity 251-254 clamps to 0); declarations under `SCRIPT_COMPAT_v400_24`.
- **Decisions:** 3.99 not covered (user, 2026-11-04: a transition phase). 3.99.102 scripts don't link in the fork or
  upstream ags4 (`IsVoxAvailable`): upstream `5e852ea37` (2025-02) removed 186 of its exports.
- **Lessons:** `cc_format_error`/`cc_get_callstack` stubs in `common_stubs.cpp` collide with
  `Tools/data/cc_script_stubs.cpp` in MSBuild `Tools.Test`; they live in `game_compat_test.cpp`.
- **Not verified / left open:** C2 skips the script component and non-default rooms, characters, GUIs, views and
  `DoBefore/AfterRestore`; C3 skips `game.*`/`system.*` offsets and signatures beyond `^N`; C4 has no plugin calling
  every method; `savegame_internal.h` isn't self-contained; the new C++ tests are CMake-only.
- **Closed since** (record moved from "Open items from finished tasks", 2026-11-23): the uninitialised
  `DataUtil::GameSettings` (47 `bool`/`int` fields with no initializer, so an absent `Game.agf` element of an
  older Editor's project left garbage in `agsbuild` and `ReadCustomDataDirectories`): `1bfcbfbb6` (2026-11-12) gives
  the scalars the Editor's defaults (`AGS.Types/Settings.cs`), `5edb9f059` `GameFPS` 60; only `PixelPerfect` had its
  default before, after CI failed on it. Open upstream PR #3187 (branch `ags4-tools-2-agfreader`, which took
  #3147's tests) still had the wrong `EXPECT_FALSE(s.PixelPerfect)` in `AGFReaderBlocks.GameSettingsDefaults`
  (checked 2026-11-12): the branch `ags4-41-fixes` corrects it.

### 1.4 Game corpus regression

- **Definition:** `ci/corpus/run.py` builds each owned game and runs every room; one command reports pass/fail per
  room. Corpus: one private AGS 4 game (53 rooms, 36 scripts, 1.6 GB); paths come from arguments or the git-ignored
  `.compare/corpus.txt`.
- **Result (2026-11-02):** `agsbuild --strict` on a fresh copy, each room 10 s (`--startr N`, Software, four at a
  time); fails on early exit, no `Loading room N`, `[ERROR]`/`[FATAL]`; warnings only with `--fail-on-warnings`.
  53/53 rooms pass; builds with `script2` (legacy compiler not tried). Parity: 114/114 files and the translation;
  auto-test 59/59, 2414/2414.
- **Found:**
  - With `--no-message-box` the engine exits with code 0 after a fatal error; only the early exit shows it.
  - `agsbuild`: clip folder settings (a child element) not read, clips lost repeat, volume, priority; GUIs written
    in folder order, not by ID (`gui[N]` wrong); FLAC clips had no file type; escapes like `\n` in GUI texts,
    properties and the game name not resolved. Also the PO translation gap (7.1m).
  - Byte differences matched: clip declaration order (now by ID, in the editor), interaction tables, two
    deprecated hotspot colours, room order, package asset order, part name and ender (`audio.vox`).
  - Not fixed: `agfreader` crashes on a `Game.agf` without `<Settings>`; `StrUtil::Unescape` reads past a trailing
    single `\`.
- **Lessons:** the parity harness skips `.git`, compiles AGS 4 rooms from sources on both sides, compares the
  `.ags` packages themselves.
- **Closed since** (record moved from "Open items from finished tasks", 2026-11-23): the `agfreader` crash on a
  `Game.agf` without `<Settings>` was fixed on 2026-11-12 (`bd10a353f`: `AGFReader::Open` refuses the project,
  `ReadFields` a missing element; test `AGFReader.OpenReportsMissingSettings` failed before the fix);
  `StrUtil::Unescape` reading past a trailing `\` is gone with its rewrite in `28badf14b` (U.3, 2026-11-10).

### 1.5 Coverage, sanitizers and warnings

- **Definition:** a sanitizer job (ASan + UBSan on unit tests and the auto-test game), per-directory `llvm-cov`
  numbers, first-party warnings as errors per directory once clean. *Done when:* sanitizers green, coverage
  published, `Common/` builds with warnings as errors. Split into 1.5a-c (2026-11-05).
- **Result (2026-11-06):** done; sanitizers green locally and in on-demand CI run 42174071706 (auto-test 2414 passed).
- **Decisions:** `analysis.yml` on demand only (user, 2026-11-05: 27 and 14 minutes); `sanitizers` on demand in
  `prepush.py` too (user, 2026-11-06: slow, rarely actionable). Debug builds do not count for performance (user,
  2026-11-06; the origin of STYLE.md "Performance").

**1.5a Warnings (2026-11-05)**
- `ags_warning_free(common)`, `option(AGS_WARNINGS_AS_ERRORS)` (set in `verify.yml`, `prepush.py`). GCC sites before
  → after: `Common` 122 → 4 (`-Wfloat-equal`, never an error), `Engine` 164 → 144, `Compiler` 71 → 33, `Tools` 69 →
  28. `-Winline` dropped. MSVC `/W4` without C4100, C4018, C4245, C4389, C4244, C4267.
- **Found** (upstream's code, fixed):
  - `room_file.cpp` (twice): `data_ver >= kRoomVersion_363_15 && data_ver < kRoomVersion_399` never true (36315 vs
    40), so 3.6.3.15+ backgrounds were read as LZW; now `< kRoomVersion_400`. No test room.
  - `guimain.cpp` `ReadGUI`: `GameGuiVersion < GameGuiVersion`; now `< kGuiVersion_LowSupported`.
  - `directory.cpp`: `GetCurrentDirectory` used the buffer after a failed `getcwd`.
  - Not fixed: `bitmapdata.cpp` 4-bit pixel writing uses mask `4`, shift 0 or 1 (needs `0xF`, 0 or 4).
- **Lessons:** `/WX`/`-Werror` in the compile database broke clang-tidy; `tidy_diff.py` passes `-Wno-error`.
- **Left open:** 87 narrowing conversions in `Common` (C4244/C4267 off); the other directories.
- **Closed since** (record moved from "Open items from finished tasks", 2026-11-23): the 4-bit pixel write of
  `BitmapData::GetPixel/SetPixel` (mask `4`, shift 0 or 1) uses the mask `0xF` and the shift 0 or 4, `d90b789ab`
  (2026-11-12, "4.1").

**1.5b Sanitizers, 1.5c Coverage** (`analysis.yml`, `Script/sanitizer_summary.py`, `Script/coverage_summary.py`)
- Coverage: total 53.7% of 101,506 lines; `Common` 61.6%, `Engine` 47.8% (`gfx` 18.6%, `gui` 8.9%, `plugin` 3.4%),
  `Compiler` 89.9%, `Tools` 68.2% (`po2tra` 0%), `Plugins` 0%.
- First sanitizer run: 47 findings (3 ASan, 2 UBSan, 42 LSan: 35 compiler, 7 engine at exit).
- **1.5b-1:** `Script/linux_jobs.sh gcc|sanitizers|coverage` copies the CI commands (keep in step); `prepush.py`
  stages `linux` (always), `sanitizers`, `coverage` (`--only`) run in WSL `Ubuntu-24.04` on the working tree via
  `refs/prepush/worktree`. Lessons: clang-cl has no leak detection, hence WSL; WSLg opened the game fullscreen, so
  the script unsets `DISPLAY`, `WAYLAND_DISPLAY`, `XDG_RUNTIME_DIR`, `PULSE_SERVER`; summary scripts need `--repo`
  outside the checkout.
- **Found, 1.5b-2 (memory errors):**
  - `String(const char *, size_t)`/`SetString(ptr, length)` ran `strlen` past `length` on unterminated buffers
    (`Utf8ToCp1252`, `data_helpers.cpp`, `readlink`, `DialogTopic`, Editor template description); now `memchr`.
    +1 ns on short texts, a 20000-character `Left`/`Mid`/`Right` 400 ns → 4 ns.
  - `CreateGlobalVars` read `_code[_fixups[i]]` before checking it; `RuntimeScript::CheckFixupInCode`.
  - `JointRTTI::Join` (upstream's code) compared names through pointers into the string table it grows; uses
    `name_stri`.
  - Seen, not touched: `FIXUP_DATADATA` reads `globaldata[_fixups[i]]` unchecked; `JoinLocation`/`JoinType`
    `if (uid <= size) resize(uid + 1)` can shrink the table (upstream too).
- **Found, 1.5b-3 (UBSan):**
  - `Memory::Read/WriteInt16/32/64` dereferenced cast pointers at odd offsets (`WFNFont::ReadFromFile`). Fixed with
    `UnalignedInt16/32/64` in `platform/types.h` (`__unaligned`, plain type on MSVC x86, `aligned(1), may_alias` on
    GCC/Clang): the 28 objects that see `memory.h` keep the code of before a50cf4f7a in MSVC and GCC builds. An
    earlier `memcpy` fix cost 0.9 → 2.1 ns per read at MSVC `/O1` and 4.0 → 13.6 ns in x64 Debug, and changed
    `scriptexecutor.cpp` with GCC `-O3`.
  - `VectorStream::Write` called `memcpy` from null with size 0; zero-byte stream reads and writes return early.
  - Not fixed: the uncompiled strict-alignment branch's `ReadInt64` sign-extends bit 31.
  - Not verified: ARMv7 clang reads 64 bits with two `ldr` where the cast got `ldrd` (code read only).
- **Found, 1.5b-4 (compiler leaks, 46 → 11 rows):** `SymbolTable` never freed its `new CTF_...` (now owned by
  `unique_ptr`; `CompileTimeFunc` got a virtual destructor); `SymbolTableEntry::operator=` leaked the old `...D`
  pointers on every scope exit; `Scanner::SymstringToSym` made a second `LiteralDesc` for a known literal. Seen:
  no move constructor on `SymbolTableEntry` (deep copies on growth).
- **Found, 1.5b-5 (engine leaks):**
  - `AGSDeSerializer::Unserialize` made a never-freed `ScriptUserObject` manager per restored struct; uses
    `globalDynamicStruct` now.
  - `OpenAlSource` never deleted pooled AL buffers, so `alcCloseDevice` refused; `ReleaseBuffers()` in
    `audio_core_shutdown`.
  - `agscc`'s `Compile()` never deleted its `ccScript`; the summary missed it (indirect leaks only) and now reports
    such logs.
  - Third-party reports suppressed in `ci/sanitizers/lsan.supp` (`SDL_EGL_InitializeOffscreen`, `ALSA_OpenDevice`,
    `GL_RunCommandQueue`) and `ubsan.supp` (`nonnull-attribute:SDL_stdlib.c`, mojoAL); a plain SDL program leaks
    the same, each entry shown necessary.
- **Not verified / left open:** macOS, iOS, Android, FreeBSD, Debian 10 image; drivers other than Software at exit;
  video playback at exit. The auto-test game reports 2414 tests on CI and 2345 in the local distro (same tag, not
  looked into). U.8 (offer the 1.5b-2 fixes upstream).

### 1.6 Mechanical-change verifier

- **Definition:** `Script/compare_objects.py` builds before and after a commit and reports translation units that
  differ; format and rename commits must come out identical.
- **Result (2026-11-01):** one worktree and build dir in `.compare/` (paths and `__FILE__` match), MinSizeRel, MSVC
  `/Brepro`; GoogleTest files are line-sensitive and tolerated. A clang-format of 4 files gave 588 identical, a
  rename 589, `return 1` → `return 2` is flagged. Not tried on Linux/macOS.

### 1.7 Build the auto-test game in CI, from source

- **Definition:** done with 7.1j: CI builds `AlanDrake/ags-test-games` with the same run's tools for every platform job.
- **Result (2026-11-02):** green in run 41442221520 (`agsbuild --strict`); hand-made releases no longer needed.

### 2.1 CI format gate

- **Definition:** pinned `clang-format 19` via `git clang-format --diff` against the PR base. *Done when:* a badly
  formatted line fails CI.

### 2.2 One-time reformat, module by module

- **Definition:** `[format]` commits per module, verified with 1.6, hashes in `.git-blame-ignore-revs`.
- **Result (2026-11-01):** ~58,000 changed lines in 7 commits, all non-test objects identical; CI checks all tracked
  C/C++ files with clang-format 19.1.7. Not formatted (`DisableFormat`): third-party code, `Editor/AGS.Native`,
  `Editor/Native`, `PSP/`, `OSX/`.
- **Lessons:** clang-format needed two passes to be idempotent (trailing comments). Run `git config
  blame.ignoreRevsFile .git-blame-ignore-revs` once. Only MSVC objects were compared.

### 2.3 Mechanical modernisation

- **Definition:** one commit per clang-tidy fix: `use-nullptr`, `use-override`, `deprecated-headers`, `use-using`,
  `redundant-void-arg`.
- **Result (2026-11-01):** four commits, objects identical; `Script/tidy_fix.py`. 157, 91, 122 (89 files) and 32
  places.
- **Left open:** seven files stay on `<math.h>`/`<stdlib.h>` (`guiinv.cpp`, `cc_compiledscript.cpp`,
  `character.cpp`, `update.cpp`, three plugins) because `<cmath>` picks other `abs` overloads; `engine.h` and
  `sys_events.*` skipped for `redundant-void-arg` (changed `game.cpp`'s object); `use-using` skipped (the fixer
  broke the build). Whole-tree gating dropped: 2.4 gates changed lines.

### 2.4 clang-tidy gate

- **Definition:** naming and function-size rules on changed lines. *Done when:* a `chaa`-style name or a 300-line
  function is flagged.
- **Result (2026-11-05):** `Script/tidy_diff.py` (`clang-tidy-diff.py` is not in the pip wheel), in `verify.yml` and
  `prepush.py` stage `tidy`; exit 0/1/2. Abbreviations via `readability-identifier-length` and `CRYPTIC_WATCHLIST`
  (`ags-cryptic-name`; functions and members not covered). CI runs 42032914043 (green), 42034663373 (7 planted
  findings).
- **Found:** on Windows `--line-filter` needs backslashes; with `/` the gate passed everything.
- **Lessons (2026-11-09):** a parameter `[rename]` brought old functions under the rules; findings on functions that
  exist in the base (`BaseFunctions`) are dropped.

### 2.5 Header guards → `#pragma once`

- **Result (2026-11-01):** 380 headers to `#pragma once` (`52cba7906`; ten unguarded left alone); 42 header
  `using namespace` removed (`5e6da0633`). 12 remain: one function-local in `characterinfo.h`, 11 in
  `Editor/AGS.Native`. Non-Windows sources checked by reading only.

### 2.6 Self-contained headers, then sorted includes

- **Result (2026-11-02):** `CMake/HeaderCheck.cmake` target `header_check`; 28 of 366 headers fixed on MSVC. Sorted
  includes (`IncludeBlocks: Regroup`, `platform/windows/windows.h` before other Windows headers) over 570 files.
  Final: MSVC 366/366, GCC 350/350, clang + libc++ 350/350.
- **Found** (by CI after the push): `fmem.h` used `size_t`, legacy `cc_symboldef.h`/`cc_variablesymlist.h` lacked
  standard includes, `delegate.h`/`indexedobjectpool.h` used `assert`, `std::find_if`, `uint32_t`, `SIZE_MAX`
  without headers; `gfxfilter_d3d*.h` now skipped off Windows.
- **Lessons:** for repo-wide changes build the MSBuild solutions too and check headers with libc++
  (`-D_LIBCPP_REMOVE_TRANSITIVE_INCLUDES`), which reproduced GCC; MSVC with `/permissive-` did not.

### 2.7 Line endings

- **Result (2026-11-01):** renormalised 457 files (mostly C#), content identical ignoring CR.

### 2.8 CI shape and the pre-push check

- **Definition:** added 2026-11-04 after 2.6 needed four pushes: CI should confirm, not discover.
- **Result (2026-11-04):** green on the second run (`7afe0be15`). `verify.yml` on every push (format, GCC build,
  `ctest`, header checks), `ci.yml` light or full (a `plan` job; full on tags, Mondays, `-f full=true`),
  `concurrency`, `paths-ignore` for docs. `Script/prepush.py` stages `format`, `build`, `headers`, `libcxx`,
  `msbuild`; `emscripten` added 2026-11-05 (GLES2 and Linux-branch syntax check). Old workflow registrations
  disabled before the first push.
- **Found:** Ubuntu's libc++ 21 rejected `time_t` and `atoi` without headers once the libc++ flags applied to the
  whole build; `AGS_HEADER_CHECK_FLAGS` now applies them to the stubs, includes added to 10 files.
- **Decisions:** macOS in its own `macos.yml` (2026-11-04): runners are often unavailable and held up the parity job.
- **Lessons:** upstream `build.yml` changes no longer cherry-pick. 7 of 13 CI breaks were code MSVC accepts.
- **Not verified:** `emscripten` covers no macOS, iOS, Android, FreeBSD code, Linux linking, GCC or tools.

### 2.9 CI and pre-push time

- **Definition:** added 2026-11-06 (the user named testing and CI as the bottleneck). **2.9a** ccache in the CMake
  jobs of `verify.yml` and `ci.yml`, the Windows CMake job on Ninja; **2.9b** a light run builds only one MSBuild
  configuration and, on a push, leaves Ubuntu x86_64 to `verify.yml`, which runs the auto-test game; **2.9c**
  `prepush.py --auto`. *Done when:* CI confirms a push that changes a few files in under 10 minutes, and a session
  that changed only the editor runs one stage. The state before it is the tag `pre-2.9`.
- **Baseline (2026-11-06,** light run 42281919227, Verify 42281919108): `ctest` 1106 tests in 8 s, the auto-test
  game about a minute per renderer. A push cost Verify 8 min and light CI 18 min, about 70 runner-minutes; longest
  chain auto-test game 81 s, Windows 907 s (configure 176, build 466), Parity 100 s. Nothing cached but the
  downloaded sources; 403 of the 945 compile steps were SDL2, SDL_sound, freetype, allegro, vorbis, theora and gtest;
  the engine compiled 8 times per push. Locally a full `prepush.py` after a Common header change was 20 to 25 min,
  `sanitizers` 13 min.
- **Result, 2.9a-c** (landed 2026-11-07, the eight commits of `probe-2.9` fast-forwarded):
  - ccache through `CMAKE_C_COMPILER_LAUNCHER`/`CMAKE_CXX_COMPILER_LAUNCHER`; `.ccache` (at most 500 MB, 1 GB in
    the `build` jobs) kept by `actions/cache` under a key with the commit hash, restored by prefix, never
    overwritten. Jobs: Verify's GCC and clang header jobs, `ci.yml`'s five `build` platforms (MSVC: ccache release
    4.14.2, checked against GitHub's SHA-256). Left out: the auto-test game job (90 s with the cache, 81 s
    without), Emscripten, Android, the Linux image jobs, `macos.yml`, `analysis.yml`.
  - The Windows CMake job builds with Ninja (the Visual Studio generators take no launcher), `CC`/`CXX` set to `cl`
    (a MinGW gcc is first on the runner's `PATH`); binaries in `build/`, not `build/Release/`. `/MP` only for the
    Visual Studio generators. ccache works with MSVC's `/GL`, `/Fd`, `/FS`: 1276 of 1318 calls cacheable, warm hit
    1275 of 1276; one MSVC build is 0.41 GB of cache, a GCC build 0.13 GB. `compile_commands.json` commands start
    with `ccache`; clang tooling drops it (checked with clang-tidy 19.1.0). The FetchContent cache key is
    `fetchcontent-2-` (a tree configured by the VS generator stops a Ninja configure).
  - 2.9b: on a push the `build` matrix is Windows alone; Verify's "Linux (GCC)" job builds and runs the auto-test
    game with both renderers; PRs and manual light runs keep Ubuntu-x86_64. `Script/linux_jobs.sh gcc` does not
    run the game.
  - 2.9c: changed paths (merge base with upstream to working tree, or `--base`) are matched against `AUTO_RULES`,
    first rule decides, unknown path means every stage; rules from what each build reads (`ninja -t deps` of the
    Emscripten tree: 0 files under `Compiler/` and `Tools/`, 54 under `Plugins/`). `--dry-run` prints the choice.
  - Probe, warm (ac4ab0650): Verify 6.9 min (GCC 408 s, clang headers 151 s, was 289); Windows 569 s (was 907),
    MSBuild Engine 156 (474), Tests 190 (456), Tools 104 (418), Editor 134 (212). Full run (8a17b00d0): 26 jobs green
    in 20.7 min.
- **Result, 2.9d x64 only on Windows** (2026-11-08, landed 2026-11-09): the MSBuild test, engine, tools and editor
  jobs build x64 Release on every run and x64 Debug in full runs; parity, PDB, tools archive and packaging take x64;
  `ags.iss` installs in 64-bit mode (64-bit Windows only) with `vc_redist.x64.exe` (14.42.34433) and
  `Magick.NET-Q8-x64.Native.dll`; `prepush.py`'s `msbuild` builds x64. The editor already had x64 configurations, so
  no port was needed. Measured: editor NUnit x64 537 passed, 25 ignored, 0 failed; `compare_builds.py` 59 identical,
  auto-test 2414 of 2414, PARITY; full run 42526395741 green, installer 75.6 MB, Windows tools zip 2.8 MB.
- **Result, first push measured** (2026-11-09, `525ddd44d`): Verify 6 min 35 s, CI 12 min 15 s (estimate was
  12.5). The push filter chose the Windows CMake job alone; caches warm (GCC 1015 of 1016 hits, clang 560 of 561,
  MSVC 1274 of 1275). Critical path, serial: auto-test game 110 s, Windows 504 s (configure 91, build 214, tests 30,
  auto-test runs 114), parity 112 s.
- **Result, follow-up** (2026-11-09, `probe-2.9-followup`, four commits): the MSBuild Tests job runs in full runs
  only (305 s there); an apt cache (~79 MB) cuts the install step by 15 to 40 s per Ubuntu job (e.g. Ubuntu-x86_64
  52 s → 21 to 22 s); an ARM64 auto-test retry (`continue-on-error` on the first attempt); every CMake job takes its
  dependencies from the `ags-deps` cache through `Script/fetch_deps.sh` (mirror 12 MB, 7 archives; download 13 to
  15 s cold, 0 to 1 s warm). The light run is not shorter: the configure (76 to 101 s) dominates, not downloads.
- **Result, the push after landing** (`a04697491..edb87dc88`): Verify 6 min 53 s, CI light 13 min 44 s; critical path
  game 89 s, Windows 619 s (configure 89, build 281), parity 108 s. Runners come in two speeds (by the cache-free
  auto-test runs: 63 to 64 s and 50 s on fast ones, 74 to 75 s and 57 to 58 s usually; build step 208 to 214 s
  against 261 to 284 s). Time to expect for a light run: about 13 minutes, 12 on a fast runner.
- **Found:**
  - Every CMake job downloaded its dependencies at every configure, cache hit or not (FetchContent runs its download
    step each time); the runs of 2026-11-09 failed there on HTTP 504. Fixed in the follow-up by the `ags-deps`
    cache and `fetch_deps.sh` (Android had it since 2026-11-02); googletest now goes through `ags_fetch_url`.
  - 2.9d's first full run (42524209246) failed in Windows Packaging: `build.ps1` checks `Source/Redist` against
    `checksums.sha256`, which still named the x86 redistributable; the survey missed it. Fixed; 42526395741 green.
  - Both Verify jobs save the apt and `ags-deps` caches under the same keys; the clang job saves first and the GCC
    job's save is refused, so the apt archive is the clang job's package set. Not changed (the job name in the key
    would end it).
  - On a fresh `_deps` extraction the Linux jobs compile 288 more calls (all hits); not looked into.
- **Decisions:**
  - 2026-11-07 (the user): LTO stays in the verification builds (2.9e). With a warm cache the Windows build step is
    15 s of objects and 255 s of `/GL` links (`tools_test` 66, `ags` 36), GCC's `ags` link 112 s; turning LTO off
    there would have taken most of it away.
  - 2026-11-08 (the user): the installer ships the x64 `acwin.exe` and editor; every x86 build with an x64
    alternative goes; what exists only as 32-bit stays; the Linux i386 packages stay, in full runs and tags only.
  - 2026-11-09 (the user): plugin DLLs are x64 from now on, nothing more needed (the seven `Plugins/*/msvc` projects
    have x64 configurations; no CI job built or shipped them). An x64 engine cannot load a 32-bit plugin DLL.
  - 2026-11-09 (the user): no 32-bit test run on a push is accepted and `ctest` is not added to the i386 package
    build; the MSBuild Tests job moves to full runs; the auto-test game stays in the Windows CMake job (a job of its
    own would have given about 10.5 min).
- **Lessons:** a branch's caches are not visible to another branch, so a probe's caches do not count for the main
  branch. The follow-up's slower times were first put down to a GitHub incident; reading 13 runs showed they are the
  usual runner speed (the cache-free auto-test runs tell the two speeds apart).
- **Not verified / left open:**
  - The "under 10 minutes" of the done-when is not met (about 13 min); the second half holds. The time left is LTO
    linking, kept by decision.
  - Still open from the plan's list: upstream's workflows, which fail on the port branches; the laptop for the WSL
    stages. Whether the `_deps` caches go: the user decides.
  - No 32-bit build runs a test anywhere; three shipped targets are 32-bit and built in full runs only (wasm32, the
    Linux i386 packages, Android `armeabi-v7a` and `x86`). `ctest` in the i386 build would need googletest in the
    builder image, a local-googletest path, `-DAGS_TESTS=1` in `debian/rules` and a probe.
  - The ARM64 retry is untested (the first attempt passed). A cold push was not observed. The Linux package and
    tools jobs in containers do not get the mirror; the i386 container still does not resolve `github.com`.
  - `setup_ags_build_deps.bat` still builds the x86 libraries and downloads the x86 redistributable.
  - 2.9d: the installer installed and run, the editor window opened by hand, an upgrade over an x86 install, the 25
    ignored NUnit tests compared with x86.

### 2.9f The time of the work itself

- **Definition:** added 2026-11-22 (the user: "we run too much, too many expensive things, and often when not
  related to the work that was being done"). Not CI's time, which 2.9a to 2.9e took: what the sessions build and
  run between two pushes.
- **Baseline** (the session transcripts from 2026-11-04 to 22, the stage times that `prepush.py` prints in its
  summaries, and the ninja logs of `.tidy/dev`; the readers are in the git-ignored `.compare/helpers/29f/`):
  - 252 `prepush.py` runs with a summary, 33.8 h of stage time, 101 of them by subagents; 155 runs passed every
    stage (14.1 h). By week: 10.5 h, 19.1 h, 4.1 h (after "WSL only at the very end", 2026-11-17).

    | Stage | Runs | Hours | Failed | Failed while every other stage of the run passed |
    |---|---|---|---|---|
    | `build` (+ `ctest`) | 122 | 9.7 | 7 | 2 |
    | `tidy` | 140 | 4.3 | 53 | 41 |
    | `emscripten` | 90 | 4.3 | 2 | 2 |
    | `linux` | 83 | 4.0 | 5 | 2 |
    | `msbuild` | 107 | 4.0 | 11 | 5 |
    | `sanitizers` | 18 | 3.0 | 10 | 10 |
    | `libcxx` | 98 | 1.8 | 3 | 1 |
    | `buildlists` | 46 | 1.2 | 5 | 3 |
    | `format` | 142 | 0.7 | 8 | 5 |
    | `headers` | 97 | 0.6 | 2 | 0 |

    The `build` stage took 225 s at the median and under 60 s in 8 runs of 122. After a failed run, 77 runs spent
    2.5 h on stages that had just passed.
  - About 600 build commands in `.tidy/dev` (500 by subagents), 9.2 h in the foreground. The latest one: 9 objects
    compiled in 5 s, then `engine_test.exe` linked in 9 s, `ags.exe` in 65 s and `engine_full_test.exe` in 109 s,
    115 s in all. The tests have `INTERPROCEDURAL_OPTIMIZATION FALSE`, but they link the `engine` and `common`
    libraries, which are compiled with `/GL`, so each program's link generates their code again. Over the tree:
    1361 objects 1441 s, 40 link steps 767 s (the sums of the steps; `compiler_test.exe` 121 s, `common_test.exe`
    88 s, each tool 26 to 38 s).
  - A configure of that tree: 108 s. Under CMake's profiler (`--profiling-format=google-trace`), 177 of 197 s
    were `GoogleTest.cmake`: `gtest_add_tests` reads every test source with CMake's regular expressions (155,819
    `string` calls) at every configure, which a new `.cpp` in a `CMakeLists.txt` causes. `prepush.py`'s
    `buildlists` stage (98 s a run) and CI's configure step (76 to 101 s, "Result, follow-up" above) are this.
  - `ctest`: 1477 cases, 38 s of processor time in all. The tests were never the cost.
  - `--auto` gave every stage to any file of Common, Engine or Plugins; the editor's solution was built for a
    change of the engine, of which it compiles no file (`NativeDLL.vcxproj` references `Common.Lib` only).
- **Result:**
  - `option(AGS_IPO ... ON)` in the root `CMakeLists.txt`; `.compare/helpers/build_dev.py` configures `.tidy/dev`
    with `-DAGS_IPO=OFF` (and still with the precompiled header). Measured there: the whole tree again, but for
    the header check's objects, 201 s; one engine source and `engine_full_test` 4 s (compile 2.2 s, link 1.1 s) against
    115 s; the 40 link steps 78 s against 767 s; `ags.exe` 1.9 s, `engine_full_test.exe` 1.0 s. The price is in the
    compile, where the code is generated now: `engine` 520 s against 316 s for its 253 objects, and a large test
    source is slow at `/O2` (`game_entities_test.cpp` 37 s in the full build). 1449 tests pass, in 12 s.
  - `ags_register_tests(target)` (root `CMakeLists.txt`) replaces the five `gtest_add_tests` calls:
    `gtest_discover_tests(... DISCOVERY_MODE PRE_TEST)`, which asks the program for its tests when `ctest` runs
    (`gtest_add_tests` stays for CMake before 3.18). The configure of `.tidy/dev`: 108 s to 3.4 s. The list of
    `ctest -N` before and after: 1449 and 1450 names, the same but for the two parameterised tests of
    `game_compat_test.cpp`, now listed by instance (`Releases/GameCompat.Room/v4_0_0_30`; 2 patterns before, 4
    names now), and `Bytecode0.P_r_o_t_o_t_y_p_e`, which is inside a comment of `cc_bytecode_test_0.cpp`: the
    source search listed it and `ctest` reported it as passed with no test run.
  - `prepush.py`: the stages that build nothing run first (`tidy` moved before `build`; it needs the configured
    tree's `compile_commands.json` only) and a failure there stops the run before the builds (`STOPPED` in the
    summary; `--keep-going`). `--quick` leaves `libcxx`, `emscripten`, `linux` and `msbuild` for the run before a
    push, but for the code nothing else builds: the editor's (keeps `msbuild`), and a change inside a platform
    `#if` or in a platform directory other than `windows` (keeps `emscripten`; the lines the diff touches are
    looked up in the file's preprocessor blocks, so a change elsewhere in such a file does not count).
    `--rerun-failed` runs the stages that did not pass in the last run (`.tidy/prepush/last_run.json`). The
    `msbuild` stage builds the solutions of `MSBUILD_RULES`: Tests and Engine for an engine file, Tools and the
    editor's for the editor's code, all of them for Common, a project file or the script API header. A
    `.vcxproj.filters` file needs no stage (no build reads it).
  - AGENTS.md "Verify before you report done" has the table of what to run when.
  - Verified: `prepush.py --auto --quick` on the working tree of 5.12 (81 paths) passed in 270 s (`format` 16,
    `buildlists` 7, `tidy` 118, `build` with LTO and `ctest` 128); `--only linux` passed (GCC, configure 7 s, 1446
    tests); the stop after a failed check, `--keep-going` and `--rerun-failed` with stand-in stages
    (`.compare/helpers/29f/check_prepush_flow.py`).
- **Decisions:** `prepush.py`'s own `build` tree keeps LTO, by 2.9e. Asked again on 2026-11-22 with these numbers,
  not answered: it is the user's to lift.
- **Not verified / left open:**
  - CI has not run the new test registration: the Windows CMake job and macOS call `ctest -C <type>`, the
    sanitizer and coverage jobs run it under their environments (a discovery under ASan was not tried).
  - The `msbuild` stage with fewer solutions on a tree built from nothing (the kept `.tidy/prepush/msb` had every
    program).
  - How much `--quick` saves in practice: a reading of the transcripts after some weeks, with the same scripts.

### 2.10a Compile time as a metric

- **Definition:** added 2026-11-15 (PLAN.md 2.10, RUNTIME-SPLIT.md 9). `Script/refactor_metrics.py --ninja-log
  <path>` reports the compile time of the first-party objects of a ninja log: the total, the median per object,
  and the same per top-level directory, `Engine/game` and `Engine/game/script_api`; `--json` carries it too.
  2.10 stays open for 2.10b (a precompiled header, unity builds).
- **How it reads:** only objects (`.obj`, `.o`) of the CMake `compile_commands.json` beside the log count; a
  step's time is its end minus its start, and the last entry of an output wins. The source of an object comes
  from that database (its `output` and `file` fields, relative to the source directory in `CMakeCache.txt`);
  sources under `libsrc`, `_deps` and the like, and anything under the build directory, are left out. Without
  the database the object's path decides (checked equal on a copy of a log: same 558 objects, same totals).
- **Result (2026-11-15):** numbers, configuration and compilers in BASELINE.md "compile time". 558 objects:
  MSVC 1731 and 1676 s (median 2.70 and 2.59 s), GCC 1604 and 1585 s (2.37 and 2.36 s). `Engine/game`: MSVC 444 and
  434 s, GCC 465 and 460 s; `script_api`: MSVC 125 and 122 s, GCC 108 and 109 s. Builds took 3.3 to 3.5 minutes
  each. The first reading of PLAN.md (446 s and 122 s, MinSizeRel MSVC) is confirmed. A fit over the files of
  `Engine/game` gives 2.4 s fixed plus 1.06 ms per line with MSVC (the first reading said 1.3 ms) and 2.3 s plus
  2.0 ms with GCC.
- **Found on the way:** the resource compile of `Engine/resource/version.rc` is a compile edge in the database
  with a `.res` output; the script counts objects only. A build directory inside the source tree (as in
  `.compare/`) makes its fetched sources look first-party unless the build directory is excluded.
- **Not verified:** the numbers come from one machine with a parallel build, so a step's time includes load from
  its neighbours; one MSVC and one GCC version; no other configuration (Release with LTO moves the compile work into
  the link and is not measured by this).

### 3.1 Dead platforms

- **Definition** (D2, D6): remove `PSP/`, `Engine/Makefile.psp`, the plugins' `Makefile.psp` and `psp.c`,
  `Engine/util/library_psp.h`, the 8 `AGS_PLATFORM_OS_PSP` branches, pre-Windows 7 code paths and toolsets; iOS and
  FreeBSD stay; delete the `ags4-framescript` branch. *Done when:* `AGS_PLATFORM_OS_PSP refs` = 0 and the folders
  are gone.
- **Result (2026-11-04):** done; tag `pre-3.1` (local) marks the commit before. Removed the PSP port, its Makefiles,
  `psp.c` and `exports.exp`, the `PSP_VERSION` blocks, parallax's `dummy()`, the 8 defines and their references.
  Pre-Windows 7: no toolset to remove (all 124 `PlatformToolset` entries are `v143`); removed the editor's
  `IsWindowsXPOrHigher`/`IsWindowsVistaOrHigher`, old Windows names in the About box, the debugger's Win9x check,
  the Win9x workaround in `AGSWin32::GetDiskFreeSpaceMB`; the installer warns below Windows 7. Verified:
  `compare_objects.py` 610 objects identical, only `ags_parallax.cpp` differs; `prepush.py` all stages; PSP refs 0;
  corpus run 53 of 53 rooms.
- **Found:**
  - `GetDiskFreeSpaceMB` ignores the `GetDiskFreeSpaceExW` result, so a failed call returns an uninitialised value
    (a TODO marks it). Returning 0 is not the fix: both callers read it as "disk full" and would refuse saves when
    the save directory does not exist yet. Open.
  - Corpus runner (1.4): `--startr` only sets the start room of a new game, so a room's script can send the player
    on (two of 54 rooms do, 25 → 503 and 500 → 502), and `run.py` charges the rest of the run to the start room
    because it only checks for `Loading room <n>`. It should report the rooms loaded.
- **Decisions:** kept by the contract: `eOS_PSP`/`eOSPSP` in the script enum (C3: removing renumbers `eOSWeb`,
  `eOSFreeBSD`), `"psp"` in the `override_os` names (C6), the savegame reader's skip of the Vista rich-media header
  (C2; later removed in 3.4 step 3).
- **Not verified / left open:** the installer, the Xcode project; the save-time call of `GetDiskFreeSpaceMB`.
  `ags4-framescript` (local, commit `5fb51ad7d`) not deleted: the agent's `git branch -D` was refused, left to the
  user.
- **Closed since** (record moved from "Open items from finished tasks", 2026-11-23): `GetDiskFreeSpaceMB` on Windows
  reports a failed `GetDiskFreeSpaceExW` (returns 100 MB, "unknown", as the other platforms' placeholders do),
  `96493c8ce` (2026-11-12, "4.1").

### 3.2a/b Makefiles to CMake

- **Definition** (D5): **3.2a** the tool Makefiles and `Compiler/Makefile` go, the `Linux Tools` and macOS tools jobs
  build and install with CMake; **3.2b** `Engine/Makefile*`, the plugins' `Makefile`/`Makefile-objs` and `make.yml`
  go, `debian/` builds through CMake. **3.2c** was re-defined (below) as "two build descriptions that cannot drift".
- **Result, 3.2a/b (2026-11-05):** full CI run and macOS run green on `32a687432`. Removed 9 tool Makefiles,
  `Compiler/Makefile`, the engine Makefiles, five plugins' Makefiles, `make.yml`. `linux-tools` runs CMake
  (`RelWithDebInfo`) in the builder image, so a failed tool fails the job; the tools archives now hold 11 programs
  instead of 4. `debian/rules` configures with CMake (`AGS_USE_LOCAL_{SDL2,SDL2_SOUND,OGG,THEORA,VORBIS}=ON`,
  `FETCHCONTENT_FULLY_DISCONNECTED=ON`, `CMAKE_INSTALL_RPATH=$ORIGIN/<rpath>`), `debian/control` needs
  `cmake (>= 3.16)`. Measured: `agscc` 34 sources both ways; engine Makefile 396 files, CMake 390, every difference
  explained (11 `apeg` MPEG files empty under `DISABLE_MPEG_AUDIO`, FreeType duplicates, guarded platform files);
  the `.deb` binary 5,418,616 bytes instead of 6,562,432 (about 1 MB was `-rdynamic`'s `.dynsym`/`.dynstr`), same
  ten `NEEDED` libraries as `e22c990b0`; Windows `ctest` 1031 passed.
- **Result, 3.2c (2026-11-07, CI-confirmed on `dd514dad9` 2026-11-08):** `NativeDLL.vcxproj` no longer links
  `Compiler_md(_d).lib`, `AGS.Editor.Full.sln` no longer holds `Compiler.Lib` (`AGS.Native.dll` 2,829,312 bytes before
  and after, `compare_builds.py` 59 identical); the unused `Release_MD`/`Debug_MD` configurations of `Compiler.Lib`
  and `Compiler.App` removed (358 lines). Drift guard `Script/check_build_lists.py` (CMake File API against each
  `.vcxproj`'s `ClCompile`/`ResourceCompile`, 15 deliberate differences with reasons), run by `prepush.py` stage
  `buildlists` and CI's Windows `build` job; first CI run: "26 .vcxproj match their CMake targets". A source added to
  one side only fails with the file named.
- **Found:**
  - The `Linux Tools`/`macOS Tools` jobs ran the Makefiles through `find ... -execdir make`, which exits 0 whatever
    `make` returns, so six tools were silently missing from the archives (`agf2dlgasc`, `agfexport`, `agsbuild`,
    `agf2dta`, `crmpak`, `spriteimport`; `crmbuild` never had a Makefile). Fixed by the CMake jobs.
  - `AGS_CASE_SENSITIVE_FILESYSTEM` was missing for `Engine/ac/file.cpp` in CMake Linux builds (set for `common`
    only; the Makefile set it for every file, so the shipped Debian engine had it). Added for the engine on Linux;
    Android and FreeBSD still do not get it, as before.
  - New in the package: `_FILE_OFFSET_BITS=64` (CMake defines it everywhere), so the i386 engine gets 64-bit file
    offsets and the `libc6` dependency goes from `>= 2.14` to `>= 2.28` (most likely FreeType's `fcntl64`; read from
    sources, not checked in the binary).
  - First full run (`672e584a7`), six builder-image jobs failed: SDL_sound's CMake package names a shared library the
    image deletes (now found through pkg-config first; an installed SDL2 sets `SDL2_LIBRARY`); `agsbuild` used
    `std::thread` without libpthread, separate before glibc 2.34 (`agsbuild` and `tools_test` link
    `Threads::Threads`); the i386 container cannot resolve `github.com` (the tools job uses the image's libraries with
    downloads off).
  - The 1.2 and 1.3 tests never reached the MSBuild test projects (`game_compat_test.cpp`, `movelist_test`,
    `plugin_api_test`, `route_finder_test`, the whole `engine_full_test`). Fixed: added, new
    `Tests.App/Engine.Full.Test.vcxproj`, the googletest submodule moved from 1.8.1 to `52204f78` (the commit
    `FetchGoogleTest.cmake` takes). MSBuild tests 990 → 1146 run, test names identical to CMake's (1147 with the
    disabled one). Still CMake-only: the two `compat_restore_*` ctest cases.
  - The shipped tools ran with asserts on: no `Tools.App/*.vcxproj` defined `NDEBUG` in Release. Fixed; every tool
    but `agscc` 20-46 KB smaller (`agsbuild` 776,704 → 730,624 bytes), auto-test package byte-identical.
  - `Convert8BitARGBTo32` (`Tools/data/sprite_utils.cpp`) stepped its `uint32_t` row pointer by the stride in bytes,
    so any 8-bit image with palette alpha taller than one row was written past its buffer; its
    `assert(dst.GetBytesPerPixel() == 32)` could never hold. Uncovered by the `NDEBUG` fix. Upstream has the same code
    (`2a7b4f1f7`, still in `upstream/ags4` `4d4b2c9cd`). Fixed 2026-11-07 (byte pointer per row, assert on
    `GetColorDepth() == 32`); test `SpriteImport.DirectImportConvert8WithAlphaTo32` crashed with
    `STATUS_HEAP_CORRUPTION` before the fix, passes after (MSVC, MSBuild, GCC).
  - `debian/make_ags+libraries.sh` read the version from a moved file and built in Debian 8 chroots (no C++17); now
    Debian 10, but Debian 10 has CMake 3.13 and no SDL_sound for SDL2, so the chroots need both installed. Not run.
- **Decisions:**
  - 2026-11-07 (the user, after seeing a CMake-generated solution with 46 projects): the hand-written solutions
    stay; 3.2c becomes a drift guard plus dropping the editor's dead compiler dependency; `Engine.Full.Test`'s
    wildcard over Engine.App's objects stays. *Done when (rewritten):* a source file in one build description and
    not the other fails `prepush.py` and CI; the editor builds without `Compiler.Lib`.
  - 2026-11-07 (the user, after talking to the maintainers): release builds keep SDL2 dynamically linked
    (`acwin.exe` + `SDL2.dll`, the Linux bundle's `libSDL2`); only CMake builds that fetch SDL2 link it statically.
    The agent's static-link change was reverted in full (it had measured `acwin.exe` 4,079,104 → 5,404,160 bytes;
    the editor copies `SDL2.dll` into every game's `Compiled/Windows`).
  - Kept: `Plugins/agslua/Makefile*` and `Plugins/agspalrender/Makefile` (standalone plugin builds, phase 7; the
    user decides after the refactor).
- **Lessons:** CI-only jobs (the Debian 10 builder image) were fixed on a temporary branch whose workflow ran only
  those six jobs, then one full run.
- **Not verified / left open:** the Debian and Linux tools jobs run only in full runs now, so a break shows late; the
  engine was not started from the new package; no dpkg-buildflags hardening in either build (read, not run);
  3.2c: the x64 editor builds at the time, a deliberately mismatched file on CI (done locally only).

### 3.3 Legacy compiler

- **Definition** (D3): remove `Compiler/script/` (the AGS 3 compiler), its tests, `Solutions/Compiler.Lib`,
  `ccCompileText`, the `ExtendedCompiler` UI, fold `test2/` into `test/`; then remove `Editor/AGS.CScript.Compiler`
  after its preprocessor's users moved to C++ (7.1c, 6.7d). *Done when:* one compiler, one preprocessor (C++), one
  test folder, no `AGS.CScript.Compiler`.
- **Result:** done 2026-11-07.
  - 2026-11-03: removed `Compiler/script` (legacy), `fmem`, their tests, `LEGACY_COMPILER`,
    `AGS_BUILD_LEGACY_COMPILER`, the editor's "AGS SCOM 3 EXT" and the legacy CI steps. Move-only renames:
    `script2` → `script`, `test2` into `test`, `Compiler2.Lib` → `Compiler.Lib`, `ccCompileText2`/`ccGetExtensions2`
    lose the `2`. A project selecting "AGS SCOM 3 EXT" (or none) gets the available compiler with a warning;
    `ExtendedCompiler` stays, unused, because the loader rejects unknown elements. Verified: CMake compiler tests
    594, editor NUnit 391, parity 59 of 59, auto-test 2414 of 2414.
  - 2026-11-07, three commits: `FastString` moved to `Editor/AGS.Editor/Utils/FastString.cs` (namespace
    `AGS.Editor`); the project deleted (50 files, about 3,200 lines) with its references, solution entries, the
    `Program.cs` assembly-resolve case and the `ags.iss` entry. Editor NUnit 547 of 547 after each commit.
- **Found:** `Compiler/Makefile` still built `agscc` with the legacy compiler (the Makefile workflow's Linux binaries
  had it); switched to `script2` at the time.
- **Not verified / left open:** the installer, the README text, `AGS.Editor.NoNative.sln` (its native project fails
  to link `Common_md_d.lib` in a fresh output directory; not compared against the parent commit).

### 3.4 Legacy data-version paths

- **Definition** (D1): five steps: game files, room files, savegames, the script API, savegame-only fields.
  Decided 2026-11-08 (D1): no legacy reader is carried; L.1 may rebuild one later.
- **Step 1, game files (2026-11-07, four commits):** `kGameVersion_LowSupported = kGameVersion_399`; older data gets
  "Game was compiled with 3.6.0.21 (data format 3060021). This engine loads games made with AGS 3.99 or later (data
  formats 3999999 - 4000034)." (still `kMGFErr_FormatVersionNotSupported`). Deleted the pre-3.99 branches in Common
  (57 lines; no `Upgrade*()` function went) and Engine (158 lines, 17 files, 29 checks), the enum values
  `kGameVersion_360_21` to `_363_16` and `_362_07`. Tests `GameDataVersion.*`. Measured: `legacy version checks`
  62 → 0 (files 22 → 0); Engine lines 125744 → 125616; ctest 1150 of 1150, auto-test 2414 of 2414, corpus 53 of 53
  with an identical per-room table.
  - Left, constant now: `GUI::DataVersion` has no reader; the four runtime behaviour switches are always on, so their
    C6 config overrides change nothing; `DialogOptions`' `line_x_off`, `normal_area_counter_align_pad`,
    `fixed_padding` are always 0; `FindNearestWalkablePoint`'s old method is called by `route_finder_test` only;
    `InventoryItemInfo::ReadFromFile`'s version parameter is unused. GUI version checks stay (3.99 data carries
    `kGuiVersion_350`). The editor's `ImportOldGame` now refuses pre-3.99 games too (6.7 deletes it).
- **Step 2, room files (2026-11-08, six commits):** `kRoomVersion_LowSupport = kRoomVersion_400`; an older room gets
  `kRoomFileErr_FormatNotSupported` with its version (pre-4.0 rooms wrote a bare 16-bit version). Deleted the
  `< kRoomVersion_400` step of `UpdateRoomData` and four enum values (17 lines). The editor refuses projects saved
  before version index 3999901 ("open and save it with the AGS 4.0 editor first"; `ProjectVersion.Check`,
  `ProjectVersionTests`); `UpgradeGameRoomsOpenFormatTask` and `ConvertAllRoomsFromCrmToOpenFormat` deleted (123
  lines); "Import existing room" and room templates read the file first and refuse an old `.crm` with one message.
  Measured: comparisons with a pre-4.0 room version 3 → 0, enum values below `kRoomVersion_400` 4 → 0; ctest 1166 of
  1166; MSBuild tests and NUnit 556 of 562 (6 skipped); the headless editor refuses copies claiming 3060316 and
  3999900; auto-test 2414 of 2414.
- **Step 3, savegames (2026-11-08, five commits):** `kSvgVersion_LowestSupported = kSvgVersion_400` (4000000; was 9),
  based on a scan of every first-parent commit from upstream's 3000d69de (2023-10-02): engines wrote 4000000 from
  there and 4000018 from 1b1d79d31; earlier 3.99.99 saves have "Game State" version 10, below that component's floor
  since 3000d69de, so no save that loads now is lost. Five component floors raised to what 3000d69de wrote (Audio
  0 → 2, GUI → `kGuiSvgVersion_400`, Mouse Cursors 0 → 1, Overlays → `kOverSvgVersion_400`, Managed Pool →
  `kManagedPoolSvgVersion_400`). The Vista rich-media header skip went (its writer was removed in 018d8790f,
  2022-04-05): such a file is now `kSvgErr_SignatureFailed`. Deleted Engine +226 −441, Common +105 −161, 66 enum
  values; values above the floors that 4.0 engines wrote are kept (Audio 3060130, 3060303, Inventory Items 3060304,
  3060314, Script Modules 3060200, Plugin Data 1, `kDialogTopicSvgVer_363`). Tests `SavegameFile.*`,
  `Savegame.ComponentOlderThan400IsRefused`; with the old floors back they fail (Overlays throws `bad_alloc`).
  Measured: comparisons with pre-4.0 save version names 82 → 10, enum values 76 → 16; Engine lines 125748 → 125629,
  Common 51000 → 50944; ctest 1169 of 1169; auto-test 2414 of 2414; `compat_restore_4.0.0.27`/`_30` pass; the
  4.0.0.30 fixture's save is identical between engines but for Game State bytes 1740-1741, which also differ between
  two runs of one engine.
- **Step 4, script API (2026-11-08, three commits):** deleted 4 unregistered wrappers (29 lines):
  `Sc_Character_GetHasExplicitTint_Old` with `Character_GetHasExplicitTint_Old` (unbound since upstream's 1295db018),
  `Sc_free_dynamic_sprite` (registration removed by upstream's 5e852ea37), `Sc_Walkarea_GetDrawingSurface` and
  `Sc_Walkbehind_GetDrawingSurface` (added unregistered by upstream's b4f32fba4). Test
  `ScriptExports.OldApiLevelsKeepTheirSaveFunctions` checks the level gate. Measured: `script_exports.txt` unchanged;
  `compare_objects.py` 637 objects identical, the four `Engine/ac` objects differ by exactly the five deleted
  functions; ctest 1170 of 1170; auto-test 2414 of 2414.
- **Found:**
  - The plan's list for step 2 was wrong twice: `ReadExt_363_Objects` stays (`WriteRoomData` writes the
    `v363_objects` block in every room; the 4.0.0.27/30 fixtures carry it), and the LZW background branch stays
    (rooms 4000000 to 4000032 have LZW backgrounds; condition now `>= kRoomVersion_400_33`).
  - `AGS.Native`'s `load_room_script` passed a `String` to `%s` (undefined behaviour, worked on MSVC because `_cstr`
    is the first member); fixed with `.GetCStr()`.
  - Audio's pre-3.6.0.9 save branch left `total_channels` uninitialised in its `else` (deleted with the branch).
  - Upstream's, kept as they were: GUI saves 4000000 to 4000009 have no control refs and `ReadGUI` leaves the old ref
    list empty (the deleted `< 36200` copy should have been `< 40010`), while `GUIMain::SkipSavestate` reads refs from
    them (a FIXME marks it); Game State saves 4000000 to 4000023 keep the running game's `dialog_options_zorder`
    (the reset was under `< 363_02`); `ReadDescription` accepts 4000001 to 4000017 without a file format block.
  - The save floors are conservative: since the Room States floor went to 40003 (1765a7451, 2024-02-14) every floor
    could rise to what that commit wrote and the `< 400_03` branches go; not done. `load_game`'s match by data file
    name is now reached only by a game with neither GUID nor legacy ID (a TODO says so).
  - The script API level is a project setting, not a data version, so it has no 3.99 floor: a 4.0 project chooses
    any level from v321 to v400_33. Kept: the gate in `RegisterGlobalAPI` (below v362 it binds `SaveGameSlot`,
    `RestoreGameDialog`, `SaveGameDialog` to the old functions) and the four runtime switches on
    `OPT_BASESCRIPTAPI`. The plan's "registrations only pre-3.99 scripts use" has no instance.
  - 20 snapshot names that `agsdefns.sh` declares at no level (e.g. `AudioChannel::SetSpeed^1`,
    `DrawingSurface::SetPixel^3`, `InterfaceOff`, `InterfaceOn`, `SystemInfo::get_Version`); the 4.0.0.30 release
    registers them, so removing them is a C3 change. `RegisterSpeechAPI` names an unused `base_api` parameter.
- **Decisions:** 2026-11-08 (the user): the editor's now-unreachable C# upgrade steps (`UpgradeGameCommonTask`'s
  thresholds below 3999901, the 3.6 halves of seven conditions, `ScriptsComponent`'s `< 3060110`,
  `UpgradeGameFontsToFontFilesTask`'s 3.0.3.2 check) are kept: L.1's C# half, or still reachable above the floor.
- **Lessons:** `.clang-tidy` got `bugprone-signed-char-misuse.CharTypdefsToIgnore: 'int8_t'` (de-indented
  `ReadInt8()` lines became changed lines and were flagged even with `static_cast<int>`). In a worktree
  `refactor_metrics.py` stops with "Run from the repository root."; GitHub release downloads gave 504, worked around
  with `AGS_FETCH_MIRROR_DIR`.
- **Not verified / left open:** step 5 (savegame-only fields) waits for the next savegame format bump (C2). For steps 1-4: macOS, iOS,
  Android, FreeBSD, the Debian 10 builder image; real 3.6 games, `.crm` files and saves, and 3.99.99 saves (refusals
  checked with written or patched headers); the auto-test game with hardware drivers; each commit on its own (only
  final trees built). Step 2: the `linux` stage, the corpus run, the editor's import and template dialogs by hand,
  opening a 3.99.99.01 project in the editor window. Step 3: the Linux clang-tidy gate with the new option. Step 4:
  a game compiled below v362. `compare_objects.py` does not apply to steps 1-3 (runtime conditions).

### 3.5 Unused functions

- **Definition:** confirm the dead-code candidates of `refactor_metrics.py --list-dead` (154 at the time, many false
  positives) with linker-verified builds and delete in batches. *Done when:* the list holds only documented
  exceptions.
- **Result (2026-11-08):** done, 14 commits (all "(3.5)"); 283 production functions and 10 test helpers deleted.
  - Method: the linker decides. (1) GCC in WSL at `-O0` with `-ffunction-sections -fdata-sections`,
    `--gc-sections --print-gc-sections`, once with `NDEBUG` and once Debug, `nm` over 526 objects against 17
    binaries (an optimised build cannot tell inlined from unused, and CMake forces LTO on "Release" types);
    (2) MSVC x64 `/Od /Ob0 /Gy`, `/OPT:REF /OPT:NOICF /MAP`; (3) `AGS.Native.dll` Debug x86 map (38 Linux-dead Common
    functions are live there only). Helpers `.compare/helpers/dead-functions/gc_build.sh`, `collect.py`. Blind spots covered by reading
    every word hit inside `#if` blocks, the macOS/iOS/Android files, a Debug build with the debug switches on, and
    the callers of virtual families.
  - Deleted: Engine 80 functions (+1 −891 lines, 89 files), including the whole `FileBasedAGSDebugger` and
    `D3D11GfxFilter`/`AAD3D11GfxFilter`, `get_eip_guiobj`, `AGSPlatformDriver::GetIllegalFileChars` and overrides;
    Common 189 (+2 −2858, 100 files), mostly the game-data, translation and GUI writers no program uses (the tools
    have their own writer), then the GUI controls' virtual `WriteToFile` family; Tools 7 and 3 test print helpers;
    Compiler 6; test stubs 7. Test-only functions went only when their whole family was dead; 4 test cases and one
    Tools test went.
  - Measured: `dead-code candidates (unverified)` 151 → 0, new metric `dead-code exceptions (documented)` 8;
    `functions scanned` 8935 → 8695; lines Common 50944 → 47958, Engine 125665 → 124742, Tools 29032 → 28909,
    Compiler 34948 → 34883, Editor 6591 → 6586; `-Wunused-function` warnings 12 → 1; MSVC function symbols
    112929 → 112088. `compare_objects.py`: pure-deletion batches "1929 removed, 0 changed, 0 added"; with the two
    virtual families 1946 removed, 62 changed (each only by vtable displacements one x64 slot down), 1 added (a
    renamed vcall thunk). Verified: prepush all stages, ctest 1165 of 1165, NUnit 556 of 562 (6 skipped), auto-test
    2414 of 2414.
- **Found:**
  - The gc builds were wrong three times, caught by reading `#if` hits: `CfgWriteFloat` is called under
    `AGS_PLATFORM_MOBILE` (`mobile_base.cpp:149`); `Stream`'s `ReadAndConvertArrayOf*`/`WriteAndConvertArrayOf*` (10)
    and `SwapBytesFloat32`/`IntFloatSwap` serve the big-endian path; `String::FillString` is called by the
    `String(char, size_t)` constructor. All kept.
  - `stream.h`'s big-endian branch does not compile (it calls `ReadAndConvertArrayOfInt24`, the function is
    `...UInt24`).
  - The `DEBUG_SPRITECACHE` and `DEBUG_PATHFINDER` builds fail at HEAD (`spritecache.cpp`'s `LoadSprite` log uses the
    private `ResourceCache::_cacheSize`; `route_finder_impl.cpp:119` names undeclared `Debug`, `xx`, `yy`).
  - Not touched: `RunEventInModules`' last parameter is always `false`; `SPRCACHEFLAG_LOCKED` is set and never read;
    `DebugManager::_freeGroupID` is only reset; 36 IAGSEngine members no plugin in the tree calls (C4 decides);
    `currentline` in `cc_internallist.cpp`, an unused variable, left for 3.6.
  - `compare_objects.py` had two bugs, fixed on the way: dumpbin's closing "Summary" line counted as code of the
    object's last function, and MSVC's local `$LN<n>` labels taken as functions. It now tells a deletion from a code
    change.
  - `prepush.py`'s format and emscripten stages opened files deleted in the working tree; it now lists tracked files
    that exist (`tracked_files`).
- **Decisions:** exceptions kept and listed in `DEAD_CODE_EXCEPTIONS`: the 7 iOS functions of `acplios.cpp`,
  `ReadAndConvertArrayOfUInt24`, `engine_set_pre_init_callback` and `pl_register_builtin_plugin` (Xcode project),
  copy/move special members (`= delete` is a decision), everything under `Plugins/` (phase 7),
  `cc_bytecode_test_lib.cpp`'s `WriteOutput*` (3.6), `CCStaticObjectArray`. `CCStaticObjectArray` is an open item: no
  value of its kind is made any more, but the script VM names it in `kScValStaticArray` branches on the hot path, so
  deleting it needs a Release codegen comparison first.
- **Not verified / left open:** macOS (`acplmac.cpp`'s override, the Xcode project lines), iOS, Android, FreeBSD, the
  Debian 10 builder image, a big-endian build; AGS.Native x64 or Release; MSVC Debug asserts in Windows-only code;
  header inline functions and templates never instantiated; virtual members other than the two families; each
  commit on its own beyond the per-batch build and ctest. `native_build.py` copies its Debug DLL over the
  git-ignored `Editor/References/AGS.Native.dll`.

### 3.7 Obsolete API stubs

- **Definition:** keep the plugin stubs games still need, drop the rest; fold `Common/util/wgt2allg.*` into
  `BitmapHelper` and delete it.
- **Result (2026-11-09):** done on branch `task-3.7`, three commits, 16 files, +30 −170.
  - `wgt2allg.*` gone (`[move]`): `wputblock_raw` is `BitmapHelper::BlitAllegroBitmap(dst, x, y, src, transparent)`
    in `Common/gfx/bitmap.*`, used by `IAGSEngine::BlitBitmap` only; the file-scope wrapper `Bitmap` is a local.
    `compare_objects.py` (MSVC x64): 634 objects identical, `bitmap.cpp` and `agsplugin.cpp` differ as expected.
    `allegro.h includes` 41 → 40.
  - Stubs dropped (`[delete]`, 272 → 198 lines) for the five built-in plugins (`ags_snowrain`, `ags_SnowRain20`,
    `agsblend`, `agsflashlight`, `agsspritefont`). They were reached only by an engine without `BUILTIN_PLUGINS`
    with the DLL missing; such a game now stops at "N unresolved imports" instead of running without the effect.
    Kept, reasons in the file header: `agsteam*`/`agsgalaxy*`, `agswadjetutil` (closed source), `ags_shell`/
    `agsshell`, `agsappopenurl`, `agsjoy` (defunct).
  - Verified: prepush all stages (linux ctest 1165/1165), `--only sanitizers` clean in 1060 s.
- **Lessons:** the agent writing this entry truncated PLAN.md to 0 bytes (a Python script opened it for writing, then
  failed on a non-ASCII character); restored from HEAD plus the pending diff. Scripts that rewrite a tracked file
  read and write UTF-8 and write to a temporary file first.
- **Not verified / left open:** the "DLL missing, no built-ins" case itself; whether Android's build sets
  `BUILTIN_PLUGINS`. After the tidy fix only format, buildlists, tidy and build were re-run.

### 7.1 Make the C++ tools the only build path

- **Definition:** (D7) games build through the C++ tools on Windows, Linux and macOS, byte-identical to the
  editor's former output; the editor builds through them (6.7d); no C# build code remains.
- **Starting point (2026-11-01):** `agsbuild` could not build an AGS 4 project. Five gaps: `agfreader` rejected
  version-string projects (since `ca79f81c5`); no AGS 4 room compiler for `Rooms/<n>/`; `agscc` knew API levels
  only up to `v363`; the C++ preprocessor lacked `#module`; `agsbuild` hung after failed tasks.
- **Result:** 7.1a-7.1j, 7.1m, 7.1o done 2026-11-01 to 2026-11-03; 7.1l done by 6.7d-9/6.7d-10 (2026-11-07: the
  editor's `game28.dta` is `agf2dta`'s, the harness compares without `unembed_scripts`). Room scripts stay in
  the `.crm`; the engine keeps reading embedded scripts (C1).
- **Decisions:** 7.1n (MO files) dropped 2026-11-03 unless upstream asks (#1780 keeps `.tra`; propose it there
  first). The thin format tools (`agscc`, `crmpak`, `spritepak`, `agspak`, `po2tra`) stay, with tests for their
  options.

### 7.1a Build-parity harness

- **Definition:** `Script/compare_builds.py` builds a project with the editor (`AGSEditor.exe /compile`, from Git
  Bash with `MSYS_NO_PATHCONV=1`) and with `agsbuild`, unpacks both (`agspak -e`) and prints a per-file table.
- **Result (2026-11-01):** `compare_builds.py <project> --editor <AGSEditor.exe> [--engine <acwin.exe>]`, tools
  from `.tidy/build`, builds under `.compare/builds/`, exits 0 only on full parity. First run: editor 17 files,
  `agsbuild` stopped on `#module` (7.1c) and room sources (7.1e).

### 7.1b Unblock the pipeline

- **Definition:** version-string projects, AGS 4 API levels in `agscc` with a drift test, `agsbuild` cancels on
  failure. Project upgrades stay in the editor; the tools say "open and save this project in the editor first".
- **Result (2026-11-01):** `agfreader` accepts formats from 4.0.0.34 on. One API level table,
  `kScriptAPINames` in `Common/ac/gamestructdefines.h`, used by `agscc` and `agf2dta`;
  `Common/test/scriptapi_test.cpp` guards it.
- **Found:**
  - `agf2dta` had its own API level list ending at `v363`, so it wrote the wrong API level into AGS 4 games.
  - The hang was in `PipedProcess` on Windows: a read could ask for more bytes than the pipe held (unsigned
    underflow) and block forever, because `agsbuild` kept its own copy of the write end. Fixed by bounded reads,
    closing our write ends after start, non-inheritable read ends, process start under one lock;
    `Tools/test/pipedprocess_test.cpp` aborts after 120 s on the old code. Upstream had it too.
- **Left open:** the POSIX branch reads stdout to EOF before stderr; a child filling stderr could deadlock it.

### 7.1c One preprocessor

- **Definition:** port what the C++ preprocessor lacks from `Preprocessor.cs`, move the C# tests to C++.
- **Result (2026-11-01):** `#module` was the only missing directive (marker
  `"__NEWSCRIPTSTART_<script>;<module>"`); all 21 C# tests already had C++ copies;
  `Compiler/test/preprocessor_test.cpp` (31 tests) now runs in `compiler_test`. All 40 auto-test scripts
  compile with `agscc`.
- **Found:**
  - `agscc` dropped the headers with the new compiler (no script saw `agsdefns.sh`); it now joins headers and
    script, as the editor does.
  - `agfreader` read `<Name>` for dialogs, items, views and GUI controls, which AGS 4 saves as `<ScriptName>`,
    so `_AutoGenerated.ash` left them out. Fixed with a test.

### 7.1d Table-driven XML reading

- **Definition:** (maintainers' design) one table per struct, rows naming member, element and reader; one generic
  `ReadFields`; defaults in member initializers, a missing element leaves the member alone. *Done when:* no
  hand-written `ValueParser::Read*` call remains.
- **Result:** `Tools/data/xml_fields.h` (2026-11-01): `XmlField<T>`, `Read<&T::M>`, `ReadWith<&T::M, Parse>`,
  `ReadElement<&T::M, Fn>`, `ReadFields`/`ReadList`; a null reader marks a known element deliberately not read;
  `UnknownElements::Skip` for tables that read part of an element. Tests `Tools/test/xml_fields_test.cpp`.
  All of `agfreader` migrated 2026-11-02, harness at 17 of 17 at each step. Left as code: entity references,
  interaction events, audio folder defaults, palette and sprite attributes, dialog file lookup. Readers use
  `UnknownElements::Report` into `XmlProblems` (`ReadAllData` is `void`).

### 7.1e AGS 4 room sources

- **Definition:** compile `Rooms/<n>/` to `.crm` in C++ (port of `convert_room_to_native` and
  `convert_room_interactions_to_native`). *Done when:* rooms byte-identical to the editor's.
- **Result (2026-11-01):** all three auto-test rooms byte-identical. `Tools/data/room_xml.*` reads every room
  format from 3.99.99.01 with the editor's load-time upgrades; `Tools/data/room_build.*` builds. New tool
  `crmbuild` (`crmbuild Game.agf <n> -o room<n>.crm --script room<n>.o`, `--header`); `agsbuild` runs header,
  `agscc`, room. Different mask resolution is an error (resizing stays in the editor); 256-colour games refused
  for now. Tests `Tools/test/room_build_test.cpp`.
- **Found:**
  - `scriptgen` did not follow the editor's `RegenerateScriptHeader` (order, `import readonly X *`), changing
    the compiled scripts' type info and TOC.
  - `agscc` lacked `SCRIPT_EXT_*`, `NEW_KEYINPUT_API` and `UNICODE`; without `SCRIPT_EXT_MANAGEDBASE` every
    managed type lost its base. Also added: TOC with `-g`, `--name`, `--ascii` reaching the new compiler.
  - `agsbuild` read obsolete `-fforce...=0` settings from elements the editor no longer saves.
  - `crmpak -e <room> script <file>` crashed (`ReadOnlyCompiledScript` passed a null room). Fixed later; upstream
    too.
  - `ImageFile::LoadPNG` copied only `width*height` bytes of RGB(A) images when no channel swap was needed. Fixed
    later with `Common/test/imagefile_test.cpp`; upstream too.
  - `agf2dta` indexes interaction events by the XML `Index` instead of the cursor schema (left open).

### 7.1f Content parity

- **Definition:** every file identical and the auto-test passing on `agsbuild` output.
- **Result (2026-11-02):** the editor's 17 files identical; compiled scripts packed separately (40 `.o` and
  `ScriptModules.lst`, loaded by the engine since 3.6.1, upstream `4de348c79`), each matching the editor's
  embedded copy; auto-test 2414 of 2414. Every script compiles against all module headers (upstream PR #1408).
  Added the AGS 4 project format to `agfreader` and the nine AGS 4 extension blocks to `data_file_writer`
  (`ext_ags399`, `v400_gameopts`, `customprops`, `fontfiles`, `guictrlgfx`, `eventtables`, `viewevents`,
  `charopts2`, `charinv`).
- **Found:**
  - Hex colours: `strtol` saturated them to `0x7FFFFFFF` on Windows; now read as `Convert.ToInt32(s, 16)`.
  - Written differently from the editor: inventory item 0 twice; views not by ID; 6-bit palette; text
    properties not unescaped; score sound and maximum score not 0; dot colour without marker style; trailing
    space in "compiled with" (`"4.00.00.34 "`); `dev_error_text` missing.
  - The dialog script converter dropped every dialog's last line (upstream too).
  - `acsetup.cfg`: `show_fps` condition inverted (upstream too); now written with `IniUtil::Merge`.
  - `compare_builds.py` did not clear its unpack folders.
- **Decisions:** `agf2dta --script-dir` removed after maintainer review (the build does not need it; it made the
  game data wait for every compile).
- **Left open:** one test project measures parity; translations, 8-bit games and old indexed interactions are
  not exercised.
- **Closed since** (record moved from "Open items from finished tasks", 2026-11-23): the "left open" notes of 7.1f were
  closed on 2026-11-12. The private 8-bit game builds byte-identical with the `pre-6.7d` reference editor in all ten
  variants (`compare_builds.py --editor <reference> --api-header pre-6.7d`, that day's `agsbuild`), once its 63
  Background palette slots hold what the reference editor writes: that editor loads a room while it builds and writes
  that room's colours into the slots, and the project's `Game.agf` (saved 2026-11-11) held another room's. Old indexed
  interactions do not exist in the 4.0 projects the tools read (D1). Found: the editor's `CopyGamePalette` shares the
  `PaletteEntry` objects with the game, so opening a room changes the game palette and the next save writes it (fork
  and upstream `ags4`; OPEN.md).

### 7.1g Drift guard

- **Definition:** unknown elements reported; a property added in `AGS.Types` without teaching the tools (or
  listing it as editor-only) fails a test.
- **Result (2026-11-02):** `agf2dta` prints `XmlProblems` as warnings, errors with `--strict` (also via
  `agsbuild`). `AgfElementsTests` (C#) checks serialized names against `Tools/data/agf_elements.txt`
  (regenerate with `AGS_UPDATE_AGF_ELEMENTS=1`); `AgfElements` (`Tools/test/agfreader_test.cpp`) checks every
  name has a row; a row without reader means editor-only, reason in a comment. 37 classes.
- **Found:**
  - Characters' `Enabled` and `Visible` never read; the writer always set both.
  - Sprites' `ImportColorDepth` (`SPF_KEEPDEPTH`) not read or written.
  - Global variables' `ArrayType`/`ArraySize` ignored; defaults not lower-cased (`bool b = True;`).
- **Left open:** `spriteimport` does not re-import as 8-bit for `ImportColorDepth` 8; rooms and translations not
  on the list.

### 7.1h Diagnostics for the editor

- **Definition:** machine-readable diagnostics and clean cancel, so the editor (6.7d) can list errors and cancel.
- **Result (2026-11-02):** `agsbuild` parses the tools' existing output (`Tools/agsbuild/diagnostics.cpp`)
  instead of each tool printing JSON. `--json`: stdout carries only JSON lines (format in
  `Tools/agsbuild/diagnostics.h`). Cancel by SIGINT/SIGTERM or `cancel` on stdin: tools killed
  (`PipedProcess::Terminate`, process group on POSIX), exit code 2, no tool processes left. `tools_test` 109
  pass; parity 17 of 17, auto-test 2414 of 2414.
- **Not verified:** the POSIX side of `Terminate` locally.

### 7.1i Split `BuildWithTaskManager`

- **Result (2026-11-02):** 535 → 45 lines: `ReadProject`, then one `Add*` function per stage on a `BuildContext`.
  Order unchanged (it decides file order in the package); 17 of 17 identical.

### 7.1j CI

- **Definition:** a Linux job builds the auto-test with `agsbuild` for the platform jobs (1.7); a Windows job runs
  the parity harness until 6.7d.
- **Result (2026-11-02):** `Script/agsbuild_autotest.sh` (strict mode, 2414 of 2414 locally); the `Auto-test
  game` job builds tools only and uploads `auto-test-game` for every `build` job; `Windows Build Parity` runs
  `compare_builds.py` (green at 2a43f3092). Green in runs 41442221520 and 41461852760.
- **Lessons:**
  - `Engine/util/library_posix.h` used `Path` unqualified after using-directives left the headers: every POSIX
    build broke.
  - MSBuild `Tools.Test` did not compile `scriptgen.cpp`.
  - Android configures CMake eight times, each downloading five dependencies; DNS blips failed the job.
    `Script/fetch_deps.sh` downloads once with retries into `AGS_FETCH_MIRROR_DIR`.

### 7.1m PO translation sources

- **Definition:** (found by 1.4) `agsbuild` asked for `<Name>.trs`, so AGS 4 projects with a `.po` failed.
- **Result (2026-11-02):** `ReadPO` follows `Translation.LoadDataImpl`, `WriteTRA` follows
  `TranslationsComponent.CompileTranslation` (`Tools/data/tra_utils.*`). The private game's `Italian.tra` is
  byte-identical to the editor's.
- **Found:** `StrUtil::GetKeyValue` ignored its separator and split on `=`: TRS annotations and PO contexts
  (`PARSERWORD:5`) were never read.
- **Not verified:** font overrides in a `.tra`; non-UTF-8 translations with escapes above 127.

### 7.1o `trac` → `po2tra`, decompiling to PO

- **Result (2026-11-03):** tool renamed `po2tra`; `WritePO` replaces `WriteTRS` (editor's layout, entries
  sorted, parser words as `??? (word <id>)`). PO → TRA → PO → TRA tests; on the private game's PO (783 texts,
  79 with escapes) both `.tra` decompile to identical POs.
- **Decisions (2026-11-03):** upstream gets `po2tra` next to its own `trac`, which stays; removing `trac` needs
  the maintainers' agreement.

### U.3 Pieces for #2316

- **Open:** branches 2 (`agfreader` reading the AGS 4 format as plain `ValueParser` reads, with the AGFReader
  tests; no tables or drift guard, per the review), 3 (`agf2dta` parity) and 4 (`crmbuild`), #3187-#3189, stacked
  on `upstream/ags4` (ledger in `docs/UPSTREAM.md`).
- **Decisions:** `--json`, cancel and the stage split stay fork-only until #2530. The game info stays unescaped,
  as the 4.0 editor writes it.
- **Lessons:** upstream is C++11; `.compare/helpers/port.py` ports hunks (and converts `xml_fields` rows to plain
  reads), `.compare/helpers/cxx11.py` checks `-std=c++11`. `verify_strict.sh` once reported "ok" with a failed
  test (now fails on any `FAILED`).

*Moved from PLAN.md U.3 "Status" (2026-11-23):* #3187 merged 2026-11-12 (`140b7d7de`); #3188, #3189 open, review round 3
answered and force-pushed 2026-11-12; rebased on `140b7d7de` and pushed again 2026-11-13 (`d8cf4ef42`, `b75cf43e4`):
`agfexport` writes `acsetup.cfg` with `IniUtil::WriteToString` again (ivan-mogilko's review: `Merge` on a deleted file
merges nothing), the game info texts unescaped as upstream's tool has them, the dialog option texts too. *Later (the
user, 2026-11-13; agreed with ivan-mogilko on #3188):* one line format in `IniUtil`, a separate change off `master`
(PLAN.md U.3 keeps the definition).

*2026-12-03, #3189's review (ivan-mogilko) and the fork:* the PR answered in one round (`a6fc9ebd8`, rebased on
`165b08e78`): no comment about what the editor does or naming its functions, unnamed entries left out where the
header lists are collected, the API header hard-linked, one `TextProperty`, a room of another game's masks scaled,
256-color rooms built, `--prepend` removed, no `--gfxdriver` in the auto-test script, `crmbuild.vcxproj.filters`.
The reviewer does not want byte parity with the editor as a design reason in upstream's tools; the fork keeps its
own comparison. Taken into the fork in `edda847b3` (Opus 5.5, Fable 5.2 reviewed the PR round): the mask scaling,
`--prepend` removed (each room's header `room<n>/room<n>.ash`), one `TextProperty`, room texts always UTF-8 (the
Windows-1252 conversion gone), unnamed entries skipped where collected, the hard link. Not taken: the comments
(a reviewer's preference), the auto-test script's `--gfxdriver` (it keeps CI runs off the platform's default
driver); 256-color rooms the fork already built. The room build cache holds (a second build kept all rooms); a
project builds its rooms once after the update. Found on the way, upstream only: `crmpak -e back0` of an 8-bit
room exports a black palette (the main palette is never copied into frame 0), and upstream's dialog script of the
private 8-bit game fails in `agscc` ("Unterminated string").

### U.4 Agent docs upstream

- PR #3185 (base `master`, `066cb1152`), open: `AGENTS.md` and `docs/context/`.
- **Decision:** the fork's `docs/context/` is a copy; review changes are made in the worktree and copied here,
  never edited here first.

### 6.0 study: ags-for-mac, #1092, #3177

- **Result (2026-11-04):** evidence in `EDITOR-SPLIT.md`. Measured on the fork: 17 `AGS.Types` files use WinForms
  (5 only through an unused `using`); 112 `[Editor]` on 10 `UITypeEditor` classes, 11 `[PropertyTab]`, 91
  portable `[TypeConverter]`; no `System.Drawing.Font` or `Bitmap` in the model (the earlier "55 Font / 15
  Bitmap" were AGS's own `Font`); `Icon`/`Graphics`/`Bitmap` only in plugin interfaces and templates; 9 static
  GUI delegates. ags-for-mac's `libagsnative`: 3,072 lines, 72 C functions, 38 of them rooms.
- **Decisions (2026-11-04):** 6.0 step 1 goes upstream as U.6. 6.7c reuses the library's conventions and its
  image, sprite-file, font and GUI entry points, not the room half. The user: breaking editor plugins is
  acceptable, the editor plugin API leaves C5, 6.0 step 2 needs no further gate.
- **Not verified:** nothing was built.

### U.6 AGS.Types property grid out

- **Status:** PR #3192 open, branch `ags4-types-propertygrid` on `de5508362`: `b622391cd` move (16 renames into
  `AGS.Controls/PropertyGridExtras`), `553a83a4a` usings, `11936b3ef` tests. NUnit 382 of 382; the user checked
  the grid in the running editor.
- **Decisions (2026-11-04):** (review, ivan-mogilko) the classes go to `AGS.Controls`, controls must not call
  `GUIController`, upstream's static delegates stay; the fork's 6.0 step 1 uses the same layout.
  `PaintColorBlock` stays in `AGS.Types.Utilities` (the user). Next step for #1092: semantic attributes in the
  model and a host-side `TypeDescriptionProvider`.
- **Lessons:** the editor assembly is `AGSEditor`; the `UITypeEditor` base name must be fully qualified or
  `ReflectTypeDescriptionProvider` drops the editor silently; upstream's `Utilities.cs` mixes LF and CRLF, so
  stage it with `git -c core.autocrlf=false add`.
- **Not verified:** the Debug configuration; a clean checkout without `Editor/References`.

### 1.3 Engine unit tests for the riskiest subsystems

- **Definition:** tests for the script VM, route finder, overlay/GUI layout, savegame components, `scsprintf`,
  sprite cache eviction, with fixtures for the globals they read. *Done when:* engine test files >= 15.
- **Result (2026-11-05):** 15 commits. `Engine/test/*.cpp` 6 → 16,
  `engine_test` 4 → 51, `engine_full_test` 8 → 111 (it now builds `Compiler/script/*.cpp`), ctest 881 → 1031 of
  1031. Mutation checks fail the expected tests. `compare_objects.py`: 602 objects identical.
- **Found (fixed, each with a test that fails without it; all in upstream `ags4` too):**
  - `RuntimeScript` destructor compared the signed link index with `0u`: slot 0 never freed, `_linkedScripts[-1]`
    read on a failed creation.
  - Link index stored as `uint8_t`: the 257th script got index 0.
  - `CalcPartsFromProgress` gave a backward run 0 steps: progress inf/NaN, a speed change jumped the walker back.
  - `GetGUIAt(kHit_Any)` used the unscaled rect.
  - `ReadComponent` read through a null handler for an unselected component (crash via
    `OPT_SAVECOMPONENTSIGNORE` or a retry).
  - Character inventory quantities saved in `unordered_map` order: save-restore-save bytes differed.
  - `ResourceCache::DisposeFreeItems` disposed the locked section, kept the free items, and erased nodes while
    iterating: `clear_cache_on_room_change` freed nothing.
- **Found (not fixed):** `FindNearestWalkablePoint` (3.6.2) skips the bottom row near the top edge (disabled
  test; a fix moves characters in existing games); `ccCompileText` section-name condition inverted (upstream
  too); `String.Format("%*d", ...)` passes `*` to `snprintf` (UB); `kSaveRestore_AllowMismatchExtra` would write
  past `game.chars` (never set); no opcode-range or code-end check in Release; joint RTTI matches types without a
  layout check and never resets; `GUIControl::IsOverControlImpl` margin only left/top; the one-argument
  `SpriteCache` constructor leaves callbacks empty; scaled-graphic AABB spans corner pixel origins;
  `WorldToLocal` truncates toward zero; the Repeat flow never shows the last point.
- **Not verified:** GCC/Linux/macOS, a Debug build, ASan, the auto-test game, the private corpus; the tests are
  CMake-only at the time (added to the MSBuild test projects in 3.2c).

### 6.0 step 1: the property grid's UI editors out of `AGS.Types`

2026-12-05, supervised by Fable 5.2, ported by Sonnet 5.5 in a worktree.

- **What:** PLAN.md 6.0 step 1 in the shape of upstream's #3192 as it stood that day (branch
  `ags4-types-propertygrid`, open, no review decision; the fork does not wait): the editors go to
  `AGS.Controls`, not to `AGS.Editor` as the plan first said, and the static delegate hooks stay. Three commits:
  the move (58 files, +231 -171, the totals of upstream's `7d9ed361d`), the unused usings (6 `System.Drawing.Design`,
  2 `System.Windows.Forms`, the `System.Design` reference of `AGS.Types.csproj`), the test.
- **How:** not a cherry-pick (22 of the edited model files differ from upstream's): the U.6 scripts were
  re-written with the tree as a parameter (`.compare/helpers/60/s1/`: `move.py`, `usings.py`, `addtest.py`), bytes
  kept outside the edits. 16 files moved with `git mv` (15 sources and `event.bmp`, embedded as
  `AGS.Controls.PropertyGridExtras.event.bmp`), `EditorTypeNames` added, 112 + 11 attributes rewritten, no
  `typeof` form left; `StringListUIEditor.Separators` became `Utilities.StringListSeparators`; five `AGS.Editor`
  files gained `using AGS.Controls;`.
- **Checked:** the 18 moved or added files equal upstream's branch but for `ColorUIEditor.cs`, where the fork's
  color mapper has its American names (`MapAgsColorNumberToRgbColor`). `Solutions/AGS.Editor.Full.sln` builds
  (Release x64) with the nine `warning CS` lines it had; NUnit 688 tests, 663 passed, 25 skipped (682, 657, 25
  before: the six new tests). The six tests prove that `Type.GetType("AGS.Controls.X, AGS.Controls")` resolves
  against the strong-named assembly and that the tab's bitmap loads. The installer lists `AGS.Controls.dll`
  already (`Windows/Installer/ags.iss`).
- **Left:** steps 2 and 3 of 6.0. Five files of `AGS.Types` still use WinForms (`ContentDocument`,
  `EditorContentPanel`, `MenuCommand`, `IDockingContainer`, `IScriptEditorControl`: step 2), and
  `Utilities.PaintColorBlock` draws with GDI.

*PLAN.md's text of this task, moved here when the docs were trimmed (2026-12-06):*

  1. [x] **Property grid out** (also U.6; done 2026-12-05 in the shape of upstream's #3192, LOG.md "6.0 step 1"):
     the UI editor classes, `StringListUIEditorControl`, `PropertyTabEvents` and `event.bmp` are in
     `AGS.Controls` (which `AGS.Types` does not reference), and the 112 `[Editor]` and 11 `[PropertyTab]`
     attributes name them by string through `EditorTypeNames` (`AGS.Types/PropertyGridExtras`); the base type's
     name is fully qualified, or the grid drops the editor silently. The static GUI delegates stay, as
     upstream's review asked (controls must not know `GUIController`); `Utilities.PaintColorBlock` stays in
     `AGS.Types` until step 2. `PropertyGridAttributesTests` resolves every attribute string with
     `Type.GetType` and fails on a `UITypeEditor` or `PropertyTab` left in `AGS.Types`. No plugin API change
     but for a plugin that names the editor types.

### 6.6: the editor's tests before its logic moves

2026-12-05, designed and supervised by Fable 5.2; an investigation, the tests and `/resave` by three Opus 5.5
agents (the last in a worktree).

- **What the investigation found:** nothing of the load, save and upgrade path runs in a test process. The 26
  components are internal and their base constructor takes `GUIController.Instance` (the project tree is null
  until the main form exists); `LoadGameFile` needs the `Game` that only `DoEditorInitialization` makes;
  `UpgradeGameManager` runs its tasks in a `BusyDialog` and shows the wizard whenever a task that is not
  implicit applies, under `/compile` too, where it blocks an unattended run. Of the sections after `<Game>` in
  `Game.agf` only `SpeechComponent` writes content (`<PamFiles>`); the other 25 write an empty `<Component>`.
  The repository held no sample room and no project older than 4.0.0.34.
- **In the test process** (`5e690a69d`): `UpgradeGameCommonTaskTests`, 64 cases: each of the twelve reachable
  steps below its version and at it (voice clip naming, the 40 FPS speed, the font height definition, the old
  looks of buttons, list boxes, text boxes and sliders, the cleared text language, labels and inventory
  hotspots, hidden border widths, the color remaps, the frame flip, the cursors' roles and events, the script
  modules of characters and items, inventory item 0, the two messages), and a current project that comes out
  as it went in. `Tools/test/data/Rooms/1/data.xml`, written by `Room.ToXmlDocument` as the editor saves a
  room, every serialized property with a value that is not its default; `RoomXmlRoundTripTests` (current
  format, the same XML after load and save, the content is there; `AGS_UPDATE_ROOM_SAMPLE=1` rewrites it) and
  `RoomXmlSample.ReadsTheEditorSample` in `tools_test` (the tools' reader refuses an unknown element).
  22 cases and the room tests were seen to fail on a changed gate, input or sample.
- **`/resave`** (`4e00063a7`): a third batch operation through `/compile`'s path. `Tasks.LoadGameFromDisk` got
  `upgradeWithoutWizard`; `UpgradeGameManager.UpgradeWithoutWizard`, which had no caller, lost its unused
  `options`, runs every task that applies without the backup task and fails when a task reports an error, also
  one the wizard lets the user skip. The rooms' optional step takes the page's default (move every object
  1 pixel up), now held by the task. Exit code 1 on a failed load, upgrade or save. `/compile`, `/maketemplate`
  and an open in the window take the branches they took. On purpose for all three batch operations: **the
  recent games list is left alone** (`StdConsoleWriter.IsEnabled`); the settings are per user and shared by
  every copy of the editor, so runs on temporary copies pushed the user's projects out of it.
- **`Script/compare_projects.py`** (`81353f493`): imports `copy_project`, `run`, `status`, `hash_file` and
  `compare_outputs` from `compare_builds.py` (which got a `labels` argument). Run with both sides the same
  build, on the test games (`ags-test-games`, branch `ags4-draconian`): `auto-test` (4.0.0.34, no task),
  `auto-test-patch` (4.0.0.31: the dialogs to the open format), `auto-test@09ea107` (4.0.0.26),
  `@e642441` (index 4000016: the rooms' optional step) and `@5f2cd90` (index 4000009: the fonts too), and a
  copy made to need the text encoding and voice clip tasks: every pair identical, 2 to 3 s a run, no
  nondeterminism; a flipped byte gave a "different" row and exit code 1. A save of an unchanged current
  project rewrites `Game.agf` only and adds `Game.agf.bak` and `Game.agf.user`.
- **Found, not fixed** (OPEN.md "6.6"): a build target without its engine files is dropped when a project is
  read; the rooms' optional step applies to AGS 4 projects saved before 4.0.0.20; the voice clip conversion
  throws on a short character name; a failed upgrade leaves the project half converted;
  `UpgradeAllRoomsOptional` is `async void`; the color remap takes a control's background and border colors
  for foreground colors; `RoomObject`'s two area switches start false under `[DefaultValue(true)]`.
- **Checked:** `AGS.Editor.Full.sln` Release x64 builds; NUnit 760 tests, 735 passed, 25 skipped (688, 663, 25
  before 6.6); `tools_test` 278 passed. **Not checked:** an open with the wizard by hand, `/maketemplate`, a
  project that needs the 16-bit or the missing sprite file path, a reference editor of another commit (none
  differs yet), `Tools.Test.vcxproj` until the push's `prepush.py`.

*PLAN.md's text of this task, moved here when the docs were trimmed (2026-12-06):*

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

### 6.0 step 2, measured: abstract the plugin surface or move it

2026-12-05, an Opus 5.5 agent, read-only; counts by grep, the sizes of option A estimated.

- **The surface is closed.** Inside `AGS.Types` its 17 files are used only by each other (`IEditorComponent`
  uses `MenuCommand`; `IProjectTree` and `BeforeShowContextMenuEventArgs` use both; `DockData` is used by
  `ContentDocument` and `IDockingContainer` only). In `AGS.Editor`: `MenuCommand` 362 references in 27 files
  (191 constructions, 36 with a `Keys` argument), `ContentDocument` 203 in 33, 16 panes deriving from
  `EditorContentPanel` (15 with a designer file; 62 overrides, 11 taking `Keys`), 20 components through
  `BaseComponent`. `AGS.Controls` and the tests use none; `AGS.Native` only the templates
  (`NativeMethods.cpp:609`, an `Icon`).
- **Where UI types cross:** `GUIController` (`RegisterIcon`, 128 calls on the concrete class; `DrawSprite`),
  `AGSEditorController` (three sprite methods), `RoomsComponent` (eight `IRoomController` members, 26 calls from
  the room panes, 8-bit indexed masks among them), the docking container, `ScintillaWrapper`;
  `ContentDocument.Control` is used 62 times as a control and passed on 37 times.
- **The two options and their sizes:** PLAN.md 6.0 step 2. A `TypeForwardedTo` for old plugin binaries is not
  possible under B (`AGS.Types` would have to reference the WinForms assembly).

### 6.0 step 2: the plugin-facing types in an assembly of their own

2026-12-07, Fable 5.2, in the main tree (a move: no builder agent); the user chose to start the way to 6.8
after the MCP server's `create` and `delete`, option B as recommended. Tag `pre-6.0-2` is the state before.

- **What:** the 17 files of "6.0 step 2, measured" moved with `git mv`, folders kept, into
  `Editor/AGS.Types.WinForms` (assembly `AGS.Types.WinForms`, namespace `AGS.Types`, .NET Framework 4.7, C# 6,
  signed with the key of `AGS.Types`; references `AGS.Types`, `System.Drawing`, `System.Windows.Forms`). 21
  public types: the 17 files' and four delegates and enums declared in them. `AGS.Types.csproj` loses the
  files and its `System.Windows.Forms` reference; `AGSEditor.csproj`, the tests and `NativeDLL.vcxproj` (the
  templates' `Icon`) get the project reference; both editor solutions, the installer's list, `Windows/README.md`
  and the editor's assembly resolver name the new DLL. `Utilities.PaintColorBlock` went to `AGS.Controls` as
  `ColorBlock.Paint` (its two callers: the property grid's color editor and the palette pane). One unused
  `using System.Runtime.Remoting.Contexts` deleted from `GraphicAnchorTypeConverter.cs`.
- **No source of the editor, the bridge or the tests changed** but the two callers of the color block: the
  namespace is the same, so the first build passed.
- **Proof of the move:** the listing of exported types and their public and protected members
  (`.compare/helpers/60/s61/api.ps1`) of `AGS.Types` at `pre-6.0-2` equals that of `AGS.Types` plus
  `AGS.Types.WinForms` now, minus `PaintColorBlock`; `AGSEditor.exe`, `AGS.Editor.Core` and `AGS.Native` list
  the same as before, `AGS.Controls` gains `ColorBlock`.
- **Tests** (`CoreAssemblyTests`, 8): `AGS.Types` references no `System.Windows.Forms` and no
  `AGS.Types.WinForms`; neither do the core and the controls; `AGS.Types.WinForms` references only the
  framework and `AGS.Types`; the sources of `AGS.Types` name no `Bitmap`, `Graphics`, `Icon`, `Image`, brush
  or pen type (the pattern of the core's test, now shared, reads a declaration, a `new`, a `typeof` or a type
  argument for `Icon` and `Image`, which members of the model are named too, and skips texts; checked against
  the files at `pre-6.0-2`: it finds each of the 11 moved files that used such a type and `Utilities.cs`).
- **Modern .NET, tried with scratch SDK-style projects** (`dotnet build`, `netstandard2.0` and `net8.0`, no
  `System.Drawing.Common`): the sources of `AGS.Types` compile, 0 errors (59 per target before, LOG.md "6.1
  probe"); those of `AGS.Editor.Core` compile but for `Mcp/PipeTransport.cs` lines 102 to 107, the pipe's
  access rule (`PipeSecurity`, `PipeAccessRule`, `WindowsIdentity` and the `NamedPipeServerStream`
  constructor that takes them: 6 errors per target). Compiled, not run.
- **Verified:** the editor's solution, Release x64, and its NUnit suite (1,577 tests: 1,552 passed, 25 skipped for
  the tools the editor's output folder lacks); the new project alone in Debug x64 and in both AnyCPU
  configurations; `compare_projects.py` against the editor of `pre-6.3`: identical on the test game at its five
  revisions and on the two private games; the window opens the test game (`open_smoke.py`);
  `prepush.py --auto --quick` on the laptop (`buildlists`, `msbuild` with the editor's NUnit).
- **Left:** OPEN.md "6.0 step 2".

### 6.1 probe: SDK-style projects

2026-12-05, an Opus 5.5 agent in a scratch worktree; nothing of it is on the branch but the deletion below.

- **Wiring found:** every `.csproj` imports `Solutions/AGS.OutputPaths.props`; `AGS.Native` (a `.vcxproj`)
  references `AGS.Types.csproj` and targets v4.7, and the editor takes `AGS.Native.dll` through a `HintPath`
  into `Editor/References`, the build order coming from the solution; `AGS.Types`' `packages.config`
  (Newtonsoft) is used by nothing.
- **Tried:** all four projects SDK-style at net47 (406, 304, 1416 and 180 lines of project file became 21, 21,
  236 and 31): builds in 54 s (52 before), NUnit 688 tests as before, `AGS.Native` builds against it, identity
  and public API identical. Two breaks that only a comparison of the built assemblies showed: the SDK names a
  form's resources by folder on net4x (77 names) unless `EmbeddedResourceUseDependentUponConvention` is set,
  and Magick.NET's native DLL no longer reaches the test folder. net48 with C# 7.3 builds once `AGS.Native`
  targets v4.8 too. `dotnet build` builds the solution without `AGS.Native` after three changes (preserialized
  resources and their five DLLs, the tests' reference to the `.vcxproj` made conditional, a `HintPath` to the
  built `AGS.Native.dll`) and cannot build the full one (no C++ targets). `AGS.Types` for `netstandard2.0` and
  `net8.0`: 59 errors per target (`Keys` 11, `Icon` 8, `Bitmap` 7, `Graphics` 5, the WinForms namespace 5,
  three controls, one unused Remoting `using`), all in the files of 6.0 step 2; as `net8.0-windows` it builds.
- **Taken:** four source files that no project compiled and globbing would have picked up are deleted
  (`eaf16ff91`: a copy of `LookInDocumentType.cs` in `AGS.Editor`, `TranslationSection.cs`,
  `TranslationEntryOptions.cs` and `Enums/RoomResolution.cs` in `AGS.Types`).
- **Not tried:** the editor's window, a Debug build, Visual Studio's designer on the new projects, CI, the
  laptop (its Build Tools have no .NET SDK).

### 6.1 step 2: the three libraries SDK-style

2026-12-07, Fable 5.2, in the main tree; `4aab59a23`.

- **What:** `AGS.Types`, `AGS.Types.WinForms` and `AGS.Editor.Core` (the last two are newer than the probe)
  are SDK-style projects for `net47`: 406, 114 and 159 lines of project file became 15, 20 and 21.
  `Editor/Directory.Build.props` holds what they share (the output layout of
  `Solutions/AGS.OutputPaths.props`, objects where they were, NuGet's files in `.obj/nuget/<project>`, C# 6,
  no generated `AssemblyInfo`, Windows PDBs) under the condition `UsingMicrosoftNETSdk`, so an old-style
  project and `AGS.Native` take nothing from it. The core's Newtonsoft.Json is a `PackageReference`; both
  `packages.config` files are deleted (the one of `AGS.Types` named a package nothing used). The editor's
  solution is built with `/restore` (`prepush.py`, `ci.yml`).
- **Found:** an `obj` or `bin` folder beside the sources, left by a build of an old revision, is taken by
  the SDK's globs (a second `TargetFrameworkAttribute`): the props file excludes both. An IDE's C# language
  service restores into `Solutions/.obj/nuget` (ignored now). `s61/dn.py` given a relative tree writes
  under each project's folder: pass an absolute path.
- **Differences in the output:** `AGS.Editor.Core.pdb` is new in Release (one debug type for every
  project; the old project asked for none); `AGS.Types.XML` holds the same lines in another order.
- **Proof:** identity, PE kind, references, attributes, resource names and sizes and the public and
  protected members of the six assemblies and the tests are the same as before the step
  (`.compare/helpers/60/s61/api6.sh`: the probe's listing plus the PE kind, the references, the two newer
  assemblies and the folders' file lists). The solution in Release x64 and the NUnit suite (1,577 tests:
  1,552 passed, 25 skipped); the three projects alone in Debug x64 and both AnyCPU configurations, and with
  `dotnet build`; `compare_projects.py` against the editor of `pre-6.3`: identical on the test game at its
  five revisions and on the two private games; the window opens the test game; `prepush.py --auto --quick`
  on the laptop.
- **Not verified:** CI (the `/restore` lines run first on step 4's probe branch); Visual Studio's project
  system and designer on the new files; an x86 build of the solution.

### 6.1 steps 3 to 7: every project SDK-style at net48, the model and the core also for net8.0

2026-12-07. Steps 3 to 5a: an Opus 5.5 agent (`high`) in a worktree, reviewed and amended by Fable 5.2; step
7: Fable 5.2 in the main tree. `58c09841e` (the tests first), `1a0c2e6f1` (3), `1e8342489` and `564eb53e3`
(4), `c21b2a62a` (5), `9cf85127f` (5a), `63c6b405b` (7), `b478c2f8e` (a test of 6.3 that CI failed).

- **Tests first:** `ResourceNamesTests` (every `.resources` name of `AGSEditor.exe` and `AGS.Controls.dll` is
  the name of a type, as `ComponentResourceManager` looks it up) and `GifDecoderTests` (the sprite import's
  reader of animated GIFs, the only user of Magick.NET, on a GIF of three frames written into the test): 1,582
  tests, 5 new.
- **Step 3:** `AGS.Controls` and `AGSEditor` (305 and 1,423 lines of project file became 22 and 235). Sources
  and the forms' `.resx` come from the SDK's globs; the editor's 170 other embedded files stay a list (its
  `Resources` folder holds files that are not embedded). Without `EmbeddedResourceUseDependentUponConvention`
  `ResourceNamesTests` fails with 75 names.
- **Step 4:** the tests (236 lines became 29). `dotnet test <dll>` gives the totals that `nunit3-console`
  gives on the same DLL; `prepush.py` asks for English messages (`DOTNET_CLI_UI_LANGUAGE`) and reports the
  tests as not run when there is no `dotnet`. Nothing reads `Solutions/packages` any more.
- **Step 5:** `net48` and C# 7.3 for the six projects, `AGS.Native` at v4.8, `app.config`, the installer's
  check (release 528040). No source changed.
- **Step 5a:** Magick.NET 14.13.1 with `Magick.NET.SystemDrawing` 8.0.22; `GetColormap` is `GetColormapColor`.
  The package's build files copy the native DLLs of x64, x86 and arm64 (62 MB) beside every .NET Framework
  project that sees the package: `MagickCopyNativeWindows` is off and the editor copies its platform's, which
  reaches the tests' folder through the project reference. `Magick.Native-Q8-x64.dll` of 14.13.1 imports
  neither `WaitOnAddress` nor `WakeByAddress` (`dumpbin /imports`).
- **Step 7:** `AGS.Types` and `AGS.Editor.Core` target `net48;net8.0`. `netstandard2.0`, which the plan named,
  is left out: the goal is an editor that builds on Linux and macOS with the same features (the user), which
  loads `net8.0`; a `netstandard2.0` core has no way to make a pipe with an access rule
  (`NamedPipeServerStreamAcl` is missing there even with the package `System.IO.Pipes.AccessControl`). The
  `net8.0` assemblies go to `Solutions/.lib/<platform>/<configuration>/net8.0` (CI packs the whole `.build`
  folder), as AnyCPU code with portable PDBs. The pipe: on Windows both frameworks set the same rule (the
  current user, nothing from the network; .NET through `NamedPipeServerStreamAcl.Create`), on Linux and macOS
  it is a Unix domain socket made with `PipeOptions.CurrentUserOnly`. `ci.yml` gets the job
  `editor-core-linux` (`dotnet build -f net8.0` of the core).
- **Found:** an IDE that had the main tree open rewrote `Editor/AGS.Editor/Properties/Resources.Designer.cs`
  four seconds after an SDK-style `AGSEditor.csproj` arrived that named `ResXFileCodeGenerator` on the `.resx`
  (90 lines of members gone, CS0117 in the build): the project names no generator and the designer file stays
  written by hand. The tests need no package reference to Magick.NET (the probe's finding held for the
  old-style test project only). `AGSEditor.exe.config` is written by the SDK's binding redirect step: the same
  content with a space before `/>` and no final line break; no redirect, and no facade DLL on `net48`.
  `AGS.Controls.dll` has the default image base and file alignment (0x11000000 and 4096 were set). A folder
  that built an older revision keeps what the new projects no longer copy (`Magick.NET-Q8-x64.Native.dll`, the
  packages' `.xml` files) until it is cleaned. Building the editor now needs an MSBuild that takes a .NET 8
  SDK (Visual Studio 2022 17.8 by Microsoft's table; both machines have 17.14) and the .NET Framework 4.8
  targeting pack. `prepush.py --auto --quick` on the laptop passes on each step's commit, and the whole
  `--auto` on the last. Step 3's commit fails once on a tree that last built step 2 (MSB3030: its test
  project, old-style until step 4, copies `Magick.NET-Q8-x64.Native.dll` from the editor's output, where the
  first build over the older tree does not put it; a second build and step 4 pass; reproduced, the cause
  inside MSBuild's incremental copy not looked for). The tip builds and passes its tests over a tree that last
  built the pushed state.
- **Differences in the output:** new in Release `AGS.Controls.pdb` and `AGSEditor.pdb`; gone the `.xml` files
  of the packages (the tests' folder: 43 files became 36 at step 4, `nunit.framework.pdb` among them); the
  `TargetFrameworkAttribute` of every assembly says 4.8; `AGSEditor.exe` references Magick.NET 14.13,
  `Magick.NET.Core` and `Magick.NET.SystemDrawing`; the folder loses `Magick.NET-Q8-x64.Native.dll` (14.5 MB;
  7.10.0 also embedded its native libraries, 12.5 MB, and extracted them to the temporary folder) and gains
  `Magick.NET.Core.dll`, `Magick.NET.SystemDrawing.dll` and `Magick.Native-Q8-x64.dll` (23 MB). Step 7 changes
  no file of the two folders.
- **Proof, each step:** identity, PE kind, references, attributes, resource names and sizes and the public and
  protected members of the six assemblies and the tests are the same as before the step but for the
  differences above (`s61/api6.sh`); the solution in Release x64 and Debug x64; `dotnet test`: 1,557 of 1,582
  passed, 25 skipped; `compare_projects.py` against the editor of `pre-6.3`: identical on the test game at its
  five revisions and on the two private games; the window opens the test game. Step 7 also: `AGS.Native`,
  rebuilt from nothing, references the `net48` `AGS.Types`; the two projects in both AnyCPU configurations and
  with `dotnet build`; a scratch program (`.compare/s61/run7`) with the `net8.0` assemblies on Windows loads
  the test game and saves it to the bytes the `net48` ones write, and a line goes through the pipe and back;
  on Linux (WSL, Ubuntu 24.04, .NET SDK 8.0.428 in `~/.dotnet`, installed for this) both projects build from
  an export of the commit in the Linux file system, the program loads and saves the test game (the saved files
  differ from Windows' in their line ends only) and the pipe answers.
- **CI**, two full runs on the branch `probe-6.1-4` (deleted since). The first built the editor with
  `/restore` from an empty cache (the runner's SDK is 10.0.115), ran `dotnet test` and kept the `.trx`, and
  failed on one test of 6.3 that had never been in CI: `PipeTransportTests.ThePipeIsTheCurrentUsersOnly`
  looked for the user's SID in the SDDL text of the pipe's rules, where the runner's user, the built-in
  administrator, is the alias `LA`. The test reads the rules as SIDs now and also checks the deny rule
  (`b478c2f8e`; the pipe is unchanged). The second run passed, 27 jobs of 27: the editor in Debug and
  Release with its tests, `editor-core-linux`, the build parity with `agsbuild`, and the installer, built
  with the new Magick.NET files.
- **Not verified:** Visual Studio's project system and designer on the new projects; the installer run
  (CI builds it; its check for .NET Framework 4.8 was not tried); Windows 7 (Magick.NET's native DLL: its
  import table only); an x86 build of the editor; macOS; a client of another user on the Unix socket; a
  build with Visual Studio 2019 or an older 2022.

### 6.0 step 3: the model and the core answer alike on .NET, their tests run on Linux

2026-12-07, Fable 5.2 in the main tree. `68632221a` (the test project), `45d27a475` (the .NET differences),
`e620523fe` (Linux), `e5c9ada26` (the pipe). **Decided by the user:** the tests move to a project of their own
(not linked sources); a save writes the system's line end (not CRLF everywhere).

- **The test project:** `Editor/AGS.Editor.Core.Tests` (`net48` and `net8.0`) took 44 files and 860 of the
  1,582 tests with `git mv`; 722 stay in `AGS.Editor.Tests`, which compiles the three shared helpers from the
  new project. Measured before the move: 845 tests compile against the two assemblies as written, 15 more
  after a change of one name; 252 test classes of the core and stay behind because their fixtures use the
  editor (OPEN.md).
- **The .NET differences**, each with a test that fails before its fix (29 new tests, 889): `Encoding.Default`
  is `Utilities.AnsiEncoding`; .NET knows no code page until `Utilities.RegisterCodePages()`; the XML
  declaration's name comes from `Utilities.XmlEncodingName` (56 of the 143 encodings both frameworks know
  differ in the name's case; of the Windows code pages only `Windows-1252`); `Utilities.InvalidFileNameChars`
  and `InvalidPathChars` are Windows' lists on every system. Without the fixes 13 tests fail on .NET on
  Windows and 10 more on Linux. `Environment.NewLine` needed no change: `ASaveWritesTheSystemsLineEnd` pins
  the decision.
- **Linux** (WSL, Ubuntu 24.04, .NET 8.0.428; sources with LF): 881 of 889 passed at first. One product
  defect: `ProjectFile.CheckNotOpenInAnotherEditor` took another editor's lock file for a stale one, since
  Linux deletes a file that is open; off Windows the file is first opened without sharing. The rest was the
  tests' own: `\` in file names, `C:\` folders, CRLF in an expected text. Four tests end as ignored off
  Windows (three make a write fail by holding the file open, one reads a Windows pipe's access rules).
  `ci.yml`'s `editor-core-linux` runs the tests, `prepush.py` has the stage `editorcore`
  (`Script/linux_jobs.sh editor`; `--quick` leaves it out, NOT RUN without a .NET SDK in the distro).
- **The pipe's Unix branch**, measured with two users in WSL and no longer only read: a client of root ended
  the server (the refused wait was taken for the cancellation, the socket file went with the last instance);
  the bridge called a socket that another user made at the pipe's path in the temporary folder, and got its
  answer; `PipeName` folded case on every system. Fixed with three tests; the two that need another user
  start a Python program through `sudo -n` (a CI runner) or as `nobody` in a run as root.
- **Traps:** `git archive` applies the checkout's line-end conversion, so the first Linux runs had CRLF
  sources and three failures that were not real (`-c core.autocrlf=false -c core.eol=lf`); NUnit 3.12's
  `[Platform]` on .NET leaves the whole fixture out without a word (880 tests listed for 889);
  `PropertyGridEditTests.AClosingFormHasNotCommittedTheCellAtFormClosing` fails on a desktop in use, with
  the build before the step too.
- **Proofs, at each step:** the public surface of the product assemblies against the build before
  (`api6.sh`: step 2 adds five members to `AGS.Types`, the others add none); the editor's 722 tests (697
  passed, 25 skipped); `compare_projects.py` against the editor of `pre-6.3` (the test game at five
  revisions and the two private games: identical) and the window smoke; `prepush.py --auto --quick` on the
  laptop.
- **CI and the whole run:** one full `ci.yml` run (47920007903) and `verify.yml` on the branch `probe-6.0-3` (deleted since): 27 and 3 jobs, all passed; the Linux job passed 887 tests with 4 ignored (the two with another user ran there through `sudo`), the Windows editor job 722, 889 and 891 in Debug and Release. `prepush.py --auto` on the laptop: 11 stages passed; `editorcore`, which its WSL cannot run, passed on the desktop (885, 6 ignored).

### Three decisions and the upgrade steps below the floor

2026-12-07, decided by the user:

- **The unreachable upgrade steps are deleted** (OPEN.md had them as "3.4-2"); L.1 takes them from upstream,
  where they stay. Out of `UpgradeGameCommonTask.Execute`: every step for a project index below 3999901 (the
  steps `< 2` to `< 3060109`, the line-break conversion of `< 3999901`), the button padding of 3.6.2 projects,
  the four helpers only they used, `UpgradeGameUtils` with its test, and `ScriptsComponent`'s
  `SetRestartPoint()` step. 387 lines. The conditions that name a 3.6 index beside a 4.0 one stay as
  upstream writes them. Proofs: 882 and 884 core tests (7 cases of the deleted converter gone), on Linux 878
  with 6 ignored; the editor's 722 (697 passed, 25 skipped); `AGS.Editor.Core` loses the public
  `UpgradeGameUtils` and nothing else changes (`api6.sh`); `compare_projects.py` against the editor of
  `pre-6.3` is identical on the test game at five revisions (project indexes 4000009 to current) and the two
  private games; the window smoke passes.
- **The rooms' optional upgrade step stays as it is:** "move every room object 1 pixel up" is for every
  project saved before the fix of the room objects' Y position (4.0.0.20), AGS 4 ones included.
- **6.5, a file the editor cannot read:** for the sprite file the user chooses (a reimport of the sprites
  whose source is recorded, the backup of `acsprset.spr`, or no change); for the text files the case is "the
  file was deleted or something is very wrong", and what the editor does is still open.

### 6.3 inventory: project load, save and upgrade

2026-12-05, an Opus 5.5 agent, read-only; the cut it led to is PLAN.md 6.3.

- **Message calls on the path:** 12 `ShowMessage`, 10 `ShowError`, 3 `ShowQuestion` (yes/no, a warning icon),
  2 `ShowOutputPanel`; console mode is one static switch read in `GUIController` (`ShowMessage`,
  `ShowOutputPanel`, `ShowQuestion`, which answers yes) and around the recent games; `BusyDialog` has no
  console branch, so `/resave` still opens its modal window.
- **Seams that exist:** `IWorkProgress` (UI-free, declared in `BusyDialog.cs`), `CompileMessages` and
  `MessageBoxIconType` in `AGS.Types`; `NativeProxy` is a concrete internal singleton without an interface;
  `InternalsVisibleTo` is used nowhere and would need the tests signed.
- **Model logic inside component handlers:** the dialogs' `.agd` files are read after the load
  (`DialogsComponent.cs:87`); the fonts' post-load adds a default font and binds the files (`:641`); the
  translations' conversion to PO (`:595`) is a post-load handler, not an upgrade task; the source paths are
  made relative in `ApplicationController` (`:114`); before a save `Game.Plugins` is rebuilt from the native
  plugin list, which drops the plugins that were not found (`PluginsComponent.cs:159`); the custom properties
  are synced with the schema before a save.
- **Dead on the path:** the only `AttemptToSaveGame` handler ends in `&& false`
  (`BuildCommandsComponent.cs:105`); `GamePostSave` has no subscriber; the scripts' post-load step is for
  index < 3060110; `IAGSEditorDirectories` is used by the color themes only.
- **Traps:** `Game.DirectoryPath` is assigned after `LoadGameFile` (`Tasks.cs:269`); the current directory
  carries the lock file, the user data, `Dialogs`, `Fonts`, `Speech`, the translations, scripts and rooms;
  the upgrade tasks and the save run on a thread of `BusyDialog`, and `SavingGame` and `SavingUserData` fire on
  it; a `/resave` with explicit tasks saves twice, so `Game.agf.bak` holds the first save; the upgrade tasks
  run in the order the components are created (common, dialogs, fonts, rooms, voice clips, then the text
  encoding), `GamePostLoad` in the order `GUIController`, `ApplicationController`, settings, dialogs, fonts,
  scripts, rooms, translations.

### 6.3 cut 1: the core project and the pure pieces

2026-12-05, designed and reviewed by Fable 5.2, built by an Opus 5.5 agent in a worktree.

- **The project** (`e5d2e2391`): `Editor/AGS.Editor.Core`, an old-style net47 C# 6 library on
  `AGS.Controls`' pattern, strong-named with its own key (the strong-named editor references it), in both
  editor solutions, referenced by the editor and the tests, named in the installer's file list
  (`Windows/Installer/ags.iss`) and `Windows/README.md`. `CoreAssemblyTests` reads the references of the
  built assemblies: the core has none to WinForms, `AGS.Controls`, the editor, `AGS.Native` or the docking
  library; `AGS.Controls` none to the editor or the core; `AGS.Types` none to the three. Seen to fail with a
  WinForms `Label` put into the core. `IWorkProgress` came out of `BusyDialog.cs`.
- **Moved** (`a41696d6f`, `844a9ee9e`): `ProjectFormat` (74 references named `AGSEditor`'s constants: 57 now
  name `ProjectFormat`, two aliases stay), `ProjectVersion`, `ProjectFile.ReadUserData`,
  `ScriptNames.GetFirstAvailableScriptName`, `ObjectIDRepair.FillGapsAndRenumberDuplicates` (returns the
  report that `Tasks.HandleObjectIDErrors` still shows, or null), `UpgradeGameUtils`. Moved lines are the old
  ones byte for byte but for class, modifiers and qualifiers (a script compared them with the parent).
  **One difference in logic:** the script-name overload with the skipped numbers ignored its `game` and
  searched the editor's current one; the core's searches the game it is given. Its only caller, the ID
  repair, passed the current game at both of its call sites, so nothing observable changes.
- **Tests:** 48 new (`CoreAssemblyTests` 4, `ProjectFileTests` 16, `ObjectIDRepairTests` 21, `ScriptNamesTests`
  7); NUnit 808 tests, 783 passed, 25 skipped; three changes to the moved logic made 13 of them fail.
- **Parity** against the editor of `pre-6.3` (`compare_projects.py`): the test game at 4.0.0.34, 4.0.0.31,
  4.0.0.26 and the indexes 4000016 and 4000009, and the two private AGS 4 games: every saved folder
  identical.
- **Found, not fixed** (OPEN.md "6.3 cut 1"): `AGS.Editor.NoNative.sln` does not build; the sample game has
  gaps in its IDs; two defects of the ID repair for audio clip types; the user data reader on a file without a
  version.
- **Not checked:** the Debug and AnyCPU configurations of the new project, the installer build, an editor
  plugin that used `IWorkProgress` (now in another assembly).

### 6.3 cut 2: the upgrade in the core

2026-12-05, designed and reviewed by Fable 5.2, built by the same Opus 5.5 agent.

- **The pages** (`ee714ea8f`): `CreateWizardPages` returned a WinForms type, so it left `IUpgradeGameTask`
  for the editor's `IUpgradeGameWizardPages`, which the tasks with pages implement and `ShowWizard` asks. The
  rooms' task still disables itself in it when it has no page (only the wizard calls it).
- **The types and the common task** (`97b65903f`, `d3adcf026`): `IUpgradeGameTask`, `UpgradeGameTaskStage`,
  `UpgradeGameTaskBase`, `UpgradeGameEventArgs`; `UpgradeGameCommonTask` whole (14 changed lines, all
  qualifiers; its unreachable branches kept). It needed the color-number functions of `ColorMapper`
  (`RemapFromLegacyColorNumber` with its scale tables, `MakeOpaque`, the two `...ToAgsColorNumberDirect`) and
  `Tasks.RemapColorProperties`: both are now `GameColors` in the core, the two halves of `ColorMapper` having
  shared no state; `PaletteEditor` and the four color depth wrappers of `Tasks` call it. The decision here was
  to let the core use `System.Drawing.Color` (a primitive, in `System.Drawing.Primitives` on .NET 8) and
  nothing else of that assembly. `AGSEditor.BaseGameFileName` forwards to `GameFileNames.BaseGameFileName(Game)`.
- **Selection and run** (`504bdfd3a`): `UpgradeGameTasks.SelectForGame` and `Run` (result `Completed`,
  `AbortedOnError` or `CancelledByUser`), the texts and icons of the loop's messages unchanged (a question
  with the warning icon, an abort with the error icon; console mode answers yes as before).
- **Tests:** `UpgradeGameTasksTests` (20: selection by version and index, a task without a version, the stages'
  order, the backup task first only when a task that is not implicit applies; the run: a task that throws or
  reports errors, skippable or not, asked or not, with the exact texts the user got), `GameColorsTests` (17);
  `UpgradeGameCommonTaskTests` pass unchanged and no longer make `AGSEditor.Instance`. NUnit 846 tests, 821
  passed, 25 skipped.
- **Parity** against the editor of `pre-6.3`: the five formats of the test game, a copy made to need the text
  encoding and voice clip tasks (both editors fail the same way), and the two private AGS 4 games: identical.
- **The window, without a user** (`.compare/helpers/60/open_smoke.py`: opens a copy of a project as a user
  does, closes the beta warning, prints the window titles, ends the editor): the current test game reaches
  the main form with its name in the title; the 4.0.0.31 and the index 4000009 projects reach the "Upgrade
  Game Project" wizard. Nobody pressed Next: the wizard's pages and the run after it were read, not run.

### 6.3 cut 3, prepared: the load path's model logic in the core

2026-12-05, the same Opus 5.5 agent; no handler, event or order of operations changed.

- **The game they are given** (`bdc118bbe`): the dialogs' and fonts' conversions, the translations' conversion
  to PO, `RoomsComponent.ProcessAllRooms`, the rooms' and scripts' handlers of a text encoding change,
  `UpdateFont` and `FindFontFileByName`, the relative paths of `ApplicationController`'s post-load handler and
  of the backup task, and `Utilities.ResolveSourcePath` (an overload with the project folder) read the game
  or folder they get. At every call site that is the object `CurrentGame` returns today: `GamePostLoad` is
  raised only by `LoadGameFromDisk` with the game it took from `CurrentGame`, the upgrade tasks get that
  game, and the encoding event carries it. Left: the components' save handlers and UI commands, which get no
  game.
- **Moved** (`3af225efb`): `ProjectDialogs`, `ProjectTranslations`, `ProjectFonts` (the editor's handler
  passes a callback that copies `AGSFNT0.WFN` out of its resources: the one changed line), `ProjectPaths`,
  `FileOperations` (`Utilities` keeps forwards for `LoadXml`, 20 callers, and `TryDeleteFile`, 35), five
  folder constants in `ProjectFormat` (three aliases stay: `AGSEditor.OUTPUT_DIRECTORY`,
  `DATA_OUTPUT_DIRECTORY`, `FontsComponent.FONT_FILES_DIRECTORY`). The dialogs' guid and file bookkeeping
  stays in the component. Moved lines compared with the parent by script.
- **Tests:** `ProjectFilesTests` (9), each in a temporary project folder made the current directory and
  restored: the dialog files read into the sample game, the standard folders, the relative paths, a TRS source
  converted to PO, the default font. NUnit 855 tests, 830 passed, 25 skipped.
- **Parity** against the editor of `pre-6.3`: the five formats of the test game and the two private games
  identical; the window smoke run reaches the main form on a current project (the test game, the private
  8-bit game) and the wizard on an older one.
- **The whole session's commits** were run through `prepush.py --auto` on the laptop (every selected stage
  passed; `emscripten`, `layers` and `buildlists` not selected by the changed files). **Not checked by
  anyone:** the editor used by hand (the wizard pressed through, a pane opened, a save from the window), the
  installer with the new DLL, `AGS.Editor.NoNative.sln`, a Debug build of the editor.

### 6.3 cut 3: the load in the core

2026-12-05, designed and reviewed by Fable 5.2, built by an Opus 5.5 agent in a worktree.

- **`Game.DirectoryPath` with the current directory** (`c54c68289`): it was assigned after `LoadGameFile`, so
  the handlers of the load's events saw the folder of the game that was open before, or none. Read handler by
  handler, nothing between the two places reads it: the lock check, `LoadedUserData` (one component persists
  user data, `DebugLogComponent`), `WorkspaceState.FromXml`, `Game.FromXml` (`AGS.Types` has no reader of the
  property), `GameLoad` (only `SpeechComponent` overrides `BaseComponent.FromXml`), the file watchers and
  timers that can fire while a message box of the load pumps messages. A plugin's component now sees the new
  folder during the load.
- **The reading** (`26a1a1745`): `ProjectFile.CheckNotOpenInAnotherEditor`, `TakeLock`, `LoadUserData`,
  `ReadGameFile`, their lines kept but for qualifiers (compared with the parent by script). The text that
  `GUIController.ShowError` appends for an exception is `UserMessageText.WithException` in the core, one copy
  for both.
- **`ProjectFile.Load` and `IProjectLoadHost`** (`2c807f5e7`): the order of `LoadGameFromDisk`, with two
  changes of order, each read handler by handler. The model steps are no longer `GamePostLoad` handlers
  (`ApplicationController`'s, the fonts', the rooms' and the translations' subscriptions are gone, the dialogs'
  keeps its guid and file bookkeeping), so the handlers that stay run after all of them instead of between
  them: `GUIController` clears four panels that no model step writes to, `SettingsComponent` sets the color
  mode of two UI converters that no model step reads, `DialogsComponent` reads the dialogs after their files
  as before, `ScriptsComponent`'s step is unreachable. The recent games are updated after the model steps
  (before: before them), which shows only when a model step throws. `AGSFNT0.WFN` moved to the core's
  resources under its old manifest name, so a load outside the editor gives a game without fonts its default
  font; `AGSEditor.LoadGameFile` and the unused `interactive` parameter of `LoadGameFromDisk` are gone.
- **A defect that came with the format** (`da7f7e494`): `ShowError` passed an interpolated string to
  `string.Format`, so an error or exception text with a brace threw `FormatException` while it was being
  reported. Fixed with two tests that failed before.
- **A batch build never waits on the wizard** (`46ed2fa85`; the user's decision of OPEN.md "6.6"): where
  `UpgradeGameManager.UpgradeWithWizard` would show the wizard and the editor is in console mode, the load
  fails with a message that names `/resave`. `/compile` and `/maketemplate` are the batch paths that reach it;
  a project whose upgrade has only implicit tasks, `/resave` and the window are unchanged.
- **Tests:** `ProjectLoadTests` (20): the lock (none, stale, read-only, held), the user data (missing, good,
  unreadable with the exact text, a handler that throws), the game file (read, another root, a bad version),
  the load with a recording host (the order of the host calls, the folder set at the first of them, the
  dialogs read, the default font, the rebuild flag, the upgrade's save request, an upgrade that fails, a
  project open elsewhere), the exception text with braces. Three changes to the moved logic made four of them
  fail. NUnit 875 tests, 850 passed, 25 skipped, in the main tree.
- **Parity** against the editor of `pre-6.3`, in the main tree on the last commit: the five formats of the
  test game and the two private games, every saved folder identical.
- **Runs of the batch switches** (fresh copies, the build tools beside the editor): `/compile` on the current
  test game exits with 0 and writes `Compiled`; on the 4.0.0.31 and 4.0.0.17 formats it exits with 1 in 2 s
  with the message, the folder byte-identical after it; after `/resave` (exit 0) the load passes and the
  build runs, and ends with the script errors of those older test games (script API that this fork does not
  have), so no build of an upgraded project ended with 0.
- **`prepush.py --auto` on the laptop**, on the branch's unpushed commits with these: every selected stage
  passed (format, helpers, tidy, build, headers, libcxx, linux, msbuild with the editor's tests; `layers`,
  `buildlists` and `emscripten` not selected by the changed files).
- **Found, not fixed** (OPEN.md "6.3 cut 3"): a load that fails over an open game; `ReadGameFile` on a file
  without `Version` or `EditorVersion`; the workspace state of the game opened before; `FreePanControlTests`
  read the real keyboard.
- **Not checked:** the editor used by hand (the wizard pressed through, a pane opened, a save from the
  window); `/maketemplate`; a plugin's component; the installer; `AGS.Editor.NoNative.sln`; a Debug build.
  The window smoke (`open_smoke.py`) is not reliable while the desktop is in use: in two runs the wizard was
  passed through by input that was not the script's, with the reference editor too.

### 6.3 cut 4: the save in the core

2026-12-05, designed and reviewed by Fable 5.2, built by an Opus 5.5 agent in a worktree; a Sonnet 5.5 agent
wrote the local helper that drives the editor's window.

- **An event nobody heard** (`e58275fc2`): `EditorEvents.GamePostSave` had no subscriber and the class is
  internal; deleted with its call.
- **The pieces** (`6f48d457e`): the write access check is `FileOperations.CanWriteFiles(fileNames, messages)`
  (`AGSEditor.AttemptToGetWriteAccess`, 15 callers, forwards; its branch for a file that does not exist is
  unreachable and moved as it is), the custom properties' sync with the schema is
  `ProjectCustomProperties.SyncWithSchema(game)`, the sprite files' names are in `ProjectFormat` (aliases in
  `AGSEditor`), `ResolveSourcePath(path, projectDirectory)` is in `ProjectPaths`.
- **`ProjectFile.Save(game, host)`** (`edac51f4f`), in the order of `AGSEditor.SaveGameFiles`: the host's
  `BeforeSave` (the editor raises `PreSaveGame`: the panes, the plugins' data, the loaded room), the schema
  sync, the modified scripts, the write check of the two project files and, when the host says they are
  modified, the sprite files, then the host's `WriteFiles` with the writing (`SaveUserData`, `SaveGameFile`,
  the host's `SaveSpriteFile`). `IProjectSaveHost` has six members over `IUserMessages`; the `<Component>`
  sections of both files are lists of `ProjectFileSection` (a name and a writer) that `ComponentController`
  gives in the components' order, and one function of the core writes their framing.
  `EditorEvents.SavingGame` and `SavingUserData`, `ComponentController.NotifySavingGame` and
  `NotifySavingUserData` are gone. The threads are as before: the writing runs on the busy dialog's.
  **One change of order:** the schema sync ran as the tenth component's `BeforeSaveGame` and now runs after
  all of them and after the loaded room's save; read handler by handler, none of those reads or writes a
  character's or an inventory item's properties or the schema (the room's own sync reads the schema only).
- **Tests:** `ProjectSaveTests` (20), with core and `AGS.Types` types only, on a project that
  `ProjectFile.Load` loaded: the order of the host calls, both files' sections, the text encoding in the
  declaration and the bytes, the backup, a second load that gives the same game, the scripts, each write
  check with its exact text, a `BeforeSave` that fails, the failures of the game file's write. Three changes
  to the moved logic made eight of them fail. NUnit 895 tests, 870 passed, 25 skipped, in the main tree.
- **Parity** against the editor of `pre-6.3` (`/resave`), in the main tree on the last commit: the five formats
  of the test game and the two private games, every saved folder identical.
- **The window, by keystrokes** (`.compare/helpers/60/save_smoke.py`, local: starts both editors on copies of
  a project as a user does, sends Ctrl+S to the main form or presses Next, Next, Finish in the upgrade wizard,
  closes the window, answers the save question with No, compares the two folders): a save of the current test
  game and of the private 8-bit game, and the wizard with its own save on the 4.0.0.31 test game, identical
  folders. The first run in which the wizard was pressed through by a script. Not covered by it: a save with
  a modified script or an open pane (the unit tests have the scripts; the panes are `PreSaveGame` handlers
  that this cut did not touch).
- **`prepush.py --auto` on the laptop**, on the branch's unpushed commits with these: every selected stage
  passed (format, helpers, tidy, build, headers, libcxx, linux, msbuild with the editor's tests; `layers`,
  `buildlists` and `emscripten` not selected by the changed files).
- **Found:** a project with a gap in its GUI IDs cannot be opened again after the editor saved it (fixed the
  same day, "The filler GUI without a size" below). **Found, not fixed** (OPEN.md "6.3 cut 4"): `Script.ToXml`
  writes the script to disk, so writing the game file's XML saves scripts
  and a read-only modified script fails the save after the user data file is written; the custom property
  schema is a static of `AGS.Types`; a load without the editor's build targets reads `BuildTargets`
  differently; a temporary file and a writer left behind when a write fails.
- **Not checked:** a plugin's component (its `BeforeSaveGame`, its section); the installer;
  `AGS.Editor.NoNative.sln`; a Debug build.

*PLAN.md's text of this task, moved here when the docs were trimmed (2026-12-06):*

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

### 6.10: the save question only when a save would change something

2026-12-05, asked for by the user during 6.3's cut 4 ("it asks if I want to save when I just saved"); designed
and reviewed by Fable 5.2, the inventory and the build by the Opus 5.5 agent of cut 4.

- **The inventory first** (read-only): every file a save or a `PreSaveGame` handler writes, with what tells
  that it is pending. It changed the design in three places: no save writes a translation, so
  `Translation.Modified` is not a reason; a dialog script's flag counts only for a dialog with a document
  (three operations set it on every dialog and nothing writes those); a dialog's `.agd` has no flag and is
  written always for a document, so it is compared like `Game.agf`. `Script.ToXml` writes the script, so the
  scripts' flags are read before the game file's text is made.
- **The fix** (`aa355ce09`): `AGSEditor.FindUnsavedChange()` returns a short reason or null;
  `QueryWhetherToSaveGameBeforeContinuing` (the exit and File > Open) asks only for a reason and otherwise
  goes on as after a No. `BaseComponent.FindUnsavedChange` is overridden by the scripts, rooms, dialogs and
  plugins components. Core: `ProjectFile.GameFileIsCurrent(game, sections)` (`SaveGameFile` split into the
  text, which assigns nothing, and the write) and `ProjectDialogs.DialogFileIsCurrent(dialog)`, each through
  the writer the save uses. No new native query for the sprites: a changed compression setting is in
  `Game.agf`, and what is left loses no work when the question is skipped.
- **The question says why** (`3a789106c`, the user's decision): the reason is shown under the question's text
  ("The game differs from the saved Game.agf.", "Room 3 is modified."), so that a question after a build or
  a click on a room layer explains itself; seen in the window for the game file's reason only.
- **The property grid's cell:** a probe (a `PropertyGrid` on a shown form) showed that the text typed into a
  cell is not in the object at `FormClosing` (the window's X, `Form.Close()`), nor after a click on a menu
  item; the question's message box took the focus and so committed it before. `CommitPropertyGridEdit` moves
  the focus to the grid before the query (`Form.Validate()` does not commit).
- **Tests:** `ProjectSaveTests` (+7: true after a save and after a load of what was saved; false after a
  setting, a section, the encoding, one byte, no file; writes nothing and assigns nothing; the dialog's the
  same), `PropertyGridEditTests` (4). Three changes made tests fail. NUnit 908 tests, 883 passed, 25 skipped,
  in the main tree.
- **The window, by keystrokes** (`save_smoke.py`, every question answered No, the editor of `pre-6.3` beside
  it, which asks always; the saved folders of both identical in each): Ctrl+S then close, not asked (the test
  game and both private games); the wizard's own save on the 4.0.0.31 test game then close, not asked; the
  test game as git has it, written by an older editor, opened and closed, asked; a project saved by this
  editor opened and closed, not asked (the test game after a `/resave`, the private 8-bit game as it is);
  Ctrl+S, one byte of `Game.agf` changed on disk, close, asked.
- **Parity** against the editor of `pre-6.3` (`/resave`): the five formats of the test game and the two private
  games identical (the save's output is unchanged by the split).
- **`prepush.py --auto` on the laptop**, on the branch's unpushed commits with this one and the filler fix:
  every selected stage passed (format, helpers, tidy, build, headers, libcxx, linux, msbuild with the editor's
  tests; `layers`, `buildlists` and `emscripten` not selected by the changed files).
- **Only read, no test and no run:** the components' checks (the text of an open script, room script or dialog
  pane, a room edit, a sprite import, files added), the order of the checks, the plugins' rebuild with a
  plugin that has data, File > Open (the same function). An edit in a pane could not be driven by keystrokes.
- **Found by the inventory, not fixed** (OPEN.md "6.10 inventory"): three defects of the dialogs' separate
  files, two of them a loss of data (run and fixed the same day, the next section); the sprite file's
  rewrite on a settings change.

*PLAN.md's text of this task, moved here when the docs were trimmed (2026-12-06):*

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

### The dialog defects of the 6.10 inventory

2026-12-05: first run without a change of code, then, by the user's decision, all three fixed here the same
day ("The fixes" below); upstream is PLAN.md U.11.

- **How:** (a) and (b) by the editor's window driven by a script (`.compare/dlg610/drive.py`: the main menu
  and the project tree by keys and tree view messages, the property grid through MSAA, the pane's text by
  `SCI_GETTEXT`; UI Automation sees neither the tree nor the menus nor the grid of this editor), with a
  snapshot of the project's files after every step; (c) by six probe tests that pass while the defect is
  there (`.compare/dlg610/probe-c.patch`, not committed) and `agf2dta` on a project with the element written
  by hand. Three editors: HEAD, the tag `pre-6.3`, and upstream `ags4` at `165b08e78` built in
  `../ags4-upstream` (its branch has no editor change). The project: the test game of `09ea107` (4.0.0.26),
  upgraded by each editor, with two dialogs given scripts of their own, a translation and two speech lines in
  the global script. First runs on the desktop, the last ones (the setting, the pane reopened in the same
  session, the controls again) on the laptop as an interactive scheduled task.
- **(a) confirmed in all three**, by each of the three triggers (the numbering, the translation update, the
  say function in the general settings): the `.dasc` of a dialog not opened since the load is the three-line
  placeholder after its pane is opened and the project saved. The control (open the pane, save) leaves it
  alone. In upstream a build before the translation update prevents it and the translation source then lists
  the dialogs' lines; whether a build after the operation compiles the placeholder into the game was not
  established (the fork's test game does not compile in upstream's editor).
- **(b) confirmed in all three:** after the numbering, a close and a reopen, `speechref.txt` lists
  `&1 option 1` and the dialogs' `.xml` still say `option 1`; with the pane open before the numbering its
  script's numbers are listed and not on disk either. Reopening the pane in the same session and saving
  writes them.
- **(c) confirmed** in the fork by the tests (a character and an inventory item keep the value through the
  same save and load, a dialog does not; a `<Properties>` element put into the file is not read and the next
  write drops it); upstream by reading: the same `Dialog.cs`, and its `Tools/data/agfreader.cpp` reads an
  element its editor never writes.
- **Found on the way:** the numbering that ends with an error after it changed everything in memory (stays,
  the user), upstream's numbering that never returns (the fork's `b208d98ab`, U.11), upstream's `SaveCrm`
  exception (OPEN.md "6.10 inventory, the dialogs").
- **Not run:** "replace game text with translation" and the voice acting script (the same code paths as the
  numbering and the translation update); the fork's build between the steps; a game with a dialog property.
- Steps for a person: `.compare/dlg610/by-hand.md`; briefs `.compare/briefs/brief-610-dialogs-*.md`.
- **The fixes.** (a) `ProjectFile.Load` reads each dialog's script with its data
  (`ProjectDialogs.LoadDialogFiles`, the one reader of a dialog's files), so no script is a placeholder after
  a load or an upgrade, and the passes see every dialog's lines; `DialogScript.Text` sets `Modified` only when
  the text changes (as `Script.Text`); the settings pane no longer marks every dialog script modified when
  the say or narrate function changes (it served upstream's cached converted scripts: here every build runs
  `agf2dlgasc` on the saved files and recompiles by the content of its inputs, `Tools/agsbuild/main.cpp`).
  (b) `ProjectFile.Save` writes every dialog of the dialog folders whose script is modified or whose `.xml`
  is not current (`ProjectDialogs.SaveDialogFiles`; not `ObjectIDRepair`'s filler, which has no reference),
  and the save question counts them (`ProjectDialogs.FindUnsavedChange`; the component keeps only a pane's
  text that is not in the dialog yet). (c) `Dialog.ToXml` writes `Properties` and `LoadDialogContents` reads
  it, **only when the dialog has a value**, so a dialog's file without one is what `pre-6.3` writes; the
  tools already read the element.
- **Verified:** 15 new editor tests (923 of 923; ten were seen failing on the old code, the others pin what
  must not change or call new functions) and two tools tests (a dialog's properties from its `.xml` through
  `ReadGameData`, and through `WriteExt400CustomProps`; 280 of 280); `compare_projects.py` against the editor
  of `pre-6.3`: identical on the test game's five revisions and the two private games; the window scenarios
  again with the fixed editor, on the laptop (`.compare/dlg610/runs-laptop/fix`): after the numbering both
  dialogs' `.dasc` and `.xml` hold the numbers at once, with no pane (`speechref.txt` lists the dialogs'
  seven script lines), also after a close and a reopen; after the translation update and after the setting
  the `.dasc` opened and saved is unchanged, and the translation source lists the dialogs' lines; the
  control is unchanged; no save question on close in any of them. `prepush.py --auto --quick` on the laptop: format, helpers, tidy, build, headers and msbuild with the editor's tests passed (`libcxx` and `linux` are left for the run before a push).
- **Not run:** "replace game text with translation" in the window; a game that reads a dialog's property
  (the engine's side is the test game's `test-dialog-props.asc`, the editor's the tests above).

### 6.3: the MCP server's first slice

2026-12-05, PLAN.md 6.3's note: designed and reviewed by Fable 5.2, built by one Opus 5.5 agent (`high`) in a
worktree, cut by cut; a second Opus 5.5 agent ran the probes and the window runs on the laptop, a Sonnet 5.5
agent wrote the laptop's parity helper.

- **The two points the note left unverified, run before the design.** *Redirected stdio of the GUI-subsystem
  `AGSEditor.exe`* (a temporary switch in the real editor, started with pipes from Python and Node, from cmd,
  PowerShell and Git Bash): byte-exact, no BOM, no line-ending translation, 1 MB lines, under 40 microseconds
  per round trip, the end of the input seen within 8 ms; handled as the first statement of `Main` it answers
  37 ms after process start and loads no WinForms; a named pipe relay adds about 20 microseconds and each
  side sees the other's death as the end of its stream. The batch modes print `AGS: ...` lines to stdout
  (`StdConsoleWriter`), so the bridge shares no code path with them. *A script that is not open in a pane*
  (14 probe tests and 21 window cases): read at load only. A build compiled the disk text and a save kept
  it, but memory stayed stale, the speech numbering rewrote every script from the text read at load, and a
  save always wrote `Game.agf` and a dialog's `.xml` from memory over an edit made outside.
- **Decided by the user** (six choices, each shown as code with its cost): the model part of the property
  handlers moves into core rules that the handlers and `set` both call; scripts are read again from disk; the
  bridge answers the protocol itself and connects to the pipe per call; `ProjectFile.Save` takes the stack
  as a parameter; Newtonsoft.Json in the core; a preference, off by default. Later the same day: the
  revision `2026-07-28` beside the handshake revisions, and the check of a GUI's `Name` stays (below).
- **Cut 1, the stack:** `IProjectCommand` (`Do`, `Undo`, the documents it changes), `ProjectDocument`,
  `CommandStack` in `AGS.Editor.Core/Changes`: a document is unsaved when a command that names it lies
  between the position and the position of the last save, in either direction, or was dropped from the
  redo tail while the saved position lay in it. `ProjectFile.Save(game, host, changes)` marks it when the
  save returns true; `AGSEditor.Changes` is cleared in `RefreshEditorAfterGameLoad`.
- **Cut 2, `set`:** `EntityPaths` (a table of the game's collections: `Characters/cEgo`,
  `GUIs/gMain/Controls/btnOk`, by script name or ID), `PropertyAccess` (the properties the grid shows,
  through the call the grid makes; conversion with the invariant culture and a converter context),
  `EditRules` (the script name checks with their per-type cases, a dialog's reference, the cursors'
  interaction schema moved from `Tasks`, a control's z-order moved from `GUIEditor`, the save folder after
  the game's title; the refusals), `SetPropertiesCommand` (everything checked before anything is written,
  all or nothing, an undo takes the follow-ups back). Nine editor handlers call the rules now. **One change
  of behavior, kept by the user:** the grid shows a GUI's `Name` beside its `ScriptName` and only the latter
  was checked, so a duplicate could be entered through `Name`; both are checked. `BaseListSelectTypeConverter`
  compared strings by reference: a text not taken from its own list was "Entry not found".
- **Cut 3, the scripts:** `FileStamp` (length and write time) in `Script`, `DialogScript`, and for
  `Game.agf` and a dialog's `.xml`; `ProjectScripts.RefreshFromDisk` reads again what is unmodified in memory
  and changed on disk and reports what changed on both sides; the editor calls it before a save (so before a
  build and the passes that save first: the numbering, the translations' update and replace, the voice
  script, the template export) and at find all usages, find and replace in the project, the event function
  insert and the module export. `ProjectFile.ChangedOnDisk` lists what a save would write over.
  **`SerializeUtils.SerializePropertiesToXML` caches each type's serialized properties** (found because the
  sweep below spent 36 of its seconds there): `Game.ToXml` on the sample 12.3 ms before, 1.24 ms after; every
  save of `Game.agf` and every 6.10 comparison is that much faster; the output is identical by the round-trip
  tests and the parity below.
- **Cut 4, the protocol:** `McpServer` (one JSON object per line: `initialize`, `ping`, `tools/list`,
  `tools/call`, and for `2026-07-28` `server/discover`, the version of each request in its `_meta`,
  `-32022` for one it does not know, `resultType` and the caching hints; read on the specification's pages
  the same day), `ProjectTools` (the nine tools, their schemas and descriptions), `PipeTransport` (the pipe's
  name is a hash of the project's folder; the current user only, `NETWORK` denied), `StdioBridge`, and the
  switch in `Program.Main`. The bridge answers 170 to 220 ms after process start and loads neither WinForms
  nor `AGS.Native` nor `AGS.Types` (a test starts the real `AGSEditor.exe /mcp` and asserts the first two).
- **Cut 5, the editor:** `EditorCallDispatcher` (a call runs on the main form's thread; refused while
  another runs and while the main window is disabled, which a modal form, a message box with or without an
  owner and the busy dialog each do: proven in tests), `MessageCapture` (during a call what
  `GUIController.ShowMessage` and `ShowQuestion` would show goes into the call's result, a question answered
  No; every dialog on the save and build paths passes there), `EditorFrontEnd`, `McpServerHost` (the pipe
  while the preference is on and a project is loaded, never in the batch modes; after a command the property
  grid, the open panes and each component's tree label and lists through
  `BaseComponent.PropertiesChangedByCommand`).
- **What the window runs found and the fixes** (the cut 5 build, then the fixed one): a number sent to a
  property with its own converter was stored raw (`SpeechColor` 12345 showed as 0 where the grid stores
  `0xFF012345`): a property with its own converter is now text in both directions, `get` gives what the
  grid shows and a number is converted as if typed; an audio clip's tree label did not follow a command
  (its node is named after the script name); typing in a script pane that was not yet copied into the
  script was not a conflict, so `save_all` wrote it over an edit made outside: the panes' modified text is
  copied into the script objects before each call. Only `save_all` and `build` ran under the capture: every
  call does now, and a refresh that throws is a message of the call, not its failure. Two alarms were the
  harness: a refused `set` read as a label that did not follow, and a save that "did not end" because the
  probe watched another copy's file.
- **Tests:** 1215 in the editor's suite at the end (1190 passed, 25 skipped; 923 before), in about 40 s (the
  sweep took 94 s before the serializer's cache). *The stack against the bytes* (`ChangesAgainstFilesTests`): every settable
  property of every object the sample project has (318 objects, 1333 properties): set, then undo: the stack
  is clean and `GameFileIsCurrent` and the dialogs' comparison say current; four seeded walks of set, undo,
  redo and save keep "not unsaved implies the file is current"; a save that fails leaves the stack unsaved;
  a direct write into the model leaves the stack clean while the bytes differ (the WinForms case, pinned).
  *`set` against the grid* (`GridParityTests`): a real `PropertyGrid` commits through the grid view's own
  commit, the handler's rule runs, the same text goes through `set` on a second copy, both are saved: 390
  properties on one object of every type, under `en-US` and `it-IT`, byte-identical folders; `get` equals the
  grid's text for 468 properties; a number through `set` equals its digits typed, for the 32 color
  properties. Each cut's tests were checked by three deliberate wrong changes.
- **Parity** against the editor of `pre-6.3` (`/resave`), after every cut and on the last build, on the
  laptop (`.compare/mcp63/parity_laptop.sh`): the five formats of the test game and the two private games,
  every saved folder identical.
- **The window, on the laptop** (the driver of `.compare/dlg610`, extended in `.compare/mcp63`). *The
  changed handlers* (the cut 2 build against the editor of `pre-6.3`, the same grid edits in both): 25 steps
  (script names free, duplicate and with the prefix and case rules, a dialog's rename with its files, a
  control's z-order, a cursor's name and event, the game's title, a sprite's name): the same boxes, cells,
  tree labels and byte-identical folders, except the GUI `Name` duplicate, which the old editor accepts.
  *The server, through the real bridge* (the fixed build): the preference on and off without a restart; the
  read tools against the grid; `set`, `undo` and `redo` with the grid, the tree and the window's title
  following; refusals without a box; **fifteen pairs, the grid with Ctrl+S against `set` with `save_all`,
  byte-identical folders**; `save_all` with a read-only `Game.agf` and after an outside edit of `Game.agf`
  and of a dialog's `.xml`; `build` with and without a script error put on disk; the numbering after an
  outside edit keeps it; a pane with typed text and an outside edit is a conflict for a script, a dialog and
  a room script; refused while Preferences, a message box, a file dialog or a build is open and while the
  game runs; the exit question after a `set` and none after its undo or after `save_all`; a bridge that
  outlives the editor; two bridges; another project loaded; `/compile` and `/resave` as before;
  `save_smoke.py`'s five modes against `pre-6.3`. No window but the busy dialog appeared during a call. On the last build a session in each protocol era through the running editor (the handshake; `server/discover` and requests with their version, an unknown version refused with `-32022`), one pair of the folder comparison and the exit question again.
- **The first real client** (Claude Code in VS Code, on a private AGS 4 game of 1086 sprites, the same day):
  it connected, and the read tools, undo and redo, the atomic `set`, `save_all` and `build` did what they
  describe; `list` and `get` were instant, `set` with `save_all` 0.6 s, a build 2 to 5 s; its files were as
  before at the end. What it found, fixed the same day: `set` reported the value asked for where a setter
  clamped (an opacity of 300 at 255: "new 300" and an undo step for nothing): the result gives the values read
  back, and a `set` after which every property has its old value leaves no step (`NothingChangedException`);
  a build that ran and found errors was a tool error: it is a result with `succeeded` false; the build's
  messages ended with the editor's summary popup; `describe` gave colors, sprites, views and fonts as
  `Int32`: a property has a `kind` (color, sprite, view, list, function, text, file) from the editor the grid
  uses for it, with a note of what `set` takes; the `set` description's own example was wrong (digits for a
  color are read as the grid reads them typed, as hexadecimal RGB: 14 is "0; 0; 20"); `describe` of the
  settings returned 575 languages: a list of more than 40 allowed values is cut and `describe` takes one
  property; lists come in ID order; a date is ISO 8601; a result names the scripts read again; `get_state`
  says what `redo` would do. **Decided by the user after it: `set` and the grid alike refuse a view or sprite
  number the game does not have ("There is no view 999."; judged on what the property holds after its
  setter, so a character's view of -1 is 0, none, for both) and a color text that cannot be read (it became
  black); an empty script name stays accepted.** For the grid's side every edit of the main grid and of the
  general settings' grid now passes one check, `GridEdits.TakeBackRefused`, where `frmMain` receives the
  grid's change with its object, before any component hears of it; the script name checks that cut 2 had
  given the seven handlers are removed again (they could no longer fire), and a refused GUI script name no
  longer leaves the refused name in the tree.
- **The window again, on the build with these changes** (the laptop): the 25 handler steps against the editor
  of `pre-6.3` with the three intended differences only (the GUI `Name` duplicate; the tree label after a
  refused GUI script name, twice), each duplicate's message exactly once; a missing view and sprite and an
  unreadable color typed into the grid (the message once, or the grid's own "Property value is not valid."
  box, the cell as before, the editor usable after it); the same through `set`; seventeen pairs of the grid
  with Ctrl+S against `set` with `save_all`, byte-identical; the read-back; `build` with warnings, with an
  error and while the game runs; `describe`'s kinds and the cut list; `save_smoke.py`'s five modes; parity
  against `pre-6.3` on the seven projects. One difference was left and fixed: `-1` typed into a character's view became 0 in the grid (the setter) while `set` refused it; on the last build both give 0, and the window showed it.
- **`prepush.py --auto` on the laptop**, on the worktree's uncommitted diff over `736022d23`, on the tree before the last change (`set` takes `null`, which has the editor's tests only): the one selected stage passed (msbuild: the tools, `AGS.Editor.Full`, the editor's tests); the others are not selected by a diff of C# and docs.
- **The client's second session**, on the build with the fixes of the first: everything it tried worked as
  described (paging, `describe` with kinds and the cut list, the read-back, every color form, the refusals,
  undo and redo, the scripts read again, a `save_all` with nothing unsaved that left the diff empty, a round
  trip that changed one line and then none, `build` with and without an error). What it found, fixed: a
  list's key given as text was refused; a path did not take the name a script uses (a view's in upper case,
  a font's, a cursor's and an audio type's script ID); the refusals said how the editor is built instead of
  where the property is changed; the instructions did not say up front what is out of reach (a room's
  contents and properties, events, custom properties, a button's image) and named room scripts wrongly
  (`room<N>.asc` in `Rooms/<N>`); the color's forms were listed in two texts; "0 is none" was said of every
  view (a character's normal view of 0 is taken, as in the grid, and the build reports it); the `build`
  description did not say what a failed build deletes. **Decided by the user: `set` takes `null` for a text
  property**: a text never set and the empty text are different values, in the file (`IsNull="True"`) and in
  the grid, which writes the empty text into such a cell; `get` gives `null`, and `set` takes it back where
  the setter keeps it (`describe` marks it). On the way: a setter that throws after it wrote part of its
  value (a cursor's `Name` stores a null, then throws) left that part behind in a refused `set`; the step
  gets its old value back.
- **Committed** as six commits on `ags4draconianr21` (the serializer; the stack; the paths, properties and
  rules with the grid's one check; the files on disk; the server; these docs), each building and passing the
  editor's tests, the fixes folded into the commit of what they fix.
- **Size:** about 5,060 lines of product code (the core's `Changes`, `Model` and `Mcp` 3,580, the editor's
  `Mcp` and `GridEdits` 570, the rest in the handlers, the components and `AGS.Types`) and 6,080 of tests; the
  design's estimate was 1,550.
- **Found, not fixed, and left for the next slices:** OPEN.md "6.3 MCP".
- **Not checked:** the editor used by hand with the preference on; a plugin's component;
  the installer; `AGS.Editor.NoNative.sln`; a Debug build; anything but Windows.
- Local: the design `.compare/mcp63/design.md`, the cuts as patches `.compare/mcp63/cuts/`, the probes and
  the window cases `.compare/mcp63/probe*.py` with their client `mcp_client.py`.

### The filler GUI without a size

2026-12-05, found by cut 4's round-trip test, fixed in `ea803ca60`: `ObjectIDRepair` filled a gap in the GUIs
with a GUI of size 0 and a gap in a GUI's controls with a label of size 0; a save wrote them and the next load
refused the project ("GUI Height must be greater than zero"), in the editor of `pre-6.3` as well (run:
`/resave` twice on a copy of the sample game). The GUI filler gets the size of a new GUI
(`NormalGUI.DefaultSize`, which the New GUI command now uses too), the label 1x1. A test makes a gap in every
list that has fillers, repairs, saves and loads again. Left (OPEN.md): a dialog filler is never saved, so every
load adds and reports it again.

### 6.5 triage: the catch-all handlers

2026-12-05, a Sonnet 5.5 agent, read-only; each `try` block and handler was read, callers only sampled.

- 140 handlers (`catch`, `catch (Exception ...)`, with or without `when`) in `AGS.Editor` (134) and
  `AGS.Types`; `AGS.Controls` has none of its own (ScintillaNET left out as third-party). By class: 83
  deliberate boundaries, 47 to narrow, 10 that swallow a failure the user should hear of, none to remove. By
  what the `try` does: file read 24, file write 24, a task boundary 20, a parse of input 14, UI 14, a delete
  14, native 10, XML or config 6, plugin or reflection 5, process 3, network 3, mixed 3.
- On the load and save paths the handlers of `WriteMainGameFile`, `SaveGameFiles`, the user data and the rooms
  report and return; `SaveUserDataFile` and the dialog and translation writers have no catch-all. The
  dangerous ones are loaders that give an empty default (PLAN.md 6.5, OPEN.md "6.5").

### 6.7d The editor builds through the tools

- **Definition:** Build runs `agsbuild` (D7) with progress, `--json` errors with jump-to-line and cancel; tools ship with the editor; then the C# build code goes (`DataFileWriter.cs`, the dialog converter, the `.tra` writer, the in-process compile, the C# preprocessor). *Done when:* output byte-identical to the last C# build on the two test projects and every 6.7d-1 variant, tests pass, the C# build code is gone. Split 2026-11-06 into 13 steps: tool gaps first (ground rule 3), then the switch, then the deletions.
- **Result:** done 2026-11-07 (6.7d-1 to 6.7d-8 on 2026-11-06, 6.7d-9 to 6.7d-13 on 2026-11-07). Reference editor: tag `pre-6.7d`, MSBuild Release x86 (locally `.compare/msb-pre67d`). Baseline before the switch: auto-test 59 files all identical (auto-test 2414 of 2414; editor 4 s, `agsbuild` 1 s); a private AGS 4 game (53 rooms, 36 scripts, a translation) 114 files identical (editor 12 s, `agsbuild` 3 s). Final: this editor against `pre-6.7d` with `compare_builds.py --tools-editor`: auto-test 59 of 59 identical, private AGS 4 game 208 of 208, private 8-bit game 53 of 53, parity in all ten variants of each; auto-test template byte-identical (119 assets); Ctrl+F5 2414 of 2414. 6.7d-12 removed about 5,900 lines.
- **6.7d-1 Parity matrix** (2026-11-06): `compare_builds.py --variants all` / `--list-variants` builds ten variants (`release`, `split`, `opengl`, `customcfg`, `packed`, `speech`, `customdirs`, `audiovox`, `noname`, `unicode`; a variant can build in a non-ASCII folder); unpacks `*.vox`; a failed build is no parity. Only `audiovox` had parity at first.
- **6.7d-2 Game data and configuration** (2026-11-06): four tool fixes (Found); `agfexport game-cfg --base <file>` merges the project's `acsetup.cfg` (`IniUtil::Merge`); mouse speed `%.7g`. `release`, `opengl`, `customcfg`, `noname` have parity; a release build runs the auto-test 2414 of 2414. 170 tools tests (`Tools.Test.vcxproj` did not compile `game_utils.cpp` before).
- **6.7d-3 What is packed** (2026-11-06): `Tools/agsbuild/package_files.{h,cpp}` (22 tests): loose files, custom data folders with the editor's checks and warnings, voice packs as `SpeechComponent` makes them, split packages with `agspak -p` (parts `.001`). Stale parts, an unneeded `audio.vox` and removed voice packs are deleted after a successful pack. `packed`, `customdirs`, `split`, `speech` have parity (63, 62, 61, 67 files); split build runs 2414 of 2414; `tools_test` 174 → 199.
- **6.7d-4 UTF-8 command lines** (2026-11-06): `CmdLineOpts::InitProgramArgs` in all eleven programs (`CommandLineToArgvW` as UTF-8, Allegro `set_filename_encoding`); `agsbuild` quotes each argument by platform rules (`ProcessArgs`). `unicode` has parity. `common_test` 110 → 113, `tools_test` +4.
- **6.7d-5 256-colour rooms** (2026-11-06): `crmbuild`'s `LoadRoomImages` remaps an 8-bit room's indexed background as the editor does (`RemapBackground`): game-wide colours of the game palette, only in the slots the image's palette has (length from the PNG `PLTE` chunk); each 8-bit frame keeps its palette, the first is the room's. Private 8-bit game (9 rooms, 6 dialogs): 53 of 53 identical, parity in all ten variants; a 20-colour-palette copy 53 of 53. `tools_test` 218 → 225 (`dialogscriptconv_test.cpp` new).
- **6.7d-6 Headers from outside, run layout, `_obj/`** (2026-11-06): `--header <file>` (repeatable, between the global variables header and module headers, section named by file name); `--data-only` (package with only `game28.dta` and scripts, rooms in `<out>/Rooms/`); `--temp-dir` defaults to `<project>/_obj`, cleared at start (only the default), `-c` deletes it after success; `Directory::DeleteDirectoryTree` (links deleted, never followed); `agsbuild`'s own option parser (`commandline.cpp`). Measured: folders always win over packages (`kAssetPriorityDir`). Command line: `<engine> [--windowed|--fullscreen|<log groups> --enabledebugger <id>] --runfromide "<proj>\_Debug" "<proj>\_Debug\Rooms":"","<proj>":"","<proj>\Fonts":"","AudioCache":"audio","Speech":"voice" "<proj>\_Debug\<name>.ags"`. 2414 of 2414 with a broken stale `room1.crm`; a halfway failure leaves nothing new outside `_obj/` and the output folder. `common_test` 113 → 117, `tools_test` 199 → 218; all ten variants parity; private game 208 of 208.
- **6.7d-7 Tools next to the editor** (2026-11-06): `crmbuild` got an MSBuild project (from upstream port branch `4b17e4b9c`, toolset v143) in `Tools.sln`, 59 of 59 and 2414 of 2414; the editor build copies `agsdefns.sh` next to it (decision T2); the editor CI job takes the tools from `windows-msvc-tools` and fails if one is missing; `ags.iss` lists them. Confirmed on probe branch `probe-67d7` (run 42213937471).
- **6.7d-8 `BuildToolRunner`** (2026-11-06): `Editor/AGS.Editor/Build/`, C# 6, no UI types: parses `--json` lines into progress and `CompileMessages` (duplicate warnings dropped); cancel writes `cancel`, after 5 s ends the tool's job object (kill-on-close, so the tools die with the editor). Editor tests 396 → 522.
- **6.7d-9 Build through `agsbuild`** (2026-11-07): `AGSEditor.BuildGame(forceRebuild)` for Build EXE, Rebuild all, `/compile` and the new-game wizard: IDs repaired, save, `PreCompileGame`, checks, one busy dialog with progress and Cancel running `agsbuild` into `Compiled/Data`, then the other targets copy from there. Plugin headers written by `Build/ScriptHeaderFiles.cs` to `%TEMP%`, passed as `--header`. Every build scans rooms for unlinked event handlers (`ScanAllRoomsForMissingEventHandlers`). `compare_builds.py --tools-editor <AGSEditor.exe>`. Parity: 59 of 59, 208 of 208, 53 of 53, all ten variants each. Errors in a module, room and dialog get the reference's names and lines. Cancel ends the build 0.25 to 0.8 s after the press, no tool left running. Room compiler warnings now reach the output.
- **6.7d-10 Run through `agsbuild`** (2026-11-07): F5/Ctrl+F5 call `AGSEditor.BuildGameForRun`, `agsbuild --data-only` into `_Debug`, the editor's own `acwin.exe` started with 6.7d-6's command line; nothing copied into `_Debug`; a Run needs no earlier Build EXE. Ctrl+F5 2414 of 2414 (reference editor 2411: three `FillDirList` tests); F5 with a broken stale `room1.crm` 2414 of 2414; an injected array index error breaks into the editor at line 11 of `room1.asc`. The engine gets 45 of 45 files identical to the reference Run's (`game28.dta`, 40 scripts, 3 rooms, `acsetup.cfg`). Cost: build before a Run of the private AGS 4 game 1.9 s, 1.8 s (reference) → 8.4 s, 8.8 s (this editor); led to 7.1k.
- **6.7d-11 The other users of the build code** (2026-11-07): `Build/ToolProcess` runs text-output tools (18 tests); a room save writes `data.xml` and modified images only (room script errors now come from the build, not Ctrl+R or closing a room); "Compile translation(s)" run `po2tra` (`Build/TranslationCompiler`); templates packed by `agspak -c` from `_obj/template/` (`Build/TemplatePackage`), a room template's `.crm` built by `crmbuild`; nothing written into the project folder. Editor NUnit 567 of 567; 59 of 59; template byte-identical (119 assets).
- **6.7d-12 Deletions** (2026-11-07): eleven commits, each built and tested: the editor's C# build (`CompileGame`, `CreateMiniEXEForDebugging`, the C# voice packs and others), the C# `.tra` writer, `DataFileWriter.cs` (2,557 lines), the `AGS.Native` room writer, the in-process compile (`IScriptCompiler`, `ScriptCompiler.cpp`, `Script.CompiledData`, `GetScriptModuleList` and others), `DialogScriptConverter.cs`, the C# preprocessor and its 22 tests, the compiler setting's list; two moves (EXE resource functions to `NativeMethods.cpp`, `_GlobalVariables.ash` text to `Tasks.MakeGlobalVariablesHeader`); `AgfexportHeaderTests` compares both editor headers with `agfexport autoash` and `glvar`. Native warnings 25 → 24; NUnit 547 of 547; 59 of 59, all ten variants parity, template identical, Ctrl+F5 2414 of 2414.
- **6.7d-13 Harness, CI, docs** (2026-11-07): `compare_builds.py` un-embeds scripts only when the editor's package lacks separate script files; otherwise plain byte comparison. CI's `Windows Build Parity` job unchanged but its comment (guards that the editor adds and loses nothing against a plain `agsbuild` run). CI's mode 59 of 59, 2414 of 2414, all 10 variants parity; old mode against the reference still 59 of 59. AGENTS.md updated; PLAN.md: 6.7d and 7.1l done, 3.3 rewritten for `AGS.CScript.Compiler`.
- **Found:**
  - `agf2dta` wrote the room names block only in debug mode; the engine reads it from every game of data version 4.00.00.13+ (`read_room_names`), so a release-mode `game28.dta` was misread. Fixed in 6.7d-2.
  - `agfexport game-cfg` ignored a project `acsetup.cfg`, wrote `OpenGL` instead of `OGL`, rounded the mouse speed (`%.f`); an empty `GameFileName` gave `.ags`. Fixed in 6.7d-2.
  - Editor bug: split package parts named `.1D3`, `.2D3` (`i.ToString(".D3")`; `.001` was meant). Not fixed in the editor.
  - `agsbuild` did not pack `preload.*`, `flic*.fl?`, `*.ogv`, ignored `SplitResources`, failed on a voice folder without voice files and on nested custom data folders, lost the voice sub-folder prefix, kept folder case, skipped `*.flac`. Fixed in 6.7d-3.
  - `agspak -p` wrote broken split packages (first part's table written before later offsets known; later parts checked as if they had one). Fixed in 6.7d-3.
  - Include patterns had no root anchor (`file1.txt` matched `CustomData/file1.txt`) and `ClipMid` stood for `Mid`, breaking every `[...]` class. Fixed in 6.7d-3.
  - `AGF::ReadAudioClips` did not read the clip's name, so a clip with no source or cache was skipped silently. Fixed in 6.7d-3.
  - Narrow `argv` on Windows: a non-ASCII project path gave "project file not found"; `agspak` could not unpack either. Fixed in 6.7d-4.
  - `StrUtil::ConvertUtf8ToWstr`/`ConvertWstrToUtf8` wrote the terminator one past the buffer and handled no surrogate pairs (an emoji folder name reached the child tools mangled); `Path::WidePathToUTF8` freed an array with `delete` (above 1024 bytes). Fixed in 6.7d-4.
  - tinyxml2's narrow `fopen` did not find a project in a non-ASCII folder. Fixed in 6.7d-4 (`ags_fopen`).
  - A game name with quotes (`--gamename` of `po2tra`) broke `agsbuild`'s child command lines. Fixed in 6.7d-4 (`ProcessArgs`).
  - `crmbuild` refused 8-bit rooms. Fixed in 6.7d-5.
  - Dialog converter: double quotes in speech not escaped (a `TODO` since the port; `agscc` failed); the function opening put on its own line and empty lines dropped, so line numbers did not match the dialog script (first statement line 2 instead of 25). Fixed in 6.7d-5.
  - `agf2dlgasc` printed messages only when there were none (`if (errors.empty())`), so a bad line was dropped and the build went on. Now prints `Error: at Dialog <id>, line <n> : <text>` and fails. Fixed in 6.7d-5.
  - `this` next to a non-ASCII byte went through `std::isalnum` with a negative value; character `CAnn` not found as `ann`. Fixed in 6.7d-5.
  - `<ScriptModule />` (empty) on a character or item became `GlobalScript.asc`; the editor reads an empty name. Fixed in 6.7d-5; a GUI's default is `GlobalScript.asc`.
  - `agsbuild --json`: unknown options accepted silently, no JSON for bad arguments, a succeeded task's `Error:` lines reported as errors (`spriteimport`), a failed task could have an empty message (`Task::Run` never stored its result), tools inherited every handle, `_temp` never removed. Fixed in 6.7d-6, each with a failing-without-fix test.
  - `agsbuild --json` did not exit after the build while stdin stayed open (thread in `std::getline(std::cin)` held the stream lock the C runtime takes at exit); `cancel` after the end crashed it. Fixed by the supervisor (6.7d-8): read with `ReadFile`/`read`; exit 0 3 of 3, `cancel` exit 2 3 of 3.
  - `agsbuild` reported a missing `agscc.exe` as "Process failed with err code: 2" per script (user's first Rebuild all; `agscc.exe` was built only by `Compiler.App.sln`). Fixed in 6.7d-9: `Tools.sln` holds `Compiler.App` and `Compiler.Lib`; `CheckBuildOptions` checks every tool before starting any.
  - Editor: "Import text" (Make default language) changed hotspot/object names without marking the room modified, so since 6.7d-9 those changes never reached disk. Fixed in 6.7d-11 (`AGSEditor_ProcessAllGameTexts`).
  - `GetPatternsForStandardGameFiles` listed its excludes before `AudioCache/*`, so templates and the upgrade backup took `_obj/AudioCache/*` (first template had 124 assets). Fixed in 6.7d-11.
  - `SaveCrm` wrote every temporary room's `.crm` with the open room's images (single image cache); gone with it in 6.7d-11.
  - CI's `Windows Build Parity` job red since the 6.7d-9 to 6.7d-11 push (run 42381421451 on f4fd487a4): the harness un-embedded scripts from a package that already had them separate, and reported an identical `game28.dta` as different. Fixed in 6.7d-13.
  - `WorkspaceState.RequiresRebuild` not read since 6.7d-9, so an upgraded project no longer got a full build. Fixed in the 6.7d-12 follow-up: `BuildGame` ORs it in, reaching `agsbuild --rebuild`.
  - Found by the user (2026-11-08): deleting the `RequiredRebuildTime` property made every `Game.agf.user` from a 3.6.3.13+ editor fail to open the project (`DeserializePropertiesFromXML` throws on an unknown element; `WorkspaceState.FromXml` was outside the try/catch). Fixed: property back as `[Obsolete]`; `LoadUserDataFile` catches any read failure, warns, resets and deletes the file; `WorkspaceStateTests` added. Editor NUnit 550 of 550 (544 passed, 6 skipped).
  - `Tasks.HandleObjectIDErrors` repaired IDs after the project was saved. Fixed for the build in 6.7d-9, for the Run in 6.7d-10.
  - `IScriptCompiler.h` put `using namespace AGS::Types` inside `AGS::Native`; `NativeMethods.cpp` relied on it. Fixed in 6.7d-12 (`AGS::Types::FontMetrics`).
  - 6.7d-12's first step dropped `<SpeechVoxFiles>`, which is in `Game.agf`, not the user file; the template check caught the 77 bytes.
  - `wchar_t` is signed on Linux: one 6.7d-4 line failed the Linux clang-tidy gate (`bugprone-signed-char-misuse`), which the Windows tidy stage cannot see. Fixed.
- **Found, not fixed:**
  - `BuildTargetBase.DeleteCommonGameFiles` deletes `filename` instead of the loop's `fileName`, so old split parts are never removed in `Compiled/Windows` (in `Compiled/Data` `agsbuild` removes them).
  - `RoomsComponent.CopyGamePalette` copies references, so opening a room changes the game palette; the editor writes the last-loaded room's background colours into `game28.dta` and `Game.agf`. On an 8-bit-background copy of the auto-test, `game28.dta` differs in those 214 slots only. Left so.
  - `File::DeleteFile` on Windows tests `errno` after `DeleteFileW`, which does not set it, so most failures look like success.
  - `String::FindAnyChar(const String &)` searches for the whole string.
  - `Path::IsSameOrSubDir` takes a parent without a trailing slash for a file.
  - On POSIX the tools still inherit every descriptor.
  - `po2tra` accepts any text as a `.po` (`ReadPO` never errors; an unterminated string gives exit code 0).
  - `NativeRoom(Room)`, `SetBackground`, `SetAreaMask`, `convert_room_to_native` have no caller outside `NativeRoomTests`; `AGS.Native` no longer needs the `Compiler_md.lib` link and include path; the rest of `AGS.CScript.Compiler` outside `FastString` has no user outside the project.
- **Decisions:**
  - 2026-11-06, user: `ags4` has no ASCII mode; arguments, paths and game text are UTF-8; legacy encodings (`agscc --ascii`, `$Encoding=ASCII`) get no parity work.
  - `Tasks.RegenerateScriptHeader` and the `_GlobalVariables.ash` generator stay (autocomplete, go-to-definition, `IAGSEditor.GetAllScriptHeaders`), with a drift test against `agfexport`. `AGS.CScript.Compiler` stays for `FastString`.
  - Run install folder is `_Debug`, `_Debug/Rooms` searched first (supervisor, 6.7d-6): the Run needs no earlier full build and `$INSTALLDIR$` writes go to `_Debug`.
  - `agsbuild` deletes stale voice packs, unlike the editor (subagent, accepted by the supervisor).
  - 2026-11-07, user: the Run's cost is fixed by 7.1k (incremental room builds), done before the C# Run is deleted.
  - 2026-11-07, user: the script compiler setting is `[Obsolete]` (read, not written; the upgrade step only warns for a compiler other than "AGS SCOM 4"); `<SpeechVoxFiles>` is no longer read or written (the two templates then differ by 149 bytes of `Game.agf` only); nothing to restore for `GetScriptModuleList` and the removed types (none in `IAGSEditor`); `RequiredRebuildTime` dead.
  - 2026-11-08, user: the user file is ancillary and must never keep a project from opening.
  - Stays in the editor, open for 7.1: the pre-build checks (`RunPreCompilationChecks`, missing event handlers), the lip-sync compiler, `AudioCache` upkeep.
- **Lessons:**
  - `**/build` in `.gitignore` (for Xcode) hid `Editor/AGS.Editor/Build/` on Windows (`core.ignorecase`); two negations added.
  - Locally only `--tools-editor` had been run, so the plain-mode CI parity job broke unseen; run the mode CI runs.
  - `/compile` needs a desktop session and exits 0 when the project path does not exist.
  - Open: `prepush.py` could run the Linux tidy gate in its `linux` stage.
- **Not verified / left open:**
  - Not reproduced by `agsbuild`: the editor's incremental pack checks, 8.3-name wildcard matches, culture-specific lower case for `sp_` names.
  - `--build-debug`/`--build-release` reach only `agscc`, not `agf2dta` or `agfexport` (open, 7.1).
  - A cmd window not on a UTF-8 code page shows the tools' output as mojibake.
  - A character or item with no `<ScriptModule>` element at all: editor writes an empty name for cursor events, the tool `GlobalScript.asc` (the engine takes empty as global). Left so.
  - The installer itself was not built (needs a full run). The output panel click was not tried.
  - Checked by the user on 2026-11-07: breakpoints, step, call stack, watches, Ctrl+F5, renamed game file, Ctrl+R, closing a room, room templates, "Compile translation". Not checked: a game with engine plugins, a plugin that adds template files or used the removed events or types.
  - A Debug/Release switch now relies on the cache's inputs instead of the time stamp (not verified).
  - Linux and macOS (the harness needs the editor).

### 6.7c: the C library `ags_editor_native`

2026-12-16. Fable 5.2 designed and reviewed; one Opus agent (`high`) built in a worktree from a written brief, in
three batches (images and sprite files; fonts and GUIs; the C# wrapper and the comparison). Fourteen commits: 79
files, 9,126 lines added, 421 removed. Rules: EDITOR.md "The C library". Left: `.crm` files (PLAN.md 6.7c).

**Decided on the way:** Common's link-time GUI hooks stay, the library is one more host of them. A GUI's sprites are
given with the call. The drawing is one source for the bridge and the library. The C# wrapper is made here and not
in 6.7e, because the comparison needs it. The conversion of a sprite is the tools', corrected where the bridge was
right.

**Built:** 36 functions (a CMake target for Windows, Linux and macOS, `AGS_BUILD_EDITOR_NATIVE`; an MSBuild project
in the editor's solution and in `Tests.sln`); `Editor/AGS.Editor.Core/Native`; the tests that EDITOR.md names.

**Changed outside the library:**
- `File::OpenFileReadDenyWrite`, which the bridge calls too; a sprite file opened with its index counts its sprites
  (`spritepak -e` with an index extracted nothing); `SpriteFileWriter::Finalize` says whether the file was written.
- The tools' import (`ConvertSpriteForGame`): 15-bit images; magenta of a 24-bit image stays transparent in a 32-bit
  game; a magenta of the palette stays visible; `ImportColorDepth` 8 in a deeper game; the chosen palette index
  in a 32-bit game and for 1- and 4-bit images; an imported alpha channel with a transparent palette entry. The
  palette of a BMP or PCX file is opaque (by reading, an engine preload image draws the same). `spriteimport` on
  the test game: no sprite changed.
- The bridge's drawing moved to `Editor/Native/editor_drawing.cpp` without HDC and managed types.

**Proof:**
- The bridge before and after the move: 90 of 90 recorded drawings identical.
- The bridge against the library: 2,640 conversions, 723 differing, each under a listed reason (the library refuses a
  deeper image as an 8-bit sprite; no transparency, the chosen index and a corner's color in a 32-bit game; 1- and
  4-bit images), 288 refused by both; 105 drawings of a made-up game in 8, 16 and 32 bits identical; the test game
  and two private games: 157 drawings and 1,656 sprites identical; the sprite and index files of six storage
  settings the same bytes.
- Windows against Linux: 10 of 10 font and GUI drawings identical (the same TTF file).
- `prepush.py --auto` on the laptop, every stage (Linux: 1,784 tests; the core's 1,595 passed and 116 skipped of
  1,711 there; the Avalonia tests 139 of 139 on both systems).

**Not verified:** OPEN.md "6.7c".

### 6.8: the plan document of the Avalonia front end

2026-12-07. [AVALONIA.md](AVALONIA.md); no product code. The user's decisions (its section 1): the property
grid's attribute strings stay; Avalonia 11.3, the program for `net48` on Windows, so that D6 holds, and
`net10.0` elsewhere, the model and the core for both; stored paths converted at load, in the model; the
default branch and two projects; the WinForms editor calls what moves into the core; a new plugin
interface; icons drawn new as vectors; a macOS job that does not fail the run; `AvaloniaEdit` for scripts,
`Dock.Avalonia` for the panes, a property grid of the fork's own over `PropertyDescription`; the engine as
the audio preview's player; a build for the user at the end of each slice.

- **Measured** (commands and scratch programs: AVALONIA.md 8; the programs are local, under `.compare/s68/`):
  the counts of the attributes, of the project tree's code and of the room pane's; the stored paths and the
  room images of the test game and two private games; a load, the lists and every room through the core on
  Windows and in WSL; a `TypeDescriptionProvider` over a semantic attribute on .NET Framework 4.8 and .NET 8;
  Avalonia 12.2.1 over the core, drawn headless, on Windows (.NET 8, .NET 10) and in WSL (.NET 8); Avalonia
  11.3.23 with `Dock.Avalonia` 11.3.11.22 and `AvaloniaEdit` 11.4.1 over the core, on .NET Framework 4.8 and
  .NET 10 on Windows 10 (headless and in a window) and in WSL (.NET 8, headless); the core's tests on .NET 10
  on Windows (882 passed, 2 skipped).
- **Found on the way:** `AGS.Types` does not compile for `net10.0` with C# 7.3 (`ICustomTypeDescriptor`'s new
  members with default implementations: 48 errors), and does with C# 8. A stored path with `\` is not found
  on Linux, by the core and by the C++ tools. The type converters' lists are filled by the WinForms
  components only. A room's masks, and an 8-bit game's backgrounds, need a reader of palette PNGs: Avalonia's
  decoder gives colors, and every mask's palette holds a color twice. A load creates the standard folders.
- **Read:** `ags-for-mac` at `3a5ba45` (Avalonia 12.1.4, `Dock.Avalonia`, `AvaloniaEdit`, a property grid of
  its own, upstream's `.ico` files, no audio preview); Avalonia 11's page on Windows 7 and 8.1.
- **Not run:** Windows 7 and 8.1, .NET 10 on Linux, macOS, the docking and script editor packages beyond one
  layout and one editor shown.
- **Proof:** `python Script/prepush.py --auto --dry-run --base HEAD` on the uncommitted docs: "would run: no
  stage" (without `--base` the run lists the stages of every unpushed commit of phase 6).

### 6.8 step 0: the libraries for .NET 10, stored paths, the two projects

2026-12-08. AVALONIA.md 3.0, in its three parts; local commits, the tag `pre-6.8-1` on the commit of 0b.

- **Decided by the user before the code:** the two new projects' source is C# 7.3, as the libraries'
  (measured in a probe: Avalonia's XAML build compiles at C# 7.3, 8.0 and 14.0 for both frameworks without a
  warning; at 14 on `net48` some features need added types, 8 types and 52 lines there, and the compiler
  refuses others); the reference editor of `compare_projects.py` is the build of the tag `pre-6.8-1`, and
  the tag `pre-6.3` stays with its build unused.
- **0a, the model, the core and their tests for `net48;net10.0`.** **Found:** Visual Studio 2022's
  `MSBuild.exe` (17.14: the desktop, the laptop, CI's `windows-2022`) takes the .NET 9 SDK, which fails on
  `net10.0` (NETSDK1045). So the three projects' frameworks are one property (`AgsLibraryFrameworks`, `net48`
  under `MSBuild.exe`), the solutions build `net48` alone, and `prepush.py`'s `msbuild` stage and CI's Windows
  editor job run `dotnet build -f net10.0` after the editor's solution. Measured: the tests of the model and
  the core, 882 passed for `net48` and 882 of 884 for `net10.0` on Windows (2 ignored), 878 of 884 on Linux
  with .NET 10.0.404 (6 ignored); the public API of the two `net48` assemblies as before (4,465 and 693
  lines, `.compare/helpers/60/s61/api6.sh`). The .NET 10 SDK was installed on the laptop and in the WSL of
  both machines (`~/.dotnet`).
- **0b, stored paths.** `ProjectPaths.MakeStoredPath` at every load, `Path::MakeStoredPath` (`Common/util`) in
  `agfreader` for a sprite's `FileName` and an audio clip's `SourceFileName` (the tools read no font's source
  file). Measured: the tests of the model and the core, 894 for `net48` and 894 of 896 for `net10.0` on
  Windows, 890 of 896 on Linux; ctest with GCC on Linux 1722 of 1722 (1719 before); `agsbuild` on Linux on
  the test game with its 4 clips' paths written with `\` and no `AudioCache`: 4 "Audio file missing" errors
  before, built after (by hand, `.compare/helpers/68/wsl_backslash_audio.sh`: no test builds a whole project);
  `compare_projects.py` against the editor of `pre-6.3`: identical on the test game at its five revisions,
  the two private games different in `Game.agf` alone, in 33 and 29 lines, each by its separators alone;
  `compare_builds.py` on the three projects: parity (59, 226 and 53 files). Then the new reference against
  the editor of the tree after it: identical on the seven projects.
- **0c, the two projects.** `Editor/AGS.Editor.Avalonia` (the program `AGSEditor`: `OpenProject` over
  `ProjectFile.Load` with the project's lock, a view model, one window) and `Editor/AGS.Editor.Avalonia.Tests`
  (6 tests of the window without a display, 2 rule tests on what the program references). Two definitions
  that both editors use went to the model and the core, and the WinForms editor calls them
  (`Version.AGS_EDITOR_TITLE`, `ProjectVersion.IsOlderFormat`). `prepush.py` has the stage `avalonia`
  (Windows, both frameworks) and `editorcore` runs the new tests after the core's; `ci.yml`: a step of the
  Windows editor job, a step of "Editor (.NET, Linux)" (the job's new name) and the job "Editor (.NET, macOS)",
  in a full run only, which fails no run.
  **Found:** a `dotnet build` of a project that references the model and the core built their `net48`
  assemblies where MSBuild.exe builds them for the WinForms editor, with the .NET 10 SDK's compiler (read
  in the project files, not run: in CI it would have come before the upload of the editor's binaries). Under
  `dotnet build` they now go to `Solutions/.lib/<platform>/<configuration>/net48`
  (`Editor/Directory.Build.props`). Measured in one tree (`.compare/helpers/68/s0c_two_builders.sh`): after
  MSBuild.exe built the editor, the `dotnet build` of the Avalonia tests changed none of the editor's five
  files compared by checksum; MSBuild.exe again compiled nothing (6 s); `dotnet build` again changed none.
  Measured: the Avalonia tests, 8 of 8 for `net48` and for `net10.0` on Windows and for `net10.0` on Linux
  (.NET 10.0.404, WSL); the tests of the model and the core, 898 passed for `net48` and 898 of 900 for `net10.0` on Windows (2 ignored), 894 of 900 on Linux (6 ignored);
  `compare_projects.py` against the editor of `pre-6.8-1`: identical on the seven projects, and the WinForms
  window's title as before. The program in a real window: on Windows 10 both frameworks show
  "ags4-auto-test - AGS Editor (Draconian Edition)" on a copy of the test game (`window_smoke.py`), and the
  lock file is gone after the end; in WSL (WSLg) the `net10.0` program runs on a copy of the sample and
  holds the lock file, a second one beside it does not get it, and a lock file that a killed program left
  stops no later start.
- **Proof:** the whole `prepush.py --auto` on the laptop, on every unpushed commit and the tree of 0c: all 13 stages passed (567 s): `linux` 1722 of 1722, `editorcore` 894 of 900 (6 ignored) and 8 of 8, `avalonia` 8 of 8 for each framework, `msbuild` 5 solutions with the editor's tests (697 of 722, 25 skipped). It lists `ci.yml`, `prepush.py`, `compare_projects.py` and (from earlier commits) `compare_builds.py` and `Windows/Installer/ags.iss` as verified by no stage; actionlint passes on `ci.yml`. Each part before it: 0a `--auto --quick` and 0b `--auto --base HEAD` on the laptop, passed (0b's `editorcore` in the desktop's WSL).
- **Not run:** macOS (the job has never run); `ci.yml`'s new job and changed steps (nothing was pushed);
  Windows 7 and 8.1 (the user, in virtual machines); the window's title on Linux in a real window (read
  without a display only); Visual Studio 2026's MSBuild on the solutions and the two projects.
- **Decided by the user after it:** the macOS job's probe is postponed; the embedded Inter font stays
  (AVALONIA.md decision 17); the program keeps the lock and its refusal of an older format; the two
  warnings of the `net10.0` build stay; no branch protection names the Linux job.
- **Then Windows 10 became the new editor's floor** (the user: the Windows 7 machine at hand is 32-bit,
  which no build of the fork runs on, and nobody uses 8.1). The program and its tests are for `net10.0`
  alone; the model and the core keep `net48` for the WinForms editor; D6 holds for the engine and that
  editor. Measured: the Avalonia tests 8 of 8 on Windows and on Linux; the build wrote no `net48` library
  and changed none of the release folder's editor files (checksums); the program in a window on Windows 10
  shows the test game's title and leaves no lock file; on the laptop `prepush.py --auto --base HEAD`:
  `editorcore` (894 of 900, then 8 of 8), `avalonia` (8 of 8) and `msbuild` (5 solutions; 697 of 722, 898
  and 898 of 900) passed, 294 s; actionlint passes on `ci.yml`, whose steps have still never run.
- **Avalonia 12, measured for the user's decision** (an Opus agent, in a side tree; nothing of it is
  committed): with 12.2.1, NUnit 4.5.1, `NUnit3TestAdapter` 6.4.0 and `Microsoft.NET.Test.Sdk` 18.12.0 the
  two projects build with no source change, as C# 8, and the tests pass 8 of 8 on Windows and in WSL; the
  window shows the title. The scratch program (`.compare/s68/ava12`, from `ava11`) on `Dock.Avalonia` and
  `Dock.Model.Mvvm` 12.2.0 and `AvaloniaEdit` 12.0.0: one line of 168 changed (its own resource address),
  431 visual elements with the room's tab in front and 509 with the script's, on Windows and Linux, where
  11.3 gives 433 and 511 (the 2 not explained); `Bitmap.Save(string, int?)` is obsolete there. The
  program's output folder: 565 MB against 129, from SkiaSharp 3.119.4 and HarfBuzzSharp 8.3.1.3, which
  bring 304 MB of native PDBs for Windows; for Windows x64 alone 130 MB against 26 (100 MB of it PDBs).
  Not tried: a pane dragged or floated, a real window on Linux, a build for one runtime.
- **Then the program moved to Avalonia 12.2.1** (the user; a Sonnet agent applied the versions): the two
  project files' version numbers alone, the tests on NUnit 4.5.1. Measured: 8 of 8 on Windows, the window
  on Windows 10 shows the test game's title and leaves no lock file, the release folder's 14 editor files
  unchanged by checksum, the 4 known warnings and no other; on the laptop `prepush.py --auto --base HEAD`:
  `editorcore` (894 of 900, then 8 of 8 on Linux) and `avalonia` (8 of 8) passed, 155 s. The output folder
  is 565 MB (129 before), 304 of them native PDBs (OPEN.md "6.8 step 0").
- **Then the two projects went to C# 14** (the user; a Sonnet agent): `LangVersion` 14.0 in the two project
  files, where they had the 8.0 that `Editor/Directory.Build.props` gives the libraries' `net10.0` target.
  Measured: the effective `LangVersion` for `net10.0` is 14.0 for the two and 8.0 as before for the model,
  the core and their tests; the build gives the 4 known warnings and no other; 8 of 8 on Windows; on the
  laptop `editorcore` (894 of 900, then 8 of 8 on Linux) and `avalonia` (8 of 8) passed, 54 s. No source
  file changed: new code uses the language, what exists is not rewritten for it.

### 6.8 slice 1: the project tree and the room viewer, read-only

2026-12-09. AVALONIA.md 3.1 to 3.3. Fable 5.2 designed and reviewed; an Opus agent (`high`) built in a
worktree, in two batches (the core, then the views) and one rework; a second Opus agent drew the icons in a
scratch folder. Six local commits.

- **`[move]`:** `RoomLayerTree`, `RoomAreaUsage`, `IRoomLayer`, `DesignTimeProperties` and `AreaDrawMode` to
  `Editor/AGS.Editor.Core/Rooms`, their two test files and the tests' `FakeRoomLayer` to the core's tests
  (`AGS.Editor.Tests` compiles the fake from there): eight renames at 100%, 51 tests moved (the editor's 722
  to 671, the core's 898 to 949 for `net48` and 900 to 951 for `net10.0`).
- **`ProjectTreeNodes`** (core): the tree's 20 roots as data and the ID, label and icon key of each kind of
  node; the WinForms components call those. **Measured:** the WinForms tree, read by TreeView messages,
  against the core's nodes on copies of the test game and of two private games: 225, 637 and 190 nodes, the
  same labels in the same order and depth. **Found:** `ProjectTree.AddTreeBranch` puts a folder of the generic
  icon above a folder of another icon that came before it (copied, with a test); an ID can repeat inside a
  component; the WinForms Plugins root lists libraries, not the game's plugins (OPEN.md "6.8 slice 1").
- **The room viewer's model** (core): `PaletteImage` (palette PNGs of 1, 2, 4 and 8 bits, the five row
  filters, `tRNS` read and not applied, zlib through `DeflateStream`), `RoomMaskColors`, `RoomItemBounds`,
  `RoomLayers` (seven layers). `IRoomController.DrawRoomBackground` takes its colors and alpha from the core,
  the filters their item IDs, names and rectangles (with their native sprite sizes); `BaseRoomEditorFilter`
  and `Utilities.GetBoundingBox` are gone. **Measured:** `PaletteImage` against GDI+ on the three projects'
  377 room images: 287 palette images, 287 equal (261 by index and palette; 26 with `tRNS`, which GDI+ gives
  as 32-bit colors, by pixel), 90 of another color type, none interlaced; the WinForms room pane's layer tree
  against `RoomLayerTree` over `RoomLayers.Of`: equal in 3 of 3, 55 of 55 and 9 of 9 rooms (351, 6,411 and
  1,044 nodes). The sample of `Tools/test/data` holds no PNG: the tests make theirs (`PngFiles`).
- **A WinForms defect fixed on the way:** an opened room's tree node got the Rooms root's icon until the tree
  was built again. Measured by the node's image index: 133, 132 with its pane open, 133 after; now 133, 134
  (its "Edit room" leaf's), 133.
- **The icons** (decision 7): `Icons/ProjectIcons.axaml`, 56 `DrawingImage` resources keyed by the core's icon
  keys and two layer marks, on a 16 by 16 grid, the outline in the theme's text color. A variant's mark (the
  debug "D", the lock, the "saving" disk, the disabled plugin) sits on the base with the base cut back along
  the mark's own outline and nothing filled behind it (the user, on the sheet). The user accepted the sheets
  at 100% and 200%, light and dark (local, `.compare/s68/icons`).
- **The views:** `MainWindowViewModel` holds the tree's roots and the documents; `DockBridge` mirrors them into
  `Dock.Avalonia` 12.2.0 (the document area is told not to collapse when empty, or it leaves the layout); the
  tree and a room's document are XAML with compiled bindings (first built in C#: 376 lines became 120 of C#
  and 105 of XAML); a room's picture is one control drawn in code (background, the shown mask in the gray-out
  colors, edges, outlines with names); tree rows of 24 pixels. **Measured:** the Avalonia tests 8 to 17, on
  Windows and in WSL, the hotspot's pixel among them (Skia draws without a display on both; the frame is
  `Rgba8888` on Windows); through the view models on copies of the three projects, every room opened with a
  picture of its size (3 of 3, 9 of 9, 55 of 55), each layer shown in turn, no room marked modified and no
  file changed (224, 203 and 1,655 files by hash); an 8-bit room's background has the RGB of the WinForms load
  path on the 15 backgrounds of the private 8-bit game; the program in a window on Windows 10 shows the test
  game's title and tree.
- **Proof:** the whole `prepush.py --auto` on the laptop, on the six commits (`--base` the commit before
  them): the three stages their files need passed, 302 s: `editorcore` (Linux: the core's tests 990 of 996, 6
  ignored; the Avalonia tests 17 of 17), `avalonia` (Windows, 17 of 17), `msbuild` (the tools, the editor's
  solution, the editor's tests and the core's for both frameworks). The same after the core's three commits
  alone (990 of 996; 8 of 8). The builder's numbers on the desktop: the editor's tests 677 (652 passed, 25
  skipped), the core's 994 for `net48` and 996 for `net10.0` (2 skipped).
- **Not run:** a pane dragged, floated, docked again or pinned; a real key or mouse on the tree or the picture;
  a real window on Linux; macOS; the model's sprite sizes against the native ones; `compare_projects.py`
  (no code of a load or a save changed). OPEN.md "6.8 slice 1".

### 6.8 slice 2: properties, events, undo and save

2026-12-09. AVALONIA.md 5, row 2. Fable 5.2 designed and reviewed; one Opus agent (`high`) built in a worktree
from a written brief, in three batches (the core, the grid, the save), two reworks and a fourth batch after the
user's try. Seven local commits.
The user chose four designs shown as code: a load keeps the build targets; several objects from the tree
now; the statics as one function; the core finds an object's path.

- **A load keeps the project's build targets.** The setter of `Settings.BuildTargets` dropped every target
  whose engine files the editor's folder lacked, so a save wrote fewer than the project had (OPEN.md 6.6's
  first item, now gone). The WinForms build leaves an unavailable target out with a warning that names the
  missing file.
- **`GameStatics.Fill(game)`** (core): the eight converters' lists, the range of the mask resolutions, the
  color mode, the color mapper and the cursors' interaction schema, in one function. The WinForms
  components' 43 calls and `SettingsComponent`'s two became it; `GameColorMapper` moved from the tests into
  the core, and the editor's `ColorMapper` keeps one function.
- **The core, for the grid and the save:** `EntityPaths.PathOf(game, object)` (by reference, no room file
  read); `CommandGroup` (several commands as one step; a member that fails takes the others back);
  the kinds `fontsize`, `resolution` and `buildtargets` (decision 1); `RoomLayer.GetItemObject`;
  `PropertyGridTitles`; `ProjectSections`. **Found:** `ProjectSections` first wrote each `<Component>`
  section as read, which kept an obsolete `SpeechVoxFiles` element of the test game that the WinForms
  component drops: it now writes what the components write (25 empty sections, `PamFiles`, `DebugLog`).
- **`GridEdits` did not move** (the plan had it): it names `GridItem`, and the new grid writes a
  `SetPropertiesCommand`, which passes the rules of `EditRules` itself.
- **The program:** the property grid below the tree (rows by category on two tabs, a cell per kind, the
  description of the selected row, the list of the pane's objects, custom properties expanded in place,
  several objects showing the rows they share), fed by the tree's selection or a room's selected layer
  item; undo and redo; the menu; the save; the question at close; `AGSEditor --resave <Game.agf>` before
  Avalonia starts. After every command the statics, the tree, the room documents and the grid are made
  again; the grid keeps its rows when the same rows are listed. **Measured** on a private AGS 4 game, median
  of ten: 11.2 ms with the room of the most items (114) open and one selected (34.4 ms before `PathOf` built
  its text on the way back only and the grid's list stopped asking for each object's path), 9.3 ms with a
  character selected.
- **After the user's try of the build** (two commits): the names' column kept 130 pixels, so a wide grid gave
  the rest to the cells: it is now a share of the rows' width (half, as the WinForms grid; the splitter
  changes the share, a resize keeps it). General Settings and Default Setup, which slice 4 listed, open as
  documents with a full grid (`PropertySheetDocumentViewModel`), as the WinForms editor's `BigPropertySheet`
  panes; the side grid leaves the two out; the window's title follows the game's name.
- **The sweep** (`PropertySweep`, one body compiled by both test projects) through commands and through the
  grid's cells gives the same numbers: 531 objects, 2,575 properties swept, saved for 32 types, 36 hidden,
  370 events (35 rows of the Events tab), 39 custom, the same swept paths.
- **Parity** (`compare_projects.py`, the reference editor of `pre-6.8-1`): the program's `--resave` on the
  test game and two private games, each with its sprite file: identical (167, 2,573 and 304 files). On
  Linux (WSL) against the Windows program's output, line ends made the same: 160, 2,571 and 296 files the
  same bytes, 7, 2 and 8 the same but for line ends, none different. The WinForms editor of the series
  against the reference on seven projects: three identical; four older revisions of the test game differ in
  `Game.agf` and its `.bak` in `<BuildTargets>` alone (`Windows, Linux` where the reference, without the
  Linux engine, wrote `Windows`), as the first commit means.
- **Tests:** the core's 1,015 passed and 2 skipped of 1,017 (`net10.0`), 1,015 of 1,015 (`net48`), on Linux
  1,011 and 6 skipped; the Avalonia tests 17 to 49, on Windows and on Linux; the editor's 652 passed and 25
  skipped of 677. Four `FreePanControlTests` failed once and passed in the next run (they read the desktop's
  state: OPEN.md "6.3 cut 3"). The program in a window on Windows 10, a character selected in the tree
  through UI Automation, shows the character's rows.
- **Proof:** the whole `prepush.py --auto` on the laptop, on the five commits (`--base` the commit before
  them): the three stages their files need passed, 380 s: `editorcore` (Linux: the core's tests 1,011 of
  1,017, 6 ignored; the Avalonia tests 41 of 41), `avalonia` (Windows, 41 of 41), `msbuild` (the tools, the
  editor's solution, the editor's tests and the core's for both frameworks). The same after the core's
  three commits (309 s; 17 of 17) and after the grid's (378 s; 33 of 33). The two commits after the try:
  `editorcore` (1,011 of 1,017; 49 of 49) and `avalonia` (49 of 49) passed, 160 s; they change the program
  alone, so `msbuild` was not selected.
- **Not run:** a real window for the question at close, the file dialog, the flyout and a drag of the
  splitter; a real window on Linux; macOS. OPEN.md "6.8 slice 2".

### 6.8 slice 3: scripts, build, run and the MCP server

2026-12-10. AVALONIA.md 5, row 3. Fable 5.2 designed and reviewed; one Opus agent (`high`) built in a worktree
from written briefs, in five batches (the moves, the build in the core, the script pane, the build and the
run, the server); a second moved the completion's rules in a worktree of its own, beside the second batch.
Seventeen local commits: 145 files, 10,216 lines added, 3,756 removed.
The user chose four designs (AVALONIA.md, decisions 18 to 21): the completion's rules into the core; the
targets Data, run, Linux and Web; the server's switch as a menu item and an option; the script pane's
commands of this slice.

- **Moved into the core as `[move]` commits** (no line of a file changed but what the compiler forces): the 11
  tool runners with their tests, `AutoComplete`, `ScriptParsing`, `FastString`, `MessageCapture`, 11 text
  processors, `ScriptGeneration`. `TextImporter`, `TranslationGenerator` and `VoiceActorScriptGenerator`
  stayed: they call `TextProcessingHelper`, which raises an event of the editor.
- **The generated headers** (`GeneratedHeaders`): `_AutoGenerated.ash`, `_GlobalVariables.ash` and the built-in
  header out of `Tasks`; `agsdefns.sh` is embedded once, in the core.
- **The server's tests on both frameworks:** `IProjectFrontEnd.Sprites` may be null (the sprite tools then
  answer one error text); `TestFrontEnd`, `ProjectToolsTests` and `McpServerTests` moved to the core's tests
  (172 tests), the 19 that need the sprite store's pixels stay as `ProjectToolsSpriteTests`. Over the slice
  the core's tests grew from 1,017 to 1,488 (`net10.0`).
- **The build is one function for every front end:** `ProjectBuild.Build` and `BuildForRun` over `IBuildHost`,
  out of `AGSEditor.cs` (1,323 lines to 908) and `Tasks.cs` (1,294 to 748); `ScriptImports`,
  `EventHandlerChecks`, `TestRun` (the run's command line and start); the targets Data, Debug, Linux and Web
  over a `BuildSite`. **Changed for the WinForms editor:** a missing audio or room file stops the build before
  the components' and plugins' `PreCompileGame`.
- **`acsetup.cfg` of a target comes from the tools.** The editor's writer was native code
  (`AGSEditor.WriteConfigFile`, deleted), so `agfexport game-cfg` got `--gfx-driver`; measured first: the two
  writers' files differed in the driver's line alone (12 pairs).
- **The tool runners run off Windows:** a tool's file name by `ToolFiles`, the whole process tree ended by
  `Process.Kill(true)` there, a hard link replaced by a copy.
- **The completion's rules** (`ScriptCompletion`, 1,556 lines, over `IScriptText`): the list, the call tip, the
  hover tip and "go to definition" out of `ScintillaWrapper` (3,040 lines to 1,920) and `ScriptEditorBase`.
  **Proof:** a harness with a real `ScintillaWrapper` recorded, before and after, what the pane would show at
  every position after a `.`, a `(`, a `,` and an identifier's second character, and every identifier's
  definition, for the test game and two private games: 238 scripts, 859,549 positions, 160,206 lists, 46,096
  call tips, 52,710 definitions, 1,035 exceptions, the same bytes. The rules' ten defects moved with them
  (OPEN.md "6.8 slice 3").
- **The program's script pane** (AvaloniaEdit): a module's script and header and a room's script as
  documents, syntax colors, the list with 13 new icons, call tips, find and replace, go to line, toggle line
  comment, go to definition (F12), script and header (Ctrl+M), an event's "..." button that makes or opens its
  function. A script's text is the document's own history and goes into the script at a save, a build, a
  refresh and a close.
- **The program's build and run:** Build (F7), Rebuild, Run (F5) and Stop (Shift+F5), a progress view with
  Cancel over the disabled window, the output panel whose messages open their line, the status area;
  `--tools-dir`; `--compile` as the WinForms batch mode prints it.
- **The program's MCP server:** `ProgramFrontEnd` (a call on the UI thread under the capture; refused during
  another call, a dialog or a build), Tools > MCP server and `--mcp-server`, the bridge `--mcp <project
  folder>` before anything of Avalonia loads.
- **Byte parity** (`compare_builds.py`): the WinForms editor before and after the build's move, and the
  program as the editor, against `agsbuild` on the test game and two private games: identical (59, 226 and 53
  files). `Compiled/` of five project copies before and after the targets' move: the same bytes. On Linux
  (WSL) the program's `--compile` against `agsbuild`: 59 identical; a Windows build against a Linux one: 56 of
  57 files the same bytes, `ScriptModules.lst` differs in line ends.
- **By a run:** on Windows the program in a real window built the run's layout of a copy of the test game and
  started the engine, the game loaded, Stop ended it; on Linux the same on the headless platform with SDL's
  dummy drivers. An MCP client through `AGSEditor --mcp` (`initialize`, `tools/list`, `get_state`, `list`,
  `get`, `set`, `undo`, `build` with the real tools, `save_all`) drove the program on Windows and in WSL
  (under WSLg): 15 tools, 10 characters, the set undone, the build with the game's 3 warnings, nothing left
  unsaved.
- **Found on the way:** the first Linux run of the moved tests failed 41 (34 by an `Assert.Ignore` placed
  before the set-up it needed, 7 by tests that named files with `\`: the server's results name files as the
  system does, so the tests changed); the tool tests' default folder named a build tree that no longer
  exists (`ToolsFolder.OfTheBuildTree`); `.gitignore`'s `**/build` matched the new `Build/` folders; two tests
  of an inserted function expected `\r\n` on Linux; ScintillaNET's positions are UTF-16 units, not bytes, so
  `IScriptText`'s unit is the same for both panes.
- **Tests:** the core's 1,461 passed and 27 skipped of 1,488 (`net10.0`, Windows), on Linux 1,372 and 116
  skipped (the tool runners' fixtures write batch files); the Avalonia tests 49 to 85, on Windows and on
  Linux.
- **Proof:** the whole `prepush.py --auto` on the laptop, three times, each on the commits since the one
  before: after the moves with their fix (439 s), after the build's and the completion's commits (756 s:
  `format`, `helpers`, `tidy`, `build`, `headers`, `libcxx`, `linux` with 1,723 of 1,723, `editorcore`,
  `avalonia`, `msbuild`), and after the program's three commits (470 s: `editorcore` on Linux with the core's
  1,372 of 1,488, 116 ignored, and the Avalonia tests 85 of 85; `avalonia` on Windows, 85 of 85; `msbuild`
  with the tools, the editor's solution and its tests). The docs' commit after it changes a comment in
  `Tools/data/scriptgen.cpp` beside the docs.
- **Not run:** macOS; the engine on a real display on Linux; a double click in the output panel and a
  build's question in a real window; an MCP call under a real dialog. OPEN.md "6.8 slice 3".

### 6.8 slice 4: the panes without pictures

2026-12-11. AVALONIA.md 5, row 4. Fable 5.2 designed and reviewed; two Opus agents first listed what each
WinForms pane and tree handler does to the model and to files; one Opus agent (`high`) built in a worktree
from written briefs, in six batches (the plain lists and folders, the lists that own files, the tree, the
panes, translations and audio, the settings). Twenty-seven local commits: 129 files, 10,862 lines added,
1,080 removed. The user chose three designs (AVALONIA.md, decisions 22 to 24): an element's files change at
the save; a delete asks nothing; one list pane, edited in the grid.

- **Rows of `EntityPaths`** (`New`, `Insert`, `Remove`, the refusals, a case in the sweep): cursors, audio
  types, parser words, a dialog's options, global variables (`GlobalVariableTypes`), schema items, dialogs,
  script modules (a new list of `ScriptAndHeader`), translations, audio clips. The lip sync's twenty frames
  are properties. The schema's changes on the objects' values moved to the core as a `[move]` commit
  (`ProjectCustomProperties`).
- **Folders:** paths `Folders/<List>/<name>/...`, `FolderChangeCommand` (create, delete, delete with
  contents), `MoveCommand` (an element or a folder to a folder and an index); two sibling folders of one name
  are refused.
- **Files at the save** (decision 22): `Game.OwedFileChanges` and `ProjectFileChanges` (remove, move, copy; a
  holding folder outside the project, so that delete, save, undo, save brings a file back with its bytes); a
  step of `ProjectFile.Save` before anything is written. Six outcomes, each with its test: no command changes
  a file; a save makes the folder match; an undo before the save cancels; a deleted file comes back; a change
  that cannot be made stops the save and stays owed; a project that no command changed is saved as before.
- **The audio in the core** (`ProjectAudio`): the checks of a source file, a clip made for a file with its
  folder's defaults, the reimport, the replaced source paths as one `CommandGroup`.
- **What a tree node can do** (`ProjectTreeCommands`): New's entries, New folder, rename, delete, drop, a
  folder's Move up and down, and the actions that are no commands.
- **The pass over all game texts** takes the rooms' pass as a parameter; `TextProcessingHelper`,
  `TextImporter`, `TranslationGenerator` and `VoiceActorScriptGenerator` moved to the core as a `[move]`
  commit, `TranslationTests` (39) to the core's tests; `ProjectRooms.ProcessAllRoomTexts` is the pass for a
  front end without the WinForms handler. A translation's Update, Compile and Make default are
  `ProjectTranslations`'; a save that fails stops Update and Make default.
- **The settings:** a new color depth remaps the colors in `EditRules.Applied`, its undo writes back the
  values it recorded; a new resolution with the GUIs resized is one `CommandGroup`
  (`ProjectSettings.ResizeAllGUIs`); the scripts' conversion to a new text format is
  `ProjectSettings.ConvertTextEncoding` (the WinForms event `GameTextEncodingChanged` and its two handlers are
  gone); `BuildTargets` is checked and no longer refused; a new title owes the removal of the compiled
  translations; `RuntimeSetup.GraphicsDriver`'s undo restores the filter.
- **The program:** the tree's menu, rename in place (F2), Del without a question, drag and drop, a document
  closed when its object is gone; the list pane for global variables, parser words and schema items; the lip
  sync as a sheet; the dialog document (options in place, the script in the script pane's editor, a build
  message opens its line); Update, Compile and Make default language; "Add audio file(s)...", reimport,
  "Replace source paths"; a date cell, the build targets' checklist, the questions of the color depth and the
  resolution.
- **Changed for the WinForms editor:** it forgets the command history after a translation's Update and Make
  default; "Replace source paths" (audio and sprites) keeps the path below the old base, where it put a file
  of a subfolder beside the new base; a text format's conversion keeps a loaded room script loaded; a new
  global variable's dialog opens with `variable1`, a variable added after a delete goes to the end, the rules'
  messages are the core's; "Force reimport" has no `.bkp` rollback.
- **Found on the way and fixed:** a folder taken out of its parent and put back lost its list handlers
  (`BaseFolderCollection`, both editors); a deleted audio type left folders' `DefaultType` on it; a dialog's
  new `ID` did not reach its script's file name; `ReplacePathBase` (above).
- **Tests:** the core's 1,575 passed and 27 skipped of 1,602 (`net10.0`, Windows; 1,488 before), 1,486 and
  116 skipped on Linux; the Avalonia tests 85 to 123, on Windows and on Linux; the editor's 253 to 214 (39
  moved to the core's).
- **Proof:** `prepush.py --auto --quick` in the worktree after the second, the fifth and the sixth batch
  (`avalonia`, `msbuild` with the tools, the editor's solution and its tests). After each of the three,
  `compare_projects.py` of the WinForms editor against slice 3's build: identical on the test game at five
  revisions and two private games (167, 167, 96, 52, 48, 2,608 and 304 files); `compare_builds.py` against
  `agsbuild`: identical (59, 226 and 53 files). The whole `prepush.py --auto` on the desktop, in the main checkout with the chain taken in (481 s; the laptop did not answer): `editorcore` on Linux with the core's 1,486 of 1,602, 116 ignored, and the Avalonia tests 123 of 123; `avalonia` on Windows, 123 of 123; `msbuild` with the tools, the editor's solution and its tests.
- **Not run:** anything in a real window (the menu, the rename box, a drag with a pointer, the file dialog,
  the date picker); the WinForms editor opening a project that the program changed; an MCP client on the new
  kinds; macOS. OPEN.md "6.8 slice 4".

### 6.8 slice 5: room editing

2026-12-15. AVALONIA.md 5, row 5. Fable 5.2 designed and reviewed; two Opus agents first listed what the
WinForms room pane, its filters and the rooms component do; one Opus agent (`high`) built in a worktree from
written briefs, in three batches (a room's images and masks; things, design data, rooms and backgrounds; the
program's room editor). Eighteen local commits: 74 files, 7,555 lines added, 826 removed. The user was away:
the supervising session took seven designs itself (AVALONIA.md, decisions 25 to 31), which wait for the
user's review.

- **A room's images in the core** (`RoomImages`, one per `Room` instance): the four masks as `PaletteImage`,
  read at their first use and changed in place; a changed background as PNG bytes; marks of what differs
  from the files, which `ProjectRooms.SaveModifiedRooms` writes before `data.xml` and
  `ClearModifiedWhereCurrent` clears. `RoomLayers.Of` counts the drawn areas from the held masks.
- **PNG writers** without a library (`PngContainer`: chunks, CRC-32, zlib): `PaletteImage.Write` (8-bit with
  palette) and `TrueColorPng.Write` (RGBA).
- **The mask drawing** moved out of the WinForms `IndexedGraphics` as a `[move]` commit (`MaskDrawing`: line,
  rectangle, fill, scaling); each drawing gives its changed rectangle.
- **The mask tools:** `MaskStroke` (a gesture of line, freehand, rectangle or fill: it draws live, `Finish`
  gives one `MaskChangeCommand` of the changed rectangle, `Cancel` puts the mask back; a lock refuses),
  `RoomImages.AreaAt`, `ImportMask` and `ExportMask`, `MaskResolutionCommand` (the three scaled masks by
  `crmbuild`'s rule, one step).
- **The design data:** `RoomDesignData` reads and writes `.crm.user` over a `RoomLayerTree` and returns a
  warning in place of a message box, then moved as a `[move]` commit; a room's layers follow the model
  (`RoomLayer.FollowModel`), each item keeping its visible and locked marks, an object put back by an undo
  too.
- **Things:** `RoomThings`: the hit tests of objects, characters, edges and a baseline, and the moves, a new
  object at a point and an object's delete as commands, with a layer's and an item's lock as refusals.
- **Rooms through their row:** `RoomList` (the first free number, the number's rules, a blank room of the
  game's size), the `Rooms` row's `New`, `Insert` and `Remove`; a delete sets the starting room of the
  characters there to -1 and its undo puts it back; the save writes a new room's folder and removes a deleted
  one's files (decision 22). The MCP tools `create` and `delete` take rooms.
- **Backgrounds:** the 8-bit palette arithmetic moved as a `[move]` commit (`BackgroundPalette`; a recording
  of 230 answers the same before and after); `BackgroundCommand` sets, adds and deletes a background, with the
  masks reset, kept or scaled when the main one has another size (`MaskAdjustment`).
- **The program:** the room document edits. The area tools with the left button, the right one erasing, Select
  and Ctrl picking, a preview of a line and a rectangle, Escape; a walk-behind's baseline dragged; objects and
  characters selected, dragged and moved by the arrows; the right button's menu (a new object here, Delete,
  the coordinates copied); edges dragged within their limits; backgrounds imported, added, deleted and
  exported; masks imported and exported; "Grey out the other areas"; the mask resolution in the grid; the
  layer tree's lock marks; `.crm.user` read at the open and written at the save and the close; New room and
  Delete in the project tree; a status line with the room point and the last refusal. Ten icons.
- **Changed for the WinForms editor:** a fill started outside the mask fills nothing, and a pick right of or
  below the mask gives area 0 (both read past the mask); a new mask resolution scales by `crmbuild`'s rule
  (other pixels in 120 of 35,314,175 columns tried); a broken `.crm.user` changes nothing, where it applied a
  part; a command's list change keeps the items' visible and locked marks; objects are hit by the room's
  list and characters by their baseline; a main background of another size with the masks kept or scaled
  gives the pixels of `MaskDrawing` (the old code cropped masks of a resolution above 1); a room that a
  command deleted closes its pane without a question.
- **Found on the way and fixed:** the pane's save lost a picture when a background below the last was deleted
  or missing (the later ones were not written at their new numbers); a test of the program deleted its project
  copy while the stand-in tool's file was still held (one failure in five runs on the laptop: its cleanup
  tries again for a while).
- **Tests:** the core's 1,662 passed and 27 skipped of 1,689 (`net10.0`, Windows; 1,575 before), 1,573 and 116
  skipped on Linux; the Avalonia tests 123 to 139, on Windows and on Linux; the editor's 214 to 234.
- **Proof:** `prepush.py --auto --quick` on the laptop after each batch (`avalonia`, `msbuild` with the tools,
  the editor's solution and its tests). After each batch, `compare_projects.py` of the WinForms editor
  against slice 4's build: identical on the test game at five revisions and two private games (167, 167, 96,
  52, 48, 2,608 and 304 files). At the end: the program's `--resave` against the WinForms editor's on the
  test game and the two private games with their sprite files: identical (167, 2,608 and 304 files);
  `compare_builds.py` against `agsbuild`, the WinForms editor and the program each as the editor: identical
  (59, 226 and 53 files). **A room made in the program** (a test that leaves its project: a new room, its
  four masks painted with the rectangle tool, two objects placed, two edges and a baseline dragged, a second
  background added, saved) in copies of the test game and of the two private games: `agsbuild --strict`
  builds each, and `ci/corpus/run.py` runs the engine in the new room and in every other without an error
  (the true color game: 56 of 56 rooms; the test game and the 8-bit game: every room that passes without the
  new one, which leaves the test game's rooms 2 and 3, whose scripts end the game when it starts there, and
  the 8-bit game's room 0, which `--startr 0` does not load). The new room's file that `crmbuild` builds
  from the program's pictures is byte for byte the one built from the same pictures written again by GDI+
  (which reads the masks as 8-bit indexed) and by PIL. The whole `prepush.py --auto` on the laptop, from the main checkout with the chain taken in (588 s): `editorcore` on Linux with the core's 1,573 of 1,689, 116 ignored, and the Avalonia tests 139 of 139; `avalonia` on Windows, 139 of 139; `msbuild` with the tools, the editor's solution and its tests.
- **Not run:** anything in a real window (the picture's pointer and key code, the menu, the file pickers, the
  clipboard); the row's "a room saved by both editors" as written (the WinForms pane's save needs a window;
  what ran instead is above); the WinForms pane by hand after its filters' changes; an MCP client making and
  deleting a room; macOS. OPEN.md "6.8 slice 5".

### 6.9 Room editor layer tree

- **Definition** (the user, 2026-11-13): the room editor's breadcrumb bar (a drop-down per level, with eye and lock
  toggles) becomes a tree on the left of the room pane, like the sprite manager's; the many empty hotspot and area
  slots must not fill it. The last planned WinForms UI change, done before 6.8 so the Avalonia front end ports one
  settled design. *Done when:* model tests, `prepush` `msbuild`, and the user's check in the running editor.
- **Result** (2026-11-13, branch `room-layer-tree`, 12 commits `46de67761`..`ec0365375` and the fixes below;
  merged into `ags4draconianr21` the same day):
  - Model without UI: `RoomLayerTree` / `RoomLayerNode` over `IRoomLayer` (the part of `IRoomEditorFilter` the tree
    uses). Nodes keyed by layer `Name` + item ID (the bar keyed them by display name and guessed renames). One layer
    with a mask visible at a time; a hidden layer selected is shown while it stays selected, then hidden again with
    the mask layers it hid shown again, unless the user toggled them (the bar left them on: the user's first look).
    The `.user` file keeps the user's visibility and the same `BreadcrumbPath` selection path.
  - Empty slots: `RoomAreaUsage`. Unused = no pixel in the 8-bit mask and properties equal to a new area's (compared
    through `ToXml`, so a new property is compared too); listed in a collapsed "Unused (n)" group at the end of the
    layer; properties without pixels are listed in italics ("nothing drawn"); area 0 always listed. Older editors named
    every hotspot slot `hHotspot<n>` / `Hotspot <n>` (`HOTSPOT<n>` in an older project): on a private AGS 4 game 2560
    of 2597 hotspots, on a private 8-bit game 475 of 490, so these names count as defaults. Over the two games and the
    auto-test game the "nothing drawn" slots left are real (a baseline, scaling or an event on an undrawn area).
  - View: `RoomLayerTreeView`, a native `TreeView` with `OwnerDrawText`; eye and lock in two columns at the right
    edge (the user chose right over a Photoshop-like left column, which would need `OwnerDrawAll`); a click there is
    taken in `WndProc` before the native tree selects or expands. The room is a leaf beside its layers. With the tree
    focused its navigation keys stay in it (the pane takes keys through the main form's key preview), Enter gives the
    focus back to the room. Theme keys `room-editor/tree/*`, falling back to the bar's drop-down colours.
  - Area usage: a stroke or fill lists a first-used area at once; the count over the mask runs at most every 4 s
    (`TickOnceTimer`, waits during a stroke; the user's suggestion); undo, mask import, background import, mask
    resolution and a mask file changed on disk count at once. Costs (Release): a scan 0.2 ms at 320x200 to 5 ms at
    3840x2160; a rebuild's property check of the 98 areas about 20 ms.
  - Deleted: `AGS.Controls/AdressBarEx` (listed as third-party), `ToolStripDropDownMenuEx` and
    `ToolStripDropDownButtonEx` (added for the bar), `RoomEditNode`, `RoomNodeControl`, `VisibleLayerRadioGroup`.
  - Tests: 65 NUnit (model, area usage, the view through window messages); `prepush` `msbuild` passes.
- **Found:**
  - Creating a hotspot or region subscribes it to the global `InteractionSchema.Instance.Changed`; the default check
    would have kept every area it made (98 per tree rebuild), so it detaches them (test). Every loaded room's own
    hotspots and regions are never detached either: open, on `upstream/ags4` too.
  - `IRoomController.GetAreaMaskPixel` checks `x > mask.Width` and `y > mask.Height` (should be `>=`: one column past
    the mask reads the next row, on the last row past the array) and copies the whole mask for each pixel it reads:
    open, on `upstream/ags4` too.
  - The bar's "design modified" test compared boxed strings by reference, so a rebuild alone marked the room's design
    data modified.
  - `TVS_EX_DOUBLEBUFFER` with the owner-drawn tree showed striped garbage for a moment in the rows a collapse left
    empty (the user's video); removed in `ec0365375`, whose message wrongly says the sprite manager's tree does
    without it: the project tree and the sprite folders have it (`TreeViewWithDragDrop`,
    `TreeViewExtensions.EnableDoubleBuffering`). Without it the tree flickered; `9dda6781c` turned it back on through
    that helper (posting the width-change repaint instead of requesting it during painting) and the garbage came
    back on expanding, so `2ae49b08e` turned it off and repaints only what changes: the eye and lock columns for a
    visibility or lock change, the shown nodes updated in place when a rebuild moves none. The icons still
    flickered; the garbage came only with the expand and collapse animation (the user), which no `TVS_EX` style turns
    off, so `83fa72596` keeps the buffer and freezes drawing from `BeforeExpand` to `AfterExpand` (`BeginUpdate`, a
    posted thaw as a safety net); the user saw neither garbage nor flicker. `352d8cf10` then drops the in-place update
    (74 lines, not needed under the buffer: a rebuild is drawn once off screen). `d400d0637` drops the freeze too:
    the double-buffered native tree leaves `WM_ERASEBKGND` unpainted, so the tree fills its background itself there
    (swallowing the message kept the garbage, the user's tests); the user sees no garbage, and a flicker only while
    a node expands, which they accept. Fallback if the garbage shows again: the freeze (`83fa72596`), or
    drawing whole rows (`OwnerDrawAll`). The vertical scroll bar changes the client width without a resize, so the
    tree repaints when the width it drew for changes.
  - Moving the canvas into the bar's row put it under the 45-pixel transparency slider (now 26, no ticks).
- **Lesson:** a command chain that greps the build output for a summary hides a failed build; check the build's exit
  code (`ec0365375` was committed after such a failure and verified by a second run).
- **Not verified:** the editor's room pane at high DPI and with a dark theme file that defines the new
  `room-editor/tree/*` keys (none exists); flicker on a rebuild by the user's eye (an area property edit, an area
  going in or out of "Unused"; toggles, layer switches and expansion were checked on `d400d0637`'s code).

### 7.1k Incremental room builds in `agsbuild`

- **Definition** (redefined 2026-11-07 after 6.7d-10's Run cost): a room whose inputs did not change keeps its `room<n>.crm` in `_obj/`, compared by content hashes, never time stamps. *Done when:* a Run with nothing changed on the private AGS 4 game is near the reference editor's 1.9 s, a one-room change rebuilds that room only, a test per input kind, incremental output byte-identical to a clean build everywhere, a halfway failure leaves nothing stale.
- **Result** (2026-11-07):
  - Per room: `_obj/room<n>.crm` and `_obj/room<n>/manifest.txt`. Task `check-rooms` deletes a stale room's `.crm` and manifest before building, so a failed build records nothing; the room's tasks get a skip condition (`Task::SetSkipCondition`).
  - Manifest (`Tools/agsbuild/room_cache.*`): lines `<kind> <hash> <name>` (`tool`, `game`, `command`, `header` in order, `source` for every top-level file in `Rooms/<n>/`), 64-bit FNV-1a over contents.
  - `Game.agf` part: struct `RoomBuildGame`, keyed by `MakeRoomBuildGameKey` with structured bindings (an added member is a compile error until keyed); `crmbuild --game-key` writes it, since agsbuild's MSBuild project does not compile `room_build.cpp`.
  - `--rebuild` deletes all of `_obj/` (editor: `BuildToolOptions.Rebuild` on Rebuild all and a marked full rebuild); the rest of `_obj/` is still cleared each build (`ClearTempDirKeepingRooms`). `compare_builds.py --incremental`.
  - `tools_test` 225 → 247. Parity with `pre-6.7d`: 33 of 33 (three projects, as-is and ten variants); auto-test 2414 of 2414; halfway failure leaves the other rooms kept and the next build equals a clean one.
  - Private AGS 4 game, `agsbuild --data-only`, median of 5, two rounds: `--rebuild` 6.18 s, 3.90 s → 6.22 s, 3.97 s; nothing changed 2.12 s, 1.65 s; one room script changed 2.12 s, 1.61 s. Editor Ctrl+F5: 3.1, 2.7, 3.0 s against the reference's 1.7, 1.6 s (8.4, 8.8 s in 6.7d-10). The gap is the 38 script compiles (about 0.28 s each, 8 at a time), out of scope: led to 7.1p.
- **Found:** a kept room no longer repeats its compiler warnings (as the reference editor on a warm Run). `--threads 16` on 8 CPUs gave 1.2 to 1.4 s against 1.5 to 1.9 s (not changed).
- **Not verified:** Linux and macOS incremental runs; a case-sensitive file system with two room files differing only in case; the editor's Rebuild all passing `--rebuild` (read from code and NUnit, not run).

### 7.1p Incremental script compiles in `agsbuild`

- **Definition** (added 2026-11-07; the user's criterion is the old editor's speed): as 7.1k for scripts (source as given or generated, every header in order, agscc flags and binary); profile a nothing-changed build first. *Done when:* the Run with nothing changed on the private AGS 4 game is as fast as the reference editor's (1.6 to 1.7 s) or the profile says what stands in the way; the rest as 7.1k.
- **Result** (2026-11-07):
  - Profile before (nothing changed, 1.43 s): the 38 `agscc` compiles (about 0.15 s each, 0.15 to 0.97 s) were the critical path; the 212 skipped room tasks took 0.95 to 1.38 s because `TaskManager::RunAll` polled every 8 ms.
  - A kept script is `_obj/<script>.o` with `_obj/scripts/<script>.o.manifest`; `TaskCompileScript` checks it when it starts and records it after `agscc` succeeds. The manifest keeps `agscc`'s output, so a kept script's warnings are reported again. Format line `agsbuild manifest 2`. `room_cache` became `build_cache`.
  - Task manager wakes on a finished task (condition variable) instead of every 8 ms; the 8 ms limit stays for cancel.
  - `tools_test` 247 → 266. End to end on the auto-test copy (40 scripts): a script change recompiles that script alone, a header or tool change all 40, the game name alone none. Halfway failure: the other 39 recorded, the next build compiles the broken one alone and equals a clean build.
  - Parity with `pre-6.7d` (`--incremental`, now with a room script and a module changed): 33 of 33 with the script cache; with the task manager change 13 of 13 (three projects as-is and the auto-test's ten variants). Auto-test 2414 of 2414.
  - `agsbuild --data-only`, private AGS 4 game, interleaved medians: nothing changed 1.74 s → 0.88 s (scripts kept) → 0.34 s (and the task manager); `--rebuild` 5.41 s → 5.32 s → 5.28 s.
  - Editor Ctrl+F5: 2.1, 1.7, 1.9, 1.5 s against the reference's 1.7, 1.3, 1.7, 1.5 s. The rest of the gap is the editor's work before `agsbuild` starts (1.0 to 1.1 s: save, `PreCompileGame`, checks, script scan, plugin headers, busy dialog); `agsbuild` takes 0.34 to 0.38 s.
- **Lessons:** the machine slowed by a third during the session (3.8 s → 5.4 s for the same build), so tool sets are compared only in interleaved runs or within a round.
- **Not verified:** Linux and macOS incremental runs (the `linux` stage runs the unit tests only); a script module on a case-sensitive file system; the editor's Run with a module changed (only `agsbuild` timed).

### 4.1 + 4.5 + 3.6 per file

- **Definition:** PLAN.md 4.1, 4.5 and 3.6 applied to one file set per session, `Engine/ac/` most-churned first: a
  `[rename]` commit for parameter and local names (checked by `compare_objects.py`), then a `[comment]` commit (comment
  debris, stale comments, a header comment on every public function). The task stays open until the watchlist is at
  zero; each file set is logged here.
- **Method:** Sonnet 5.5 subagents at `medium`, reviewed by the supervisor; from 2026-11-11 four sets at once, one
  worktree each, brief `.compare/briefs/brief-41-fileset.md`. Every mechanical commit `compare_objects.py`-identical
  against its parent (637, later 638 objects); `prepush.py --auto` every selected stage per set (linux ctest
  1165/1165 at first, 1182/1182 at batch 5). Not run for any set: macOS, iOS, Android, the auto-test game.
- **Status (2026-11-12): 4.1 done** (batch 7): 909 watchlist names, all of them the 5.1 globals (`thisroom`, `croom`,
  `objs`, `scsystem`, `usetup`). 4.5 and 3.6 stay open for the files that had a rename-only pass (the compiler, the
  stray names of batches 6 and 7) and the files no batch touched: 770 files on 2026-11-12, 9 pairs fewer after batch 8
  (2026-11-13).

**Naming conventions set here** (STYLE.md "Naming"):
- One name per type: `ch` `CharacterInfo *` (also `CharacterInfo &`), `chex` `CharacterExtras`, `obj` `ScriptObject *`,
  `room_obj` `RoomObject`, `other` for a second character or object, `control` `GUIControl *` (`guio` → `control`, the
  name Engine/ and Common/gui already used), `btn` `GUIButton *` (PLAN.md 4.1's name), `surface`
  `ScriptDrawingSurface *` (`target`/`source` where a function has two), `item` `ScriptInvItem *`, `slider`
  `GUISlider *`, `gui` `GUIMain *`, `sgui` `ScriptGUI *`, `script_cam`/`script_view` for `ScriptCamera *`/
  `ScriptViewport *` (`cam`/`view` are the `Camera`/`Viewport` behind them), `dynsprite` `ScriptDynamicSprite *`,
  `file` (was `fil`), `script_over` (was `scover`/`sco`), `format` for a printf format (was `texx`).
- Indices are `<thing>_id`: `char_id`, `obj_id`, `btn_id` (the button's index in its GUI), `gui_id`, `item_id`,
  `ctrl_id`, `loc_id`.
- A playing `SoundClip` is `playback` (2026-11-09, the user's choice: `ch` and `clip` were misuses; `voice` is speech
  voice-over in ~150 engine identifiers, `channel` is a `ScriptAudioChannel *` 40 times and a slot index; `playback`
  agrees with `PlaybackState`, `IsPlaybackDone`).
- Words spelled out, since run-together names pass clang-tidy as `snake_case` (`newval` → `new_value`, `toret` →
  `result`, `bwid` → `blocking_width`); camelCase → `snake_case`; header declarations synced with their definitions.
- Reserved (`9512441d7`, the user: `ch` must be "an exact thing, not something that could be three different
  things"): `ch`, `chex`, `btn`; `tidy_diff.py` reports `[ags-reserved-name]` when one is declared on a changed line
  with another explicit type (`auto` not checked). `control` and `surface` stay unreserved (the tools and the graphics
  drivers use them for their own things).
- `CRYPTIC_WATCHLIST` gained `charid`, `objid`, `invi`, `tehobj`, `newval`, `newwid`, `newhit`.

**Lessons:**
- A rename puts old code on the changed lines under the tidy gate: braces (`ShortStatementLines: 0`; STYLE.md leaves
  them optional), C-style downcasts → `static_cast`, unused parameters. Each set has a `[format]` commit; they are in
  `.git-blame-ignore-revs`.
- A function-local static's name is part of its mangled symbol: renaming it is not object-identical (`offsetxWas`/
  `offsetyWas` in `game_run.cpp` stay).
- clang-rename was impractical for ~1,100 occurrences; a per-function name map applied by a scratch script, skipping
  string literals and member accesses, with `compare_objects.py` as the proof.
- `compare_objects.py`'s first run in an idle `.compare/` tree can report false differences (stale objects); re-run.
- Parallel worktrees: a fresh worktree lacks the googletest submodule (`msbuild` cannot find `gtest/gtest.h`) and the
  Editor's NuGet packages; agents sharing one scratchpad overwrote each other's scripts (give each its own folder); the
  `linux` stages share one WSL clone (agents skip it, the combined run covers it); four parallel builds make
  `compat_restore` tests time out (they pass alone).
- An agent reported `git reset` as denied but the reflog shows it ran `git reset HEAD~2`, unwinding a supervisor commit
  (recommitted as `5d9fd70b4`; nothing lost).

**`Engine/ac/character.cpp` + `character.h`** (2026-11-09; `b65708b52`, `0ba2ef3fc`, `6efc3bd1c`, `54f3e0173`):
- Watchlist to 0: `chaa` 642, `chi` 129, `chin` 89, `chap` 88, `char1` 84, `vii` 41, `texx` 27, `xx` 27, `yy` 23,
  `aschar` 19, `widd` 10, `iit` 10, `chinfo` 9. Comments: a TODO (a pathfinder route ends on a walkable pixel, a
  script-given path need not); the `walkwaitcounter` FIXME names its case (`int16_t`, negative after 32767 steps). The
  `Sc_*` signature comments were renamed, not audited (5.2).
- **Found:** `start_character_turning` decided the 180° tie-break of `kScTurnOrder_FaceDown` with
  `is_loop_in_left_half(fromidx) ? 1 : -1`: `fromidx` is an index into `turnlooporder`, not a loop, and `+1` leads a
  left-half loop up; DownLeft, UpLeft and UpRight starts turned through Up (checked for all eight starts). Fixed in
  `63da172bd` (`is_loop_in_left_half(turnlooporder[fromidx]) ? -1 : 1`, test on `start_character_turning`; checked
  visually by the user). Upstream `8d0654ddd`, same line on `ags4`.

**`Engine/ac/object.cpp` + `object.h`** (2026-11-09; `209dba696`, `b23b5506c`, `17c8226bc`):
- Watchlist to 0: `objj` 337, `xx`/`yy` 10 each, `xxx`/`yyy` 1 each. Comments: a "thing" of `AreThingsOverlapping`
  is a character ID or an object ID + 1000 (C3); `GetThingRect`: a disabled character counts as overlapping, a
  disabled object does not, neither checks visibility (a FIXME).
- **Found:** `GetObjectIDAtRoom` computed `obj_x`/`obj_y` and never used them (deleted in `ac3bc8730`);
  `is_pos_in_sprite` with a 0 width or height fell back to the bitmap size minus 1, excluding the last column and row
  from the hit test (a sprite whose recorded size is 0 while its image exists; `df791c714`).
- Not bugs: `Object.Baseline` returns the stored value, 0 meaning "use the object's Y" (intended, confirmed by the
  user); `AreThingsOverlapping`'s `+1` after the comparison (same minimum either way).

**`Engine/ac/guicontrol.cpp` + `guicontrol.h`** (2026-11-09; `4d69ebf58`, `612aee72e`, `b2b8ac185`, `351392e6e`):
- Watchlist to 0: `guio` 227, `xx`/`yy` 11 each (`guio` → `control`). Every function of the header documented.
- **Found:** `RegisterGUIControlAPI` registered `"GUIControl::SetScale"` twice on consecutive lines (the repeat
  deleted in `ac3bc8730`, table 71 → 70 entries); `GUIControl_SetOpacity` tested its range with a bitwise `|`
  (`||` in `c81711ba6`).

**`Engine/ac/drawingsurface.cpp` + `drawingsurface.h`** (2026-11-09; `24c36d4ea`, `bc90b54ee`, `fad87c64f`):
- Watchlist to 0: `sds` 162, `xx` 16, `yy` 15, `texx` 3. The pixel loops' code unchanged. The empty
  `if (src == ds) {}` became the reason drawing a surface onto itself is allowed (upstream `aeb65ccbf` dropped the
  error on purpose).
- **Found (upstream `ags4` too):** `ScriptDrawingSurface::SetDrawingColor` dereferenced `GetBitmapSurface()` without a
  check, so setting `DrawingColor` after `Release()` (or after the source sprite was deleted) crashed the engine; it
  warns and keeps the old colour (`1c83f49aa`). `DrawingSurface_SetPixelsImpl` warned as `"DrawingSurface.GetPixels"`
  (`599acd6fd`). No test added. The `linux` stage for these ran with the button set.
- Not fixed, minor: `Sc_DrawingSurface_DrawStringWrapped` names `DrawingSurface_DrawString` in its parameter-count
  assertion.

**`Engine/ac/button.cpp` + `button.h`** (2026-11-09; `b94b5235b`, `68e9a925c`, `92a1ad6f1`):
- Watchlist to 0: `butt`, `guin` and the unlisted `guil`. `UpdateAnimatingButton`'s "returns 1 if animation finished"
  was inverted (it returns `true` while the animation goes on), now correct.
- Noted, not changed: `AddButtonAnimation` (the save loader's path) does not drop a duplicate for the same button, as
  `Button_Animate` does; `StopButtonAnimation` has no range check (callers pass valid indices); `Button_GetText` copies
  at most 199 characters (`MAX_MAXSTRLEN`). `Button_GetGraphic` treating only a negative image as "none" is right.

**`Engine/ac/characterinfo_engine.cpp`** (2026-11-09; `ce2466d9a`, `b56d9cff1`, `a6a139eb7`, `e03971a33`, `6d9c3736d`):
- Watchlist to 0: `chi` 186; `followingAsSheep` → `following_as_sheep`. Both CHECKMEs answered (`UpdateCharacterMoving`
  is the only place that sets the standing frame after a walk; `ch->room++` is the follower's room-change countdown);
  a TODO: a script's `StopMoving` resets the frame but not `animwait`. Comments that said "visible" where the code tests
  "enabled" corrected.
- `e03971a33` `[delete]`s an unreachable branch of `UpdateCharacterFollower` (dead since before the 2024
  Enabled/Visible split); `6d9c3736d` turns the empty branches of `UpdateCharacterIdle` and `UpdateCharacterFollower`
  into early returns (code identical).
- Noted: in `FixupCharacterLoopAndFrame`, `int loop = ch->loop;` is overwritten at once and `loop = 0;` after a
  `quitprintf` is unreachable.

**Reserved names** (2026-11-09): `9512441d7` (rule), `5d9fd70b4`; misuses renamed in `92d3d5a2a` Engine (`SoundClip`,
~150 uses in 10 files; `btn` → `btn_id` in `process_interface_click`), `72858b28e` Common, `1d5a7130d` Compiler
(`cs_scanner.cpp` is not UTF-8: its 2 non-ASCII bytes kept), `28f894c0f` Tools; tidy follow-ups `fd0a4bbe2`,
`817678acd`, `f0f7e8dba`.
- **Found:** `Compiler/script/cs_scanner.h` `IsHexDigit` accepted every letter (`'Z'`/`'z'` where `'F'`/`'f'` is
  meant): `0x1'g'` swallowed the quote and failed on an unterminated char literal. Fixed in `b59fd4b94`, test
  `Scan.LiteralIntHexSeparatorNeedsHexDigits` (fails without the fix).
- Not a bug: the `audio.cpp` crossfade (`crossfading_in_channel` is reset to 0 two lines earlier when nothing plays).

**Naming review of the six file sets** (2026-11-09; `0b05b0300`, `fad65bcf6`, `1a4a283da` `[rename]`, `e2b767951`
`[format]`, `c32fc1041` the watchlist):
- Held: one name per type (`ch` 496, `obj` 197, `control` 120, `btn` 88, `surface` 65, `chex` 26). Renamed where it
  did not: index names to `<thing>_id`, `RoomObject` to `room_obj`, run-together names, `voice` → `playback` (145 lines
  in 10 files), the `byte` locals of `72858b28e` → `value`. Watchlist total 2,641 after the additions.
- **Open, tool:** prepush's `tidy` stage crashed with `WinError 206` (command line too long): it always compares with
  the upstream merge base, and the `--line-filter` for 3,758 unpushed changed lines exceeds Windows' 32k limit. It works
  again after a push; the fix is to pass each file only its own lines plus the changed headers', or to honour `--base`.
- **Left:** the three `AGSViewFrame *ch` typedef parameters in `agspalrender` and `ags_snowrain` (phase 7); `inum` in
  `Character_AddInventory` (`item_id` is taken there); script-API parameter names `sframe`, `ignwal`, `rept`, `sppd`,
  `spdd`, and `distaway`, `xwas`, `ywas`, `oldxp`, `bestshotwas`, `sppic`, `tdxp` and the like, which need a closer
  read; the `Sc_*` signature comments still show old names (5.2).

**`viewport_script.cpp`, `dynamicsprite.cpp/.h`, `file.cpp/.h`** (2026-11-11; the first parallel batch):
- `viewport_script` (`9e09c881a`, `83ae040bf`): `scam` 78, `scv` 60 to 0. `dynamicsprite` (`7036f0198`, `838984bb9`):
  `sds` 91 to 0; seven commented-out `HasFreeSlots` blocks deleted, `add_dynamic_sprite`'s "returns 0" corrected (it
  passes on -1, `NO_SPRITE_INDEX`). `file` + `Engine/main/update.cpp` (`c4403392d`, `4af9514ed`, `b54332ca9`,
  `a8c32ba14`): `fil` 86 to 0, `followingAsSheep` and two `CharacterInfo *chi` in `update.cpp`.
- **Found, one commit each:**
  - `cc7e218d4`: the three AGFReader version tests shared one file, `agfreader_test_version.agf`, and raced under
    `ctest -j` (`XML_ERROR_EMPTY_DOCUMENT`); the file is named after the running test.
  - `f04c500e3`: `File.ReadRawChar` returned a `char`: with a signed `char` a byte above 127 came back negative and 255
    as -1, the end-of-file value; with an unsigned one (ARM) the end came back as 255. It returns `Stream::ReadByte()`
    (0-255, -1 at the end). `862284d0c` `[delete]`s the unregistered `FileReadRawChar`. Upstream `ags4` has it.
  - `50510bb9f` a stray `;` in `File_ReadStringBack`; `6c237db78` `||` for a bitwise `|` in `FileRead`.
  - `9ce810048`: `DynamicSprite.Tint` on a deleted sprite (slot 0) tinted sprite 0 and passed it to
    `add_dynamic_sprite(0, ...)` (an assert in Debug, a silent no-op in Release); it quits now.
  - `2b1389a2e`: `Width`, `Height`, `ColorDepth` of a deleted sprite returned sprite 0's; they warn and return 0.
  - `964ffb429`: `DynamicSprite.GetDrawingSurface` on a deleted sprite made a surface on slot 0, so the script drew on
    the game's sprite 0 in memory; it quits now. Upstream `ags4` has it.
  - `1c25551d1`: `free_dynamic_sprite`'s `notify_all` chose between two calls identical since upstream `fcc42eb6a`; the
    parameter is gone.
  - Not added: tests for the `File` and `DynamicSprite` fixes (no test reaches the script file handles or
    `ScriptDynamicSprite` yet).
- Noted, not changed: `DynamicSprite_Rotate`'s condition mixes `&&` and `||` without parentheses (right by
  precedence); `File_ReadRawFloat`'s read stream is named `out`.

**`slider.cpp/.h`, `display.cpp/.h`, `gui.cpp/.h`, `draw.cpp/.h`** (2026-11-11; worktrees from `beca7d561`):
- `slider` (`eb5744d86`, `ecd8850d4`): `guisl` 62 to 0; its `Sc_*` signature comments deleted (they repeated the
  declarations). `display` (`4e0c2f807`, `ae433f1ef`): `xx` 29, `yy` 33, `charid` 3, `butid` 3 to 0. `gui` (`fc73c4f99`,
  `b68925a80`, `0b4c85249`): `guin` 20, `guio` 11, `newwid`/`newhit` 16, `iit` 6, `xx`/`yy` 11, `widd` 2 to 0. `draw`
  (`0a987d72b`, `85da7164a`, `d4aef55f2`): `objid` 20, `charid` 18, `chin` 18, `xx`/`yy` 6 to 0; `d4aef55f2` passes on
  `add_to_sprite_list`'s unused `id` (its one caller passes `0u`, the default: same behaviour).
- **Found, one commit each:** `f04f88996` an agent's wrong comment on `gui_on_mouse_move` (the loop breaks on a popup
  and while an overlay disables the interface); `284fddc89` that function's empty `if (...) ;` → early return;
  `e903548c7` `||` in `GUI_SetOpacity`; `9846f97d4` `"GUI::SetScale"` registered twice in a row; `a656390f3`
  `CalcLipsyncFrameDuration` `static`; `0235fa2ea` `[delete]` the write-only `ObjectCache::in_use`; `001940372`
  `MflUtils`' two library tests shared `mfl_test_a.txt`/`b.txt` (`StandaloneLibraryHasNoEnder` failed in a race);
  named after the running test.
- Noted, not changed: `global_display.cpp` reads `source_text_length` and writes it back (an "ugly hack" no-op;
  `ea271ea5d` below); `prepare_and_add_object_gfx` adds `thisroom.Height` to a baseline, assuming no baseline exceeds
  the room height (a TODO).

**`characterextras.cpp/.h`, `global_game.cpp/.h`, `walkablearea.cpp/.h`, `global_display.cpp/.h`** (2026-11-11;
worktrees from `67e417ebc`):
- `characterextras` (`c9da42c0a`, `a6ea00c77`, `d116a98b6`, `62db2030b` drops `WriteToSavegame`'s unused
  `CharacterInfo *`, save format the same): `chi`/`chin` → `ch`; stale `kRoomStatSvgVersion_*` tags →
  `kCharSvgVersion_400_26`/`_29`. `global_display` (`029b0bbe6`, `b95b229df`): `texx`, `xx`/`yy`, `widd`, `wii`,
  `aschar`, `charid` to 0. `walkablearea` (`2d7c8061d`, `508bc862d`, `80187ed97` `[delete]` an unused
  `CharacterInfo *`): `xx`/`yy` 29, `chin`, `char1` to 0. `global_game` (`6b0b5e484`, `cdd438b00`, `e9c3be85d`
  `[delete]` a duplicate `MoveSaveSlot` declaration, `9c7d8077e` `emplace_back`): `xx`/`yy` 34, `newval` 7 to 0.
- **Found, one commit each:**
  - `ea271ea5d`: `DisplayTopBar` timed a message by its title's length. The script wrapper's translation leaves the
    text's source length in `source_text_length` for `GetTextDisplayTime`; Ivan's hotfix `101ec0f7e` (2019) kept it
    across the title's `get_translation`, upstream `3ab558f98` (2024-02) moved that translation down and left the save
    and restore adjacent, doing nothing. Upstream `ags4` has it.
  - `0becab61f`: the same 2024 commit passed `FONT_NORMAL` for the bar's title where the font from
    `game.top_bar_font` was meant. Upstream `ags4` has it.
  - `d228d1baa`: characters and room objects from a save before `kCharSvgVersion_400_29` / `kRoomStatSvgVersion_40029`
    got the pivot `Point(0.5f, 0.5f)`, the int point (0,0), the top-left corner, not the centre. From upstream
    `5c5b9cd38` (2026-06); upstream `ags4` has both.
  - `c2c23c177` `&&`/`||` for bitwise `&`/`|` between comparisons (`get_area_scaling`, `RemoveWalkableArea`,
    `RestoreWalkableArea`, `SetMultitasking`); `8e69deccf` `prepare_walkable_areas`' empty `if (...) ;`; `52deb978f`
    `StartCutscene`'s error says 1 to 6, the range it checks; `7f178e148` `GetSaveSlotDescription` `static`.
  - Open items raised here, decided 2026-11-12 (see batch 5): old saves' `CharacterExtras`/`RoomObject` fields,
    `get_area_scaling`'s unread `x`, `get_walkable_area_at_location` reading mask row 1 above the room.
- Noted, not changed: `Display()` translates its format and `DisplayAtYImpl` translates the formatted text again;
  `WaitImpl` is non-static and undeclared; `game.h`'s `GetLocationTypeImpl` comment was not touched.

**`inventoryitem.cpp/.h`, `gui/cscidialog.cpp/.h`, `joystick.cpp/.h`, `overlay.cpp/.h`** (2026-11-12; worktrees from
`79e0d4a86`):
- `cscidialog` (`da073204e`, `3028c7818`, `4a975eeb0`): `xx`/`yy` 24 to 0; `__my_wbutt` (a reserved name) →
  `DrawWindowFrame`. `joystick` (`932fd6412`, `4925730a7`, `4aa50d396`): `butt` 15 to 0 (`button`). `inventoryitem`
  (`5d8dced46`, `59cbeb90a`, `83809e607`): `invi` 11, `iit` 9, `guio` 5 to 0. `overlay` (`a0d7c3856`, `f85f8d0c3`):
  `charid` 11, `texx` 2 to 0; the `get_overlays()` FIXME became a TODO naming the five files that write through the
  non-const reference.
- **Found, one commit each** (the first three in upstream `ags4` too):
  - `4b1ce87fb`: `Joystick.GetHat` passed the hat index through `Joystick_Hat_AGStoSDL`, a hat direction mapping:
    indices 5, 7, 10, 11 and 13 on became 0 and read hat 0 (since `ac83c3e86`, 2023). `89c2c1d6f` `[delete]`s the
    mapping.
  - `a3e21a6e3`: `InventoryItem.CursorHotspotAlignment` returned `hotx`, the X hotspot (since upstream `11e52329b`,
    2026-09).
  - `9d81c631c`: `Overlay.Tint` on a removed overlay called `SetTint` through null.
  - `6b718c3d1` `Overlay.Height`'s warning said "SetWidth", `AnimatedOverlay.Animating` reported errors as "Animate";
    `0fd70e037` `&&`/`||` for bitwise tests (`CSCIWaitMessage` called `finddefaultcontrol` for every key;
    `Overlay_SetOpacity`); `578f83fb2` `UpdateOverlayState`'s assert allowed the ID one past the end.
  - `d16516831` `[delete]` cscidialog's write-only `windowcount` and unused `curswas`; `516989d26` `[delete]`
    `set_inv_item_pic`'s second store of the same sprite; `3482377ff` four file-local helpers `static`.
- Noted, not changed: `checkcontrols` ignores the window level; `CSCISendControlMessage`/`CSCIDeleteControl` do not
  range-check `ctrl_id`; `add_joystick` skips every later device for good once one fails to open
  (`_joysticks.size() != device_index`); `Joystick_IsGamepadButtonDown`/`GetGamepadAxis` call SDL with a null
  controller for a plain joystick (SDL returns 0); `overlay.h` uses `std::unique_ptr` without `<memory>`;
  `Overlay_CreateGraphicCore`'s `SIZE_MAX` check is dead.

**`global_api.cpp`, `game/savegame_components.cpp/.h`, `main/game_run.cpp/.h`, `global_audio.cpp/.h`** (2026-11-12;
worktrees from `a241df4d1`):
- `game_run` (`56e42b338`, `08277469f` `[delete]` a duplicate `cur_mode` extern, `17dcedcff`): `objid`, `charid`,
  `guin` to 0. `global_api` (`4b33e4137`, `9c5784b48`, `3fb808e7d` `[delete]` the undefined `Sc_Said` extern and a
  doubled `MoveSaveSlot` row): `texx` → `format` in the `ScPl_*` functions; the remaining `texx`/`xx`/`yy` are in `Sc_*`
  signature comments (5.2). `global_audio` (`57e9b345c`, `b48210153`): `charid` 9 to 0, `sndid` → `cue_id`.
  `savegame_components` (`6e8cd9cf7`, `c729d942e`, `a2d3fe098`): `chi` 11 to 0; names in the
  `#if (DEBUG_SAVECOMPONENTS)` blocks (no compiler sees them) checked by reading; `ReadRTTI`'s `kType_Generated` in a
  field's flags → `kField_Generated` (same value); no old-save field gap here (`RestoredData` defaults them). Tidy
  follow-ups `09b8cd946`, `7eef32c49`.
- **Found:**
  - `edadb75aa`: the save prescan (`PrescanViews`) skipped 18 bytes per frame whatever the component version, and not
    the frame event names `WriteViews` writes after each loop's frames since 4000024: with a two-loop view it read a
    frame count from a name and failed, so `Game.ScanSaveSlots` left compatible saves out. Test
    `SavegameContent.PrescanStepsOverViewFrames` (failed before: frame count 1885697139, the bytes "step"). From
    `dcd2870cc`; upstream `ags4` has it.
  - `603365067` the Ctrl+D object list labelled opacity "trnsp"; `a8ee0fa4b` `||` in `SetSpeechVolume`; `[delete]`s
    `a1e9f1ef7` `GameLoopUntilState::GetDisabledFor`, `fb692f132` an unused `scrAudioChannel` extern, `84fd23f6e`
    `ReadAudio`'s `Speed = 1000` overwritten on the next line.
  - Voice lip-sync works only with the default `speech.vox`: `LoadLipsyncData` reads `syncdata.dat` once at startup,
    and `play_voice_speech` compares the clip's asset name, which carries a voice pack's path (`<name>/EGO.1` for
    `sp_<name>.vox`), with the bare names the editor writes; after `Game.ChangeSpeechVox` no line matches and the
    pack's own sync data is never read (older than `71aba62e4`; upstream too). Not fixed (PLAN.md open items).
  - A pre-3.6.1 script's `DisplayAtY(y, text)` goes through `ScriptSprintf` with the text as the format (a `%` is read
    as a format spec; not tested).
- Noted, not changed: `ReadScriptModules`/`PrescanScriptModules` repeat ~40 lines; `kSaveRestore_AllowMismatchExtra`
  is never set (with it the readers would index past the game arrays); `check_gamepad_controls` sends no gamepad event
  to scripts; `stop_voice_nonblocking` ignores a voice played with `as_speech` false.
- **Decisions (the user, 2026-11-12) on the open items of batches 3-5:**
  - `8a25d5732`: characters from saves before `kCharSvgVersion_400_28`/`_26` get the default `audio_speed` (1000) and
    view anchor/offset (as `SetUnlockedView`), room objects before `kRoomStatSvgVersion_40028` the default
    `audio_speed` (0, normal speed in `SoundClipWaveBase`), instead of keeping the running game's
    (`CharacterExtras::ReadFromSavegame` read into the live `charextra[i]`). No test (the component tests write the
    current version only).
  - `fb0b14838`: `get_area_scaling` takes the row only: its `x` was converted and never read since the source was
    opened (`ac.cpp`, 2012).
  - `6e8d72c93`: a point above the room reads mask row 0, not 1 (row 1 was the old engine's 1..height design).
  - The pre-3.6.1 `DisplayAtY` formatting does not matter; the lip-sync limitation is checked (PLAN.md open items).
  - One upstream PR with all the bugs found in this stage, once 4.1 is finished.

**Batch 6, the engine's tail, Common and the data writer** (2026-11-12; four worktrees from `3ce6340df`; from this
batch the agents prove each commit with `compare_objects.py` only and the supervisor runs `prepush.py` once on the
combined branch, the user's rule):
- GUI controls (`bd41c4301`, `fd5fe1234`): `gui/mylistbox`, `mylabel`, `mypushbutton`, `mytextbox`, `listbox` (`guisl`
  → `listbox`), `invwindow` (`chaa` → `ch`), `guio` → `control` in `game_init` and `cc_guicontrol`. The `my*`
  constructors take `left`/`top`/`width`/`height` (`x`/`y` would shadow `NewControl`'s members).
- Speech, strings, plugin API (`d287298f7`, `81ceef5d6`): `speech`, `string` (camelCase parameters), `agsplugin.cpp`
  (definitions only; `agsplugin.h`, C4, untouched), stray names in `hotspot`, `system`, `cc_character`, `cc_serializer`,
  `route_finder_impl` (the `DEBUG_PATHFINDER` block's undeclared `xx`/`yy` → the call's `dstx`/`dsty`; no compiler sees it).
- Codecs, fonts, video (`61e318149`, `8eff99e08`, `f6937d690`, `ca2b78320`, `e854aa59d`, `29f899b4c`): `image_pcx`
  (`xx` → `pixel_x`, beside the byte column `x`), `lzw`, `fonts`, `script.cpp`, `scriptcamera` (`scam` → `script_cam`),
  `abuf` → `audio_buf` on `VideoPlayer::NextAudioFrame` and its override.
- Data writer (`c8e0f5cc5`, titled `Common` though it renames `Tools/data/data_file_writer.cpp` too; `25bb5eb98`):
  `chinfo`/`chin` → `ch`; the writer's comments name the readers that exist (`ScriptEventHandlers::Read_v361`/`Read`,
  `GUIControl::ReadFromFile*`), not the deleted `DataFileWriter.cs`, `interactions.cpp`, `guiobject.cpp`.
- Tidy follow-ups: `fb4b004d2` (`textheight_` → `text_height`; the plugin hook fields' parameter names back to the
  base, since the camelCase fields beside them mirror `InbuiltPluginDetails` and are 4.3's), `8816ae27e` (named casts,
  `lzw.cpp`'s `min` macro → `std::min`, `emplace_back`; measured: `insert()` identical,
  `AddManagedObjectReader` changed). `9b26aaa95`: `check_helpers.py` took `String_Trim` and five other script API
  functions whose parameters were renamed for new helpers; a function counts as new now only if its file lacked it
  at the base.
- **Found, not fixed (PLAN.md open items):**
  - `Speech.SkipStyle` does not read back what was set: `user_to_internal_skip_speech` adds `SKIP_GAMEPAD` to the key
    styles and `SKIP_TOUCH` to the mouse ones, `internal_skip_speech_to_user` compares the flags with `==` without
    them, so every style with key or mouse reads back as `kSkipSpeechTime` or `kSkipSpeechNone` (`speech.cpp:61-90`;
    since the gamepad and touch flags, `c5c1c83a7`, `3ee7cf33b`; upstream too). Read, not run.
  - `MyPushButton::pressedon` tracks the press position it was given, not the mouse, so dragging off a button of the
    built-in dialogs never releases it (`mypushbutton.cpp:78`; the parameters shadowed the globals before `aa2a418b4`).
  - `WriteGlobalMessagesBlock` writes `Game.agf`'s `<GlobalMessages>` after the lip-sync block, which the reader skips
    only before `kGameVersion_400_33`. Unreachable: neither `AGS.Types` nor the `pre-6.7d` C# writer has global
    messages, and `agfreader` refuses pre-4.0 projects; a `[delete]` of the read and the write.
  - `lzwcompress` stores a `short` through a cast into a byte buffer (unaligned, host byte order: a big-endian host
    writes other bytes; `lzw.cpp:188`). `ListBox_AddItem` tests `AddItem(...) < 0`, which never happens.

**Batch 7, the compiler, the editor's native layer, `agspalrender`** (2026-11-12; two worktrees from `9b26aaa95`):
- `d8941fa41`: the parser's `EvaluationResult`s `eres` → `eval_result` (`lhs_result`, `rhs_result`, `term1_result`...,
  `unused_result` for `eres_dummy`), `TypeQualifierSet`s `tqs` → `qualifiers` (`vardecl_qualifiers`...), 683 names in
  `cs_parser.cpp/.h` and `cc_symboltable.h`; `5237f2a4e`: the scanner's `char0`..`char3` → `byte0`..`byte3` (the bytes
  of one UTF-8 sequence). Upstream changed `cs_parser.cpp` 8 times in the past year: a cherry-pick there may need the
  names mapped by hand.
- The parser commit was not object-identical at first: MSVC names a lambda after a hash of its body, so three
  functions with `[&]` lambdas came out as 120 functions removed, 120 added. `f05423b49`: `compare_objects.py` compares
  with `<lambda_hash>` read as `<lambda>`; the commit is identical then (636 + 2 identical in code), and the
  `emplace_back` commit still shows its change.
- `21dcce05b`: `agsnative.cpp` (`xx`/`yy` → `x`/`y`, `newwid`/`newhit`, `charid`); `f80252e5d`: `agspalrender`'s
  `xx`/`xxx` → `x_squared`/`x_cubed`. Not covered by `compare_objects.py`: proved by `dumpbin /disasm` of the MSVC x64
  Release objects before and after (identical; `agspalrender` built without `/GL` for the comparison).
- `b5a19fa06`: `refactor_metrics.py` strips raw string literals: the shaders' `.xxx` swizzles counted as 4 names and
  their `main()`s as 8 functions. **The watchlist is at 0 outside the 5.1 globals (909): 4.1 done.**
- `43a7d79a6`: the rename put five `qualifiers[(error_tq = TQ::k...)] || ...` chains under tidy
  (`bugprone-assignment-in-if-condition`); `TypeQualifierSet::HasAnyOf(list, found)` replaces them (three parser
  functions change, compile time only).
- Verification of the combined branch (`3ce6340df..43a7d79a6`, base `3ce6340df`): `prepush.py --auto` every stage
  (format, helpers, build + ctest, tidy, headers, libcxx 341 headers, linux ctest 1187/1187, msbuild 5 solutions +
  Editor NUnit); emscripten linked at `f05423b49` (the two commits after it touch no engine code). Runs took 15-18
  minutes for all stages. Not run: macOS, iOS, Android, the auto-test game.
- Left for later: the `Sc_*` signature comments keep the old names (5.2 moves them; the metric skips comments); the
  compiler's comment pass (4.5, 3.6) and the camelCase parameters of files that had no full pass.

**Batch 8, 4.5 + 3.6 on the most-churned engine files** (2026-11-12/13; PLAN.md "Next up" 3; four worktrees from
`3a88a5fb6`, brief `.compare/briefs/brief-45-fileset.md`: 4.1 is done, so a `[rename]` commit now takes the camelCase
and run-together names and the comment pass is the larger part). 770 first-party files (~280k lines) never had a
comment pass; this batch takes the top of a churn ranking (commits since 2024), leaving out the compiler (its own
plan) and the D3D/OpenGL drivers (they need the GL and emscripten builds to verify).
- `game`, `gamestate` (`5db5878ca`, `7f0207fb9`): 497 renames (`slotNum`/`slotn`/`slnum` → `slot`, `view_index` →
  `viewport_id`, `charat`/`hsat`/`objat` → `char_id`/`hotspot_id`/`obj_id`, `kgn`/`mbut`/`gbut` → `key`/`mouse_button`/
  `gamepad_button`); `GamePlayState` documents which fields `Read`/`WriteForSavegame` leave out and which other
  components save.
- `room`, `dialog` (`59acb1933`, `128fc241e`, `ba1766fe8`, `e198805b5`): 703 renames (`dlg`/`dlgnum`/`dialogID` →
  `dialog_id`, `sd` → `script_dialog` beside the global `dialog`, `write_dialog_options`' parameters spelled out); the
  `DialogOptions` members stay (4.3), so some parameters now differ from the field they feed. The parser's F3 CHECKME
  answered (it appends the missing tail of the previous entry).
- `savegame`, `game_init`, `script` (`8036cddd0`..`b1d6fdf73`): 351 renames; the save file's format block, bitmap
  block, header and plugin data documented against the readers; `b1d6fdf73` deletes the unused `TempEip`, the
  undefined `post_script_cleanup` declaration and a `SaveGameState` declaration with no definition.
- `guimain`, `engine` (`7205218c9`..`0d9a1d745`): 331 renames; the `RebuildGUI` CHECKMEs answered (controls cannot
  update their graphic space while game data is read, sprite info may not be loaded yet).
- Every `[rename]`, `[comment]` and `[delete]` commit `compare_objects.py`-identical (640 objects; the delete commit 2
  in bytes, not in code). The agents ran one comparison per stage and split it into per-file commits afterwards.
- Tooling (`58b6da252`, `fb2836de7`): `check_helpers.py` read `Game.StopAudio` in a comment as a missing member of the
  Editor's `Game` class (9 findings); it now accepts what `agsdefns.sh` declares on a struct of that name or as its
  extender. `tidy_diff.py` leaves out a rewritten line whose code without its `//` comment and spacing is that of a
  line the hunk removes: a fixed comment on a legacy field put the field's name under the gate.
- `c04c4a073`: the gate's 14 findings on renamed lines (named casts, `make_unique`, `empty()`, unnamed unused
  parameters, `(-3053)`, `{false}`) and the first first-party `NOLINT`: `RunScriptFunction`'s `cached_error` is a copy
  on purpose (`cc_get_error()` returns the global the run changes; the copy is what is restored).
- Verification (`3a88a5fb6..c04c4a073`): `prepush.py --auto` format, helpers, build + ctest, tidy, headers, libcxx
  341, emscripten, linux ctest 1196/1196; msbuild (5 solutions + Editor NUnit) passed at `0d9a1d745`, not rerun after
  `c04c4a073` (orphaned MSBuild nodes of the interrupted run held its log). Not run: macOS, iOS, Android, the auto-test
  game, the `BUILD_STR` branch of `get_engine_version_and_build` (renamed by reading).
- **Found, not fixed** (all on upstream `master` and `ags4`, checked 2026-11-13; PLAN.md open items):
  - `GameState::DeleteRoomViewport`/`DeleteRoomCamera` renumber the remaining script objects through
    `_scViewportHandles[index]`/`_scCameraHandles[index]`, not `[i]` (`gamestate.cpp:326`, `:406`): with two or more
    after the deleted one, their script objects get wrong IDs.
  - `Game_SetAudioTypeVolume` indexes `change_str[change_type - VOL_CHANGEEXISTING]` before checking `change_type`
    (`game.cpp:301`): an invalid value from script reads past the array and hands it to `printf` as a string.
  - `DialogOptions::RunKey`'s text-input branch fills `runDialogOptionTextInputHandlerFunc`'s parameters and then runs
    `runDialogOptionKeyPressHandlerFunc` (`dialog.cpp:1524`): `dialog_options_text_input` is never called from there and
    the key handler runs twice.
  - `get_room_bg_surface` tests `bg_index >= 0 && bg_index && ...` (`room.cpp:1226`): background 0's attached surface
    (only a restored save attaches one) is never found.
  - `MakeSaveGameDir`'s "remapped to" warning prints the path after clearing it (cosmetic).
  - Smaller: `unload_old_room`'s `croom == nullptr` test after `croom` was used; `DialogOptions::End` sets the overlay
    id to 0 where "none" is -1; `inv_item_wid` has no initializer; `FreeProperties` leaves `guicontrolProps`;
    `GUIMain::SkipSavestate` without `ctrl_refs` leaves the stream misaligned (no caller does that); `InitGameState`
    `std::move`s from a `const` (copies); `moduleRepExecAddr` is written, never read.
  - Not a bug, though reported as one: `WriteBitmap`'s `Seek(end_pos, kSeekEnd)` (`savegame.cpp:234`) would leave a
    hole, but the save is a `BufferedStream`, whose `Seek` clamps to the end; `kSeekBegin` would say what is meant.
- **Closed since** (record moved from "Open items from finished tasks", 2026-11-23; commits titled "(4.1)", 2026-11-12
  unless said): voice lip-sync with every voice pack, not only `speech.vox` (`405cb0086`; `4c07f1e11` reads a named
  pack's lip-sync data from its folder; needs a run in a game); `Speech.SkipStyle` reads back the style that was set
  (`e036d4ade`); a built-in dialog's push button follows the mouse while pressed (`14c94fcc9`; needs a run in a
  game); `lzwcompress` stores a back reference as explicit little-endian (`a0085f0fa`); the data writer no longer
  writes the legacy global messages (`f161028ac`); the unreachable failure check in `ListBox_AddItem` is deleted
  (`f21086076`); the camelCase parameters of four script API functions (5.2 step 1 had listed
  `AudioChannel_SetRoomLocation` and `dialog_options_rendering`) are renamed (`9d650c26c`, 2026-11-13); `Game_SetAudioTypeVolume` checks `change_type` before it indexes
  (`Engine/game/game.cpp`, with a test in `Engine/test/game_entities_test.cpp`; 5.13 step 1).

**Batch 9, 4.5 + 3.6 under new comment rules** (2026-12-02; PLAN.md "Next up" 2; Sonnet 5.5 `medium` agents, Opus 5.5
supervising; brief `.compare/briefs/brief-45-batch9.md`, sets and findings `.compare/briefs/batch9-*.md`).
- **The rule changed first** (the user, with Fable 5.2's proposal): "a header comment on every public function" had
  produced comments that repeat the name (`// Draws the GUI with all its visible controls` over `DrawWithControls()`).
  STYLE.md "Comments" now says a declaration gets a comment only for a contract its name and signature do not show
  (sentinel, unit, ownership, precondition, unexpected side effect, failure, why), with a test (could it be written from
  the signature alone?) and four rules (trim to the fact; an existing comment one doubts stays, a new one is not
  written; no comment for symmetry; a comment that only makes up for a bad name stays and the name is reported).
  Section banners all stay (the user). Existing obvious comments, upstream's included, go in the files a pass opens.
- **Files:** those with no `[comment]` commit, 787 files (~225k lines) on `e79c50eff`, ranked by commits since 2024
  (`.compare/helpers/b9/untouched.py`, `rank.py`): the 66 most-churned file pairs outside the compiler and the tests in
  seven sets (GUI controls and fonts; room and translation files with `Tools/data`; start-up, main loop and platform
  base; the driver bases, the software driver and `Common/gfx`; `Common/util`; the script runtime; the world, audio,
  screen, game context and memory inspector), then the OpenGL, Direct3D 9 and 11 drivers and the script shaders (two
  sets), and the 74 files batches 1 to 8 had commented under the old rule (two sets, delete or trim only).
- **Method:** one worktree per set (four at once; a finished set's worktree, with its warm `.compare/` build, took the
  next), each set one commit per program and kind, each proved by `compare_objects.py`; the supervisor read every
  diff against the rules. The 26 commits were stacked (`b9-renames`, `b9-all`; every set's files on the stack equal
  to its branch) and landed as six: one `[rename]` and one `[comment]` for Common, Engine and Tools, each
  `compare_objects.py`-identical against its parent.
- **Result:** parameter and local names spelled out in about 2,200 lines (`mslot` -> `movelist_id`, `hsnum` -> `hotspot_id`,
  `bmpToDraw` -> `bitmap`; parameters of `SetGamma`, `ClearRectangle` and `SetStretch` in the base and every override);
  comments: about 1,540 lines deleted and 360 written, most of the deletions name repeats, overrides' copies of their
  base's comments and commented-out code; stale facts corrected (a function said to return a bool returns a frame, one
  said to quit returns false, `CopyConvert`'s conversions, the shader uniforms), CHECKMEs answered or made precise TODOs.
- **Verification:** the tidy gate flagged 25 findings of old code on renamed lines (C-style casts in the drivers,
  `make_unique`, `emplace_back`, `nullptr`, `empty()`, a needless copy): fixed in an Engine and a Tools commit after the
  six, as batch 8 did; and `tidy_diff.py` could not analyse `bitmap.h` and `allegrobitmap.h`, which include each other,
  handed over alone: a header now goes through its own source (a Script commit). A deleted comment left two `#define`s
  of `runtime_defines.h` for clang-format to align: restored in the Engine comment commit. `prepush.py --auto` then
  passed every stage: format, helpers, layers, tidy, build, headers, libcxx (349 headers), emscripten (`ags.wasm`, the
  Linux branches' syntax check), linux (ctest 1668/1668), msbuild (5 solutions, Editor NUnit). Not run: macOS, iOS,
  Android, the auto-test game.
- **Found, not fixed:** OPEN.md "4.5 batch 9" (the room file's region count against its interactions, the script
  shaders' serialize size, module statics with game state in `audio.cpp` and `speech.cpp`, and about 25 smaller ones);
  names for 4.2.

**Batch 10, 4.5 + 3.6 on the less-churned files** (2026-12-03; PLAN.md "Next up" 1; Sonnet 5.5 `medium` agents, Opus
5.5 supervising; brief `.compare/briefs/brief-45-batch10.md`, sets and findings `.compare/briefs/batch10-sets.md`).
- **Files:** every file with no comment pass, by stem (`.compare/helpers/b10/untouched.py`: batch 9's `untouched.py`
  counted a file of an opened set as untouched when its own commit changed nothing in it), outside `Compiler/`, the
  tests, `Plugins/agspalrender` and the third-party `Common/libinclude`: 343 pairs, ~89.7k lines on `4f93d0386`, in 13
  sets by directory (`sets.py`): `Common/util` in two, the script API and runtime value, gfx with the gui controls,
  render/world/save blocks, device and platform, the game and data records, the managed objects and engine UI, media
  and video, the tools in two, the remaining engine and debug files, the built-in plugins.
- **Method:** four worktrees at once, each reused warm by the next set; one commit per program and kind per set, each
  proved by `compare_objects.py`; the supervisor read every diff and checked each new contract comment against the
  code (a camera's clamps, `walkbehinds_cropout`'s baseline rule, `GetChar`'s strict decoding, `ConvertBitmap`
  returning its source...). One set (tools2) was sent back for a second pass that its first had made too light (12
  comments in 7.9k lines, name repeats kept); one 130-column comment was wrapped (`ReflowComments` is off, so
  clang-format does not catch one). The sets touch disjoint files; they landed as eight commits, a `[rename]` and a
  `[comment]` for Common, Engine, Tools and Plugins (`.compare/helpers/b10/land.py`), every set's files on the stack
  equal to its branch, each commit `compare_objects.py`-identical against its parent (Tools' rename: 3 objects differ
  in bytes, not in code; the Tools and Plugins comment commits proved together).
- **Result:** parameter and local names spelled out in about 2,950 lines (`gui_dialog.cpp`'s ~140 locals, the
  `CC*::Serialize` locals named for their object, `move_list.cpp`'s `xpermove` -> `x_per_move`, `utf8.h`'s decoders,
  agsbuild's `c` -> `ctx`; `OnDialogEvent`, `NextVideoFrame` and `FindWordInDictionary` in the base and every
  override); nothing renamed in a function only another platform compiles. Comments: about 1,500 lines deleted and
  610 written, most deletions name repeats, overrides' copies, plugin template boilerplate and commented-out code;
  stale facts corrected (`DEFAULTCACHESIZE_KB` in bytes, a sound's position units, the RTTI and TOC format tables,
  the video core's comments copied from the audio core, `AssertCursorValidForEvent`, `OverlayFlags` "uint16"),
  CHECKMEs answered (the library key's 11 characters, the walk-behind `Y2`, `sc_File`'s mode 0) or made TODOs.
- **Verification:** the tidy gate flagged 107 findings of old code on renamed lines (53 C-style casts, 31 `push_back`,
  the plugins' unused debug-hook parameters, two copies in `cc_reflect.cpp`, three integer divisions in `AGSBlend.cpp`,
  two steps in `utf8.h`'s loop conditions) and could not analyse `stl_utils.h` and `string_types.h`: `tidy_diff.py`
  now reads a header handed over alone as C++, with `-EHsc` for an MSVC database (clang-tidy had taken a C source's
  command for them). Fixed in a commit per program (a Sonnet agent), `PrintScriptTOC`'s unused copy deleted in a
  `[delete]`; `utf8.h`'s two loops keep their step in the condition under a NOLINT, since the step written in the
  body gave GCC 13.3 another block layout (-O2, -O3; MSVC identical) on a hot path; `AGSBlend.cpp`'s divisions stay
  under a NOLINT (the plugin's behavior); `openalsource.cpp` keeps `push_back` (emplace adds a deque instantiation on
  the audio path). Generated code changed only in cold code: `agsbuild`'s `emplace_back`s, `IniFile::Read`,
  `PrintScriptTOC`. `prepush.py --auto` on the laptop then passed every stage: format, helpers, layers, buildlists,
  tidy, build, headers, libcxx (345 headers), emscripten (`ags.wasm`, the Linux branches' syntax check), linux (ctest
  1677/1677), msbuild (5 solutions, Editor NUnit). Not run: macOS, iOS, Android (the comment edits in their files are
  compiled by no local build), the auto-test game.
- **Found, not fixed:** OPEN.md "4.5 batch 10" (the room viewports' renumbering, `AGSBlend`'s `Blur` deleting the
  engine's row pointers, `GetText`'s buffer, `video_core_slot_stop`, the sprite index's count, two save sizes smaller
  than written, and about 40 smaller ones and dead code); names for 4.2.
- **The tests** (the user, 2026-12-03): no pass of their own. Their 3,900 comment lines in 38k lines are mostly the
  fork's, written as specifications (a file's coverage, why an expected value holds, the regression a case pins), and
  `compare_objects.py` cannot prove a test object; STYLE.md "Tests" now says which comments a test keeps. Cleaned
  instead: the TODO/FIXMEs made precise (DeflateStream's finalize, SpriteFileIndex's public lists, the inventory
  check of v400_charinv, the sprite fixture's 3.x resolutions; the disabled route finder test's FIXME already names
  its case), a commented-out assertion on the old `invq`, comments naming `ReadOverlays`, `SectionStreams` and
  `GfxDriverFactory` (found by `.compare/helpers/b10/test_dead_names.py`: identifiers in test comments that no code
  has), and the only camelCase locals (`cmdlineopts_test.cpp`: `parse_result`, `options_with_values`).

### 7.3 Ports

- **Result (2026-11-09; a slice of 7.3, the other ports open):** `Script/check_build_lists.py` reads
  `OSX/xcode/AGSKit/AGSKit.xcodeproj/project.pbxproj` (PBXBuildFile → PBXFileReference → PBXGroup paths, by regular
  expressions) and compares its compiled sources with the CMake targets `common`, `engine`, the libraries and the
  built-in plugins, in the Windows tree. 18 deliberate differences with reasons (other platforms' drivers,
  `alplmac.mm`, Allegro's `win/` and `unix/ufile.c`, FreeType's `builds/windows` and `builds/unix/ftsystem.c`, the MPEG
  audio files `DISABLE_MPEG_AUDIO` empties, the four git-ignored libraries `libsrc/download.sh` unpacks: ogg, vorbis,
  theora, SDL_sound). `OSX/xcode/ags/ags.xcodeproj` (`plugin_registration.cpp`) is in `NOT_IN_CMAKE`; every compiled
  file must be tracked by git, by exact case.
- The project was far out of step: 82 sources missing (all of `Common/data/`, 4.0's script-API files, FreeType 2.x and
  SDL_ttf, `stb_image.c`) and 71 compiled files that no longer exist (`Common/core/asset*.cpp`, the old `global_*.cpp`,
  `cc_instance.cpp`, `freetype-2.1.3`, `alfont`): 118 references removed, 82 added, 480 compiled sources (469 before).
  Three case mismatches fixed (`AAROT.c` is `aarot.c`, the `AGSflashlight` group is `agsflashlight`), five empty groups
  dropped.
- **Decisions:** iOS is ignored until the refactor is done (no `project.pbxproj` on `ags4`, a DIY port with a forum
  guide); the plan's compile-only iOS job is dropped from 7.3.
- **Not verified / left open:** an Xcode build (no Mac). Build settings untouched and probably need a pass on a Mac:
  `HEADER_SEARCH_PATHS` still names `freetype-2.1.3`, `alfont-2.0.9` and a misspelled `Common/lbsrc/aastr-0.1.1`, not
  `libsrc/freetype/include`, `libsrc/sdl_ttf` and `libsrc/stb`, nor FreeType's `FT2_BUILD_LIBRARY`-style definitions.
  The check compares with a Windows CMake tree, so macOS-only CMake sources (what `if(MACOS)` adds besides
  `alplmac.mm`) are not seen.

### Sprite placement and the Direct3D 9 half-pixel offset (outside the plan)

- **Definition (the user, 2026-11-12):** find why a maintainer's viewport test is off by a pixel at some zooms and
  window sizes, and why animation frames of different sizes jump at the game resolution; bring both fixes into the
  fork for long-term testing.
- **Result (2026-11-12, done; two engine commits, one in `ags-test-games`):**
  - `4e94f0c5f` Direct3D 9: its half-pixel offset came from the game-to-window ratio and was added before the batch
    transform, so it was wrong on the native surface and render textures, depended on the window size and grew with
    the camera's zoom (29 of 320 columns off at 200% with a window of the game's size). Now set per render target with
    the viewport and applied after the batch transform; D3D9 picks the same texels as D3D11. Ported from the branch
    prepared for upstream, `ags4-d3d9-halfpixel` (`docs/UPSTREAM.md`).
  - `c232e1aab` sprite placement: the hardware renderers rounded the origin on each frame's truncated scaled size and
    mirrored even-width flips around half a pixel, so frames of different sizes drifted (up to 4 game pixels under a
    x3 camera). `Common::GetSpriteQuadEdge` puts the origin texel on the position, draws at the exact zoom
    (`IDriverDependantBitmap::SetScaleRatio`, characters and room objects) and mirrors flips around that texel, moving
    off texel-edge ties by half the edges' grid; `GraphicSpace` takes the view frame's flip, so the software renderer
    and hit tests agree for unscaled flips. 5 unit tests (`SpritePlacement.*`).
  - Measured with a probe in the auto-test (frames 31x50 to 48x77, zoom 50-150%, camera x1-x3, flip; 40 cases per
    driver), cases that move / worst game pixels: D3D9 37/4 -> 6/1, D3D11 37/4 -> 6/1, OpenGL 36/4 -> 3/1.
  - `ags-test-games` `f71a8e0` (branch `ags4-draconian`, tag `draconian-auto-test-2`, which CI checks out): the
    h-flipped character frames (even width) are expected one pixel right; with the older tag CI's OpenGL and Software
    auto-test runs fail 4 tests. Auto-test 2414 of 2414 on D3D9, D3D11, OpenGL and Software; `ctest` 1187.
- **Follow-up (2026-11-13, the user testing in a game with scaled characters):** with `c232e1aab`, odd-width frames
  stood a pixel off even-width ones in flipped loops. Tried: the flip of the original placement for every sprite
  (flipped loops right, unflipped off the other way), then the per-flip rule below for every sprite (both right).
  Kept, `e9a465e20`: `Common::SpriteOriginRule`. `kOriginRule_Classic`, the default, rounds the origin half up and
  mirrors a flip inside the same quad, as AGS always did; overlays, GUIs and the rest keep it, so `x - width / 2`
  centres exactly and a flipped overlay does not move (`c232e1aab` had moved those on the hardware renderers only).
  `kOriginRule_MirrorAround`, for characters and room objects (`IDriverDependantBitmap::SetOriginRule` in `draw.cpp`,
  and `GraphicSpace`, which takes the rule and a `GraphicFlip`), rounds half down and turns a flipped sprite around
  that same texel of its image. Visible change against every earlier version: an unflipped character or object of
  even width with a centred origin stands one pixel right. `ags-test-games` `b10d691`, tag `draconian-auto-test-3`
  (`aa6be98ad` points CI at it). Verified: prepush without `linux`, `ctest` 1196; the auto-test game was not run on the
  final version (2414 of 2414 on four drivers on the first try); the user checked the characters in the game.
- **Not done:** the software renderer still scales with Allegro's stretch (scaled frames still drift there);
  `GraphicSpace` uses the truncated scaled size for hit tests (up to a pixel off the drawn sprite); frame offsets are
  scaled with truncating division (`draw.cpp`); the camera's own nearest-texel ties at x1.5 and x2 (1 pixel). Not run:
  the `linux`, `emscripten` and other prepush stages.

### 5.2 step 1 and 5.3: bindings apart, `Engine/ac/` reorganised

- **Definition:** PLAN.md 5.2 step 1 (each file's `Sc_*` block and `Register*API` to its own file, `[move]`) and
  5.3 (`Engine/ac/` into folders by domain). The layout was redesigned first (the user, 2026-11-13): four rings
  instead of ten flat folders, the domain folders nested under `Engine/game/`.
- **Status:** done 2026-11-14, pushed as `dfdee4868..cd0e7010a` (221 commits, with what was waiting), the tag
  `pre-5.3` on `b0777d74d` (local). `Engine/ac/` and `Engine/gui/` no longer exist; `Common/ac/` holds
  `def_version.h` alone, which CI and the packaging scripts of every platform name (it stays: the user, 2026-11-14).
- **The rings** (`Script/check_layers.py` has the table): Common; base (`Engine/util`, `debug`); host (`platform`,
  `device`, `gfx`, `media`); the script VM (`Engine/script`, with the eight managed-object files it uses in
  `script/dynobj`); the game module (`Engine/game`: `world`, `navigation`, `dialog`, `ui`, `render`, `audio`,
  `video`, `input`, `save`, `lib`, `dynobj`, `script_api`, and `game`, `game_state`, `event`, `system`, `file`,
  `translation`, `script` at its root); composition (`main`, `plugin`). Upstream's draft names and rules where they
  exist ("Script VM: only Utils", renderers with "no game logic", `game` with subdirs). Two changes against the
  first sketch, both from the include graph: no `script/lib` in the VM (String, the containers and utils read game
  state: the script library is `game/lib`), and `script/dynobj` gets only what the VM includes (73 other `dynobj`
  files are game types).
- **Tools, all in `Script/`, all with `--repo`** so that the work can be replayed on an upstream tree:
  `split_bindings.py` (bindings found by name, moved byte for byte, includes derived from the identifiers the text
  names, the declarations the bindings need added to the headers first), `move_functions.py` (folds functions from
  one file into others from a map), `apply_moves.py` (whole-file moves from a map: `git mv`, every `#include`,
  three CMake files, ten `.vcxproj` + `.filters`, the Xcode project), `compare_objects.py` (two new verdicts:
  functions moved between objects, moved or renamed files), `check_layers.py`. The decisions are tables:
  `docs/refactor/moves-5.3.tsv` (278 files, 154 renamed: also the path table for ports) and
  `docs/refactor/fold-5.3.tsv` (137 rows).
- **5.2 step 1** (86 commits): 44 files split, 1,547 functions and 8,618 lines moved to
  `Engine/game/script_api/<type>_api.cpp`, about 885 declarations added first (a declare commit per file: the
  wrappers were the only callers of some 650 API functions, which no header declared; 10 `static` functions became
  external; five files got a header). `compare_objects.py` over the range: 1,573 functions moved, 1 changed
  (`RegisterCharacterAPI`: same source, the same symbols referenced, MSVC builds its table with different inlining
  in the new translation unit). `ScriptExports.*` covers the tables, which the object comparison does not.
  Outside `script_api/`, `script/script_api.h` is still included by `script/runtimescriptvalue.h`, so nearly every
  engine file gets it transitively: cutting that include is a change of its own.
- **5.3, the fold** (13 commits): the thirteen `global_*.cpp` pairs (the flat API by topic) folded into their
  domain files, one new pair (`keyboard`). Range: 215 functions moved, 3 changed, each with unchanged source:
  `SkipUntilCharacterStops` and `StartCutscene` lose a call to the empty `initialize_skippable_cutscene()`, now in
  their file; `remove_popup_interface` calls `IsInterfaceEnabled()` once instead of twice, its one-line body now
  visible. Every fold commit builds and passes `ctest`.
- **5.3, the moves** (20 commits, one per destination folder, each built and tested before it was committed):
  278 files, 1,999 include lines in 397 files. Range: `move: 144 objects moved, code identical (mechanical)`.
- **Verification of the final tree:** `prepush.py`, every stage (MSVC, GCC 13 in WSL with `ctest` 1197 of 1197,
  Emscripten, libc++ headers, MSBuild with the Editor's NUnit tests); the auto-test game 2414 of 2414 on Software
  and D3D9, built by `agsbuild` from this tree. Not built: macOS, iOS, Android (five rewritten includes are in
  their platform files; the Xcode list is checked by `check_build_lists.py` only).
- **Performance** (STYLE.md "Performance"): a wrapper and the function it calls are now in two translation units.
  With LTO nothing changes: MSVC Release (CMake and MSBuild), all 1,620 wrappers identical instruction for
  instruction before and after; GCC 13 `-O3 -flto`, cheap wrappers identical, benchmark within 0.05 ns. Without
  LTO, GCC 13 `-O2`: 455 cheap wrappers call instead of inlining, `Sc_Math_GetPi` 1.41 → 2.16 ns a call,
  `Sc_Math_DegreesToRadians` 1.59 → 2.62 ns (called through a function pointer in a loop, not through the VM). That
  was the build of `debian/rules`, which also makes the Linux bundle: it now passes
  `CMAKE_INTERPROCEDURAL_OPTIMIZATION=ON` (`bcd220a96`; checked in WSL: no call again; **not** tried on the Debian
  10 image with GCC 8, by the user's choice: the next full CI run shows it). Emscripten has no LTO and was not
  measured.
- **Layering debt, measured:** 129 includes break the ring rules and are the baseline of `check_layers.py`
  (prepush stage `layers`, `verify.yml`), which may only shrink: game → composition 70 (`main/game_run.h` 22: the
  blocking script calls that run the game loop; `main/game_setup.h` 18: `usetup`; `plugin/plugin_engine.h` 12:
  plugin hooks), host → composition 16, host → game 15 (`runtime_defines.h`, `asset_helper.h`: both mix host and
  game content), base → above 21 (`debug/debug.cpp`, `memory_inspect.cpp`, `util/timer.cpp`), VM → game 6, VM →
  host 1. `game_setup.h` was tried in `util/` and put back: it includes `main/graphics_mode.h` and game headers,
  so it is composition data that the game reads, which 5.1's contexts are for.
- **Gates changed on the way:** `tidy_diff.py` and `check_helpers.py` do not count a moved or copied line as new
  (an added line whose code is in the base copy of a file the diff touches; 1,216 diagnostics → the 5 real ones on
  the split), and `tidy_diff.py` passes its line filter in a response file (a 114-file diff exceeded the Windows
  command line). Known limits: a new line equal to an existing line of a touched file is not checked, nor a new
  function with the name of one that existed in a touched file.
- **Found on the way, not fixed:** `Walkbehind_SetBaseline` does not set `walk_behind_baselines_changed`, its
  older twin `SetWalkBehindBase` does; six script API methods only forward to a flat function (`Game_Pause`,
  `Game_Resume`, `Game_GetSpeed`, `Game_SetSpeed`, `Character_SayAt`, `Walkarea_SetScaling`); camelCase parameters
  left in `AudioChannel_SetRoomLocation` and `dialog_options_rendering` (4.1 missed them);
  `Solutions/Engine.App/Engine.App.vcxproj` lists `Engine\main\def_version.h`, which does not exist; the comments
  above the `extern` declarations in `game.h` name the API file that first needed them.
  Closed since (2026-11-23): the `def_version.h` line is gone from `Engine.App.vcxproj` (`b637b8f35`).
- **Lessons:** a tool proved on three cases is not proved (the fold broke the build on the ten that were only
  dry-run: names reached through macros, `using` lines left without their header; since then every `[move]` commit
  is built and tested before it is committed); an MSBuild tree from before the moves fails to link
  `Engine.Full.Test` (it links every object in Engine.App's folder, the old names included): delete
  `.obj/x64/Release/Engine.App`; `prepush.py`'s `linux` and `msbuild` stages do not run from a linked worktree, so
  the supervisor's prepush runs in the main tree after the fast-forward.

### 5.2 step 2: the template binder

*Definition:* replace the `API_*` macros and the hand-written `Sc_*` wrappers with a C++17 binder that generates
each wrapper from the signature of the function it calls, without changing what any wrapper does or the code the
script VM runs.

**Status (2026-11-14): done**, 54 commits.

- **What a binding is now:** one table row, `ScMethod<&Character_AddInventory>("Character::AddInventory^2")` or
  `ScStatic<...>`; `ScMethodFormat` and `ScStaticFormat` for the 18 functions that take a format and its arguments.
  `Engine/script/script_binder.h` (VM ring) reads each parameter and returns the result as the C++ type says;
  `Engine/game/script_api/bindings.h` (game ring) names the manager of each returned type (`ScriptManagerOf<T>`)
  and holds the format rows, which translate the format. A returned type without a manager must be an
  `IScriptObject`, else the row does not compile; a `void *` result must be tagged.
- **Before the design, measured:** 1,603 wrappers; 1,574 a single plain macro, 16 sprintf-style, 13 hand-written.
  In 1,552 of the 1,574 the macro said what the signature says. A probe of six made-up functions compiled to
  identical code with MSVC at `/O1` and `/O2` in five cases, the sixth a probe artefact.
- **Conversion:** `Script/convert_bindings.py` rewrote 1,644 of 1,645 rows in 45 files, one commit per file. The
  first 8 files were built and tested one by one (about 3 minutes each), the other 37 in batches of 7 with one
  build and `ctest` per batch (about 35 s per file; the build is about 165 s whatever the batch size), so those
  commits were not built singly.
- **Tags, 69 rows:** where the old wrapper differed from the signature, the row keeps the old contract with a
  tag: `ScUndefinedResult` 35 (setters whose macro returned an undefined value, not 0), `ScManagedBy<globalDynamicArray>`
  21 (`void *` arrays), `ScVoidResult` 3 (`*_RunFrameEvent` return a `bool` the script never sees), `ScBoolResult` 3
  (an `int` returned as a script bool), `ScBoolArg` 3 (`String.EndsWith`, `StartsWith`, `Replace` take `int`), `ScIntArg`
  2 (`Overlay.set_AutoSize`, `VideoPlayer.Open` take `bool`), `ScResultAs<sc_File>` 1 (`File.Open` returns `void *`),
  `ScManagedBy<ccDynamicGUIControl>` 1 (below). Each is a candidate for a signature fix, which would be a
  behaviour change and is not done.
- **Proof, generated wrapper against the macro wrapper it replaced** (`Script/compare_bindings.py`, pairs by table
  row; the tables' names, order and plugin functions unchanged in every run; `ScriptExports.*` unchanged):

  | Build | Identical | Different |
  |---|---|---|
  | MSVC `/O1 /Ob1` objects | 1,600 of 1,600 | 0 |
  | MSVC Release `/O2 /GL` LTCG, `ags.exe` | 1,599 | 1: `RunAGSGame`, one store with base and index registers swapped |
  | GCC 13.3 `-O3 -flto` | 1,600 | 0 |
  | GCC 13.3 `-O2`, no LTO | 1,584 | 16: the 15 format wrappers and `RunAGSGame` |

  The 16 with GCC `-O2` are the same up to the last `ret`; the exception landing pad sits at the function's end
  where the old wrapper had it in a `.cold` part (2 instructions fewer each). No cost on the normal path.
- **The design change that the proof forced:** the first binder called an inner helper per call; MSVC at
  `/O1 /Ob1` did not inline it for 2 of the first 144 wrappers. Each binding is now one function template that
  reads its parameters in its own body, and no `__forceinline` is needed.
- **After the conversion:** `script_api.h` holds `ScriptSprintf`, `ScriptVSprintf` and the two macros of the
  plugins' C-variadic functions (840 lines to 81); `runtimescriptvalue.h` no longer includes it (the layering
  baseline 129 to 128). `Sc_System_Log` is written by hand: it formats without translating.
- **Cost** (MSVC Release, three runs each, old and new alternated in one source and build directory, idle
  machine): clean engine build 56.8–58.2 s before, 53.8–58.3 s after; LTCG link 35.4–38.4 s before, 34.9–41.5 s
  after: no measurable difference. `ags.exe` 6,962,688 to 6,959,104 bytes. The 46 API objects grow from 2.2 MB
  to 5.3 MB (unreferenced template copies and longer names, which the linker drops).
- **Compilers:** MSVC 19.44, GCC 13.3, Clang 20 with libc++ (47 files clean). Not compiled: GCC 8 (the Debian 10
  builder; the binder uses `template <auto>`, `if constexpr` and fold expressions, no partial specialisation on an
  `auto` parameter), macOS, iOS, Android.
- **Verified on the merged tree:** `prepush.py` with every stage (format, helpers, layers, build lists, MSVC build
  and `ctest`, tidy, headers, libc++, Emscripten, the Linux GCC job with 1,207 tests, MSBuild with the Editor's
  NUnit tests); the first run failed the tidy gate on `<stddef.h>` and `<stdint.h>` in the rewritten
  `script_api.h`, fixed. The auto-test game 2414 of 2414 on Software and D3D9.
- **Found, not fixed:** `GUIControl.OwningGUI` returns a `ScriptGUI *` with the GUI control manager, probably a
  defect, kept by its tag; three macros asserted the wrong parameter count (`LockViewAnchored` 1 of 6,
  `BlendSurface` 10 of 11, `SetConstantF4` 3 of 5), the binder asserts the real one (Debug builds only).
- **Lessons:** build time compared across two source directories is not a fair test (7% difference on unchanged
  files; use one source and one build directory, alternate the trees, idle machine); batches of 7 files per build
  cut the conversion from about 2 hours to 25 minutes at the price of commits not built singly; a long agent run
  is split at a phase boundary with a written handoff note, and the second agent did the proof phase from it.

### 5.1 step 1: every global declared once

*Definition:* take the `extern` declarations out of the engine's source files: each global is declared in one
header, the file that defines it includes that header, and the files that use it include it too. No function's
code changes.

**Status (2026-11-15): done**, 5 commits (`92a98be06`..`3c0a21a65`) and the rename `632e3fec5`; prepush
passes every stage; not pushed.

- **Before, measured:** 552 `extern` lines in 107 source files of `Engine/` (533 without the tests; BASELINE.md
  had 596 at the start of the refactor), naming 190 globals and functions. 39 of the names had a header
  declaration that the files did not include; 151 had none, 47 of them functions.
- **What was done:** the missing declarations written by hand into the header of each global's domain, with a
  comment each (86 `extern` and 49 function declarations in 26 headers; `game/game.h` now has 38, `game/script.h`
  18, `game/world/character.h` 14). Then `Script/collect_externs.py` deleted 549 lines, added 137 includes and
  took the keyword off 3 forward declarations of functions (`prescan_saves`, `dispose_engine_overlay`, and
  `main` in the iOS file); it also gives a defining file the include of its declaration when it lacks it (4
  includes: `game.cpp` for three `scr*` arrays, `minidump.cpp`). The `Register*API` functions are declared in
  `game/script_api/exports.h`, which `bindings.h` includes. One new header, `platform/windows/minidump.h`.
  `mousex`, `mousey` and `ignore_bounds` were declared in `game/ui/mouse.h` and defined in
  `device/mousew32.cpp`: `device/mousew32.h` alone declares them now.
- **Result:** `extern` declarations in engine source files 552 to 0; in the engine as a whole 652 to 203, all
  in headers, one per global. `Script/check_layers.py` fails on a new one (prepush stage `layers`,
  `verify.yml`).
- **No declaration disagreed with its definition** (MSVC, GCC and Clang compile each definition against its
  header now).
- **The 15 dependencies that the `extern` lines hid.** A file of a lower ring that named a global of a higher
  one broke the ring rules without an include to show it. The includes are in the layering baseline now, 128 to
  143, and are the first things for step 2 to remove:

  | File (ring) | Global | Now includes |
  |---|---|---|
  | `util/timer.cpp` (base) | `game_update_suspend`, `want_exit`, `abort_engine` | `game/game.h` |
  | `debug/debug.cpp` (base) | `game`, `displayed_room`, `want_exit`, `abort_engine`; `thisroom`; `check_dynamic_sprites_at_exit` | `game/game.h`, `game/world/room.h`, `game/render/dynamic_sprite.h` |
  | `device/mousew32.cpp` (host) | `switched_away` | `game/game.h` |
  | `gfx/ali3dogl.cpp`, `platform/windows/gfx/ali3dd3d.cpp`, `ali3dd3d11.cpp` (host) | `palette` | `game/render/draw.h` |
  | `platform/emscripten/acpemscripten.cpp` (host) | `gfxDriver` | `game/render/draw.h` |
  | `platform/windows/win_ex_handling.cpp` (host) | `proper_exit`, `spriteset`; `eip_guinum`, `eip_guiobj` | `game/game.h`, `game/ui/gui.h` |
  | `script/scriptexecutor.cpp` (vm) | `scriptExecutor` | `game/script.h` |
  | `game/game_init.cpp`, `game/script.cpp`, `game/world/room.cpp` (game) | `logScriptRTTI`, `logScriptTOC` | `main/main.h` |

- **Found by the object comparison: an include changed code.** The first MSVC comparison showed 4 functions of
  each Direct3D driver compiled differently: `TRUE` had become -1. `<windows.h>` and Allegro each define `TRUE`
  only if it is not defined yet, as 1 and as -1, and `game/render/draw.h` brought Allegro in ahead of the
  Direct3D headers, so `SetRenderState(D3DRS_SCISSORTESTENABLE, TRUE)` passed `0xFFFFFFFF`. The two drivers
  include `platform/windows/windows.h` first now and compile to the code they had. It compiled and linked; only the
  object comparison showed it. The trap is older than this task and is in
  STYLE.md ("Headers and includes").
- **Proof, MSVC** (`compare_objects.py HEAD`, `/O1`, 674 objects): 537 identical, 120 with the same code in
  another order, 8 test objects that differ as test objects do, and 9 where one compiler helper was added and
  no function changed (`vector constructor iterator` in 5, `std::locale::id::id<0>` in 4; `dumpbin /relocations`
  shows that nothing but the helper's own unwind data refers to it). The tool's verdict is "not mechanical"
  because of those 9 helpers. The `ags.exe` of prepush's Release build is 6,959,104 bytes, the size 5.2 recorded;
  its functions were not compared.
- **Proof, GCC 13.3 in WSL** (`.compare/helpers/gcc_cmp_51.sh`: both trees built in one source and build
  directory, objects hashed, the differing ones compared function by function):

  | Build | Result |
  |---|---|
  | `-Os`, no LTO, 708 objects | 697 byte-identical; 8 test objects differ; 3 engine objects differ in bytes: `game.cpp` and `ali3dogl.cpp` in the order of their functions only, `draw.cpp` in one libstdc++ function |
  | `-O3` with LTO (Release), 17 linked programs | 15 byte-identical (the tools, `agscc`, the other tests); `engine_full_test` differs (a test); `ags`: 33 of 14,530 functions differ, text 7,943,205 to 7,943,461 bytes (+256) |

  The one function at `-Os` is `vector<unique_ptr<Bitmap>>::_M_default_append`: GCC inlined the destructor of
  the moved-from elements, which does nothing, where it called it before (93 to 85 instructions). The 33 at
  `-O3` include FreeType (`FT_Stroker_CubicTo`, `cff_get_ros`, `tt_done_blend`), SDL (`DSP_PlayDevice`) and
  `std::regex` functions, which no changed header reaches: the whole-program optimiser decides by the order of
  what it is given. None of the 33 is in the script VM, a blender or a pixel loop (the engine's own:
  `prepare_roomview_frame`, `init_translation`, `video_core_slot_init`, the four `MotionPath_GetStage*` and
  their bindings, `AssetManager::RemoveLibrary`, `RoomStruct::~RoomStruct`, ...).
- **Verified:** `prepush.py --auto` with every stage: format, helpers, layers, build lists, MSVC build and
  `ctest`, headers, libc++ (335 headers), Emscripten (`ags.wasm` linked), the Linux GCC job (1,207 tests),
  MSBuild with the Editor's NUnit tests: pass. `tidy`: see the next point. The auto-test game 2414 of 2414 on
  Software, Direct3D 9, Direct3D 11 and OpenGL.
- **The tidy gate, two things.** It reported `croom`, `objs` and `scsystem` as banned abbreviations "in a new
  name": their `extern` lines were new header lines. `Script/tidy_diff.py` no longer applies that check to an
  `extern` declaration, which repeats the name of its definition. One finding was not from this task:
  `game/world/room_object.h:71`, "invalid case style for public member `audio_speed`", on the line whose
  initializer `0b94d780b` changed from 0 to 1000 (the gate reads a changed declaration line as a new name).
  The member is `AudioSpeed` now, in `RoomObject` and in `CharacterExtras`, which has the same thing for a
  character (the user, 2026-11-15; `632e3fec5`, a first piece of 4.3; 674 objects identical). With it
  `prepush.py --auto` passes every stage.
- **Not compiled by any local build:** `platform/ios/acplios.cpp` (the keyword of one forward declaration
  removed), and the macOS and Android builds, whose changed files are the shared engine sources that the Linux
  and Emscripten stages compile.
- **`#pragma once` was not everywhere, and nothing checks it.** Nine first-party headers lacked it; one of
  them had an include guard instead. `device/mousew32.h` and `platform/base/sys_main.h` got it with the engine
  commit, because their second inclusion failed the build; the other seven in `9078a8c83` (the user,
  2026-11-15: all of our code uses it): `gfx/ogl_headers.h`, `platform/base/mobile_base.h`,
  `Common/data/data_helpers.h`, `Compiler/preproc/preprocessor.h`, and `diagnostics.h` (which had a guard),
  `pipedprocess.h` and `test/spriteimport_env.h` of the tools. `compare_objects.py` on that commit: 657 objects
  identical, 17 with the same code, "mechanical change"; prepush with every stage ran on the tree that has it.
  The two `resource.h` files
  (`Engine/resource`, `Editor/AGS.Native`) are left: Visual Studio's resource editor writes them and `rc.exe`
  reads them.
- **Also found:** two source files have a second block of includes in the middle, left by the folds of 5.3
  (`game/game.cpp`, `game/dialog/speech.cpp`); outside the engine, `extern` in source files:
  `Editor/AGS.Native` 61, `Common` 5 (4 of them Allegro's blender functions), `Compiler` 2, `Plugins` 2.
- **Commits**, in the order that keeps each one passing its checks: `92a98be06` the tool and the tidy gate's
  rule for `extern` declarations; `2805bc661` the engine, its build lists and the 15 baseline lines, with the
  comparison results in its message; `2356f0c20` the `extern` check of `check_layers.py`; `9078a8c83`
  `#pragma once`; then the documents.
- **Lessons:** a change that only adds includes is not mechanical until the objects say so; a helper COMDAT
  that nothing references shows up as an "added function" in `compare_objects.py`, which could tell it apart
  by its relocations; GCC's objects are byte-identical when only declarations move, so a hash comparison in
  WSL is a cheap second proof, but a Release build there is LTO and only its linked programs can be compared,
  where a few dozen functions move with the input order whatever the change.

### 5.1 step 2 and 5.1a: the design

*Definition:* decide what the 203 globals become and how design data is kept apart from runtime state, before
any conversion.

**Status (2026-11-15): designed with the user, no code changed** (`fecc3d7f9`). The design and its evidence are
`RUNTIME-SPLIT.md`; PLAN.md has the tasks (5.1 steps 2 to 4 and 5.1a rewritten; 2.10, 5.8 to 5.12 and L.3 new)
and their order in "Next up".

- **Decided:** globals are placed by lifetime (`GameDef`, `Game`, `Room`, `EngineServices`); the definitions
  are kept as loaded and a live object is built from its definition; three words, `XDef`, `X`, `XState`, with
  each field declared once in a struct; the Editor's class name as the stem, room entities with the `Room`
  prefix; `GUI` with the namespace renamed `GUIUtil`, `EngineConfig`, `GameState` once `GamePlayState` is sorted
  by owner, `RoomDef` for `RoomData` with `RoomStruct` merged into `Room`; the accessors `X::Current()`; a
  component describes itself (game file methods on the records, the new savestate format from property rows)
  and today's save code is gathered into one legacy reader; the savestate format is free to change, with a
  legacy routine for older saves (C2 constrains reading only); the editor's C library stays (6.7c).
- **Changed during the review:** deriving the live class from its record instead of redeclaring fields
  (the user: fields are a struct's job); no file per save component (the user: compile time; measured at 2.4 s
  per file); the game file's methods stay on the records instead of moving to free functions (the user:
  components serialise themselves); the suffix `Def` instead of `Info` (below); no base type for the tools'
  part of the room (the two room types are a definition and its runtime
  form, not two definitions).
- **Found by a last review against the code, and corrected in both files:** `GameSetupStruct` has a member
  named `GameInfo` (the game's descriptive texts), which is also a script type frozen by C3, so the first
  draft's class `GameInfo` would have shared its name: the user chose the suffix `Def` for every definition
  (`GameDef`, `CharacterDef`...), which leaves `Info` to mean facts about a thing; the sprite cache writes `game.SpriteInfos` through a reference; the audio clip
  needs a live object because scripts hold its address; `CharacterInfo` and `CharacterExtras` both have
  `flags`; `RoomObject` repeats `RoomObjectInfo`'s fields under other types; the palette is game state, so the
  drivers are given it instead of it moving down a ring; `debug/debug.cpp` reads game state, so 12 of the 15
  exposed includes go with `EngineServices`, not 15, and 21 carry `usetup`, not 18 (the target of 110 holds);
  an in-place exchange of two `Game` objects conflicts with the pool's address map (left to 5.11); the engine
  structs' and private-member classes' save methods stay where they are until 5.12.
- **Left for the tasks:** how far the property rows go towards data-driven code (opens 5.9), the shared parts'
  names (5.1a step 2), dynamic sprites with two `Game` objects and `RestartGame()` without a restart point
  (5.11), matching lists by script name in a savestate (5.12), a precompiled header or unity builds (2.10b).
- **Found:** three defects in today's save code, read in the code and not fixed (PLAN.md open items).

### The three save defects of the design pass

*Definition:* PLAN.md "Next up" item 2 (a): fix the three defects of RUNTIME-SPLIT.md 11, a test each.

**Status (2026-11-15): done** (`1dc82bb6c`, not pushed). By an Opus 5.5 subagent in a worktree, the patch read and applied
by the supervisor.

- A character's animation volume is restored (`CharacterExtras::ReadFromSavegame` read it into a member nothing
  used and rebuilt the animation with 100; the member `cur_audio_volume` is gone); an animated overlay's wait
  counter is restored (`AnimatedOverlay::ReadFromSavegame` read it into a local); `RoomStatus::ReadFromSavegame`
  reads the walk-area count before the walk-behind count, as the writer writes them. The stream's bytes are the
  same in all three.
- Tests, in `Engine/test/savegame_components_test.cpp`, each seen failing before its fix:
  `SavegameContent.CharacterAnimationVolumeIsRestored`, `SavegameState.AnimatedOverlayWaitIsRestored`,
  `SavegameState.RoomStatusReadsTheCountsInTheWrittenOrder` (a stream with 1 walk area and 2 walk-behinds, which
  no engine writes: both limits are 16).
- **No existing save loads differently through the third fix:** the counts came with `ddc9d21b7` (2024-02-15),
  the writer has had no version branch since, and `MAX_WALK_AREAS` went from 15 to 16 a month before; read in
  the history, not tried with saves. Through the first two, a save now restores what it holds.
- **Checked on the way** (RUNTIME-SPLIT.md 11): `init_object_states`' double assignment is redundant, not a
  defect; `move_object` on a moving object leaks the move list and leaves `Object.MotionPath` stale;
  `GetObjectIDAtRoom` tests against the scaled size; `RoomStatus::ReadFromSavegame` does not check its counts
  against the fixed arrays. Open (PLAN.md open items).

### 5.1 step 2: `EngineServices`

*Definition:* the globals that live as long as the process become members of one struct reached through
`EngineServices::Current()`; the engine's config moves to the host ring with it. *Done when:* the layering
baseline is 110 or less and these globals are reached only through the accessor.

**Status (2026-11-15): done**, 10 commits (`b8ac51d20`..`59b5d7092`, the save fixes among them); prepush
passes every stage; not pushed.
Designed and supervised by Fable 5.2, the batches by four Opus 5.5 subagents and one Sonnet 5.5 (the
measurement), each batch built once.

- **The design, where it differs from PLAN.md's text.**
  - `EngineServices` is a plain struct in `Engine/platform/base/engine_services.h` (host ring, global namespace
    like `EngineConfig` and `AGSPlatformDriver`): `Version`, `Config` (the `EngineConfig`, by value), `ResPaths`,
    `VoiceAvail`, `SeparateMusicLib`, `TextLanguage`, `TextLocaleName`, `Platform`, `GfxDriver`, `Assets`, the
    loop flags (`SwitchingAwayFromGame`, `SwitchedAway`, `GameUpdateSuspend`, `WantExit`, `AbortEngine`,
    `ProperExit`), `LogScriptRTTI`, `LogScriptTOC`. The engine's own instance is a static of
    `engine_services.cpp` and `_current` is initialized with its address, a constant, so `Current()` is valid
    before any dynamic initialization, as the globals were; `SetCurrent()` is for tests.
  - **"Every ring can include it" was wrong for two rings.** The host ring is above `util` and `debug` and beside
    the script VM. The VM does not need it. `util/timer.cpp` (the frame wait loops read the loop flags) and
    `debug/debug.cpp` include it: two new baseline lines, with the reason that both already include the host's
    `agsplatformdriver.h`. A struct of forward-declared pointers in the base ring would have had no such lines,
    and could not have held the config by value.
  - **The sprite cache stays a global until step 3.** `SpriteCache spriteset(game.SpriteInfos, ...)` keeps a
    reference to a vector of the game struct, which it resizes and writes for dynamic sprites, and
    `texturecache(spriteset)` in `draw.cpp` binds to it during static initialization: a pointer in the struct
    would be null at that moment, and an owner in the struct would have to own the sprite table too, which is
    step 3's question (`GameDef` and `Game`) and 5.11's (dynamic sprites per `Game`).
  - **The palette: a pointer given once, not a call per change.** `IGraphicsDriver::SetIndexedPalette(const RGB
    *)`, stored in `GraphicsDriverBase`, called in `main/graphics_mode.cpp` where the driver is created. The
    three hardware drivers convert 8-bit bitmaps with it and no longer include `game/render/draw.h`. About ten
    places change the palette in place; a call at each would be ten chances of a stale copy.
  - **Use sites:** one use in a function is `EngineServices::Current().Member`; more than one,
    `EngineServices &services = EngineServices::Current();` as the first statement and `services.Member`.
    Always the reference to the struct, never a copy of a member pointer (the drivers and the asset manager are
    created and destroyed while the engine runs).
- **The batches**, each kept as a snapshot `refs/wip/51s2/<name>` made with `git stash create` (no branch,
  index or working tree change) until the commits were cut along them:
  1. `prep`: the display setup types (`WindowSetup`, `DisplayModeSetup`...) from `main/graphics_mode.h` to
     `gfx/display_setup.h`; `eScriptSystemOSID`, `RuntimeBehaviorSwitch`, `SkipSpeechStyle`, `SpeechMode` to
     `platform/base/engine_defines.h`; `[rename]` `GameSetup` to `EngineConfig`; `[move]` `main/game_setup.h` to
     `platform/base/engine_config.h`; 11 includes of lower-ring files switched or dropped. Baseline 143 to 111.
  2. `moves`: `scriptExecutor` defined in `script/scriptexecutor.cpp`; `eip_guinum`, `eip_guiobj` in
     `debug/debug.cpp`, declared in `debug/debugger.h`. Baseline 107.
  3. `services`: the struct, `Script/use_context.py`, 656 uses of 14 globals in 41 files (148 direct, 508
     through the local in 113 functions), the definitions and `extern` lines deleted. Baseline 97.
  4. `savefix`: the three save fixes above, applied on top.
  5. `state`: the palette; `voice_avail`, `separate_music_lib`, `enable_antialiasing` and the text language out
     of `GamePlayState`. Baseline 94.
  6. `final`: four lines for the tidy gate and one for `check_helpers.py` (below).
- **`Script/use_context.py`** (864 lines): a tokenizer that skips comments, literals and preprocessor lines, a
  brace tracker that tells function bodies from namespace, class and initializer blocks and follows `#if`
  branches; a use in a `[&]` lambda goes through the local, in any other lambda or in a class defined inside a
  function it is direct; parameters, locals and class members of the same name are left alone; `--dry-run`,
  `--check`, `--self-test`. The context's type, accessor, local name, header and name map are one table entry:
  step 3 adds `Game` and `Room`. **A tool proved on three files was not proved here either:** on the whole tree
  it turned the member `SavegameDescription::EngineVersion` into the global's replacement in a copy
  constructor; found by reading the diff, and the tool knows class members since.
- **What left `GamePlayState`.** `voice_avail` and `separate_music_lib` described the running engine's packs
  and were carried around a restore by `PreservedParams::SpeechVOX` and `MusicVOX`, which are gone. The save
  keeps its slot: the reader reads `separate_music_lib` and drops it, the writer writes the engine's value
  (test `SavegameContent.RestoreKeepsTheRunningEnginesMusicPack`). `enable_antialiasing` was a copy of
  `Config.AntialiasSprites`, which nothing writes after the config is loaded: `ShouldAASprites()` reads the
  config and is out of line (`game_state.h` must not include the config, which brings SDL). The text language
  and its locale name are members; `SetGameTextLanguage` is a function of `game/translation.cpp`.
  Two edges: a plugin whose restore callback asks whether the music pack is there now gets the engine's answer,
  not the save's (no engine code does); after a failed restore the engine's value stays instead of the save's.
  `unload_game` no longer resets the four values; `InitGameState` and `engine_init_game_settings` set them when
  the next game starts.
- **Proof of the mechanical batches, MSVC** (`compare_objects.py`, `/O1`, 674 objects). `prep` against HEAD: 19
  objects differ, exactly the 19 sources that name `usetup`, because MSVC puts a variable's type into its
  symbol (`?usetup@@3UGameSetup@@A`). Against "HEAD with only the word renamed" (a commit object made by
  `.compare/helpers/mk_rename_ref.py`): 652 identical, 22 with the same code, "mechanical change". `moves`
  against `prep`: "move: 0 functions changed" (the global's initializer went from one object to the other).
- **The conversion is not mechanical, by design:** 39 objects, 337 functions changed at `/O1`. Not among them:
  the script VM, `Engine/gfx` and `Common/gfx` (the software renderer and the blenders), `Common/util`, the
  sprite cache, the audio mixing.
- **Measured, MSVC x64 `/O2` without `/GL`** (cl 19.44; the four changed objects on or near a hot path,
  compiled from the `moves` and `services` snapshots with the Release flags, `dumpbin /disasm` compared function
  by function; scripts and tables in `.compare/perf51`):

  | Object | Instructions | Bytes | Functions changed |
  |---|---|---|---|
  | `game/render/draw.cpp` | 37,271 to 37,660 (+1.04%) | 136,149 to 137,763 (+1.19%) | 66 of 2,131 |
  | `game/render/screen.cpp` | 3,552 to 3,599 (+1.32%) | 13,252 to 13,544 (+2.20%) | 23 of 205 |
  | `util/timer.cpp` | 643 to 647 (+0.62%) | 2,440 to 2,454 | `WaitForNextFrame` |
  | `media/audio/sound.cpp` | 5,329 to 5,333 (+0.08%) | 18,373 to 18,395 | 2 of 458 |

  The functions that run once per drawn object (`prepare_objects_for_drawing`, `prepare_characters_for_drawing`,
  `prepare_and_add_object_gfx`, `construct_object_gfx`, `sync_object_texture`, `add_to_sprite_list`,
  `draw_sprite_list`) are byte-identical. A function with the local loads `_current` once at entry and reads
  members through a register; in `render_to_screen`, `put_sprite_list_on_screen` and `draw_gui_controls_batch`
  that replaced a load of the global inside the loop by none. **Two loops reload `_current` per iteration:** the
  per-GUI loop of `draw_gui_and_overlays` (two uses, from single-use helpers inlined into it) and the loop
  condition of `ShakeScreen`. A micro-benchmark of the pattern (100 million virtual calls, the pointee in
  another translation unit): the global 1.42 to 1.45 ns per call, `Current().Member` per iteration 1.64 to 1.71,
  a held reference 1.43 to 1.46. So the cost was about 0.2 ns per reload, twice per GUI per frame. **Moved out
  of the loops** (the user, 2026-11-15): a helper inlined into a loop loads the pointer again, whatever local
  its caller has, so the helpers take the services from the caller: `recycle_render_target`,
  `recreate_drawobj_bitmap` and a second `CreateCompatBitmap` have an `EngineServices &` first parameter, and
  `ShakeScreenState` holds the reference as a member. Checked in the `/O2` object
  (`.compare/perf51/verify_loops.py`): `draw_gui_and_overlays` loads `_current` once, at its entry, and none of
  its three loops does (491 instructions; 488 before the conversion, 494 after it); `ShakeScreen` loads it
  once, before its loop. This is the first use of what step 4 makes the rule: the context as a parameter.
  Most of the growth in instructions is not loads: MSVC now inlines
  `recycle_ddb_bitmap` and `CreateCompatBitmap` at six sites (+23 to +46 instructions each, the executed path
  about the same); why its inliner decided so was not found.
- **Measured, GCC 13.3 `-O3` with LTO** (the linked `ags` of `moves` and of `final`, in WSL): text 7,942,301 to
  7,945,361 bytes (+0.04%); 1,470,249 to 1,470,758 instructions over all functions (+0.035%).
  `ScriptExecutor::Run(int)` has 2,718 instructions in both, and its diff is the name of the neighbour of its
  jump tables. 902 functions differ in instructions by `.compare/helpers/gcc_exe_code_51s2.py`, many with equal
  counts: the new virtual method moves the vtable offset of every later `IGraphicsDriver` call, and LTO moves a
  few dozen functions with any change of input (5.1 step 1). The functions that differ have 487 instructions
  fewer in all.
- **Compile time** (2.10; BASELINE.md "compile time", "After 5.1 step 2"; two clean builds each): MSVC total
  1685.5 and 1687.8 s against 1731.4 and 1676.4 before, median per object 2.62 and 2.57 s against 2.70 and
  2.59: inside the spread. GCC: the first reading was disturbed (`Common`, untouched, 10% slower than in the
  second); the second is 1625.4 s against 1603.9 and 1585.3 (+1.3% to +2.5%), `Engine/game` 460.6 s against
  464.8 and 459.6. `script_api` took 123.2 s against 108.4 and 108.9 with GCC, which the step does not explain
  (none of its files includes the new header): to read again in 2.10b. 47 source files and no header include
  `engine_services.h`.
- **Verified:** `prepush.py --auto` with every stage: format, helpers, layers (94), build lists, the MSVC build
  and `ctest`, tidy, headers, libc++ (338 headers), Emscripten (`ags.wasm` linked), the Linux GCC job (1,211
  tests), MSBuild with the Editor's NUnit tests; `--only sanitizers` (ASan, UBSan and leaks on the unit tests and
  the auto-test game): no finding. The auto-test game 2414 of 2414 on Software, Direct3D 9, Direct3D 11 and
  OpenGL, with the project at tag `draconian-auto-test-3`.
- **The first prepush run failed two stages**, both fixed: `helpers` took `EngineServices::Current()` for a
  copy of `Directory`'s (listed in `check_helpers.py`'s `KNOWN`: the accessors of the contexts); `tidy` reported
  four old lines that the conversion touched (`push_back(make_pair)`, `reset(new)`, a C-style cast, the unused
  parameter `game` of `ApplyBehaviorOptions`, whose name is commented out now).
- **A false alarm worth knowing:** the first auto-test run showed 5 failures in the character placement tests
  on every renderer. The local export of the test project (`.compare/proj/ags4/auto-test`) was older than the
  tag; `.compare/helpers/run_autotest4.sh` now takes the project directory, exported from the tag.
- **Not compiled by any local build:** `platform/ios/acplios.cpp` (1 use, 2 includes), `platform/android/
  acpland.cpp` and `platform/osx/acplmac.cpp` (an include each), the `BUILD_STR` and
  `AGS_SEARCH_FOR_GAME_ON_LAUNCH` branches of `main/engine.cpp` and `main/main.cpp` (4 uses), the mobile branch
  of `main/graphics_mode.cpp` (1 use); the Xcode project's edit (`engine_services.cpp` added,
  `game_setup.h` renamed) was not opened in Xcode. Not run: a game with 8-bit colour on the hardware drivers
  (the path `SetIndexedPalette` serves), the corpus game.
- **Left:** `util/timer.cpp` is frame pacing that needs the host (five baseline lines) and would be at home in
  the host ring; `asset_helper.h`'s host half; `ApplyBehaviorOptions`' unused parameter; `ResourcePaths::
  VoiceAvail` beside `EngineServices::VoiceAvail`; `AGSPlatformDriver::GetDriver()` beside
  `EngineServices::Platform`.
- **Lessons:** a ring table has to be read before a sentence like "every ring can include it" is written; a
  global whose constructor takes a reference to another global is not a service until that reference has an
  owner; a rename of a type shows up in every object that names a variable of that type (MSVC), so a
  `[rename]` is proved against a base with the rename applied; snapshots by `git stash create` under
  `refs/wip/` let several agents build on one working tree in turn and keep the batches apart for the commits;
  the tidy gate reads a reformatted old line as new, so a conversion pays for the lines it touches.

### 5.1 step 3: `GameDef`, `Game`, `Room`

*Definition:* the globals of one play-through become members of `Game`, the room-loaded ones of `Room`, the
rest of the process-wide ones and the sprite cache of `EngineServices`; `GameSetupStruct` becomes `GameDef`.
*Done when:* no `extern` of mutable state in an engine header but the contexts and a list of exceptions in
`Script/check_layers.py`; the median compile time per file not higher than before.

**Status (2026-11-16): the plan's text is done; committed, not pushed** (`26a9122bb`..`0501021fe`, 20
commits: the tool, the rename in three, a commit per batch, two for the tidy gate, the documents). The
commits were cut from one snapshot per batch (`refs/wip/51s3/*`, made with `git stash create`, deleted
since) by `.compare/helpers/51s3/commit_51s3.py`, which keeps the documents out of the code commits. Designed and
supervised by Fable 5.2; the batches by Opus 5.5 subagents (the tool, `core`, `room`, `world`, `ui`, `script`,
`services`, `exceptions` and `sprites`, `hot`, `roomfields` and `viewports`, `gamedef-lists`) and Sonnet 5.5
ones (the rename, the probe, the code comparison, the tidy fixes), each batch built once. The user built the
tree and ran a game on it after `hot`. The compile-time cost is real (median per object +5%, below) and
accepted by the user. The `linux`, `emscripten` and `msbuild` stages, left open for the last six commits (the
tidy fixes and the three batches of 2026-11-16), passed on `ec0098a2a` later that day (`ags.wasm` linked;
1,218 tests under GCC; 5 solutions and the Editor's NUnit tests); pushed, 111 commits
(`ffa8705f4..ec0098a2a`), and CI's `Verify` and `CI` runs passed.

- **The design, where it was decided here** (RUNTIME-SPLIT.md 2 and 9 hold the reasons):
  - `class Game : public GameDef` and `class Room : public RoomStruct`: the definition and the live state stay
    one object until 5.1a gives an entity a live copy, so `game.chars` reads as before through `Game &game`,
    each use was converted once, and `GameDef::Current()` waits for the first kept definition.
  - The contexts have headers of their own (`game/game_context.h`, `game/world/room_context.h`), not
    `game/game.h`. A probe decided how members are held: today's module headers for every member type, forced
    into the 120 sources that would use the contexts, made those 28% slower to compile (+0.95 s each, `Engine`
    +17%, all +8%; the files without it +4%). So: by value from light headers (the `GameDef` base, `Play`,
    state structs of plain values declared in the context header, `std::vector`s of forward-declared types
    with the constructor and destructor out of line), a reference member where only a module header defines
    the type (`Game::Scripts`, `Room::TempState`, `EngineServices::Sprites`). The plan's "about 335 files"
    counted the word `game` in include paths: `game/game.h` has 101 includers, 73 files named `game` or `play`.
  - The loose globals are grouped: `RoomChange`, `Speech`, `LipSync`, `TextLayout`, `Cursor`, `BuiltinDialogs`,
    `Scripts`, `Handles`, `Events` in `Game`; `Input`, `Debug` in `EngineServices`.
  - The sprite cache: `SpriteCache` takes its table and callbacks after construction (`SetSpriteInfos`,
    `SetCallbacks`, a table of its own until then; two unit tests, one seen failing first); the services own it;
    `init_sprite_cache()` attaches the game's table as the second statement of `initialize_engine`; the texture
    cache of `draw.cpp` no longer binds during static initialization.
- **The batches** (uses converted by `Script/use_context.py`, direct form + through the local):
  1. `rename`: `GameSetupStruct` to `GameDef` (equal to a word replacement of HEAD but two re-wrapped lines),
     the files to `game_def.h/.cpp` (`compare_objects.py`: mechanical, 3 objects moved), the base folded in.
     The fold is not byte-mechanical: the member offsets are the same (checked in `GetCharIDAtRoom`), MSVC
     `/O1` generates other code in about ten functions that read both former halves (only that one was
     disassembled); `tools_test` now compiles `main_game_file.cpp` too.
  2. `core`: `game` 1,020 uses, `play` 1,510, 73 files. Two macros hid `play` (`FONT_NORMAL`, `FONT_SPEECH`):
     removed, written out.
  3. `room`: `thisroom`, `croom`, `objs`, `troom`, `roomscript` and six more, 689 uses, 25 files.
  4. `world` with dialog: 47 globals, about 980 uses, 53 files. `loaded_game_file_version` stays a value of its
     own (`Game::LoadedDataVersion`): `--tell data` prints it after the pre-read, when it is still undefined.
  5. `ui`: 29 globals, about 530 uses; `CursorGraphicState` moved to a light header. Corrected in the next
     batch: three "state" values of the built-in dialogs were constants (`constexpr` in `csci_dialog.h` now),
     and the init functions of `game_init.cpp` take `Game &`, not `GameDef &`.
  6. `script`: script modules and callbacks, handle arrays, events, `ScSystem`, audio channel objects, the
     palette, about 450 uses. `ScriptEventCb` is `const`. No `"system"` export by address exists.
  7. `services`: start-up values, input state, debugger state, `GameScaling`, 27 globals, about 310 uses; the
     layering baseline 94 to 92.
  8. `exceptions`: `EXTERN_ALLOWED` in `check_layers.py`, 41 variables (8 constants, 24 stateless script
     managers, 5 of the script ring, 4 crash handler values, `pluginReaders`); the check fails on another
     `extern` variable in an engine header and on a stale entry (both seen failing). `extern` lines in engine
     headers: 190 to 41. `gl_SysConfig` and `pluginsWantingDebugHooks` are services members,
     `roomBackgroundBmp` a static of `draw.cpp`. The design said 26 `ccDynamic*` managers; there are 19.
  9. `sprites`: 164 uses. Four savegame tests crashed until their fixtures attached the table: they had relied
     on the old static being bound to the game's table from process start.
  10. `hot`: about 45 helpers of the draw, update, walkable-area, hit-test, overlay and input paths take the
      context from their caller (`Game &`, `Room &`, `EngineServices &`, in that order); the transition
      classes hold the references.
  11. `roomfields` (2026-11-16): the fields of `GamePlayState` that describe the room on screen are members
      of `Room` (`BgFrame`, `BgFrameLocked`, `AnimBackgroundSpeed`, `WalkableAreasOn`, `EnteredAtX`,
      `EnteredAtY`, `EnteredEdge`, `BgModified`, `MaskModified`, `ScriptFinished`, `LoadedWidth`,
      `LoadedHeight`; about 110 uses), reset by `Room::ResetPlayState()` beside the one place that rebuilds the
      play state (`unload_game`). The Game State save component keeps its byte order and reads into the room;
      where each value is set, reset, saved and restored relative to the room load was traced per field and is
      the same (room loading assigns only the `RoomStruct` base). **`room_width` and `room_height` are not the
      room's `Width` and `Height`:** they are 0 until the first room is loaded and after `unload_game`, while
      the `Room` object starts at 320x200 and keeps the last room's size, so `game.room_width` read in
      `game_start` would have gone from 0 to 320; they moved as they are, under names that say so.
  12. `viewports` (2026-11-16): `GameViewports` (`game/render/viewport.h`), 32 bodies moved verbatim from
      `GamePlayState` with ten data members, held as `Game::Viewports`; 184 call sites in 29 files; reset
      beside the play state's; the save component's sequence and `DoBeforeRestore`/`DoAfterRestore` unchanged.
      `GetGlobalTransform` reads the shake offset from the game.
  13. `gamedef-lists` (2026-11-16): `GameDef` holds `Views`, `Dialogs`, `Guis`, the six control lists and the
      compiled scripts; the loader reads into them (`LoadedGameEntities` keeps `CharEx`, the GUI version, the
      plugin infos and the sprite flags); `Game` lost its own lists. `DialogTopic` and `ViewStruct` are
      forward-declared in `game_def.h` and `GameDef`'s special members are defined in `game_def.cpp`.
      `InitGameState` no longer copies the lists (they were copies: `ents` is const, so `std::move` copied).
      The compiled scripts died at the end of `load_game_file`; they are kept until `unload_game` now: about
      1.6 MB for the auto-test game (669,504 bytes of code), which a second `Game` from the `GameDef` needs.
      The GUI control lists are freed at `unload_game` now; before, the next load replaced them.
- **`Script/use_context.py`** (864 to about 1,300 lines): the contexts `game` and `room`; a global that is the
  context itself (`game`, `thisroom`); a local's name that is taken means the direct form; incremental runs
  (a later batch reuses the declaration or turns direct forms into the local; proved equal to one run on a copy
  of the tree, and idempotent); **a use inside a loop takes the local** (added after `core` left
  `chan_id < Game::Current().numGameChannels`; 23 functions). Two misreadings found by the batches and fixed
  with a self-test each: `x > dialog[i]` read as the end of a template type, and a later declarator of
  `int a = 0, b = 0, win_y = ...;` read as a use. A skipped function cannot hide: the global is deleted and the
  compiler rejects it.
- **Measured, MSVC x64 `/O2` without `/GL`** (instructions, nothing timed; scripts in the session's scratch
  directory, method of step 2). After `room`, 13 objects: `draw.cpp` +0.38%, `object.cpp` +3.1%,
  `walkable_area.cpp` +6.2%, `update.cpp` -4.6%, `game_run.cpp` -3.1%: a function that holds one reference
  instead of addressing `game` and `play` many times is shorter (`doNextCharMoveStep` 197 to 117). The cost was
  step 2's pattern, a helper inlined into a per-entity loop reloading `_current` (seven loops). After `hot`, 19
  objects: 139,914 instructions before the step, 139,516 after the conversions, 139,841 after `hot` (-0.05%);
  no per-frame or per-step loop loads a context pointer in its own body; what remains is on rare branches or
  in functions declared in Common or bound to the script API. GCC was not compared.
- **Compile time, MSVC: the step costs 2.4% of the build and the criterion is not met** (BASELINE.md "After
  5.1 step 3"). On an idle machine, before, after, before, after: total 1,728 and 1,717 s against 1,773 and
  1,754 s; median per object 2.57 and 2.61 against 2.76 and 2.68 s (+5.1%); the 95 engine sources that
  include a context header +7.3% (0.27 s each), the 160 other engine sources +1.6%, the sources outside
  `Engine` +0.9% (mostly `main_game_file.cpp` compiled a second time, into `tools_test`). A first reading,
  taken the evening before with the machine in use, was worthless: three builds of the unchanged tree
  differed by 26%, and by a control group it showed no cost at all. The cost is the context header's
  includes (`game_def.h`, `game_state.h`, `viewport.h` reach every user of `Game`); `Play` and `Viewports`
  held through reference members would take two of them out, at one more load per use. By what each of the 95
  sources included before (`/showIncludes`, `.compare/helpers/51s3/ct_why.py`): the 53 that already saw both
  `game_state.h` and the game struct pay 0.08 s each, the 42 that saw one or neither carry 21.5 of the 26 s
  (the 19 that saw neither named a global from a light header, such as `displayed_room` or `guis`). The user
  accepts the cost (2026-11-16); reference members are decided against, and PLAN.md 2.10b has the order of
  what lowers compile time from here. GCC not measured (the user).
- **Verified:** `prepush.py` with every stage on the tree after `hot`: format, layers, build lists, the MSVC
  build and `ctest`, headers, libc++ (341 headers), Emscripten (`ags.wasm` linked), the Linux GCC job (1,218
  tests), MSBuild with the Editor's NUnit tests pass; `helpers` and `tidy` failed (the two new `Current()`
  accessors, two comments; 32 diagnostics on old lines the conversion touched) and were fixed in 27 files.
  A second run, stopped by the user, passed format, helpers and layers on the fixed tree. The last three
  batches (2026-11-16): the MSVC build, `ctest` (1,218), the header check, the libc++ check of all 341
  headers, format, layers and build lists, by their agents. **The auto-test game on the finished tree: 2414 of
  2414 on Software, Direct3D 9, Direct3D 11 and OpenGL** (the project at tag `draconian-auto-test-3`, built
  with the tree's tools).
  `format`, `helpers`, `layers` and `tidy` on the final tree (2026-11-16): one tidy finding, on `GameDef`'s
  move constructor, which is defined out of line now and is read as a function that must not throw; it is not
  `noexcept`, as before (a `std::map` member's move may allocate), so the line says so and silences the check.
- **Not verified:** the `linux`, `emscripten` and `msbuild` stages on the tidy fixes (ten renames,
  `RBSwitchNames` to `kRBSwitchNames`, six named casts, of which the two `reinterpret_cast`s in
  `agsplugin.cpp` were chosen without reading the types; they compile with MSVC and pass the tidy gate) and on
  the last three batches (`Editor/AGS.Native` constructs a `GameDef`, whose special members are out of line now: read in its
  project, not built); no sanitizer run; no `compare_objects.py` beyond the rename; the GCC comparison of the
  linked engine; the corpus game; macOS, iOS, Android (one edit in an Android-only branch of
  `main/engine.cpp`); a plugin that asks for the debug hook.
- **Found on the way** (PLAN.md open items): `DialogOptions::RunKey` runs the key-press callback where it
  prepared the text-input one (upstream `ags4` too); `SetSpriteNum` resets every animating overlay's image on
  every frame.
- **Lessons:** a count by `grep -w` of a word that is also a directory name is not a count of uses; a probe
  with today's headers settled in half an hour what the design left open; macros hide globals from a
  token-level tool; a tool rule ("a use in a loop takes the local") is cheaper than a list of loops to fix by
  hand, and what it cannot see (a helper inlined into a loop) needs the disassembly; a compile-time reading
  needs a quiet machine and nothing started beside it, and when the user changes what a running agent does,
  the agent is stopped, not messaged.

### 5.1a step 1: `Character`

*Definition:* PLAN.md 5.1a step 1: one live list in `Game` replaces `game.chars` + `charextra`; the
`Character_*` functions take `Character *`; `GameDef`'s characters are not written after load; first an alias
and the signatures, then the class; `CharacterInfo` becomes `CharacterDef`; with 4.3 for the two structs
(5.1a point 6).

**Status (2026-11-16): done, 17 commits (`f47b8ccb4`..`7347023cb`), not pushed**, cut by
`.compare/helpers/51a1/commit_51a1.py` from one snapshot per batch (`refs/wip/51a1/*`, deleted since:
`prep-flags`, `prep-chars`, `prep-alias`, `class`, `fields`, `names-types`, `names-common`, `names-engine`,
`fieldnames`, `trim`, `cleanup`, `runners`; the tool, the tidy fix, the prepush fix and the documents are
commits of their own; 88 files, of them 64 under `Common`, `Engine`, `Tools` and `Editor`). Designed and supervised by Fable 5.2 (`.compare/briefs/brief-51a1-*.md`); the batches by Sonnet 5.5
`medium` (`prep`, `names`, `fieldnames`, `trim`, the code comparison) and Opus 5.5 `high` (`class` and
`fields`, one agent; the rename tool), each batch built once. **Compile time: no measurable change**
(below). **Open:** the GCC comparison of the linked engine.

- **The design, where it was decided here** (RUNTIME-SPLIT.md 2, "What 5.1a step 1 built"):
  - **No layout was frozen**, which the old comments still claimed: `AGSCharacter` is opaque to plugins, and
    scripts reach one field by offset, through `CCCharacter`. So fields could move between the structs.
  - **The game file had stopped holding the play-only fields long ago**: `ReadFromFile` skips twelve slots as
    `[UNUSED]` and writes zeros (`prevroom`, `wait`, `idleleft`, `activeinv`, `blinkinterval`, `blinktimer`,
    `blinkframe`, `z`, `walkwait`, `loop`, `frame`, `walking`; `walkwaitcounter` never had a slot). They moved
    to the state with no reader change.
  - **Three definition fields were outside the record**: blend mode, graphic anchor and graphic offset were
    read into `CharDataEx` and copied into `CharacterExtras` at init. They are fields of `CharacterDef` now,
    read into directly; `CharDataEx` and `LoadedGameEntities::CharEx` are gone. The defaults were equal, and
    the copy ran for every game (the loader always sized the side list), so a game file without the extension
    behaves as before.
  - **`Game::Characters` hides `GameDef::Characters`.** `GameDef::chars` was renamed `Characters` first, as a
    `[rename]`; when `Game` got its own `std::vector<Character> Characters`, every `game.Characters[i]` of
    the engine meant the live list without a text change, and a write to the definitions through a `Game &`
    cannot compile into existence by oversight. The definitions are read through `game.Def()`, in one place
    (`InitGameState`). `GameDef::Current()` was not needed and was not added.
  - **Behaviour on the class, data in the structs**: the methods of `CharacterExtras` are `Character`'s,
    without their `ch` parameter; the three methods of `CharacterInfo` that only the engine defined
    (`get_baseline`, `get_blocking_top`, `get_blocking_bottom`) and its three predicates on play-only fields
    left Common. Seven free functions lost their `CharacterExtras *chex` parameter.
  - **One header, one source fewer**: `character_extras.h/.cpp` merged into `character.h/.cpp`,
    `character_info_engine.cpp` is `character_update.cpp`, `Common/game/character_info.{h,cpp}` are
    `character_def.{h,cpp}`.
- **The batches:**
  1. `prep`, three `[rename]`s: `CharacterExtras::flags` to `RuntimeFlags` (11 places, found by type),
     `GameDef::chars` to `Characters` (186), the engine's `CharacterInfo` to `Character` through an alias
     (546; the alias was needed in six headers, two more than the forward declarations).
     `compare_objects.py`: mechanical, 672 objects identical.
  2. `class`: `class Character : public CharacterInfo, public CharacterExtras`, the live list, `chex` folded
     away; 27 files. Two methods' parameters would have shadowed members (`SetLockedView`, `RunFrameEvent`:
     MSVC does not warn). The agent listed every `GameDef &` in the engine and every `GameDef` method that
     names the characters: all run before the live list is built. One difference in moment: the definition
     part of a live character is cleared at the `Characters.clear()` of `unload_game`, earlier than the
     `GameDef` reset that cleared it before; nothing reads a character in between.
  3. `fields`: the thirteen fields to the state, `CharDataEx` into the definition; 9 files. Inside `Character`
     the name `BlendMode` is the member, so the type is written `AGS::Common::BlendMode` there.
  4. `names`: the two type names (a whole-word replacement of the snapshot before it, shown by a script, but
     two history comments rewritten), then the Common move and the engine merge and move
     (`compare_objects.py`: "3 objects moved, code identical; 15 functions moved between objects, 0 changed").
  5. `fieldnames`, PLAN.md 4.3 for the two structs: 78 fields by `Script/rename_fields.py` with the map
     `.compare/helpers/51a1/fieldnames.tsv`, 37 files, no refusal, nothing left "by hand", a second run
     "nothing to do"; two lines under `#if (AGS_PLATFORM_DEBUG)` in `draw.cpp`, which no Release unit
     compiles, were converted by hand from the tool's list; 20 comment lines follow.
     `compare_objects.py`: mechanical, 671 objects identical. The names are the script properties' where one
     exists; decided with the user: `AnimWait` (was `wait`) and `WalkAnimWait` (`animwait`), `Zoom` (not the
     script's `Scaling`: room objects have the field too), `TintLevel` and `TintLight` (`tint_light` is also
     the light level); `ID`, not `Id` (29 public members against 2).
  6. `trim` (2.10b item 3): `game_state.h` included the character header and named nothing of it, so every
     user of a context got it; `inv_window.h` and `room.h` included the definition for a parameter type;
     `game_def.h` forward-declares `CharacterDef` now. First-party translation units that see
     `game/world/character.h`: 104 to 34 of 451; `game/character_def.h`: 119 to 40. Two sources gained the
     include they had relied on (`cc_character.cpp`, `agsplugin.cpp`), three in Common for `game_def.h`'s.
  7. `cleanup` and `runners`, by the supervisor: comments of the merged header, `tidy_diff.py`'s reserved
     names (`chex` gone); `compare_builds.py` and `ci/corpus/run.py` pass `--windowed --background`.
- **`Script/rename_fields.py`** (new, 1,342 lines; Opus 5.5 in a worktree): renames data members by a map of
  `Struct::old<TAB>New`, finding each reference through libclang's Python bindings (`clang==19.1.7` with
  Visual Studio's `libclang.dll`; the venv is `.compare/renameenv`) over `compile_commands.json`, the units
  chosen by `clang-scan-deps` closure. It refuses a new name that a parameter would capture, that would hide
  a type used in a member function, or that a sibling base has; lists references in macro bodies, dependent
  ones in templates, comments, and code no unit compiles; `--self-test` has 32 checks. `clang-rename` is in
  the same LLVM directory and was not used: no collision checks, silent about macro bodies, no report. Its
  trial on six awkward fields (`x`, `flags`, `view`, `name`, `defview`, `room`): 449 references in 26 files,
  the tree built with no hand edit, and a token-level diff showed nothing else changed. Limits: template
  instantiations are not walked; token pasting is not found.
- **Measured, MSVC x64 `/O2` without `/GL`** (instructions and bytes of 15 objects, `prep-alias` against
  `fields`; nothing timed; scripts in the session's scratch directory, method of 5.1 steps 2 and 3):
  - a character is 752 bytes before and after (392 + 360 in two arrays; 376 + 232 + the 144-byte graphic
    space in one object);
  - the per-character functions have the same or fewer instructions: `UpdateCharacterMoving` 184 to 170,
    `UpdateCharacterAnimating` 185 to 176, `UpdateCharacterTurning` 112 to 106,
    `prepare_characters_for_drawing` 149 to 140, the loop of `update_character_move_and_anim` 37 to 35 (one
    pointer stepped where two were); `Character::UpdateEffectiveValues` 11 to 12 is the one growth;
  - no loop gained a load of a context pointer; about 68 `Character_*` script functions lost theirs (no
    lookup of the extras by index);
  - the state's fields sit at offset 376 and up, so their accesses take a 4-byte displacement where 1 byte
    did: more code bytes in those functions (`UpdateCharacterAnimating` +72, `construct_char_gfx` +46), not
    more instructions. `character.cpp` -3.6% bytes, `character_update.cpp` +2.0%;
  - `game_init.cpp` +3,900 instructions: the copy constructors and vector code that build the live list at
    game load.
  The four `Character_LockView*` script functions grew by about 45 instructions each (a changed inlining
  decision, not traced). GCC was not compared.
- **Compile time, MSVC** (BASELINE.md "After 5.1a step 1"; `ec0098a2a` against `7347023cb` in worktrees,
  before, after, before, after, on an idle machine with nothing beside it): total 1,687.6 and 1,658.5 s
  against 1,703.4 and 1,652.9 s (+0.3% of the averages), median per object 2.59 and 2.58 against 2.63 and
  2.56 s (+0.3%), wall-clock 202.7 and 198.7 against 204.3 and 197.9 s. The readings of one side differ by
  1.7% and 3.0%, so there is no measurable change: the class made `character.h` heavier and the trim took it
  out of 70 translation units. GCC was not measured.
- **Verified:** per batch, the MSVC build, the header check and `ctest` (1,218). The auto-test game, 2414 of
  2414 on Software, Direct3D 9, Direct3D 11 and OpenGL, on the binaries of `class` and again of `fields`
  (the second run windowed and in the background: the same result). `prepush.py` with every stage on the
  finished tree: `format`, `helpers`, `layers`, `buildlists`, `build`, `headers`, `libcxx` (340 headers),
  `emscripten` (`ags.wasm` linked) and `linux` (1,218 tests) passed; `tidy` had one finding, a C-style cast
  on a changed line of `IAGSEngine::GetCharacter` (a `reinterpret_cast` now); `msbuild` failed on stale
  objects, below. After the two fixes `format`, `helpers`, `tidy` and `msbuild` (5 solutions, the Editor's
  NUnit tests) pass; the other stages were not rerun for a cast, comments and scripts. `compare_objects.py`
  from `fieldnames` to the finished tree (the trim, the comments, the cast): no code generation difference,
  so the auto-test run on the binaries of `fields` stands for the finished code.
- **Found on the way:**
  - **A renamed engine source broke the local `msbuild` stage.** `Engine.Full.Test` links every object in
    `Engine.App`'s directory and `prepush.py` keeps its MSBuild output between runs, so `character_extras.obj`
    and `character_info_engine.obj` joined the link with the old symbols (10 unresolved). CI builds from
    nothing and does not see it. `prepush.py` now deletes the objects that no source of `Engine.App.vcxproj`
    gives before it builds.
  - `game_state.h` had carried an include of the character header that nothing in it used, probably since
    upstream's file.
  - `def` cannot be a reserved name for a definition: older code uses it for a default value
    (`CfgReadInt(..., int def)`). STYLE.md recommends it without enforcing it.
- **Not verified:** the GCC Release comparison of the linked engine and GCC's compile time; sanitizers; that a
  real game's save and game file are byte-identical before and after (the save round-trip tests, the tools'
  tests and the auto-test game pass; the code was read); the two debug-only lines of `draw.cpp` (the MSBuild
  Debug jobs of a full CI run compile them); the Xcode project's entries; macOS, iOS, Android; the corpus
  game.
- **Lessons:** renaming the base's member first and letting the derived class hide it converts every use
  site for free and makes the wrong access a different type; a rename of a type is proved as a word
  replacement of its parent, a rename of fields by objects; a tool that asks the compiler what a name refers
  to costs an afternoon once and makes hundreds of `x` and `flags` safe; a test program that links a
  directory's objects by wildcard needs that directory cleaned when a source is renamed.

### 5.1a step 2: the room's entities

*Definition:* PLAN.md 5.1a step 2: `RoomObject` and the room entities as definition, state and live class;
`RoomStatus` to `RoomState`, `RoomData` to `RoomDef`; the object's copies of its definition's fields removed;
the field groups it shares with the character declared once; with 4.3 and 5.9 step 5 for these structs.

**Status (2026-11-16): built, verified and committed, not pushed** (7 code commits and one of documents,
cut by `.compare/helpers/51a2/commit_51a2.py`: the user asked not to split excessively, so adjacent
snapshots are grouped by theme and a rename's own proof is in the message). One snapshot per sub-step,
`refs/wip/51a2/*` (35 of them, in order: `names-types`, `names-common`, `names-engine`, `net-extract`,
`net-tests`, `net-fix-id`, `net-fix-region`, `net-fix-walkbehind`, `fix-assert`, `objnames`, `types-sprite`,
`types-baseline`, `types-blocking`, `object-class`, `object-list`, `entities-wbtype`, `entities-class`,
`entities-comments`, `prepush-fixes`, `fieldnames`, `faceratio`, `parts`, `names2-rename`,
`names2-showplayer`, `names2-idlebool`, `names2-charxyz`, `names2-fix-destination`, `tables-diff`,
`tables-aggregate`, `tables-rows`, `tables-tests`, `trim`, `role`, `movestate-predicate`, `movestate-uses`);
102 files, of them 82 under `Common`, `Engine`, `Tools` and `Editor`. Designed and supervised by Fable 5.2
(`.compare/briefs/brief-51a2-*.md`); the batches by Sonnet 5.5 (`names`, `objnames`, `fieldnames`, `names2`,
`trim`, `movestate`, the code comparison, the pre-push fixes) and Opus 5.5 `high` (`net`, `types`, `object`,
`entities`, `parts`, `tables`, `role`), each built once per batch in `.tidy/dev`. Closed on 2026-11-17
("5.1a step 3" below): the auto-test game (2414 of 2414 on four renderers), the compile-time reading (total
+1.2%, median -0.6%) and the order of `RoomObject`'s members. **Open:** the GCC comparison of the linked
engine.

- **The design, where it was decided here** (RUNTIME-SPLIT.md 2, "What 5.1a step 2 built"):
  - **Two lifetimes in one live entity.** A definition field of a room entity is either kept by the room
    state between visits and saved, or given again by the room file at every load. `BindRoomState` (extracted
    from `load_new_room` and `init_object_states`, so that a test can call it) is the one place that says
    which; each live class has `RebindDefinition`. Nothing of what is kept or saved changed, with the one
    exception the user decided (the face ratio, below).
  - **The live lists hide `RoomDef`'s**, as `Game::Characters` hides `GameDef::Characters`: `Room::Objects`
    and the four others point at the bound state's lists, `Room::Def()` reads the file's values. Proof that
    the engine no longer writes the definitions: a scratch build with `RoomDef`'s lists `const`, 0 errors in
    the engine.
  - **A rectangle stays one value** (the user): the object keeps `Rect BlockingRect` of its definition and its
    four `blocking_` copies go; the character keeps four fields; which shape both take is marked for a later
    review in PLAN.md.
  - **A fourth field role, `FromDefinition`** (the user, on the finding of the batch `tables`): the 24 rows
    of the room's definitions that the file gives again had borrowed `Derived`.
  - **Names** (the user, STYLE.md "Naming"): a field is named for what it does (`AnimationDelay`,
    `BgAnimDelay`, not "speed"); a boolean takes `Is`/`Has`/`Needs`, or starts with its verb
    (`ShowPlayerCharacter`, `ProcessIdleThisTime`), whatever type holds it, and is named for the positive
    sense, the stored value turned round at the file boundary; the script's names do not follow.
- **The batches:**
  1. `names`: the Common types (`RoomData`, `RoomObjectInfo`, `RoomHotspot`, `RoomRegion`, `WalkArea`,
     `WalkBehind` to `RoomDef`, `Room...Def`), `RoomStatus` to `RoomState`, `roomdata.*` to `room_def.*`,
     `room_status.*` to `room_state.*`. Proved as a whole-word replacement of the parent tree by a script, and
     by `compare_objects.py` ("3 moved, code identical").
  2. `net` (ground rule 3): `BindRoomState` extracted, then `Engine/test/room_state_test.cpp`: first visit,
     later visit, a restored state, the object's save round trip, region light and tint, walk-area scaling.
     The extraction first returned `!been_here`, which differs from the old test for a negative `beenhere`;
     made exact by the supervisor. Three defects found by the tests and fixed, each its own commit (below).
  3. `objnames`, `fieldnames`, `names2-rename`: PLAN.md 4.3 by `Script/rename_fields.py` (38 fields of the
     object, 14 of `RoomState`, 6 more after the naming rules), each `compare_objects.py`: mechanical (674,
     674 and 672 objects identical; the test files differ by `__LINE__`).
  4. `types`, one commit per field with a test at the limit: `Sprite` and `Baseline` take the definition's
     32-bit type and narrow explicitly where the 16-bit copy did implicitly; the blocking rectangle.
  5. `object`, `entities`: the classes, the state structs, the copies gone, the hiding pointers, region light
     and tint and walk-area scaling off the definition. `Room::WalkableAreasOn` stays in `Room`.
  6. `faceratio`: a behaviour fix the user decided, below. `parts`: the four shared structs
     (`entity_state.h`), 24 of 26 fields; `AnimWait` takes `int` and the object narrows explicitly, pinned at
     the limit; `MoveListID` defaults to 0 in the part and `RoomObject`'s constructors assign the object's -1.
     `sizeof` unchanged (`Character` 752, `RoomObject` 608).
  7. `names2`: `ShowPlayerCharacter` (was `PlayerCharacterOff`; turned round at the room file read and write,
     a test pins the byte), `ProcessIdleThisTime` as `bool` (the save byte read as `== 1`, as its one reader
     tested), `Character.X`, `Y`, `Z` in `agsdefns.sh` beside the lowercase ones (the engine has registered
     both spellings since before the fork point).
  8. `tables` (5.9 step 5): `DiffFields` descends into a base or a member that has a table; the definitions
     as aggregates (`RoomObjectBase` is `ID` and `ScriptName`, each definition with events declares `Events`,
     `RoomDef` no longer derives from it); 11 tables; one test per entity type from the rows, which replaced
     87 lines of hand-kept mirror structs. `role`: `FromDefinition`, `AlterFields(object, role)`.
  9. `trim` (2.10b item 3): first-party translation units that see `game/roomstruct.h` 118 to 30,
     `room_object.h` 35 to 19, `room_state.h` 23 to 19, `room_def.h` 133 to 127 (the `MAX_ROOM_*` constants
     keep it in `game_context.h`).
  10. `movestate` (the user): `MoveState::kNoMoveList` and one `IsMoving()` in the shared part; the two
      `is_moving()` copies and every comparison of `MoveListID` with a literal are gone.
- **Defects found and fixed, each with a test seen failing** (the first three and the fifth are in upstream
  `ags4` too: candidates for a PR):
  - `SetAreaLightLevel` accepted a region number equal to the count (`>` for `>=`).
  - `get_walkbehind_pixel` read the walkable-area mask.
  - `Object.DestinationX` and `DestinationY` of an object that has not moved since the room's first visit
    dereferenced null: the object starts with `MoveListID` -1 and the two functions tested it for non-zero
    (an access violation in the test before the fix).
  - A restored room object had id 0 until the room was entered (`RoomState::ReadFromSavegame` now sets it).
  - **`WalkableArea.FaceDirectionRatio` set by a script was lost** on leaving the room and on restoring a
    save, although the room state's save has a slot for it (the room's and the character's ratio are kept).
    It is a kept field now. A save of an older engine holds in that slot the first visit's copy of the room
    file's value, so it restores as before unless the room file changed since.
  - A stale `assert(ch->walking > 0)` from step 1 (asserts are compiled away in the builds the rename tool
    sees).
- **Defects found and recorded, not fixed** ("Open items" below): the object's frame offsets after a
  restore, the room file writer's uninitialised stand-in image, `walkbehinds_cropout`'s unchecked mask index,
  `Walkarea_GetScalingMin/Max`, and three in the save code.
- **Measured, MSVC x64 `/O2`** (`objnames` against `prepush-fixes`; nothing timed): the per-frame functions
  that touch a room object gained 0 to 4 instructions (one pointer load); `sizeof(RoomObject)` 336 to 608 and
  `sizeof(RoomState)` 7,136 to 30,608, since the live entities hold their definition part. A reordering of
  `RoomObject`'s members (the hot fields span about four cache lines, two before) waits for a timing run.
- **Verified:** per batch, the MSVC build with the header check and `ctest` (1,218 to 1,266 tests).
  `prepush.py --auto --emsdk` three times: after `entities` (found a GCC link error on an in-class `static
  const`, 61 tidy findings and a stale comment reference: fixed in `prepush-fixes`), again (all 11 stages),
  and on the finished tree: `format`, `helpers`, `layers`, `buildlists`, `build`, `headers`, `libcxx` (342
  headers), `emscripten`, `linux` (GCC, 1,266 tests) and `msbuild` (5 solutions, the Editor's NUnit tests,
  `agsnative.cpp`) passed; `tidy` had one finding, the constant's name (`kNoMoveList` now).
- **Not verified:** the GCC Release comparison; sanitizers; macOS, iOS, Android, the Xcode project's two new entries; a real game's
  saves before and after (the round-trip tests pass); the corpus game.
- **Lessons:** the tests written before the surgery found five defects that had nothing to do with it; a
  hand-kept mirror struct with a `sizeof` assert is a fair stand-in for a table for a few batches, and goes
  when the table comes; MSVC accepts an odr-used in-class `static const` that GCC does not link (`constexpr`);
  a predicate that exists twice is bypassed about thirty times: one definition, and no literal left to
  compare with.

*Moved from PLAN.md 5.1a step 2 (2026-11-23), "For a later review (the user, 2026-11-16): the blocking rectangle's
shape".* The object keeps the definition's `Rect BlockingRect` (a rectangle is one value; its four `blocking_` copies
go), the character keeps its four fields (`BlockingX`, `BlockingY`, `BlockingWidth`, `BlockingHeight`) until the review.
To weigh then: one shape for both types; Common's `Rect` stores left, top, right and bottom with inclusive edges, while
the room file, the game file, the saves and the script properties have x, y, width and height, where a size below 1
means "from the sprite"; an x/y/width/height value type would be a third way. (Listed in OPEN.md, "for the user to
decide".) The wording of PLAN.md's step 2 before the trim also said: today's `RoomObject` repeats its record's fields
under other names and types (`x`/`X` as `int`/`int32_t`, `num`/`Sprite` as `uint16_t`/`int32_t`, `baseline`/`Baseline` as
`int16_t`/`int32_t`, four `blocking_` fields against a `Rect`), so deriving from `RoomObjectInfo` removes the copies, and
each type difference is a behaviour commit with a test.

### 5.1a step 3: the plain entities

*Definition:* PLAN.md 5.1a step 3: the inventory item, the mouse cursor, the audio clip and its type, the view,
the dialog, the options and the sprite table as definitions with live copies in `Game`; with 4.3 and 5.9 step
5 for these structs, and step 2's open items (the auto-test game, the order of `RoomObject`'s members).

**Status (2026-11-17): built, verified and committed, not pushed** (`b635a47d7` for the first three batches,
then `449e40175`..`35c6d5a8f`, 7 commits cut from the snapshots `refs/wip/51a3/*` by
`.compare/helpers/commit_snaps.py`). Designed and supervised by Fable 5.2 in a session the user left
unattended (`.compare/briefs/brief-51a3-*.md`); the batches by Sonnet 5.5 (`names`, `lists`, `headers`,
`fieldnames`, `trim`) and Opus 5.5 `high` (`net`, `live`, `sprites`, `tables`, the layout benchmark), one at a
time in the main tree, each built once per batch in `.tidy/dev`.

- **The design** (RUNTIME-SPLIT.md 2, "What 5.1a step 3 built"): every list the game changes has a live copy
  in `Game` that hides the definition's by name, so no use site changed its text; the live types are aliases
  of their definitions until they hold more (the user, 2026-11-16); `Game::SpriteInfos` is the live sprite
  table and the cache is attached to it (the user: "table in Game now").
- **The batches:**
  1. `names`, `net`, `lists` (2026-11-16, in `b635a47d7`): the ten type names, the engine's aliases,
     `DialogOptionsState`; `Engine/test/game_entities_test.cpp` with the fixture `GameEntities`; `GameDef`'s
     lists and values under the names both copies have.
  2. `headers`: a room object starts at `MoveState::kNoMoveList` (the user: one constant, so that changing the
     value is redefining it), and the move list table names the constant; `Engine/game/anim_flow.h` and
     `Common/game/room_limits.h` split out. Translation units that see `room_def.h`: 128 to 46.
     `compare_objects.py` on the two moves: mechanical (642 identical; 2 objects lost an unreferenced
     `std::locale::id` constructor).
  3. `live`: `StartFromDefinitions`, the live lists, options and values; the save code takes `Game &`; two
     readers that run before the game starts read `Def().Options`; the fix-ups in the loader; `GameInfo` read
     without `operator[]`. The scratch build with 14 members `const`: no error in the engine.
  4. `sprites`: the live sprite table. The order of events at start was read first: `init_sprite_cache`
     (attaches the still empty live table), the loader (writes the definition), `StartFromDefinitions` (the
     copy), `EnlargeTo`, then the sprite file's sizes; nothing touches the table between the first and the
     third.
  5. `fieldnames`: 74 fields by `Script/rename_fields.py`, no refusal; `compare_objects.py`: 671 objects
     identical, no code generation difference. `Editor/AGS.Native`: 49 lines by hand.
  6. `tables`: ten tables with the count check; the structs made aggregates (three constructors now generated
     inline where the structs are built, load-time code only); five "every saved field is restored" tests
     from the rows; with six roles flipped on purpose all five fail and name the field.
  7. `trim`: `game_def.h` drops three includes (about 90 translation units lose each).
- **Visible changes:** a save holds 0 where it held -1 as the move list of an object that has not moved (a
  restored -1 still means "not moving"); a cursor whose view is past the game's views has none from the
  loader on, for the tools too; `GameChannelCount` is 32 from the start, where it was 0 until the game was
  initialised (nothing read it then).
- **Found, not changed** ("Open items" below): `GameDef::IsSpriteValid` has no caller;
  `AudioClipDef::IsRepeatingByDefault` is a `char`; `CharacterDef::ScriptName` is a `Saved` row that no save
  holds; two includes of `game_def.h` that a small move would free.
- **The order of `RoomObject`'s members** (step 2's open item): measured, and left as it is. A benchmark
  (a disabled test injected into `engine_full_test`, kept local in `.compare/helpers/layout/` with the
  candidate patch and `run_bench.py`) makes a room of 256 live objects and runs the engine's own per-frame
  update over it (`update_cycling_views`, `update_object_scale`), warm and after the cache was flushed, in
  three mixes; a synthetic loop reads the fields the draw preparation reads (the real one needs a graphics
  driver). The candidate order puts the definition's hot fields first and the bounding box before the
  matrices of `GraphicSpace` (one cache line fewer per object for the scale update, 1.5 fewer for the draw
  read; sizes unchanged, 608 and 752 bytes). MSVC x64 Release on an idle machine, pinned to one core, five
  alternated runs, run-to-run spread 0.7 to 2.5% warm:

  | Per pass over the room | as it is, warm / cold | candidate, warm / cold |
  |---|---:|---:|
  | update, all idle | 49.9 / 66.2 µs | 50.3 / 65.6 µs (+0.8% / -0.9%) |
  | update, all animating | 56.4 / 75.9 µs | 57.1 / 76.4 µs (+1.2% / +0.7%) |
  | update, half the objects off | 25.3 / 40.5 µs | 25.6 / 36.5 µs (+1.4% / -9.9%) |
  | draw read (synthetic), all idle | 1.38 / 9.1 µs | 1.32 / 8.6 µs (-4.6% / -5.5%) |

  A full room's update is 0.3 to 0.45% of a 16.7 ms game loop and is computation (the two transforms of
  `UpdateGraphicSpace`, the walk-mask lookup), about 200 ns per object. Everything memory costs is the gap
  between cold and warm, 15 to 20 µs per pass (0.1% of a loop): that bounds what step 2's growth from 336 to
  608 bytes can cost, and the reorder moves it by at most 4 µs one way (half the objects off) and half a
  microsecond the other (warm, in every run). No case for reordering; GCC was not measured.
- **Verified:** per batch, the MSVC build with the header check and `ctest` (1,283 to 1,305 tests). On the
  finished tree: `prepush.py --auto --emsdk`, every stage (`format`, `helpers`, `layers`, `buildlists`,
  `build`, `headers`, `libcxx` with 344 headers, `emscripten`, `linux` with GCC and 1,305 tests, `msbuild`
  with 5 solutions and the Editor's tests); `tidy` had 5 findings on renamed lines, fixed (`35c6d5a8f`) and
  rerun clean. The auto-test game: 2414 of 2414 on Software, Direct3D 9, Direct3D 11 and OpenGL, at
  `b635a47d7` (which also closes step 2's) and on the finished tree.
- **Compile time** (BASELINE.md "After 5.1a steps 2 to 4"; MSVC, an idle machine, two readings a side that
  agree within 0.1%): against the tree after step 2, total +0.6% (1,674.8 to 1,684.3 s), the median
  unchanged at 2.55 s per object, `Engine/game` -1.7%; the new test source alone compiles in 11.9 s, more
  than the whole difference. **Step 2's own reading**, which was open, comes from the same run: total +1.2%
  (1,655.1 to 1,674.8 s), median 2.57 to 2.55 s, `Engine` +2.5%, wall-clock 198.8 to 200.6 s.
- **Not verified:** the GCC Release comparison of the linked engine; sanitizers; macOS, iOS, Android, the
  Xcode project's new entries; a real game's saves before and after (the round-trip tests pass); the corpus
  game.
- **Lessons:** a live copy that hides its definition by name moves hundreds of uses without touching them,
  and the compiler proves the rest (`const` in a scratch build); what runs before the copy exists must be
  looked for by hand (two readers of the options, found by reading the start order, not by the build); a
  role has to say what a restore does, and for a list of structs that is the elements' business.

### 5.1a step 4: what was left of `GamePlayState`

*Definition:* PLAN.md 5.1a step 4: the per-object custom property lists go to the live objects; the rest is
the game's own state, renamed `GameState`, the blocking-loop base class of that name renamed with it; with
4.3 and 5.9 step 5 for the struct.

**Status (2026-11-17): built, verified and committed, not pushed** (`532891144`..`0eda178d5`, 9 commits, cut from the snapshots
`refs/wip/51a4/*` by `.compare/helpers/commit_snaps.py`). Designed and supervised by Fable 5.2
(`.compare/briefs/brief-51a4-*.md`), partly while the user was away; the batches by Opus 5.5 `high` (`net`,
`props`, `tables`) and Sonnet 5.5 (`names`, `fieldnames`, `trim`, `positive`).

- **The design** (RUNTIME-SPLIT.md 2, "What 5.1a step 4 built"), with what was decided here:
  - The play values of a custom property are a member of the live object, **`PropertyOverrides`** (the
    supervisor's name, told to the user: it is what the lookup does with them, and it leaves `Properties` to
    the definition's values, as the room's definitions have it).
  - **The GUI's two lists stay in the state** until the GUI has live classes (step 5); the definition's six
    lists stay in `GameDef` (renamed); the room's lists stay in `RoomState`.
  - **The three script switches with negative names stay the script's `int`** (the user, 2026-11-17, after
    seeing both versions side by side): `DisableAntialiasing`, `DisableDialogParser`, `NoMultiLoopRepeat`,
    with positive predicates for the engine's logic (`ShouldAASprites()`, `IsDialogParserEnabled()`,
    `ShouldRepeatMultiLoop()`). The ruling of 2026-11-16 had made them positive `bool` fields; that costs two
    inversions per switch at the script and at the save, and a script that wrote 5 would read back 1.
    `NoMultiLoopRepeat` has a `CHECKME`: only a script can set it (no game option, no Editor setting;
    upstream `ags4` has it too; neither private game nor the test game names it).
  - **A fifth field role, `Transient`** (the supervisor's, told to the user): play state that a save does
    not hold and a restore does not give back. 15 rows of `GameState` have it; no other table yet.
- **The batches:**
  1. `net` (ground rule 3): 19 tests; the fixture `GameEntities` gains GUIs with controls and a property
     schema. The property functions of the eleven kinds, their save round trip and bytes, the three
     switches at the script and in the save, the state's bit fields, the script timers.
  2. `props`: `CharacterState::PropertyOverrides`; `InventoryItem`, `Dialog` and `AudioClip` become classes
     of a definition and a state struct; playback takes `const AudioClipDef *` and the playing clip is found
     by id; `FreePropertyOverrides` before a restore. Save bytes unchanged.
  3. `names`: `GamePlayState` to `GameState`, the loop base to `GameLoopState`; proved by tokens (10 and 53
     replacements in 18 files, nothing else).
  4. `fieldnames`: 143 fields of `GameState` and `GameDef`'s six lists by `Script/rename_fields.py`, no
     refusal; 58 declarations name the script's variable or API property; `compare_objects.py`: 673 objects
     identical, no code generation difference.
  5. `trim`: `Engine/game/game_loop_state.h`; `game_state.h` no longer includes `speech.h` (107 to 22
     translation units), `move_list.h` (118 to 53), `graphicsdriver.h` (112 to 36). `compare_objects.py`: no
     code difference.
  6. `positive`: the three switches named and asked through predicates. `compare_objects.py` (MinSizeRel):
     the two predicates emitted as functions, one caller changed (`DialogOptionsState::Begin`), the
     per-frame reader unchanged.
  7. `tables`: `GameState` an aggregate (constructor gone, the eight private members public under plain
     names, used through their methods), 154 counted rows (134 `Saved`, 5 `Derived`, 15 `Transient`);
     `field_table.h` gains `std::array`, `std::unordered_set`, a time point, and an integer alteration that
     steps down at the type's maximum; `SavegameContent.EveryGameStateFieldIsRestored` (four exclusions,
     each checked to be still needed); three methods read `this`.
- **Defects found.** Fixed, with its test seen failing first (also in upstream `ags4`): **a restore kept
  the GUI controls' custom property values set after the save** (`FreeProperties` did not clear their
  lists). Recorded, not fixed ("Open items"): a restore appends the saved parsed words (a disabled test);
  `OverlayCount` after restoring a save that had overlays (not tested); the transient fields that a restore
  leaves from the game played before.
- **Visible changes:** the fix above; `InventoryItemWidth` is 0 instead of indeterminate between a `Game`'s
  construction and `engine_init_game_settings` (which sets 40).
- **Sizes** (MSVC x64): `Character` 752 to 824, `InventoryItem` 216 to 280, `Dialog` and `AudioClip` 72 to
  136 (one map each).
- **Verified:** per batch, the MSVC build with the header check and `ctest` (1,305 to 1,330 tests); a
  syntax check of the counted 154-row table with GCC 8.3 in the builder image. On the finished tree:
  `prepush.py --auto --emsdk`, every stage (`libcxx` with 345 headers, `emscripten`, `linux` with GCC and
  1,330 tests, `msbuild` with 5 solutions and the Editor's tests). Its first run found three `tidy` findings
  on changed lines and, with GCC only, a byte test that compared two saves of property maps with two values
  (the hash map's order, "Open items"); both fixed, the second in the commit that adds the test, and
  `format`, `build`, `tidy` and `linux` rerun clean. The auto-test game: 2414 of 2414 on Software, Direct3D
  9, Direct3D 11 and OpenGL.
- **Compile time** (BASELINE.md "After 5.1a steps 2 to 4"): against the tree after step 3, total +1.2%
  (1,684.3 to 1,705.0 s), median 2.55 to 2.58 s per object, `Engine/game` +0.8%, wall-clock 202.0 to
  203.8 s. Over steps 2 to 4 together: total +3.0%, of which more than half is two new test sources;
  `Engine/game` -0.6% in total and -3.7% in the median, the header trims outweighing what came into the
  headers.
- **Not verified:** the GCC Release comparison of the linked engine; sanitizers; macOS, iOS, Android, the
  Xcode project's new entry; a real game's saves before and after (the round-trip and byte tests pass); the
  corpus game.
- **Lessons:** a question put to the user with a recommendation is not yet a question they can answer: the
  three switches were settled only when both versions were shown as code, and the answer reversed an
  earlier ruling; a table for a 150-field struct pays at once (one test replaces a hand-written check of 16
  fields and names what a restore leaves behind); a role that is missing shows as rows nobody can label.

### 5.1a step 4a: the definition is no longer the game's base

*Definition:* PLAN.md 5.1a step 4a, added after a review of steps 3 and 4 (the user asked for it, 2026-11-17,
then "make the changes you recommend"). The review found no defect in the 16 commits of those steps and four
things to change: `class Game : public GameDef` has to end before 5.11 (a second `Game` cannot share a base, and
the proof that the engine does not write the definition was a scratch build to repeat), with the GUI lists
still written in the base; the field roles carried several meanings each and a list row hid its elements; one
member of `GameState` that keeps an invariant had been made public; and the rename maps were local files.

**Status (2026-11-17): done**, 8 commits (`8d4e8e58e` the label's initializer, `322102cb1` `guilive`, `832e9173f`
`timers`, `29ea3e0ae` `roles`, `8f7ce89ea` `defref`, `9a40cf335` `noragame`, `35f4ac0b9` the maps, `74325a2eb` the
`[rename]` of `Game::DefForLoader` to `MutableDef`: the user found the first name unclear and chose this one,
so the text below says `MutableDef` throughout), cut from the snapshots `refs/wip/51a5/*`. Designed and supervised by Fable 5.2
(`.compare/briefs/brief-51a5-*.md`); the batches by Opus 5.5 `high` (`guilive`, `roles`, `defref`) and Sonnet
5.5 `medium` (`timers`, `namemap`, `noragame`, and the verification run), `guilive`, `defref` and `noragame`
one after the other in the main tree, `roles`, `timers` and the verification in worktrees at the same time.

- **The batches:**
  1. `guilive`: live copies of the seven GUI lists in `Game`, the same classes as the definition's, copied by
     `StartFromDefinitions`, linked by `InitGameState`'s `GUI::RebuildGUI`, cleared by `unload_game`. A
     `GUIMain` owns nothing through a pointer and the game file's reader does not link a GUI to its controls
     (the brief had assumed it does), so a copy carries no pointer into the definition; a test links the
     definition's GUIs on purpose, starts the game and checks that no live GUI's control is an element of a
     definition list. The scratch build with all 64 public data members of `GameDef` `const`: 8 error lines in
     3 engine files, six of them `TryLoadGameScripts` (the loader, on a `GameDef &`), two read-only uses
     through non-`const` pointers, fixed (`construct_font_override`, `GetLipSyncFrame`). 3 tests.
  2. `timers`: `class ScriptTimerSet` (the map private; `Start`, `Stop`, `GetPos`, `Check`, `Update`, and for
     the save code `Clear`, `Restore`, which skips without an assertion what `Start` would refuse, and
     `Running`), held as `GameState::ScriptTimers`, one row (`FieldValue<ScriptTimerSet>` in
     `game_state.cpp`); `GameState`'s five timer methods are gone, their four callers call the member's. Save
     bytes unchanged (the timers are still written in the map's order). 5 tests. The review had proposed the
     same for the two shader pairs: dropped, since `GraphicState` holds a shader's id and handle as two public
     fields too, and a class in one place would be the odd one.
  3. `roles` (5.9): `field_table.h` compares and alters a vector, plain array or `std::array` of structs with
     tables element by element and never resizes it; on a member with rows of its own `Saved` means "see its
     rows" and any other role covers the whole member (`FieldOps::Alter` takes a `whole` flag); the roles'
     comments say what a restore gives; `ViewDef::Loops`, `ViewLoopDef::Frames`, `DialogDef::Options` plain
     rows, `AudioClipState::PropertyOverrides` `Transient`; each `Transient` row of `GameState` says whether a
     restore keeps the running game's value or what it sets. `EveryViewFrameFieldIsRestored` and
     `EveryDialogOptionFieldIsRestored` run through the tables; with `ViewFrameDef::Delay` flipped to
     `FromDefinition` the first fails and names `Loops[0].Frames[0].Delay: 20 != 21`. 6 tests.
  4. `namemap`: `docs/refactor/fields-5.1a.tsv` (435 lines over 21 upstream structs: `GamePlayState` 185,
     `CharacterExtras` 44, `RoomObject` 44, `CharacterInfo` 42...) and `types-5.1a.tsv` (44 types, 167 globals),
     made from the seven local maps `rename_fields.py` was run with (373 lines, none missing) and from both
     trees, each line checked to exist in `upstream/ags4` and in the working tree by a script;
     `.compare/helpers/port.py where` prints the names as hints under each file of an upstream change (a field
     only when its struct's type or a variable of it is in the hunk, or the name has 8 characters or more);
     a paragraph in `docs/UPSTREAM.md`.
  5. `defref`: `Game` holds a `GameDef *` (`explicit Game(GameDef &)`, `Def()` `const`, `MutableDef()`); the
     engine's pair is two statics of `game.cpp`; 369 reads of the definition through a `Game` converted by a
     script (`.compare/helpers/51a5/defref.py`, which imports `use_context.py`'s function and loop finder):
     277 through a local `const GameDef &game_def = game.Def();` in 100 functions, the rest direct. With the
     base gone the build failed on two uses the script had missed (a class member `Game &_game` in the fades)
     and on the tests' writes, nothing else. `ApplyBehaviorOptions` and `PrintBehaviorOptions` lost their
     unused `GameDef` parameter (an open item of 5.1 step 2). `Script/check_layers.py` has a table of
     restricted calls (`CALL_RULES`): `MutableDef(` outside `main/game_file.cpp`, `game/game.cpp`, the
     context header and the tests fails; shown failing on a planted call. `sizeof(Game)` 76,880 to 72,872.
  6. `noragame`: `RunAGSGame` is a stub that quits with a game error; `test_game_guid` and the callback
     overload of `FindGameData` are gone; `load_game` refuses a save of another game file; what is left of the
     reload is `ScheduleGameReloadForRestore` and `ReloadGameForRestore` for `RetryWithClearGame`
     (`EngineServices::ReloadGameForRestore`, `ePSAReloadGameForRestore`), unchanged in what it does but for
     the two points under "Visible changes".
- **The decision on `RunAGSGame`** (the user, 2026-11-17, on the supervisor's finding that the value passed
  to the next game is reset on the way, in upstream too): "it's a very unconventional feature by today
  standards. If it's gonna put a wrench on the cleanliness of how redesign, I want it gone"; the stub with the
  import kept was the supervisor's proposal, accepted. The auto-test game and the private AGS 4 game never
  call it; the private 8-bit game's calls are leftovers of a second game that does not exist.
- **Visible changes:** `RunAGSGame` ends the game with an error; a save of another game file gives the
  GUID-mismatch error where the engine used to look for that game's file and run it; a restore that needs the
  reload keeps the active translation (the reset to the default one was for another game's translation); under
  the editor's debugger that reload is refused with a message of its own.
- **Found, not changed** ("Open items" below): `reload_restore_cmp` (was `load_new_game_restore_cmp`) is set
  and never read; nothing tests the reload or the refusal of another game's save (both need a running
  engine).
- **The cost of the pointer** (AGENTS.md "No silent performance loss"; for the user to accept): MSVC x64 `/O2`
  objects of ten sources before and after `defref` (`draw.cpp`, `update.cpp`, `game_run.cpp`, `gui.cpp`,
  `screen.cpp`, `character_update.cpp`, `object.cpp`, `character.cpp`, `mouse.cpp`, `overlay.cpp`; 107,000
  instructions; `.compare/helpers/51a5/perf_refs.py`): +264 instructions (+0.25%); 97 functions grew, nearly
  all by 1 to 5 (one load of the pointer per function, sometimes a saved register), 6 shrank
  (`adjust_x_for_guis` by 32); no loop reloads the pointer (read in `update_character_move_and_anim` and
  `prepare_characters_for_drawing`; the conversion script reports none without the local); per drawn entity
  `get_local_tint`, `construct_object_gfx`, `CreateCompatBitmap` +1 each, `apply_tint_or_light` 0;
  `display_speech` +101 (964 to 1,065, inlining; once per spoken line), `Character_AddInventory` +16.
  GCC 13 Release (`-O3`, LTO), the whole linked engine before and after `defref` (`gcc_cmp_51s2.sh`, counted by
  `.compare/helpers/51a5/gcc_insn_delta.py`): +450 instructions of 1,416,859 (+0.032%), `.text` +2,284 bytes
  (+0.029%); 319 functions grew, 301 of them by 1 to 5, and 28 shrank; `construct_object_gfx` +1,
  `apply_tint_or_light` +5, `display_speech` -1, `Character_AddInventory` +5; the six that grew by more than 20
  load, save or start the game (`read_savedgame_description` +49, `StartFromDefinitions` +28, `quit` +21).
- **Verified on the finished tree** (the six batches together, uncommitted): `prepush.py --auto` with every
  stage: `format`, `helpers`, `layers` (0 restricted calls out of place), `buildlists`, `build`, `headers`,
  `libcxx`, `emscripten`, `linux` (GCC, 1,344 of 1,344 tests), `msbuild` (5 solutions, the Editor's NUnit) pass;
  `tidy` found one name (`schedule_game_reload_for_restore`), renamed with its partner to
  `ScheduleGameReloadForRestore` and `ReloadGameForRestore`, and passes; after the rename the MSVC build, its
  1,344 tests and the auto-test game, 2414 of 2414 on Software, Direct3D 9, Direct3D 11 and OpenGL.
  `ci/corpus/run.py`: 53 of 53 rooms of the private AGS 4 game, with the script warning the earlier run had.
  The sanitizer stage (ASan, UBSan and leaks on the unit tests and the auto-test game) found one defect that
  the live GUI copies turned into a read: `GUILabel::_textMacro` has no initializer (upstream too) and a label
  whose text was never set is copied by `StartFromDefinitions` ("load of value 3200171710, which is not a valid
  value for type 'GUILabelMacro'"); it has one now (`kLabelMacro_None`); the other GUI classes' constructors
  set every member. That run's build, its 1,344 unit tests and the auto-test game were otherwise clean; the
  stage ran again, without a finding, on the tree with the two 5.11 batches on top ("5.11 step 1, second
  batch" below; the user, 2026-11-17: WSL runs only when necessary or at the very end).
- **Not verified:** build parity on this tree (nothing a tool reads changed: `Common/game` lost one overload
  that only the engine called, a label got an initializer, and the field tables are not in the tools' path; the
  50 commits under it were compared, below); the reload for `RetryWithClearGame` and the refusal of another game's
  save, which no test reaches; the Linux builder image's GCC 8, macOS, iOS and Android, which only CI compiles;
  compile time (two members and a pointer; not measured).
- **The 50 commits before this step, verified again** (a worktree at `7de2cfe30`, its own build): build
  parity with the `pre-6.7d` reference editor (`compare_builds.py --editor <reference> --api-header
  pre-6.7d --variants all`) in all ten variants for the auto-test game (59 files in the plain variant), the
  private AGS 4 game (208) and the private 8-bit game with its reference palette (53): no file differs, which
  the steps since step 1 had not checked; the auto-test game 2414 of 2414 on Software, Direct3D 9, Direct3D
  11 and OpenGL; `ci/corpus/run.py` 53 of 53 rooms; `ctest` 1,332 with the two `compat_restore` fixtures.

### 5.11 step 1, first batch: `GameState()` is the starting state

*Definition:* PLAN.md 5.11 step 1, the batch that needs no decision: the constants that
`engine_init_game_settings` assigns to `game.Play` become `GameState`'s member initializers, pinned first by a
printed state, so that a `GameState` built for a second `Game` or a new game needs no settings function for
them and a `Transient` row's initializer is what a new game has.

**Status (2026-11-17): done**, `3386587ae` (snapshot `refs/wip/511s1/initializers`). By one Opus 5.5 `high` subagent in a worktree
(brief `.compare/briefs/brief-511s1-initializers.md`); the four constants it left were moved by the supervisor.

- **Pinned first:** `GameEntities.StartedGameStateIsAsPinned` compares the state after the settings function,
  one line per row of the field table (154; runs of equal list items collapsed, `LastParserEntry: [0 x200]`),
  with a text in the test: the review artifact for "what does a new game have". The clock's two fields
  (`RandomSeed`, `IgnoreUserInputUntilTime`) are fixed before the print. The text was taken from the unchanged
  code and passes unchanged after it. A dump of the same lines at the real start of the auto-test game (a
  temporary print, software renderer) before and after: identical but for those two fields.
- **What moved:** 97 statements left `engine_init_game_settings`: 38 members got another initializer
  (`InventoryItemWidth` 40, `MessageTimeLeft` -1, `AbortKey` 324, `SpeechVolume` 255, `TextReadingSpeed` 15,
  `SpeechVoiceMode` `kSpeech_VoiceText`...), 57 already had the value, and two calls set what a default member
  holds (`SetWaitSkipResult(SKIP_NONE)`, `BadParsedWord.Empty()`). `GameState` is still an aggregate with the
  same members in the same order.
- **The four that an earlier writer sets** (`TextReadingSpeed`, `MinimumTextDisplayTimeMs`, `SpeechVoiceMode`,
  `SkipDisplay`): `InitGameState` applies the configuration's accessibility options before the settings
  function, which overwrote them with the constants and applied the options again at its end. With the
  constants as initializers the options are applied to them twice, to the same result; nothing reads the four
  between the two calls (the readers are the text display, the speech and the script).
- **What stays in the settings function**, the input of the rest of step 1: the values the game or the
  configuration decide (`GameEntities.NewGameStateDiffersFromTheStartedOneByTheGame` lists the fields in which
  a started state differs from `GameState()`: `DebugMode`, `GlobalSpeechAnimationDelay`, the five colours from
  `GUI::GetStandardColor`, which reads the game's colour depth, `SpeechTextWindowGui`, `NarratorSpeech`,
  `SpeechSkipStyle`, the audio types' volumes, the GUI property lists, the behaviour switches; `GameName`,
  `ShowSingleDialogOption`, `FaceDirectionRatio` and the right-to-left alignments equal the initializer in the
  fixture); `ClearIgnoreInput()` (the clock); the room's (`BgFrame`, `WalkableAreasOn`...), the characters' and
  the script objects' starting values, the palette, the precaching, the GUI options, the translation. The
  repeated `ApplyAccessibilityOptions` is still needed for `SpeechSkipStyle` (the game's option is set after
  `InitGameState`'s call); the repeated `ApplyBehaviorOptions` is not in the real start, and is the only one
  the test fixture has.
- **Other code that sets the same constants** (unchanged; for step 3): `unload_game` (`game.Play =
  GameState()`), `DoBeforeRestore` (the two overlay ids), `unload_old_room` (the portrait and the hidden
  character), `load_new_room` (`GlobalScriptTimer`, `PlayerRegionID`).
- **Verified** (the tree with step 4a under it): the MSVC build and 1,346 of 1,346 unit tests; the auto-test
  game, 2414 of 2414 on Software, Direct3D 9, Direct3D 11 and OpenGL; the pre-push stages `format`, `helpers`,
  `layers`, `buildlists`, `build`, `tidy`, `headers`, `libcxx`, `emscripten` and `msbuild`. GCC and the
  sanitizers: with the second batch, below (the user, 2026-11-17: WSL once, at the very end).
- **Not verified:** a plugin's or a script's write to the state between `InitGameState` and the settings
  function (reasoned: no script runs before the start, and the plugin API's `GetGameOptions` is not supported).

### 5.11 step 1, second batch: one start of a game's values

*Definition:* PLAN.md 5.11 step 1: what gives a `Game` its starting state, spread over `InitGameState` and
`engine_init_game_settings` and mixed with the engine's side effects, in one function that takes the game and
writes nothing else, so that a second `Game` on the same definition can be started.

**Status (2026-11-17): done**, `3fee80612` (snapshot `refs/wip/511s1/start`). By one Opus 5.5 `high` subagent in a worktree (brief
`.compare/briefs/brief-511s1-start.md`), reviewed by the supervisor.

- **`void StartGameValues(Game &game, const EngineConfig &config, bool debug_mode)`** (`game_init.cpp`):
  the GUI property lists' sizes, `FadeEffect`, `StandardGuiTextHeight`, the game's error text, the characters'
  idle time, full-step marker and starting loop (which reads the views), the starting inventory, the split of
  the speech animation option, `DebugMode`, the right-to-left alignments, the speech skip style, the five
  standard colours, `ShowSingleDialogOption`, `NarratorSpeech`, `SpeechTextWindowGui`, `GameName`,
  `FaceDirectionRatio`, the audio types' volumes, and the configuration's options applied once (the behaviour
  switches before the alignments that read them, the accessibility options last, since they may replace the
  game's skip style). `InitGameState` calls it after the registration and the fonts: `InitAndRegisterCharacters`
  writes `Loop = 0`, `StandardGuiTextHeight` is the height of font 0, and `GUI::GetStandardColor` reads the
  colour depth that `InitGameState` gives the GUI module. Those two (the font module, `GUI::Context`) are what
  it reads outside the game, its definition and the configuration; `debug_mode` is the command line's `--test`,
  which is not in `EngineConfig`. `StartFromDefinitions` is still the first statement of `InitGameState`.
- **Dropped as constants the members already hold:** the characters' `ActiveInventory`, `WalkWaitCounter`,
  `Z`, `Zoom`, `ProcessIdleThisTime`, `SlowMoveCounter`, `WalkAnimWait` (every `Character` is built new by
  `StartFromDefinitions`), and the script objects' ids (the registration sets them). `FullStepX = INVALID_X`
  stays an assignment: tests build characters without a start and move them, where 0 and the marker differ.
  `Paused`, `IfacePopped` and `DisplayedRoom` are assigned although the initializers hold the values, for the
  restore's reload, which starts the same `Game` object again.
- **`engine_init_game_settings` is the engine's part alone:** the randomizer, the audio packs, the text
  format, the palette, the precaching, the room's values, the GUI options, the translation, the inventory
  lists, the game speed. `ApplyBehaviorOptions` writes the game only: `GUI::Options.ApplyTextDirection` is set
  by its two callers' callers (`InitGameState`, `DoAfterRestore`). The two repeated calls that applied the
  configuration at the end of the settings function are gone.
- **The window** between a value's new place and its old one (the rest of `InitGameState` with the plugins'
  startup and the script linking, the graphics mode, the preload image, the sprites): no engine code reads or
  writes a moved value. **The palette stays in `engine_init_game_settings`**: the Direct3D and OpenGL drivers
  hold the address of `game.Palette` and draw an 8-bit game's preload image with it, all black at the first
  start, and a plugin's startup can read it (`GetPalette`); filling it earlier would change that image. A
  plugin that calls a script getter at startup (`Character::get_Loop`...) sees the started value where it saw
  the game file's raw one, and one that wrote a moved value there would keep its write where the settings
  function overwrote it: none of the plugins in the repository does either.
- **Two games:** `GameEntities.SecondGameStartsAsTheFirstDid` builds a second and a third `Game` on the
  fixture's definition, starts them with the two functions and compares them with the field tables (`Play`,
  both tables of every character, the options, the palette); the third is started after every field of the
  first was altered, and equals the second. Nothing stops a second `Game` from being built. What is still
  shared, for step 2: the font module and `GUI::Context`, read by the start; the script arrays, the managed
  pool and the symbol table that `InitGameState` fills around it (`StaticAudioClipArray`, `StaticHandlesArray`);
  and the character fields that `InitAndRegisterCharacters` writes inside the registration (`MoveListID`,
  `BlinkInterval` 140, `BlinkTimer`, `ID`, `PreviousRoom` -1, `Loop` and `Frame` 0, `WalkWait` -1,
  `UpdateEffectiveValues`): a start without the registration misses them.
- **Pins:** `StartedGameIsAsPinned` (195 lines: every row of both tables of three characters, the options, the
  palette, `Paused`, `IfacePopped`, `DisplayedRoom`, the error text) beside the first batch's two, all written
  on the unchanged code and unchanged after; a dump of the real start of the auto-test game (the state, every
  character, the options, the palette, the GUI's text direction, the script objects' ids; 1,400 lines) before
  and after: identical but for the clock's two fields.
- **Verified** (the whole tree before it was cut into commits: step 4a, the label's initializer, both
  batches; the commits between were not built one by one, each is a snapshot's state or differs from one
  by the label's initializer and the two reload functions' names): the MSVC build and
  1,348 of 1,348 unit tests; the auto-test game, 2414 of 2414 on Software, Direct3D 9, Direct3D 11 and OpenGL;
  the pre-push stages `format`, `helpers`, `layers`, `buildlists`, `build`, `tidy`, `headers`, `emscripten`
  and `msbuild`. Then the one WSL pass of the session: `linux` (GCC: the build, the header check, 1,348 of
  1,348 tests), the sanitizers (ASan, UBSan and leaks on the unit tests and the auto-test game: no finding,
  which also confirms the label's initializer), and `libcxx` (345 headers).
- **Not verified:** an 8-bit game's preload image (read in the code, not run); the reload for a restore; a
  real plugin at startup.

### 5.11 step 2: a restore reads into a second `Game`

*Definition:* PLAN.md 5.11 step 2: a restore reads the save into a second `Game`, validates it and makes it
the running one; a failed read or a refused `validate_restored_save` goes back to the first; one managed pool
and one set of dynamic sprites per `Game`. The design is RUNTIME-SPLIT.md 8, "The design of step 2".

**Status (2026-11-17): done**, in seven commits, "Engine: the play-through state is a member of Game or Room
(5.11)" to "Docs: 5.11 step 2, a restore into a second Game (5.11)", cut from the batches' snapshots; not
pushed. The supervisor (Fable 5.2 `high`) wrote the design from two
inventories made by Opus 5.5 subagents (everything that holds an address into `Game`, `Room` or the pool; every
path of a dynamic sprite), then five Opus 5.5 subagents built it in batches, each built and tested once and
reviewed: the sprites in a worktree beside batch A1, the others one after the other in the main tree.

- **Batch A1, the play-through state into the contexts:** the room states, the overlays and their animations,
  the move lists, the GUI button animations, the script shaders' numbers, the video controls and the script
  handles of audio clips, joysticks and touch pointers are members of `Game`, the room's drawing surface
  handles of `Room` (they were module statics, which a read into a second game would have overwritten). The
  managers of regions, walkable areas, walk-behinds and audio clips now write the restored handle into
  `Game::Handles`, as the others did (a defect: the script's `region[]`... arrays kept the handles of the
  start).
- **Sprites:** `DynamicSpriteSet` (`Common/gfx`), `Game::DynamicSprites`; the sprite cache answers a dynamic
  slot from the attached set and keeps its storage, limit and eviction for the sprite file's sprites;
  `SwitchGameSprites` attaches another game's table and set and carries the asset sprites' infos over.
  `SpriteCache::operator[]` has one more test of the slot's flags, which it had already loaded, before the
  unchanged asset path; `IsSpriteLoaded` asks the cache's storage first and the set only on a miss. A dynamic
  sprite is no longer dropped when the cache's limit is 0.
  **Timed** (2026-11-17, MSVC x64 Release only, by the user's choice; a benchmark built into `common_test` of
  two worktrees, the commit before the step and the finished tree: a cache over an in-memory sprite file with
  every sprite loaded, 1,024 dynamic sprites, the file's sprites read in a fixed shuffled order; the best of 9
  passes, the two programs run in turn 5 times; nanoseconds per call, before and after):

  | Call | 4,096 file sprites | 5,000 file sprites |
  |---|---|---|
  | `operator[]`, a loaded sprite of the file | 22.1 → 20.9 | 22.1 → 22.6 |
  | `operator[]`, a dynamic sprite | 8.1 → 6.3 | 8.8 → 6.9 |
  | `DoesSpriteExist` then `operator[]` | 19.8 → 19.4 | 20.3 → 21.0 |
  | `IsSpriteLoaded` | 9.6 → 10.1 | 10.0 → 11.1 |

  A dynamic sprite's read is 22% faster (its hash table holds the dynamic sprites alone). A file sprite's read
  moves by 0.5 to 1 ns either way with the number of sprites: the cache's table no longer holds the dynamic
  ones, and with 4,096 against 5,120 entries the two builds had different bucket counts in the first column
  (the standard library's table grows eightfold past 4,096), equal ones in the second, where the read costs
  0.5 ns (2%) more. `IsSpriteLoaded` costs 0.5 to 1.1 ns more (it is no longer a tail call); the draw module
  calls it once per texture made, not per frame. The benchmark is
  `.compare/helpers/511s2/spritecache_bench_test.cpp`. GCC was not timed. **Accepted by the user**
  (2026-11-17): the 0.5 ns on a file sprite's read and the `IsSpriteLoaded` nanosecond.
- **A second game:** a `Game` owns its `Room` (`GetRoom()`, the global `engineRoom` is gone) and its managed
  pool (the script ring's `pool` is the current game's; `ManagedObjectPool::Swap` parks the other's: no access
  of the VM changed); `Game::SetCurrent` and `CurrentGameScope` switch the game, its room, the pool and the
  sprite cache's attachment. `StartGame(Game &, config, debug_mode)` starts any game and writes that game
  alone: the registration of the script objects in the pool is apart from their export to the script system
  (`ExportGameEntities`, once, for the engine's game). `EndGame` ends a game aside. What was left of step 1 is
  placed: the character fields that the registration wrote are initializers (`PreviousRoom`, `BlinkInterval`,
  `BlinkTimer`, `WalkWait`) or part of `StartGameValues` (`ID`, the effective values), the palette's copy is
  `SetStartingPalette`, called where it was (the 8-bit preload image is unchanged), and a new game's room has
  its starting values from `SetStartingRoomValues`. The pinned start text changed for five character fields,
  to the values the engine's start has always given: the fixture's partial start had not run the registration.
- **The exchange:** `Game::ExchangeContents` (`game_exchange.cpp`), by the table of RUNTIME-SPLIT.md 8; the
  pools are rebound by address (`ManagedObjectPool::RebindAddress`) over the 17 lists of static script objects;
  the scripts' global data changes places with the other game's `ScriptData` image; a
  `static_assert(sizeof(Game) == ...)` in the Windows x64 Release build makes a new member fail the build
  until it is placed there.
- **The restore** (`RestoreGameState`, savegame.cpp; `DoBeforeRestore` is gone): `ReadSaveIntoGame` (a game
  started aside, the components that the game's `OPT_SAVECOMPONENTSIGNORE` leaves out carried from the running
  game through the component code, the save read, the plugins' data buffered), `SuspendRunningGame`,
  `KeepAcrossRestore`, the exchange, `EnterRestoredGame` (the old `DoAfterRestore`), and on a refusal
  `LeaveEnteredGame`, the exchange back and `ResumeGame`. In room.cpp: `LeaveRoomScreen`, `SuspendRoom`,
  `ResumeRoom`, `ExportRoomEntityNames`, `RemoveRoomEntityNames`. A game aside is silent
  (`Game::IsCurrentAside()`: `notify_sprite_changed`, the two shader deletions and the room surfaces' release
  return early). `load_game` no longer has `data_overwritten`: an error means the game goes on.
- **Found by an audit of every restored type against its reader** (which fields no component writes, a script
  can change and nothing recomputes or keeps): the character's inventory quantities (the reader added the
  saved ones to those the character had; fixed: cleared first, test
  `SavegameContent.ItemsThatTheSaveDoesNotListAreNotKept`) and the buttons' image offsets (kept across a
  restore as before; saving them is for 5.12). Everything else is saved, recomputed, kept, or never written
  after the start.
- **Found and fixed on the way:** a save cut inside the managed pool ended the engine (`quitprintf` on an
  unknown object type): `ReadFromDisk` checks each entry and returns an error; the two room surface release
  functions indexed an empty list for a surface that was not attached.
- **Tests:** 27 new unit tests (the set and the cache, `Swap` and `RebindAddress`, a game started aside leaves
  the current one as it was, a save read into a game aside equals the game that wrote it, two games exchanged
  hold each other's contents, a save cut at six places leaves the running game as it was, what a restore
  keeps, the carried components, the plugins' data buffered, a game aside notifies no sprite change, the reset
  of a script's global data); and **`restore_flow`**, a game run by `ctest` like `compat_restore`
  (`Engine/test/data/restore_flow`: its script, the built package and `make_fixture.py`, which unpacks the AGS
  4.0 Sierra template, upgrades it with the fork's editor and builds it with the tree's `agsbuild`): it saves,
  then restores a truncated save, a save its script refuses, a save with the GUI component ignored and a plain
  one, and checks script variables, a managed array, the player, a dynamic sprite's pixels, two overlays, a
  label and a hotspot after each. Before the last batch the engine quit in the second and third.
- **Verified** (the whole tree, 2026-11-17): the MSVC build of `.tidy/dev` and 1,376 of 1,376 tests
  (`restore_flow` and both `compat_restore` among them); `restore_flow` also on Direct3D 9, Direct3D 11 and
  OpenGL; the auto-test game, 2414 of 2414 on the four renderers; the pre-push stages `format`, `helpers`,
  `layers`, `buildlists`, `build`, `tidy`, `headers`, `libcxx`, `emscripten` and `msbuild`.
- **Not verified:** the `linux` stage, the sanitizers and GCC, the sprite lookup's cost with GCC included (no
  WSL run: the user's choice for this step; CI's GCC job is the first to compile it); the Debug build, where
  the new asserts run; the audio and the
  plugins' data given back after a refusal, videos, script shaders and an 8-bit game through a restore (no test
  has them); the build without the video player (read only); macOS, Android, iOS.

### 5.11 step 3: the reload deleted, what a restore keeps settled, a restart from the definition

*Definition:* PLAN.md 5.11 step 3: delete what step 2 made unreachable (the reload of the game file for a
restore and what hung on it); settle, line by line, what `KeepAcrossRestore` takes from the running game;
`RestartGame()` without a restart point starts a new game from the definition. The design is
RUNTIME-SPLIT.md 8, "The design of step 3".

**Status (2026-11-18): done**, in five commits, "Common, Engine: nothing reloads the game file for a restore
(5.11)" to "Docs: 5.11 step 3, what a restore keeps and a restart (5.11)", cut from the batches' snapshots (a,
c, b, in that order), then the supervisor's two corrections with the three fixes that the sanitizers asked
for, then the documents; not pushed. The supervisor
(Fable 5.2 `high`) wrote the briefs and the design, reviewed each batch and asked the user four questions;
four Opus 5.5 subagents did the work, one after the other in the main tree, each with one build: the
deletions, a read-only inventory beside them, the restart, the settling.

- **Batch a, the deletions:** `ReloadGameForRestore`, `ScheduleGameReloadForRestore`,
  `EngineServices::ReloadGameForRestore`, `ePSAReloadGameForRestore`, `reload_restore_slot`,
  `reload_restore_cmp`; `SaveRestoreFeedback` and `RestoreGameStateOptions` (a restore takes the component
  selection; `load_game` lost `startup`); `kSaveRestore_ClearData` (nothing read it once the retry branch was
  gone); `PreservedParams::GameOptions` and `CopyPreservedGameOptions`; `DialogOptionDef::OriginalText`;
  `GameState::FreeProperties`; `GameDef::GetPreservedOptions` (batch b). What the deleted code did and must
  still hold is in one place each: `ReadGameSetupStruct` does not take the restricted options at or below 39
  from a save (no restricted option is written after the start: grep of every one); `Dialog_SetOptionText`
  and `ReadDialogOption` compare with and take the definition's text. One difference: the two "preserved"
  options (55, 58) are now taken from the running game after it was suspended, not before (they differ only if
  a leave event sets one). `game.cpp` no longer includes `main/engine.h`, one line less in the layers'
  baseline.
- **The inventory** (`.compare/briefs/inv-511s3-keep.md`, local): every line of `KeepAcrossRestore`, every
  `Transient` row and the script data question, each with its writers, readers, script visibility and what
  dropping the copy changes; and every statement of the engine's first start sorted by "once per process" or
  "per game start". It found that step 2 had changed one outcome without saying so (the script data of a
  module that the save lacks: the reload used to give it its compiled values), that three kept values were
  defects, that six were the process's, and the defects listed below.
- **Decided by the user** (2026-11-18; two dialogs, the options shown as code): (1) the six process values
  leave `Game` for `EngineServices` (not: one function that copies them for good); (2) every other leftover
  becomes a new game's value, the four changes that can be noticed included (the first form of this question,
  a list of member names in groups, was answered "I don't understand what this is about"; asked again with
  one concrete example and the visible effects in plain words, it was answered at once); (3) the script data
  of a module that the save lacks stays the running game's, against the supervisor's advice of the compiled
  data; (4) `RestoredSaveInfo.RetryWithoutComponents` stays a refusal, with a message that says so.
- **Batch c, the restart:** `RestartGameFromDefinition` (savegame.cpp), `EnterNewGame` and `BeginNewGame`
  (game_init.cpp; `start_game` is `set_runtime_start` and `BeginNewGame`), `restart_game` restores the restart
  point if its save exists and restarts from the definition otherwise. `StartGame` gives a new game the
  inventory lists (`FillInventoryLists`, in `StartGameValues`) and the translation's values
  (`ApplyTranslation`, split out of `init_translation`). Departures from the brief, all kept: `BeginNewGame`
  takes whether to fade out (the running game's room has faded out already; a second fade-out would send
  `AGSE_TRANSITIONOUT` twice); a restart asked for in `game_start` with no restart point is refused (the new
  game's `game_start` would ask again); `EnterNewGame` gives the audio the new game's master volume (the
  inventory had missed it).
- **Batch b, the settling:** `RoomChangeCount`, `EventClaimed`, `GammaAdjustment` and `Screen` (`ScreenState`:
  `IsFadedOut`, `InRoomTransition`, `SavedViewportBitmap`) are members of `EngineServices`; three rows left
  `kGameStateFields`, `sizeof(Game)` went from 75,552 to 75,536; `KeepAcrossRestore` holds the options above
  39 and the buttons' image offsets, each "until 5.12"; every deleted line was checked against the code
  first; the unit tests of the `GameEntities` fixture get a new `EngineServices` each, so that none depends on
  the order. Functions that run every frame and gained one `EngineServices::Current()` (a pointer load):
  `processallevents`, `run_function_on_non_blocking_thread`; per event: `run_claimable_event`,
  `process_event`, `run_event_script`. None is on a hot path as STYLE.md lists them, and nothing was timed.
- **The supervisor's two corrections after batch b:** `GameRestoredCount` is counted when the running game is
  suspended (in `RestoreGameState` and the restart), no longer at every attempt in `load_game`: with batch
  c's check in `new_room`, a `RestoreGameSlot` of a missing slot in a leave event would have cancelled the
  room change; and the error text is translated when a restored or restarted game is entered
  (`TranslateGameErrorText`), since a game aside cannot ask the plugins, which translate first.
- **Defects found and fixed:**
  - `new_room` went on after its leave events with a game that a restore had replaced: it ran the restored
    game's leave event and the plugins' hook, wrote `BgFrame` into the replaced game's `Room`, which was
    destroyed, and loaded the old target room. It returns now when `GameRestoredCount` changed; the scenario
    `leave_restore` fails without the check ("overlay=invalid textoverlay=invalid room entries=2(before 1)");
  - `Play.OverlayCount` was 0 after a restore with overlays (confirmed: neither `ReadOverlays` nor
    `restore_overlays` counted), went negative, and reset the draw index while overlays were alive; the
    restored overlays all had draw index 0, the walk-behinds'. `restore_overlays` counts them and gives them
    their indexes; the row is `Derived`;
  - a pending `ChangeRoom`'s position and auto-position were applied in the restored game; the location
    remembered by `Mouse.SaveCursorUntilItLeaves` replaced the restored cursor on the first frame (both by
    dropping the copy);
  - `Game.ChangeTranslation("")` left the translated error text; `close_translation` puts the game's back;
  - a game started aside had starting items and empty inventory lists.
- **What a script, a plugin or a player can see that differs from before step 3:**
  - `RestartGame()` with no restart point restarts the game where it showed "Unable to restore": scripts'
    variables at their compiled values, `game_start` and the first room's events run again, the loop counter
    0, the mouse at the centre, a new random seed, the volume, speed and title of a new game, the gamma kept.
    Plugins see `AGSE_TRANSITIONOUT`, `AGSE_ENTERROOM`, `AGSE_TRANSITIONIN`, no restore event and no data:
    they keep their state. A restart point left in the save folder by an earlier run is still restored, as
    before; the Sierra template's `game_start` sets one;
  - a restore or restart asked for in a room's leave event leaves the game that comes in in its own room; a
    refused restore there also drops the room change (the game was suspended and resumed in its room);
  - after a restore: `Game.BlockingWaitSkipped` is 0 until the next wait; a restore asked for in "before
    fade-in" no longer runs `validate_restored_save` and `on_event` as if inside that event; an animated
    mouse cursor starts at its first frame (one with `MCF_ANIMMOVE` advances one step on the first frame);
    the built-in dialogs' row height follows font 0 as loaded now; a `NewRoom`, `RunDialog` or `StopDialog`
    called from `validate_restored_save` or `on_event(eEventRestoreGame)` of a restore that was asked for
    inside `dialog_request` is handled as an ordinary call (not traced to the end);
  - restored overlays of equal z-order are drawn in the order of their ids;
  - a failed restore (no such save) no longer claims the event that asked for it: the other modules' handlers
    of that key or click run, as when nothing happened;
  - the first start fills the inventory lists before the plugins start (the same values, earlier).
- **Tests:** 1,382 unit and game tests (step 2 ended at 1,376; +2 with batch a, +4 with c, the same count
  after b, where one was replaced and one added). New or rewritten:
  `RestoreLeavesTheRestrictedOptionsAsTheGameHasThem`, `DialogOptionWithoutItsOwnTextTakesTheDefinitions`,
  `GameExchangedInByARestartIsANewGame`, `StartedGameListsTheStartingItems`, `RestoredOverlaysAreCounted`,
  `RestoreTakesTheSaveAndKeepsWhatNoSaveHoldsYet`, `KeepAcrossRestoreGivesWhatNoSaveHoldsYetAlone` (the
  running game changed in every field of every role and every member without a table; after the keep the
  incoming game differs from a new one in the options and the button offsets only). `restore_flow` has nine
  scenarios: step 2's five (the mouse mode added to both states: a restore gives the save's), `restart`,
  `after_restart`, `restart_point`, `leave_restore`.
- **Verified** (the finished tree, 2026-11-18): `prepush.py`, every stage: `format`, `helpers`, `layers`,
  `buildlists`, `build` with `ctest`, `tidy`, `headers`, `libcxx`, `emscripten`, `linux` (GCC 13 in WSL,
  1,382 of 1,382: **the first GCC build of step 2 as well**, and it compiled without a change), `msbuild` (five solutions, the editor's NUnit
  tests); the auto-test game, 2414 of 2414 on Software, Direct3D 9, Direct3D 11 and OpenGL; `restore_flow` on
  the four renderers (after batch b; the corrections after it ran it on Software, in `ctest`).
- **The sanitizers** (`prepush.py --only sanitizers`: ASan, UBSan and leaks on the unit tests and the
  auto-test game with GCC in WSL; the first run since before step 2) found three things, all step 2's, fixed
  here; the second run has no finding in 7 logs:
  - a leak in every engine run: the two copies of the walkable areas that a room load makes
    (`Room::WalkAreaBackup`, `WalkableAreasTemp`) were globals until step 2 and are raw pointers of `Room`
    since; the running game's `Room` is destroyed at exit without `ReleaseRoomResources`. `Room::~Room`
    deletes them;
  - a write past `Game::Handles.Characters` in `CCCharacter::Unserialize`, in the test
    `TruncatedSaveLeavesTheRunningGameAsItWas`: the test altered every saved field of the characters, `ID`
    among them, so its save held an index one past the list. The test keeps `ID` now; the readers still
    trust a saved index (open item);
  - a load of 2 from an `AnimFlowDirection` (two values) in the tests' `PrintFields`: `FieldValue::Alter`
    added one to an enum. It gives an enum 1, or 0 if it was not 0.
  After these three fixes: the MSVC build and 1,382 of 1,382 tests, `format`, `helpers`, `layers`, `tidy`,
  `headers`, `libcxx` and the sanitizers again; the other stages and the auto-test game on Windows ran before
  them and were not repeated (the fixes are a destructor, one branch of a test helper in a header, and a
  test).
- **Not verified:** the translation's values on a started game and the `close_translation` fix (no
  translation fixture); audio (the test games run without sound), plugins, videos and an 8-bit game through a
  restart; a failed restore in a leave event (the counter's correction has no scenario); the refusal of a
  restart in `game_start`; the draw order of restored overlays (the indexes are given, not checked); the cost
  of the new `EngineServices` lookups (not on a hot path, not timed); macOS, Android, iOS, the Linux builder
  image's GCC 8.

### 5.12 step 1: the new save file, written from the field rows

*Definition:* PLAN.md 5.12 step 1: the field records in Common, the new file (signature, one revision, block
framing), the eight blocks whose structs have tables written as records with every object in full, the
other blocks carried as the legacy component's bytes, the writers of the converted components deleted, the
schema snapshot, a save of the last engine with the old format as a fixture. The design is RUNTIME-SPLIT.md
6a, "The design of 5.12".

**Status (2026-11-18): done**, in four commits, "Common, Engine: field records, the stored form of a struct
(5.12)" to "Docs: 5.12 step 1, the new save format (5.12)", cut from the batches' snapshots (the codec, the
safety net, the blocks with the fixes of the verification, the documents); not pushed. The supervisor (Fable 5.2 `high`) designed it, wrote the briefs, reviewed each batch and
ran the verification; four Opus 5.5 subagents did the work: a read-only inventory, the codec (main tree), the
safety net (a worktree at `e22f606f3`, beside the codec), the blocks (main tree, after both).

- **Decided by the user** (2026-11-18, before any code): the versioning. Asked for the decision first, shown
  one revision number for the whole save with names inside it; asked what happens with feature branches that
  each change a component (both take the next number: a branch build's saves may be misread after a merge),
  shown a list of named format features instead (a merge is a union); chose the single number: "savegames are
  low priority, they don't have to guarantee to work until we bundle an actual commit on the main branch". A
  plain counter from 1, not a release number as upstream's `4000034` (the supervisor's choice on the user's
  open question, not objected to).
- **The inventory** (what the seven components with tables write, against the rows): every `Saved` row was
  written but `CharacterDef::ScriptName` (a wrong role: `FromDefinition` now, as the dialogs' and cursors')
  and a dialog option's `Text` when no script set it (by design; kept); about thirty saved values are members
  of `Game`, `Room`, `Camera` and `Viewport`, outside any table; two written values were dropped by the reader
  (`SeparateMusicLib`, the gamma); `Properties::ReadValues`' error was ignored in three readers; the timers, the
  do-once tokens and every property list were written in the hash table's order.
- **The codec** (`Common/util/field_record.h/.cpp`, `field_table.h`): `FieldTable` has a name (43 `Fields()`
  definitions); eight stored kinds (`FieldKind`), `ValueShape`, `RecordType`, `RecordSchema`, `RecordOutput`,
  `RecordInput` (one error state with the path of the value, a bound on every count, length notes for a list
  of records that keeps its length); `Shape`, `Write`, `Read` and `EqualSaved` per value type; `AddRecordType`,
  `AddRecordTypePart`, `WriteRecord` (whole, and the fields a type lists), `ReadRecord`, `SavedFieldsEqual`.
  `field_table.h` went from 682 to 1,184 lines; a file that includes only it compiles in 0.53 s against 0.48 s
  (MSVC Release, the fastest of three). Five tool projects compile the table sources themselves and got the new
  file. Found by the supervisor's review: the reader bounds counts by `Stream::GetLength`, which a deflate
  stream does not have, so a block of records is inflated into memory first.
- **The safety net**, made on the unchanged tree, where the old writers were known good:
  `Engine/test/data/legacy_save/` (`agssave.plain`, 29,759 bytes, and `agssave.deflated`: one state with every
  saved field altered, two GUIs with twelve controls, overlays, two room states, a temporary room, move lists,
  dynamic sprites; `plain.txt`, `deflated.txt`: the 1,922 lines `<place>.<field>: <restored> != <started>` that
  the buffer changes in a new game) and the test `LegacySave.OldFormatSavesAreReadAsTheEngineWroteThem`, which
  requires every line (a row added later gives no line; a row dropped later loses its line by hand). Proved
  once: with `ch.Baseline`'s read removed it fails naming the three characters' `Baseline`. The generator is
  `.compare/512/net/generator.patch` (local; it works at `e22f606f3` only). Not in the buffers: playing audio
  channels, plugin data, the script components (the whole-save fixtures have those), the loop counter. And
  `compat_restore_draconian-old-format`: a save written by the engine of `e22f606f3` on the 4.0.0.30 fixture
  game (`compat_restore.cmake` takes a `GAME`).
- **The blocks** (`Engine/game/save/savegame_blocks.h/.cpp`, 1,657 lines; `savegame_components.cpp` went from
  2,784 to 2,177): as RUNTIME-SPLIT.md 6a describes them and "As built" there. `SaveRevision`, `SaveDataFormat`
  (which format, which number: it replaced the `SavegameVersion` parameter of the restore functions),
  `ReadGameData`, `PrescanGameData`, `UpgradeRestoredGame` (no step yet), `ReadFramedData` (the deflate handling,
  one function for both formats), `SavegameComponents::FindCarriedComponent`. Deleted: `WriteAllCommon`,
  `WriteComponent`, the eight converted components' writers and their helpers, `GameState::WriteForSavegame`,
  `Character::WriteToSavegame`, `QueuedAudioItem::WriteToSavegame`. Every statement of the eight legacy
  readers that is not an assignment or a version branch was listed with where it went (the agent's report):
  the restricted options' filter, the values that go through `RestoredData`, the cameras and viewports made
  for the pool's reader, `FinishRestoredCharacter` (the inventory's cap, `UpdateEffectiveValues`), the audio
  position's clamp and the clip index check, the dialogs' definition texts, the content assertions with the
  same messages.
- **What a script or a player can see that differs:** the options 40 to 98 that a script sets come back from
  the save (they were the running game's; `OPT_GAMEFPS` now agrees with the saved speed); the parsed words of
  the restored game replace the list (they were appended: the disabled test of 5.1a is enabled);
  `HasSpeechVoice` is its own value (it read as "voice or blocking"); a save of this engine is not read by
  upstream's or by an earlier build of the fork ("not an AGS save"); a save of a later revision is refused
  with the engine version that wrote it.
- **Size**, the same state saved by both engines, deflated: the fixture game's restart point 7,850 to 10,331
  bytes; a private AGS 4 game's own save in one room 26,244 to 28,084 bytes (144 KB to 120 KB inflated). The
  names cost about 2 KB a save, a fixed amount; step 2 leaves out what the play never changed.
- **Tests:** 1,416 (1,382 at the end of 5.11). Every test of the
  three save files is listed with its fate in the agent's report: the round trips moved to the blocks with no
  field excused but `GuiProperties` and `GuiControlProperties` (the carried GUI block; the test process has no
  GUIs); `GameStateFlagsAreInt32sAtTheScriptsDistances` removed (the old writer's layout; the reader's side is
  three lines of `plain.txt`); `ProcessIdleThisTimeIsOneByte`, `SaveOlderThan400IsRefused` and
  `DescriptionWithoutFileFormatBlockIsRead` rewritten on legacy bytes built by hand. New: `SaveSchema.*`
  (the snapshot `Engine/test/data/save_schema.txt`, 347 lines; every field storable; no two tables of one
  name), `FieldRecord.*` (11), the file's signature and revision cases, a field or a record type that one side
  lacks, objects left out of a list and in another order, an unknown, a truncated and a short block, the same
  state giving the same bytes whatever the order of its maps, the options, and
  `LegacySave.OldFormatSaveComesBackTheSameThroughTheBlocks` (the legacy buffer read, written as blocks, read
  again: the same lines but `RestoredData`'s).
- **Verified** (the finished tree, 2026-11-18): `prepush.py`, every stage: `format`, `helpers`, `layers`,
  `buildlists`, `build` with `ctest`, `tidy`, `headers`, `libcxx`, `emscripten`, `msbuild` (five solutions, the
  editor's NUnit tests), `linux` (GCC 13 in WSL, 1,416 of 1,416; one WSL pass, at the end); the auto-test game,
  2414 of 2414 on Software, Direct3D 9, Direct3D 11 and OpenGL; `ci/corpus/run.py`, 53 of 53 rooms; the three
  `compat_restore_*` cases and `restore_flow` (its nine scenarios save in the new format) in `ctest`. Fixed
  after the first run: two clang-tidy findings in test helpers (suppressed with their reasons), `Shape` listed
  in `check_helpers.py`'s `KNOWN` beside `Equal` and `Alter`.
- **The sanitizers** found one thing, at two lines: a revision of 2 read into `SaveRevision`, an enum of the
  values 0 and 1 (the test of a newer save). The enum has a fixed underlying type (`int32_t`): it holds
  whatever number a file has until it is refused. After the fix: the MSVC build and 1,416 of 1,416 tests, and
  the sanitizers again with no finding in 8 logs (the GCC build of that run compiled the fixed header; the
  `linux` stage and the other Windows stages ran before the fix and were not repeated: one enum's underlying
  type).
- **Not verified:** a restore of a new-format save in the private game (its script saves; nothing in the run
  restores); audio channels through a save (the test games run without sound); plugins; an 8-bit game; the
  speed of the codec (it reads a number a byte per virtual call; a save is not a hot path; time on the corpus
  game is step 2's measurement); macOS, Android, iOS, the Linux builder image's GCC 8; the Xcode project (the
  build-list check only).
- **Closed since** (record moved from "Open items from finished tasks", 2026-11-23, of 5.1a steps 3 and 4): a
  custom property map with more than one value and the script timers were written in the hash map's iteration order,
  so two saves of the same state could differ; a map is stored and printed in the order of its keys now
  (`FieldValue` of `std::unordered_map`, `Common/util/field_table.h`, `7de5382c8`). The restore that appended the
  saved parsed words to `GameState::ParsedWords` replaces them: the test `SavegameContent.ParsedWordsAreReplacedByARestore`
  (`Engine/test/savegame_components_test.cpp`) is enabled (`d9e941aa6` removed its `DISABLED_`). A save's voice flags are two `bool` fields
  (`HasSpeechVoice`, `IsSpeechVoiceBlocking`), so a save no longer takes any non-zero word as "has voice".

### 5.12 step 2: a save holds only what differs from a new game

*Definition:* PLAN.md 5.12 step 2: an object of an entity list whose saved fields equal a new game's is left
out of the save; size and time on the corpus game against the old format. The design is RUNTIME-SPLIT.md 6a,
"Only what differs from a new game".

**Status (2026-11-21): done**, in two commits, "Common, Engine: a save holds only what differs from a new game
(5.12)" and "Docs: 5.12 step 2, saves without the unchanged objects (5.12)"; not pushed. The supervisor (Fable 5.2 `high`) wrote the brief (`.compare/briefs/brief-512-step2.md`), reviewed the
result and ran the verification and the timing; one Opus 5.5 subagent did the work in the main tree, in one
batch with one build.

- **The baseline** (`savegame.cpp`): `StartGameToReadInto` (`StartGame`, `ClearForRestore`) is the one function
  that starts the game a save is read into; `ReadSaveIntoGame` and `StartSaveBaseline` call it.
  `SaveGameState` starts a baseline when the selection has a block with an entity list
  (`SavegameBlocks::HoldsEntityLists`, a column of the block table), gives it to `WriteAll` with the scope
  closed and ends it. `WriteComponentsToBuffer` passes none.
- **The writer** (`savegame_blocks.cpp`): `EntityRecords<Records...>` states an entity's record types once
  (`CharacterRecords`, `InventoryRecords`, `DialogRecords`, `MouseCursorRecords`, `ViewRecords`,
  `AudioTypeRecords`) and gives the schema's describe list, the write, the comparison and the read;
  `ObjectsToWrite` lists the objects that differ from the baseline's (and any that the baseline's list lacks);
  a block with no object writes an empty schema. Dialogs: the live dialogs are compared, the copy with the
  blanked texts is written, as before. The format, `kSaveRev_Current` and `save_schema.txt` are unchanged: a
  build of step 1 reads these saves.
- **Where a save runs** (read in the code): `SaveGameSlot` and `SetRestartPoint` (queued inside a script, run
  when the script stack is empty), the save dialog and the save key (outside a script), a plugin through
  those script functions, and `validate_restored_save` calling `SaveGameSlot` (run as a post-script action
  inside `EnterRestoredGame`, after the exchange). No script is on the stack and no game is aside at any of
  them. A save runs where a restore cannot, in `game_start`; a game started aside does not depend on the
  running game's room.
- **Size**, the same state by the three engines, deflated as the engine writes: a private AGS 4 game's own
  save in one room 26,244 (old format), 28,084 (step 1), **24,682** bytes (6.0% under the old format); the
  fixture game's restart point 7,850, 10,332, 9,091 (a new game: no object in any list, and the names of the
  "Game State" and "Audio" records are the fixed cost left). Per block of the first, stored bytes:

  | Block | Old format | Step 1 | Step 2 | Objects written |
  |---|---|---|---|---|
  | Audio | 54 | 246 | 233 | 0 of 5 types |
  | Characters | 403 | 975 | 885 | 5 of 8 |
  | Dialogs | 15 | 88 | 14 | 0 of 0 |
  | Inventory Items | 296 | 390 | 14 | 0 of 21 |
  | Mouse Cursors | 71 | 137 | 14 | 0 of 10 |
  | Views | 3,673 | 3,257 | 502 | 1 of 84 |
  | All blocks | 20,336 | 22,432 | 19,003 | |

  The empty schema is 333 of those bytes (25,015 without it, 1.3%; the brief's bar was 1%).
- **Time**, the write of the game data alone (`SaveGameState` into memory; not the screenshot, not the file),
  the same save, by three engines built with a local timer (`.compare/helpers/512/apply_timer.py` in worktrees
  of `e22f606f3`, `b637b8f35` and the snapshot; `time_save.py`: five rounds, the engines in turn, 200 writes
  each, nothing else running, MSVC Release):

  | Engine | Bytes | Median of a write | Fastest |
  |---|---|---|---|
  | old format | 21,429 | 2.53 ms | 2.39 ms |
  | step 1 | 23,342 | 2.50 ms | 2.36 ms |
  | step 2 | 19,911 | 2.77 ms | 2.53 ms |

  Step 2 costs 0.25 ms a save: the start of a whole game (the copies of every list and of the GUIs, the GUIs
  rebuilt, every script object registered and then unregistered by `ClearForRestore`), of which the
  comparison needs the entity lists and the characters' start values. Reported to the user with the
  recommendation to accept it (a save is not a hot path; a lighter start would split the function that the
  reader and the writer share). **Decided by the user** (2026-11-21): kept for now and logged for a later
  review, which is PLAN.md L.4.
- **Tests:** 1,426 (1,416 after step 1). `FieldTable.AlterFieldChangesOneRowAlone` (`AlterField`, new in
  `field_table.h`: one row's field changed alone; `AlterInto`'s row body is shared, not copied); in
  `savegame_test.cpp` a list with an empty schema read by the reader, and the selections that have entity
  lists; in `game_entities_test.cpp` the fixture `SaveAgainstBaseline` with seven tests: without a baseline
  every object is written; a new game saves no object and restores equal; an object changed in one record is
  the one object saved, with all its records (a character by its definition and by its state, one object of
  every other list, a view by one frame); **every saved row of every record type changed alone puts its
  object in the save**; changed and unchanged objects come back, and save, restore, save gives the same
  bytes; a dialog's texts (the definition's but the script's); a patched definition (an untouched character
  takes it, a played one keeps its save whole).
- **Verified** (the finished tree, 2026-11-21): `prepush.py --auto --base HEAD`: `format`, `helpers`, `layers`,
  `build` with `ctest` (1,426 of 1,426), `tidy` (one finding in a test helper, fixed, then clean), `headers`,
  `libcxx`, `emscripten`, `msbuild`; the auto-test game, 2414 of 2414 on Software, Direct3D 9, Direct3D 11 and
  OpenGL; `ci/corpus/run.py`, 53 of 53 rooms; `restore_flow` and the three `compat_restore_*` cases in `ctest`.
  WSL, once, at the end: `linux` (GCC 13, 1,426 of 1,426) and the sanitizers (ASan, UBSan and leaks on the
  unit tests and the auto-test game: no finding in 8 logs; each save there starts and ends a game aside).
- **Not verified:** a restore of a step 2 save in the private game (nothing in the run restores; `restore_flow`
  restores its own); a save made in `game_start` or from `validate_restored_save` at run time (read in the
  code); why one view of 84 differs from a new game's in the measured save (written, so restored as saved);
  macOS, Android, iOS, the Linux builder image's GCC 8.

### 5.12 step 3: what no save held, and the lists' script names

*Definition:* PLAN.md 5.12 step 3: what `KeepAcrossRestore` copies and the open items of 5.11 steps 2 and 3 that
are state a restore loses, each a behaviour change with its test; and the user's decision on matching lists by
script name. The design is RUNTIME-SPLIT.md 6a, "As built", step 3.

**Status (2026-11-21): done**, in two commits, "Engine: a restore gives back what no save held, script names
checked (5.12)" (`5dffb7191`) and "Docs: 5.12 step 3, what no save held and the lists' names (5.12)"; not
pushed. The supervisor (Fable 5.2 `high`) read the restore code, sorted
the items, wrote the two briefs (`.compare/briefs/brief-512-step3a.md`, `-step3b.md`), asked the user two
questions, reviewed each batch's diff and ran the verification; two Opus 5.5 subagents did the work, one after
the other in the main tree, each with one build (batch b one more, to see its tests fail on batch a's engine);
a Sonnet 5.5 subagent ran the games.

- **Sorted before any code:** of the six items of "Next up", four were a row's role or a few lines of the
  restore (the camera's shader, the last wait's result, the saved cursor's location, the room load); two live in
  carried blocks, which the format's rule says are replaced and never extended (the room objects' frame
  offsets, the buttons' image offsets). The first of the two turned out to be computable, the second not: it
  stays in `KeepAcrossRestore` until the GUI's block is records (5.1a step 5).
- **Decided by the user** (2026-11-21, one dialog, each option as code with a v1.0 and a v1.1 list of
  characters; both answered at once):
  1. *A save against a patched game:* the script names are in the save as a check, the index stays the key
     (not: the state follows the name, which leaves every other number of the save, a script's variables first,
     on the old list; not: today's, where the same count with two IDs swapped loads onto the wrong objects
     without a message). The cost stated in the option and accepted: a renamed script name refuses older saves.
  2. *A room object's frame offset:* always the current view frame's, 0 for a plain sprite (not: saved as it
     was in step 4, with the play unchanged). It changes what two cases draw during play (below).
- **A whole save of revision 1 first** (batch a, before any edit): the 4.0.0.30 fixture game run by the engine
  of `57cde9db0`, 10,011 bytes, restored by it with `PASS`. No whole save of revision 1 existed, and the unit
  tests write the current revision only. The new engine restores it: the first whole save that has a field
  the engine dropped. It ran as a case of `ctest` in the repository through the step's verification; **the
  user then decided** (2026-11-21) that such saves stay on the developer's machine and out of the repository:
  it is `.compare/save-revisions/draconian-rev1/agssave.001` (git-ignored), and `Engine/CMakeLists.txt` adds a
  case `compat_restore_local-<name>` for each save found there when the build is configured. CI runs none.
- **Batch a** (`savegame.cpp`, `game_state.h/.cpp`): `RestoreViewportsAndCameras` applies a camera's shader
  (the handle as the save holds it: the saved pool counts the camera's reference, as for a viewport) and takes
  the game as a parameter, so that a test runs it; `WaitSkippedBy`, `WaitSkippedByData`,
  `LocationNameSaveCursor`, `SwapPortraitLastLastCharacter` are `Saved`; `RandomSeed` is deleted (the two
  starts call `srand(time)` without it; `sizeof(Game)` 75,536 to 75,528; the legacy reader reads past the
  number, the two `legacy_save` texts lost their line by hand); `KeptAcrossRoomLoad` holds the six values the
  restore's room load must not take; `CheckRestoredCursor` refuses a saved cursor look or mode outside the
  game's cursors while the save is read (`kSvgErr_InconsistentData`). `compat_restore.cmake` passes
  `--background` (it lacked it).
- **The inventory of the room load** (every saved value assigned between the start of `LoadRestoredRoom` and
  the end of `EnterRestoredGame`; the agent's report has the table of 22 lines): besides the six kept, the
  loaded size (the room file's, right), the regions' light and tint and the areas' scaling (the save already
  wins, `ApplyRestoredRoomChanges`), the cursor (the saved one applied; differs only for a disabled mode), the
  accessibility options (the player's configuration wins, by design), and **the palette's background slots of
  an 8-bit game**, which the room load takes from the room file: not fixed, there is no 8-bit fixture.
  `set_cursor_mode` does not end the engine on a bad mode, as the brief said: it returns; the crash was the
  index into `MouseCursors`.
- **Batch b, the names** (`savegame_blocks.cpp`): `NamedList` (the list's name in the messages, a function that
  gives an object's script name from a definition) for the characters, inventory items, dialogs and mouse
  cursors; `WriteListNames` after the length and the counts, `ReadListNames` in `ReadListHead` and
  `ReadDialogsHead` (was `ReadDialogCounts`), which the read and the prescan of each list call. Each name is
  read within the block (`RecordInput::ReadString`); nothing is allocated from the saved count. The revision
  is still 2, renamed `kSaveRev_ListNames` (nothing of batch a was committed); the reader's branch for
  revision 1 is inside `ReadListNames`. `save_schema.txt` holds the rows and the revision, nothing of a
  block's layout: batch b did not change it.
- **Batch b, the frame offset** (`update_object_scale`, object.cpp): 0, then the frame's offsets when the
  object has a view and the game's views have its loop and frame. Per object and frame it costs a plain-sprite
  object one comparison and two stores, an object with a view four comparisons and about seven loads whether it
  animates or not (the `is_animating` test is gone); no context lookup and no call; not timed, and not on a hot
  path as STYLE.md lists them. The update runs before the first draw after a restore and after `SetView`, so
  no second place computes it.
- **What a script, a plugin or a player can see that differs:**
  - after a restore: a camera keeps its shader; `Game.BlockingWaitSkipped` gives the saved wait's result (it
    was 0 until the next wait); the cursor that `Mouse.SaveCursorUntilItLeaves` remembered comes back when the
    mouse leaves the location (a script that calls it at every frame over a hotspot used to remember the hover
    cursor as the one to go back to); portraits placed by the speakers' positions use both of the last two
    speakers; `game.anim_background_speed` keeps the script's value and an animated background its timing; a
    player standing on a region does not get its "walks onto" event again; a player still beyond the edge he
    came in by does not get the edge event; an object that stopped on a frame with an offset is drawn there;
  - during play: `Object.SetView(view, loop, frame)` shows the frame with its offset from the next update, not
    only once the object animates; `Object.Graphic = n` drops the offset of the frame shown before; an
    animation that ends with `eOnceReset` has the first frame's offset, not the last animated one's;
  - a save made before a patch that inserted, deleted, moved or renamed a character, an inventory item, a
    dialog or a mouse cursor is refused with a message that names the index and both names, where it loaded
    with states on the wrong objects (or was refused by its count); `Game.ScanSaveSlots` leaves its slot out;
  - a save with a cursor number the game does not have is refused and the game goes on, where the engine
    crashed;
  - a save of this engine is revision 2: step 2's build refuses it; revision 1 saves load. Random numbers do
    not change (the seed was never applied). Plugins see no change.
- **Size**, the private game's own save in one room, stored bytes: 24,682 (step 2) to **25,017** (+335, 1.4%;
  the old format's is 26,244): Characters 885 to 927, Inventory Items 14 to 165 (21 names), Mouse Cursors 14
  to 90 (10 names), Dialogs 14 (the game has none); the three new rows and the dropped one are in the rest.
- **Tests:** 1,442 with the local revision 1 save, 1,441 without it, as CI has it (1,426 after step 2; +3 with
  batch a: the revision 1 save's case, `RestoredCameraTakesItsSavedShader`,
  `SaveWithACursorOutOfRangeIsRefused`; +13 with batch b). Seen failing without the change: `restore_flow` with
  the new fixture on the engine of `57cde9db0` (`anim_background_speed=5` in five scenarios, `region_walks=2`
  in `leave_restore`); every test of batch b but the two that pin what must not change, each run alone on batch
  a's engine: the names in the block for every object written or not, two objects swapped and one renamed
  (four lists each: the restore was accepted and then crashed in `EnterRestoredGame`), the prescan, a list of
  revision 1 without names (the names stripped from a written save), names that run past the block, and four
  of the five frame-offset tests of `room_state_test.cpp` (the fifth pins the animating case). Reasoned and not
  run without the fix: the camera's shader, the three rows through `RestoreTakesTheSaveAndKeepsWhatNoSaveHoldsYet`
  (the schema snapshot was seen failing), the cursor check. `restore_flow`'s game has a region over the whole
  room with a "walks onto" event counted in a global, and sets `game.anim_background_speed` in both states
  (`make_fixture.py` `patch_room`; `game.ags` 281,093 to 284,804 bytes).
- **Not shown by a test:** the entry edge (only the edge events' guard reads it: it needs a room entered at an
  edge, an edge handler and a save with the player still beyond the edge) and the background animation's wait
  (a room of one background shows nothing of it); both are kept by the same function as the two that are.
- **Verified** (the finished tree, 2026-11-21): `prepush.py --auto --base HEAD`, every stage: `format`,
  `helpers`, `layers`, `buildlists`, `build` with `ctest`, `tidy` (two findings: constants of the new test
  fixture declared as plain members; made `static inline const`, the test target rebuilt, its five tests and
  the stage run again, clean; the other stages were not repeated for those two lines of a test), `headers`,
  `libcxx`, `emscripten`, `linux` (GCC 13 in WSL, 1,442 of 1,442), `msbuild` (five solutions, the editor's
  NUnit tests); the sanitizers, once (ASan, UBSan and leaks on the unit tests and the auto-test game: no
  finding in 9 logs); the auto-test game, 2414 of 2414 on Software, Direct3D 9, Direct3D 11 and OpenGL;
  `restore_flow`, nine scenarios, on the four renderers (Software in `ctest`); the four `compat_restore_*` (the revision 1 save among them, still in the repository then)
  cases in `ctest`; `ci/corpus/run.py`, 53 of 53 rooms. The corpus run's first try, with its default parallel
  jobs while the `prepush` build ran beside it, gave 43 of 53 (ten rooms "not loaded", the engine's log ending
  after SDL's start); with one job beside the build, and with the default jobs on the idle machine, 53 of 53:
  a corpus run is not started beside a build.
- **Not verified:** a restore in the private game (nothing in its run restores); a camera's shader through a
  restore in a running engine with a renderer that has shaders (the unit test runs the function); audio,
  plugins, videos and an 8-bit game through a restore; the cost of the frame offset's guard (not timed);
  whether upstream's restore has the same room-load and camera defects (the frame offset's code was read
  there, the others not); macOS, Android, iOS, the Linux builder image's GCC 8.

### 5.12 steps 4 and 5: the last carried blocks as records, the old format's reader deleted

*Definition:* PLAN.md 5.12 steps 4 and 5, with 5.9 step 5 for `RoomState`: room states, the loaded room, move
lists and overlays as records; the blocks of bytes written and read beside the others; then (D8, the user's
review of 2026-11-22) the reader of upstream's save format deleted with its tests and saves. The design is
RUNTIME-SPLIT.md 6a, "As built", steps 4 and 5; the briefs are `.compare/briefs/brief-512-step4-design.md`,
`-step4a.md` to `-step4d.md` and `brief-512-step5e.md`.

**Status (2026-11-22): done**, in six code commits and one of documents, not pushed: `9840c7767` (the
`[rename]`), `a3798c8b9` (the tables), `c9cce4cb3` (the five blocks as records), `c28373b49` (the `[move]`),
`80c6b5bba` (the `[delete]`), `8055dcdc2` (the refusal). One session: the supervisor (Fable 5.2 `high`) read
the code, designed, wrote the briefs and reviewed; five subagents worked one after the other in the main tree
(a Sonnet 5.5 `medium`, b, c and e Opus 5.5 `high`, d Opus 5.5 `medium`), each with one build. The commits were
cut from a snapshot per batch (`refs/wip/512s4/*`), since the tree also held another task's uncommitted work
(2.9f), which they leave out. The plan changed under the step: the
user's review (commits `b4f9e4fba`, `6185d10d1`) dropped the old save format while batch b ran, and the user then
dropped the fork's own revisions 1 and 2 and asked for step 5 in the same session.

- **Decided by the user** (2026-11-22): the legacy reader gets no new work, and its fixtures follow a rename only
  as far as the tests force; revisions 1 and 2 are not read (they held the five blocks as the old format's
  bytes, so reading them would have kept five old readers alive past step 5): the engine reads revision 3 on;
  step 5 in this session.
- **Decided by the supervisor, for the user to confirm:**
  1. *The rooms' script names are checked at the restore*, for every room the save holds a state of, against
     the room files read without their images, before the games exchange; not when the player enters the room
     (no refusal is possible there), and not in a prescan (every visited room's file per slot of a save list).
  2. *Names* (they are names of the save format now): `MoveList`'s `Path`, `StageSpeeds`, `StageFlags`, `Stage`,
     `StageStart`, `StageSteps`, `Done`, `RunParams`, `CurrentPos`; the overlay state's `Sprite`,
     `SpriteTransform`, `TintRed`..., `SpeechCharacterID` (`docs/refactor/fields-5.1a.tsv` has every line).
  3. *`RoomState`'s shape:* no `ObjectCount`, `ScriptDataSize` or `ContentFormat`; `IsVisited` a `bool`; the
     entities' play property values in each entity's state.
  4. *The 4.0 games' cases stay as `compat_game_<release>`* (the engine runs the game, which saves, and
     restores that save), where step 5's text deleted the cases with their saves.
- **Batch a** (`refs/wip/512s4/rename`): `MoveList`'s nine fields renamed with `Script/rename_fields.py` (257
  references in 6 files, 54 units); three `assert`s and six comments by hand: the tool reads Release units, where
  `assert` is compiled out, so a name inside one is found by search only. `compare_objects.py`: 683 objects
  identical. A whole save of revision 2 was made first (10,119 bytes); it is moot since revisions 1 and 2 are not
  read: both local saves are in `.compare/512/dropped-revisions/`.
- **Batch b** (`tables`): `FieldValue<Size>`; tables for `MoveList` (`CurrentPos` is `Derived`),
  `ScreenOverlayState` ("Overlay"; `ScaledSize` `Derived`) and `AnimatedOverlayState` ("AnimatedOverlay", on
  `ViewAnimState`), each the private base of its class with `GetState()` and a constructor from a state;
  `RoomState` an aggregate with its table; `PropertyOverrides` in `RoomObjectState`, `RoomHotspotState`,
  `RoomRegionState` and the new `RoomWalkableAreaState`; tables of base rows for the five live classes of the
  room. Proof that no save changed: every block written from the old-format test save, 19,298 bytes, equal
  before and after. `AnimFlowParams`' table moved from `object.cpp` to `move_list.cpp`: `engine_test` links a
  part of the engine, and a table must live in a source its users' targets link. What it found:
  `ContentFormat` could hold an older version when a save was written (a state restored and not entered since:
  the old writer wrote it back; nothing read it); `ScriptDataSize` could be 0 over stale `ScriptData` (a room
  without a script; both places clear the data now, the bytes written are the same); a state with `IsVisited`
  0 that holds property values starts them empty at its first visit (no engine writes such a state).
- **Batch c** (`blocks`): revision 3, `kSaveRev_RoomRecords`, and `kSaveRev_LowestSupported`. The five blocks'
  layouts are in the head comment of `savegame_blocks.cpp`; one writer and one reader of a room state serve
  "Room States" and the temporary state of "Loaded Room State"; the bitmaps of the loaded room keep
  `WriteBitmap` inside the block, their stated size checked against what the block has left before one is made
  (`ReadBlockBitmap`). `CheckRestoredRoomNames` (savegame.cpp) with `ReadRoomFileScriptNames` (room.cpp: the
  main block, `ObjScNames`, `v400_areanames`, `SkipImageData`). The five old writers and the classes'
  `WriteToSavegame` deleted; the tests of the states' round trips moved to the blocks. Beyond the brief: a list
  block that writes no object writes an empty schema, and "Loaded Room State" the areas' type alone when the
  room has a state of its own (the fixture save 11,914 to 10,887 bytes); a saved overlay ID, animation's
  overlay ID and move list length are capped (`kMaxSavedSlots`, 65,536), a state's objects at
  `MAX_ROOM_OBJECTS`, the backgrounds at `MAX_ROOM_BGFRAMES`: no count bounds them, and the old readers
  resized to the saved number. The free move list slots: the reader calls `restore_movelists()`, which
  `EnterRestoredGame` already called, so a whole restore is as before.
- **Batch d** (`moved`): the writers, readers and prescans of the six blocks of bytes and of the GUI's block
  moved into `savegame_blocks.cpp`; `FindCarriedComponent` and `CarriedComponent` deleted. The agent's own
  object comparison died with a restart of the session; the supervisor ran it again: 679 objects identical, 2
  in bytes only, 2 in code (`savegame_blocks.obj`, `savegame_components.obj`): not "purely mechanical" by the
  tool, since the moved functions changed namespace (listed as removed and added) and the block table's
  functions changed by design. The save's bytes before and after: equal (18,190).
- **Batch e** (`deleted`, then `refusal`): 55 files, 7,519 lines deleted. `savegame_components.cpp/.h`; the
  eight `ReadFromSavegame` methods (`GameState`, `Character`, `RoomState`, `RoomObject`, `MoveList`,
  `ScreenOverlay`, `AnimatedOverlay`, `QueuedAudioItem`) and six version enums; `SavegameVersion`,
  `SaveDataFormat::IsLegacy`, the legacy header; the version parameter and the old branches of the byte
  blocks' readers; `RestoredData::HasLoopCounter`, `HasOptions`, `HasRoomNames`, `PluginDataVersion`; the
  legacy part of `KeepAcrossRestore`; `LEGACY_*` constants without a user; `LegacySave.*` and
  `Engine/test/data/legacy_save/`; the three saves under `Common/test/data/compat/`. Kept though it looks old:
  `Common/gui`'s save methods and `kGuiSvgVersion_*` (the GUI's block), `GameState::LEGACY_MAXGLOBALVARS` (the
  script's offsets), `SavegameDescription::LegacyID` (the game's unique ID), the signature itself, as
  `SavegameSource::UpstreamSignature`. The round trip of a whole game through the blocks, which the old-format
  save gave, is `RoomSaveBlocks.WholeGameComesBackTheSameThroughTheBlocks` (every saved field altered through
  the tables; over 500 lines compared). `CheckRestoredRoomNames` only checks now (a save always holds the
  names). The refusal: `kSvgErr_OtherEngineFormat`, "Saved by another engine or by an earlier version of this
  one, which this engine does not load.", in `OpenSavegameBase`, so for a restore, a prescan and a
  description alike.
- **What a script, a plugin or a player can see that differs:**
  - a save of an AGS 4.0 engine, of this fork before 2026-11-18, or of a development build of revisions 1 and
    2 is refused, the game goes on: `RestoreGameSlot` shows "Unable to restore the saved game." with the
    message; `ListBox.FillSaveGameList` lists the slot as "INVALID SLOT n"; `Game.GetSaveSlotDescription`
    gives null; `Game.ScanSaveSlots` leaves the slot out (read from the code, not run in a game);
  - a save made before a patch that inserted, deleted, moved or renamed an object, a hotspot, a region, a
    walkable area or a walk-behind of a room the player has visited is refused with "Mismatching Room 5
    Objects: #2 is "…" in the save and "…" in the game."; `Game.ScanSaveSlots` still lists its slot (the
    prescan reads no room file) and `validate_restored_save` does not run for it;
  - a corrupt save with an overlay ID or a move list length of 65,536 or more, a room state of more objects
    than a room file holds, more backgrounds than a room has or a bitmap larger than its block is refused,
    where the engine allocated what the number said;
  - a restore reads the head and the names of every visited room's file (below). Plugins see no change.
- **Size**, stored bytes: the corpus game's own save in room 108, 25,066 (revision 2) to about 25,870 (three
  runs: 25,845, 25,894, 25,869; the old format's was 26,244): "Room States" 447 to 1,217 (inflated 6,117 to
  4,467), "Loaded Room State" 34 to 106; the cost is the room state's schema once and 98 entity names per
  visited room. The fixture game: 10,119 to 10,887.
- **Time of the names check** (a temporary timer, the real reader on the corpus game's 53 room files): 31.8 ms
  the first time (cold files; median 568 µs a room, the largest 2.9 ms), then 6.25 and 6.70 ms (median 104 and
  113 µs).
- **Tests:** 1,443 at the start (with two local saves); 1,449 after b; 1,457 after c (+12 `RoomSaveBlocks`,
  the refusal of a revision below the lowest; the tests of revision 1 and the two local cases gone); 1,449 at
  the end (the old format's tests gone, two for the refusal, two `compat_game_*` for three
  `compat_restore_*`); 1 disabled and 2 skipped throughout. The new tests of batch c were not seen failing on
  the old code.
- **Found and not fixed** (PLAN.md 5.13 has the readers' list): a finished backward move can leave
  `MoveList::Stage` at `UINT32_MAX` (`NextStage` decrements from 0, then `Complete()`), which
  `StageSpeeds[Stage]` would then index (reasoned, not run); `CalculateMoveList` doubles a one-point path and
  sizes `StageSpeeds` and `StageFlags` for one stage; `AddAnimatedOverlay` resizes to a saved ID (capped by the
  block's reader now). **Still shaped for the old format, reported and left** (each a behaviour change to
  decide): a room object's `Sprite`, `Baseline`, `BlockingRect` and `AnimWait` and a walk-behind's `Baseline`
  kept within 16 bits (room.cpp `StartObjectsFromDefinitions` and `StartEntitiesFromDefinitions`,
  room_object.cpp, object.cpp, with three tests of `room_state_test.cpp` that pin it);
  `RoomRegionState::IsEnabled` a `char`; `RestoredData::RoomLightLevels` and the two zoom arrays `short` where
  the room's fields are `int`.
- **The rename tool and `assert`**, the test target's partial link, and `git rm` refusing a file with local
  changes (the deletions of batch e are staged, nothing else is) are what cost time.
- **Verified** (the finished tree, 2026-11-22): `prepush.py --auto --base HEAD`, every stage: `format`,
  `helpers`, `layers`, `buildlists`, `build` with `ctest`, `tidy` (two findings on changed lines, a C-style
  cast in `screen_overlay.cpp` and a `push_back` in a test: fixed, the stage run again, clean), `headers`,
  `libcxx`, `emscripten`, `msbuild` (five solutions, the editor's NUnit tests), and once at the very end
  `linux` (GCC 13 in WSL, 1,448 of 1,448 run) and the sanitizers (ASan, UBSan and leaks on the unit tests and
  the auto-test game: no finding in 9 logs); `ci/corpus/run.py`, 53 of 53 rooms (its first try stopped on the
  known "access denied" of its work directory before any room ran); `compare_objects.py` for batch a
  (identical) and batch d (above).
- **Not verified:** a restore refused for a room's names in a running game (unit tests, with the real reader
  on a room file written by the test; `restore_flow` runs the check on equal names); what a script sees of a
  refused upstream save in a running game; audio, plugins, videos and an 8-bit game through a restore; the
  Xcode project (edited, built by nothing); macOS, Android, iOS, the Linux builder image's GCC 8.

### 5.12 step 6: the codec parses from a buffer

*Definition:* PLAN.md 5.12 step 6 (D9): a block is read into memory once and its numbers are taken from the
buffer, where step 1's codec made a virtual `Stream` call per byte. The design is RUNTIME-SPLIT.md 6a, "As
built", step 6.

**Status (2026-11-22): done**, `e4e4f926e`. One session, Opus 5.5 `high`, no subagent.

- **The codec** (`Common/util/field_record.h/.cpp`): `RecordOutput(std::vector<uint8_t> &)` appends;
  `RecordInput(const uint8_t *, size_t)` (or a vector, never a temporary one) parses with a pointer, the end checked
  per byte of a number. Before, a number was a `ReadByte` per byte through `Stream` and `StreamBase` (two virtual
  calls each) and every count's check asked the stream for its length and position (two more); a written number was
  a `Stream::Write` per number, and a shape a `WriteByte`. `RecordSchema` lost `Write(Stream *)` and `Read(Stream *)`:
  the schema is `RecordOutput::WriteSchema` and `RecordInput::ReadSchema`, and the reader owns the schema it read
  (a second `ReadSchema` replaces it and drops the row matches and record sizes kept for the first). New:
  `WriteRaw`, `ReadRaw` (a pointer into the reader's data), `GetPosition`, `Remaining`, `RecordSchema::Clear`. Two
  messages say "data" for "stream": "the data end early", "a count of N, more than the data hold".
- **The blocks** (`savegame_blocks.cpp`): the 14 writers take a `RecordOutput &`, the 25 readers and prescans a
  `RecordInput &` (converted by a script; four framing functions it caught by mistake were put back), so no function of a block of records sees the stream. `WriteBlockData` writes a block into a vector and then
  in one `Write`; `ReadRecordsBlock` reads it into a vector, as before, and checks `Remaining()` for unread data.
  The loaded room's bitmaps: `WriteBitmap` into a scratch vector, copied in with `WriteRaw` (one copy of a changed
  background per save); `ReadBlockBitmap` checks the header and the pixels' size against `Remaining()`, then
  gives `ReadBitmap` a `MemoryStream` over the block's own bytes (no copy). The blocks of bytes are unchanged.
- **The format is unchanged**: no revision, no schema snapshot change; the benchmark's block is 171,159 bytes
  before and after, and the 4.0 games' saves restore (`compat_game_*`).
- **Performance** (the hot-path rule: `Common/util`): `.compare/512/step6/codec_bench.cpp`, a block of 300 views
  of 8 loops of 8 frames and 200 characters of 40 numbers, two strings, a list and a float, written and read 40
  times a round, 15 rounds, the median; HEAD's `Common` (`git archive`) against the working tree's, run
  alternately five times; the machine otherwise idle (the user's go). The read is into objects of the saved
  shape, as a restore's. MSVC 14.44 x64 `/O2 /GL`, `/LTCG`: write 2.61 to 1.46 ms (−44%), read 2.72 to 2.01 ms
  (−26%). GCC 13.3 (WSL) `-O3 -flto`: write 1.66 to 0.67 ms (−60%), read 2.09 to 1.16 ms (−44%). The rounds
  agree within 3%. What is left of the read is `field_table.h`'s per field (the path's `EnterField`/`Leave`,
  the row match, a function pointer per value): not this step's. The before side writes to a `VectorStream`,
  the cheapest stream; the engine's saves are deflated, so the real gain of the write is larger. The corpus
  save's reading (2.11) was not asked for.
- **Tests:** the tests that wrote or read through streams use the buffers (`field_table_test.cpp`,
  `savegame_test.cpp`, `game_entities_test.cpp`, `room_state_test.cpp`); `FieldRecord.ATruncatedStreamIsAnError`
  is `ATruncatedBlockIsAnError`; `APartOfARecordIsReadAsTheWhole` reads its two schemas with one reader, which
  covers `ReadSchema`'s replacement.
- **Verified:** `.tidy/dev` `common_test` and `engine_full_test`, every `ctest` case (1,449; three disabled or
  skipped as before); `prepush.py --auto --quick`: `helpers`, `layers`, `buildlists`, `tidy` passed, `format`
  failed on four lines of `savegame_blocks.cpp` (clang-format applied), then `--rerun-failed`: `format`, `build`
  with `ctest`, `headers` passed. GCC 13 compiled the codec in the benchmark, not the engine.
- **Not verified:** `libcxx`, `emscripten`, `linux` and `msbuild` (left for the run before a push); the corpus
  save's read and write time; the Linux builder image's GCC 8, macOS, Android.

*PLAN.md's text of this task, moved here when the docs were trimmed (2026-12-06):*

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

### 5.1a step 5 parts 1 and 2: the GUI's data as records, its save block from the tables

*Definition:* PLAN.md 5.1a step 5 and what was left of 5.12 ("Next up" rows 2 and 3). The design is
RUNTIME-SPLIT.md 2, "The design of 5.1a step 5": three parts, of which this is the first two and the property
move the user decided with them.

**Status (2026-11-22): parts 1, 2 and 2b done**, `bcec2825f`..`a96059141` (five commits, not pushed); part 3 is
not built (the user, 2026-11-22: it adds types and code for no function; RUNTIME-SPLIT.md 2). Fable 5.2 `high` for the design and the reviews; an inventory by a
Sonnet 5.5 agent, parts 1 and 2 by Opus 5.5 agents, part 2b by a Sonnet 5.5 agent, one after the other in the
main tree, each building one program in `.tidy/dev`.

- **The user's decisions:** the records are protected bases and the engine keeps the classes' accessors (a
  setter marks the GUI for redraw; about 900 call sites unchanged); the game file's property values become a
  member of each `XDef`, for every entity.
- **Part 1, records in place** (`Common/gui`, 20 files; `gui_engine.cpp`, `gui_inv.cpp`, the bridge's
  `acgui_agsnative.cpp`): nineteen aggregates with tables, one `Def` and one `State` per level; the classes
  declare no data member; `Record<R>()`/`MutableRecord<R>()` per class. No behaviour change but two
  initializers: a button's right-click data was left uninitialized (now 0), a slider's `HandleRange` had no
  initializer. Gone: `GUIMain::_focusCtrl` (never read or set), the shadowing `_textToDraw` of the button and
  the list box.
- **A defect found by part 1, fixed with a test** (`GUI.TextOutlineColorIsNotTheTextColor`):
  `GUITextBasedControl::GetTextOutlineColor()` returned the text's colour, so the script's `TextOutlineColor`
  of a button, label, list box and text box read back `TextColor`. Upstream `ags4` has it
  (`Common/gui/guitextbasedcontrol.h`): a candidate for an upstream PR.
- **Part 2, the "GUI" block as records** (revision 4, `kSaveRev_GuiRecords`; lowest supported 4: a revision 3
  save holds the block as bytes, whose reader is gone). Seven entity lists and the button animations; the
  layout is in `AGENTS.md` "The save format". One deviation from the brief: each GUI's control count is in the
  head, for the script's `RestoredSaveInfo.GUIControlCount`. Deleted: the `...Savegame` methods of the eight
  `Common/gui` classes and of `AnimatingGUIButton`, `GUIMain::SkipSavestate`, `GuiSvgVersion`,
  `GUILabel::SetDefaultLooksFor363` (only the save reader called it), the remapping of a save's controls by
  ranges, `KeepAcrossRestore`'s copy of the buttons' offsets, `GameState::GuiProperties` and
  `GuiControlProperties`. `AnimatingGUIButton` is an aggregate with a table and STYLE.md names. `sizeof(Game)`
  75,528 to 75,336.
- **What a player or a script can see of part 2:** a save of revision 3 or lower is refused; a button's image
  offset, a control's fractional rotation and a list box's top item come back from a save (the first was the
  running game's, the second an integer, the third 0); a save whose GUI or control has another script name at
  an index is refused whatever the flags, and controls are matched by index only; `GUIControlCount(i)` holds
  the saved counts after a restore too (it was filled by the prescan alone); a saved index out of range (the
  control under the mouse, the pressed one, a list box's selected and top item, an inventory window's top item
  and character) gets a new game's or the definition's value; a button animation of a button, GUI or frame
  that the game lacks is dropped with a warning.
- **Part 2b, the properties:** `Properties` of `CharacterDef`, `InventoryItemDef`, `DialogDef`, `AudioClipDef`
  and `GUIObjectDef` (a `FromDefinition` row each) in place of six lists of `GameDef`; the game file's layout
  and the save's schema are unchanged; `fields-5.1a.tsv` has the upstream names. Each definition and live
  object grows by one map (about 64 bytes, MSVC x64); not measured, no hot path reads it.
- **Tests:** `RoomSaveBlocks.WholeGameComesBackTheSameThroughTheBlocks` now alters every saved row of every GUI
  record and a button animation (it compared a few getters before) and asserts the three former defects by
  row; new `GuiBlockHoldsTheGuisAndControlsThatDifferFromANewGame`,
  `RestoreIsRefusedWhenAGuiOrAControlHasAnotherName`, `GuiNumbersOutOfRangeGetANewGamesValues`,
  `GUI.RecordTablesAreDistinct`, `GUI.ControlsHoldTheirRecords`. `ctest` in `.tidy/dev`: 1454 passed.
- **Verified:** `prepush.py --auto --quick` three times (after parts 1 and 2, its rerun, after 2b). The first
  stopped at the checks: `RecordOf` named like `ValueShape::RecordOf` (now `RecordIn`), two clang-tidy style
  findings, and `check_helpers.py` reading `if constexpr (` as a function named `constexpr` (the word added to
  its `NOT_FUNCTIONS`). The last: `format`, `helpers`, `layers`, `tidy`, `build` with `ctest`, `headers`,
  `emscripten`, `msbuild` (Tools, the editor, its NUnit tests) passed.
- **Not verified:** `libcxx` and `linux` (GCC; `DescribeEachOnce` compares function pointers in a constant
  expression, which MSVC and emscripten's Clang accept), the builder image's GCC 8, macOS, Android; the
  auto-test game and a corpus game were not run; no performance reading (no hot path changed).
- **Seen and left:** `GUIListBox::SortItems` does not reorder `SavedGameIndex` or the selection;
  `GUIListBox::InsertItem` returns the last index, not the one inserted at; `GUISlider::UpdateMetrics` divides
  by `MaxValue - MinValue`, which may be 0 (reported by an agent, not checked). The old `refs/wip/51a2` to `51a5` snapshots of committed
  steps are still in the repository.

### 5.13 step 1: the known defects of the save readers

*Definition:* PLAN.md 5.13 step 1 ("Next up" row 2b): the defects known in the readers on a saved index or count,
each a behaviour commit with a test that fails without its fix, the list checked again against the code that 5.12
steps 4 and 5 left.

**Status (2026-11-22): done**, `3e299f568`..`df9840a69` (four commits, not pushed; the GCC fix of a 5.1a test
is `74296f2bc`). Opus 5.5 `high`, in the main tree,
one program built in `.tidy/dev` per batch.

- **The list checked again:** the four items of the plan are all still there; the managed pool's reader turned a
  negative entry size into a `size_t` near `SIZE_MAX` and resized its buffer to it (a `std::length_error`, which
  ended the engine), so `AGSDeSerializer`'s own check of a negative size could not be reached; the base-type GUI
  control reader (`UnserializeGUIControl`) had the same unchecked indexes as the eleven. The legacy reader's
  defects closed with it in 5.12 step 5.
- **An unknown type or a negative size refuses the pool's read** (`ICCObjectCollectionReader::Unserialize`
  returns `bool`, the reason goes to `cc_error`; `ManagedObjectPool::ReadFromDisk` refuses a negative size before
  it allocates): the restore fails with "Managed pool deserialization failed: unknown object type '...'" and the
  game goes on, where the engine ended (`quitprintf`). Such a type is one of a plugin that is not loaded. Tests
  `ManagedPool.UnknownObjectTypeRefusesTheRead`, `NegativeEntrySizeRefusesTheRead`.
- **A static object outside the game's lists registers nothing** (`RegisterRestoredStaticObject`,
  `script/dynobj/dynobj_manager.h`, for the characters, inventory items, dialogs, GUIs, audio clips and the
  room's objects, hotspots, regions, walkable areas and walk-behinds; the audio channels and the GUI controls
  check their own, `CCGUIControl::RegisterRestored` for both control readers): the script's pointers to it read
  as null, where the readers wrote the game's handle lists and registered an address past the game's lists.
  Such an index is not always damage: a save that left a component out, or a longer list that the restore
  allowed (`kSaveRestore_AllowMismatchExtra`), holds the handles of objects the game no longer has, so it is
  not refused. **A change for the inventory:** an item outside the list was registered at a static dummy item
  (upstream's way, for saves of old versions), which a script could pass to the item functions as an item with id
  -1, which they index with; it reads as null now, as every other static object. Test `ManagedPool.StaticObjectOutsideTheGamesListsRegistersNothing` (an
  index of 5000 and of -1 for every type, both control readers).
- **A restored room object whose view, loop or frame the game's views lack** shows its sprite without a view or
  an animation, as a new object, and **one whose sprite the game lacks** shows sprite 0, as the drawing does for
  a missing sprite (`FinishRestoredRoomObject`, which takes the game now; "Views" and "Dynamic Sprites" are read
  before the room blocks). The engine indexed with them in `GetObjectIDAtRoom`, `construct_object_gfx`,
  `RoomObject::UpdateCyclingView` and `update_object_scale` (`SpriteInfos[Sprite]`, and
  `RoomObject::get_width`/`get_height`). Test `ObjectFrameOffset.RestoredFrameOrSpriteThatTheGameLacksIsANewObjects`.
  Ten tests that alter every saved field gave objects a view 65534 and sprites that their game lacked: their games
  have such views and sprites now (`GameWithTheObjectsContent` in `room_state_test.cpp`, `ShowWhatTheGameHas`
  in `RoomSaveBlocks`).
- **`Game.SetAudioTypeVolume` with a change type that is none of the three** warns and changes nothing, where its
  log line read the type's name from before or past an array of three (an access violation in the MSVC build).
  Test `GameEntities.AudioTypeVolumeWithAnUnknownChangeTypeChangesNothing`.
- **Each test fails without its fix:** the five, built with the engine sources stashed and the tests kept, all
  failed (three of them with an access violation); with the fixes `ctest` in `.tidy/dev` passed 1459 of 1459.
- **Verified:** `prepush.py --auto --quick`, twice: the first stopped at the checks (one line not formatted,
  nine clang-tidy names on changed lines: the reader's parameters, the helper first named
  `ccRegisterUnserializedStaticObject`, a local and a test constant), the rerun passed `format`, `tidy`, `build`
  with `ctest`, `headers`, `emscripten`, `msbuild` (Tools, the editor, its NUnit tests); `helpers` and `layers`
  passed in the first. Then the whole `prepush.py --auto` on the unpushed commits of 5.1a step 5 and this work
  (2026-11-22): every stage passed but `linux`, whose GCC did not link `engine_full_test`:
  `SavedGuiBlock::kListCount` (`game_entities_test.cpp`, from 5.1a step 5 part 2) was an in-class `static const`
  that `EXPECT_EQ` binds by reference, with no definition (MSVC accepts it); made `static constexpr`, the rerun of
  `linux` passed (1456 tests).
- **Not verified:** GCC and Clang (`libcxx`, `linux`), the auto-test game, a corpus game's restore; no
  performance reading (no hot path: the readers run once per restore).
- **Found and not fixed (for step 2 or later):** a restored character's `View`, `Loop` and `Frame` and its five
  views (`NormalView`, `SpeechView`, `IdleView`, `ThinkView`, `BlinkView`) are not checked against the game's
  views (the engine indexes `game.Views` with a character's view in about 50 places): the same defect as the room
  object's, left because the right value for each of the five is a question of its own (the definition's, or
  none); a pool entry's size has no upper bound but the stream's (a damaged save can make the reader allocate up
  to 2 GB before the truncation check refuses it); two entries with one handle register twice; a plugin's reader
  that registers nothing leaves the handle unregistered with a log line.

### 5.13 the restored character's numbers

*Definition:* PLAN.md 5.13 ("Next up" row 2b), the item found by step 1: a restored character's views checked
against the game's, as the room object's are; what each of the five becomes was the user's choice.

**Status (2026-11-22): done**, one behaviour commit, not pushed. Opus 5.5 `high`, in the main tree.

- **The user's choice (2026-11-22): the definition's.** A view of `NormalView`, `SpeechView`, `IdleView`,
  `ThinkView` or `BlinkView` that the game's views lack (below -1, or at or past their count) takes the value the
  game file gives the character, as a new character has it; the other option was -1 (none) for the four optional
  views. A `View`, `Loop` and `Frame` that the game lacks unlock the character (`SetUnlockedView`) to its normal
  view at the loop a new character starts in (`SetStartingLoop`, `character.cpp`, now the one rule that
  `StartGameValues` uses too; it skips a view the game lacks), without an animation. `FinishRestoredCharacter`
  takes the game and the index; `HasViewFrame` (`savegame_blocks.cpp`) is the check of both readers. "Views",
  read after "Characters", changes no view's loops or frames, so the game's are known when a character is read.
- **Found on the way and fixed with it:** `Following` (indexes `game.Characters`) and `ActiveInventory`
  (`game.InventoryItems`, `ScInvItems`) were saved numbers used as indexes unchecked too; outside the game's lists
  they are -1 (follows nobody, no active item). They go wrong for a list longer than the game's that the restore
  allows (`kSaveRestore_AllowMismatchExtra`), or a damaged save.
- **Test** `SavegameContent.RestoredNumbersThatTheGameLacksAreTheDefinitionsOrNone` (a character whose six views,
  followed character and active item the game lacks, one whose loop and one whose frame it lacks, one that keeps
  everything): fails with the reader's change stashed, passes with it. The fixtures of ten tests gave their
  characters views and an item their games lacked, and no definition list: `SetCounts` (`savegame_components_test.cpp`)
  and `TestCharacters` (`savegame_test.cpp`) give the game the views and the item and fill `GameDef::Characters`.
  `ctest` in `.tidy/dev`: 1460 of 1460.
- **Verified:** `prepush.py --auto --quick` passed `format`, `helpers`, `layers`, `tidy`, `build` with `ctest`,
  `headers`, `emscripten`, `msbuild` (Tools, the editor, its NUnit tests).
- **Not verified:** GCC and Clang (`linux`, `libcxx`: `--quick`), the auto-test game, a corpus game's restore; no
  performance reading (the reader runs once per restore; `SetStartingLoop` once per character at the start).

### 5.13 step 2: the fuzz target of the save reader

*Definition:* PLAN.md 5.13 step 2 ("Next up" row 2b): a fuzz target for `ReadSaveIntoGame` (libFuzzer with ASan and
UBSan in the WSL distro, on demand like the `sanitizers` stage), run for a time the user agrees; what it finds is
fixed or listed.

**Status (2026-11-23): done**, `506a5971f`..`f91c44b28` (five commits, not pushed: the move of the tests' game,
the target, the string's length, the enums, the readers' checks). Opus 5.5 `high` for the target and the first two
runs, Fable 5.2 for the review of the fixes and the end; one Sonnet 5.5 subagent finished the enums. The user's
choices: the tests' game shared with the target; runs of 30 minutes with one job; 2^22 as the largest managed handle;
no fix of what is undefined and harmless at a cost on a hot path (below).

- **The target** (`Engine/test/save_fuzz.cpp`, CMake option `AGS_FUZZ`, Clang only, no `.vcxproj`): each input is a
  whole save file, read as a restore and a prescan read it up to where a restore would exchange the games: the
  signature, the description with every part, `ReadSaveIntoGame` into a game aside (ended after), `PrescanSaveState`.
  The running game is the tests' game, started once, with an empty global script: no game file, no driver, no loop.
  `CheckSaveSignature` and `ReadDescription` are declared in `savegame_internal.h` for it.
- **The tests' game is shared** (`Engine/test/test_game.h`, `.cpp`: `MakeDefinition` and its parts, `StartWholeGame`,
  `EmptyScripts`, the counts), a move out of `game_entities_test.cpp`, whose fixture calls them; `AlterTheWholeGame` is
  the body of the whole-game test, a fixture function now. `compare_objects.py` on the move's commit: 681 objects
  identical, the test file's differs, `test_game.cpp` added, and the verdict "not a purely mechanical change" (it
  does not pair the functions that leave a test file's object): the move's proof is the tests.
- **The seeds are saves of that game**, not `restore_flow`'s as the plan said: a save of another game stops at the
  first check of the script names. `RoomSaveBlocks.WritesTheFuzzSeedsWhenAsked` writes three whole files when
  `AGS_FUZZ_SEEDS` names a directory (skipped otherwise): a new game, the game with every saved field altered plus a
  loaded room, move lists, an overlay, a dynamic sprite and two managed objects, and the same deflated.
- **How it runs:** `python Script/prepush.py --only fuzz [--fuzz-seconds N] [--fuzz-jobs N]` (`Script/linux_jobs.sh
  fuzz`): a RelWithDebInfo tree with `-fsanitize=address,undefined,fuzzer-no-link`, the seeds from `engine_full_test`,
  libFuzzer in fork mode (a finding is kept and the run goes on; 25 s and 2.5 GB per input), the corpus kept between
  runs in `~/build/fuzz-corpus`, each finding replayed for its report. About 100 inputs per second on this machine.
- **Found and fixed**, each with a test that fails without the fix unless said:
  - *A string's negative length* (`StrUtil::ReadString`, `SkipString`; every file reader's, not only a save's): the
    length became a `size_t`, the buffer's size wrapped around and the file's bytes were read past it (a heap
    overflow). An empty string now. `Stream.StringWithANegativeLengthIsEmpty`. MSVC `/O2`: `ReadString` 29 to 30
    instructions, `SkipString` 16 to 22; GCC not compared. A candidate for upstream.
  - *A screenshot's or a sprite's size* (`ReadBitmap`): a negative width, a height below 1, a depth that no bitmap
    has or more than `INT32_MAX` bytes of pixels asked for the allocation, whose exception ended the engine. No
    bitmap now. `SavegameFile.DamagedDescriptionNumbersAreReadSafely`.
  - *Counts that the block's bytes cannot hold* (dynamic sprites, script modules in the read and the prescan, RTTI
    locations, types and managed pointers): lists of 3 to 17 GB, loops of two thousand million rounds. Refused with
    the count named (`CheckSavedCount`: the count against the block's size and an entry's smallest size).
    `GameEntities.NumbersThatTheBlockCannotBackRefuseTheRestore`, which without the fix runs 30 s and fails.
  - *A dynamic sprite's slot*: the sprite cache grew to the saved top slot or to an entry's slot. The top slot is
    refused from the game's sprite count plus `kMaxSavedSlots` (65536) on, an entry's slot outside 1 to the top
    slot is refused. The same test.
  - *A managed handle* (`ManagedObjectPool::ReadFromDisk`): the pool's table grew to the handle (6 GB, or a
    time-out). A handle above 2^22 refuses the read (the user's choice; such a table takes about 200 MB).
    `ManagedPool.HandlePastTheLargestRefusesTheRead`.
  - *A managed entry's size* (the item that step 1 left): the buffer was resized to it, up to 2 GB, before the entry
    was refused as incomplete. The entry is read a megabyte at a time, the buffer growing as the bytes arrive. No test
    can tell: the entry was refused before and is refused now; the fuzzer's memory limit was the check.
  - *A number that is no value of its enum* (`SpriteTransformFlags` 56, the description's `GameDataVersion`):
    undefined to load for an enum without a fixed underlying type. A field's enum must have one (`enum E : int`; a
    `static_assert` in `FieldValue`, `field_table.h`): 14 enums of Common and the engine got ` : int`, the field
    table test's own, and `GameDataVersion`. No change of the generated code is expected (the enums were as wide as
    `int` and promote to `int` as before), but the objects were not compared. The reader's range check (`IntFits`)
    is now the same with every compiler: the underlying type of such an enum was `unsigned` with GCC and Clang, `int` with
    MSVC (probed). The value itself is not checked: see "not fixed".
  - *The harness*: the game is set up in `LLVMFuzzerInitialize`, and its managed objects are released at exit, as the
    tests' `TearDown` does (the leak check reported the two of the primary viewport and camera).
- **Tried and taken back** (the user's question, then the review): a saturating float to int conversion in
  `GraphicSpace` and `glmex::full_transform`, for a GUI's saved scale of 1e27. It cost instructions on the hit test
  (`GUIControl::IsOverControl` 27 to 58, `GUIObject::UpdateGraphicSpace` 89 to 123, MSVC `/O2`), did not end the
  problem (the clamped rectangle then overflows in `Rect::GetWidth`), and a script's `GUI.ScaleX = 1e27` reaches the
  same code. GCC's `-fsanitize=undefined`, which the `sanitizers` stage uses, has no such check (probed: Clang's
  has); the fuzz job is built with `-fno-sanitize=float-cast-overflow`, so both check the same.
- **Not fixed, listed:** a float of a save or of a script past `int`'s range, converted to `int` (the GUIs' scale
  and rotation at least: x86 gives `INT_MIN`, nothing crashes); a saved enum's number is kept whatever it is (only
  `BlendMode`'s uses were read: range checks and switches; the other enums' uses were not audited); from step 1,
  two pool entries with one handle register twice, and a plugin's reader that registers nothing leaves the handle
  unregistered.
- **The runs** (30 minutes each, one job): the first, after the fixes of a 60 s trial (the string, the bitmap, the
  version, the harness's leak): 16 findings in 6 kinds (the counts, the sprite slots, the handle, the scale, the leak
  at exit). The second, with those fixed: 143,006 inputs, one finding (the enum). The third, with the enums fixed and
  the conversion taken back: 128,048 inputs, one finding (the entry's size, out of memory in a job). The fourth, on the
  final tree: 220,515 inputs, 2,298 in the corpus after it, **no finding**.
- **Verified:** `prepush.py --auto --quick` and its rerun after one clang-tidy finding (a new using-directive in the
  test: `TestGame` is an inline namespace of `AGS::Engine` instead): `format`, `helpers`, `layers`, `buildlists`,
  `tidy`, `build` with `ctest` (1465 of 1465), `headers`, `emscripten` (run apart, with `--emsdk`), `linux` (GCC 13:
  1462 of 1462; `--quick` keeps it for `linux_jobs.sh`), `msbuild` (Tools, the editor, its NUnit tests). Each of the
  four new tests fails with its fix stashed (the string's with wrong values, the description's with `bad
  allocation`, the blocks' after 30 s, the handle's at once).
- **Not verified:** `libcxx` (left by `--quick` for the run before a push); the commits between the first and the
  last were not built one by one (the first by `compare_objects.py`, the last is the tree that was verified); a
  restore's time before and after; the target builds with Clang in WSL
  only (no CI job runs it; MSVC, GCC and the workflows never compile `save_fuzz.cpp`); the auto-test game, a corpus
  game's restore; GCC's code for `StrUtil`.

### The push of 5.1a step 5 and 5.13

*Definition:* PLAN.md "Next up" row 2: `prepush.py --auto` once, the push of the 20 local commits
(`bcec2825f`..`e802fe0c2`), one full CI run.

**Status (2026-11-24): done**, pushed with one fix, `4c5646936`. Sonnet 5.5 for the push, Opus 5.5 for the fix.

- **Before the push:** `prepush.py --auto`, every stage passed (`libcxx` and `emscripten` need `--emsdk
  E:/Programmi/emsdk`, or they report NOT RUN).
- **The first full run (45415434651) failed in two places**, both from code that MSVC, GCC 13 and Clang accept:
  - *GCC 8, the six builder-image jobs:* `std::underlying_type<int>` is an error there, not a substitution failure,
    and 5.13's check that a field's enum has a fixed underlying type (`HasFixedType`, `field_table.h`) asked it of
    every arithmetic field. `FixedTypeIfEnum` asks it of enums only.
  - *GCC 11, Ubuntu-Arm64 (`ubuntu-22.04-arm`):* GCC before 12 does not compare the addresses of two different
    functions in a constant expression, which `DescribeEachOnce` does for `kGuiTypes` (`savegame_blocks.cpp`). There
    since `6f6ca4a82` (5.12): the light runs do not build Arm64, and no full run had been made since. `kGuiTypes` is
    `const`, initialized before `kBlocks`, which is defined after it in the same file.
- **Reproduced and verified locally**, without a CI run: the engine and the tools built with GCC 8 in the builder
  image (`ghcr.io/alandrake/ags-draconian-linux-builder-image:ags4-amd64`, in WSL's Docker, on a copy of the tree in
  `/tmp`); every engine and Common source that uses the field tables syntax-checked with GCC 11.4 in an
  `ubuntu:22.04` container, with the engine's flags from the GCC 8 tree, where HEAD's `savegame_blocks.cpp` failed as
  in CI. Then `prepush.py --auto`, every stage.
- **The second full run (45425310175): green**, every job. The macOS workflow is separate and did not run; its
  scheduled run of 2026-11-23 failed for want of a runner, not in the code.
- **5.14's test and 0.8's documents followed the same day** (`0cafe463a` and the documents' commit), Fable 5.2 with
  two Sonnet 5.5 subagents: one ran `prepush.py --auto` on the test's commit (every selected stage passed; `linux`
  1462 of 1462), one checked the six documents (no private name, no broken link, every `LOG.md "..."` and section
  citation matched; one stale line of OPEN.md and one absolute path of PLAN.md corrected). No full CI run after
  them, only the light run of the push, which has no Arm64 job: the committed test was syntax-checked with GCC 11.4
  as above (the builder image has no googletest and compiles no test).
- **macOS: tried, no runner** (run 45437171881 on `ee047c058`, as the scheduled run of the day before: "the job was
  not acquired by Runner of type hosted", GitHub's arm64 capacity). The user closed the row without it: the item is
  in OPEN.md ("What only CI compiles"), "Next up" rows 2 and 3 are gone, 5.1a is ticked, and 5.15 is row 1.
- **Not verified:** macOS since 5.11; `savegame_test.cpp` with GCC 11 outside its target (it needs the target's
  flags; the CI job of the full run built it).

### 5.14: the test that guards `ExchangeContents`

*Definition:* PLAN.md 5.14 ("Next up" row 2b): the `static_assert` on `sizeof(Game)` misses a member that lands in
padding and exists in one build only. A test alters every member of one game (the field tables' `AlterFields` where
a member has one, by hand for the rest), exchanges with a second game and compares both ways; the assert stays as the
first, cheaper notice. *Done when:* a member left out of `ExchangeContents` in a scratch build fails the test.

**Status (2026-11-23): done**, `0cafe463a` (committed and pushed 2026-11-24, after `prepush.py --auto`). Fable 5.2 `high` (the plan said Opus 5.5 `high`; the user's remark:
routine steps to agents), one Sonnet 5.5 subagent for the last verification. The engine's code did not change: the
work is in `Engine/test/game_entities_test.cpp`.

- **The proof is a scratch build**, not a reading of the test: a local script (`.compare/helpers/514/
  mutate_exchange.py`, not in the repository) rewrites `game_exchange.cpp` so that each statement that exchanges,
  rebinds or fixes up something is skipped when an environment variable holds its number (101 statements: the swaps of
  the three groups, the overlays' four fields, the 17 lists of the pool's rebind, the sprite cache's two calls, the
  room, the pools, the fix-ups, the scripts' data), builds `engine_full_test` once and runs the two exchange tests
  once per number. The file is put back by the script, which checks that it holds nothing else.
- **Before: 19 of 101 unnoticed.** The existing test (`ExchangedGamesHoldEachOthersContents`, of 5.11) changed one
  thing per group. Not changed at all: the seven GUI lists, `DisplayedRoom`, `LipSync.LoopsPerCharacter` and
  `CurLinePhoneme`, the overlays' `Animations`, `AnimationOfOverlay` and `FreeAnimationIDs`,
  `Handles.TouchPointers`, `Videos`. Changed to no effect: the audio clips (their play state has one row, a transient
  one, and the saved role was altered). Checked too weakly: `Room::SetCurrent` (the test read `Room::Current()` after
  a `CurrentGameScope` had set it), the cache's `SetDynamicSprites` (both games held their dynamic sprites in the same
  slots) and `CopyAssetInfos` (both tables held the same infos of the sprite file's sprites).
- **After: 0 of 101 unnoticed**, each by a failed expectation, none by a crash. `ChangeEveryGroup` now also sets the
  GUIs' and their controls' values through the script functions (`SetGuiValues`, moved out of the fixture to a free
  function), alters the clips' transient row, sets the three plain values and the touch pointers' handles, and makes
  n overlays with their own sprites and an animation each, the last one's removed again (so the three animation
  fields differ between the games, and the second game has a dynamic sprite in a slot that the first has not).
  `ContentLines` prints them, and leaves out the infos of the sprite file's sprites, which are the cache's. The test
  itself: a video's slot without a control in each game (making a control opens the video core; taken away before
  the games end, since `EndGame` stops the controls), an info of the game aside made stale by hand, the room read
  before any scope, the cache's slots after the exchange back, and the members that stay expected to stay (the voice
  pack's lip-sync lines, `ScSystem`, `ScMouse`). The comparisons print the differing lines (`DiffLines`) instead of
  two whole texts.
- **Tried and taken out (the user's decision):** a notice for a member *added* later, which the test cannot give (it
  changes the members it knows, and a new one is equal in both games). A structured binding must have one name per
  data member, so `const auto &[...77 names...] = *this;` at the end of `ExchangeContents` stops building, with any
  compiler, when `Game` gains a member, and the same for `OverlayState`, `LipSyncState` and `ScriptHandles`. MSVC,
  GCC 8.3 (the builder image), GCC 13 and Clang 18 compiled it without a warning (`-Wall -Wextra -Wshadow`); that
  an added member fails there was not shown (the probe was stopped). Removed: lists of names in the shipped engine's
  source for a check that says "look here" and nothing more.
- **What the test does not cover:** a member added to `Game` after today, until someone changes it in
  `ChangeEveryGroup`: the `static_assert` on the size is the only notice, in the Windows x64 Release build, and it
  misses a member in padding, one inside another platform's `#if`, and a field added to `OverlayState` (behind a
  pointer), `LipSyncState` or `ScriptHandles`, which are exchanged field by field (the rule in `AGENTS.md` is all
  there is). A statement added to `ExchangeContents` later is not proven until the script is run again. A real
  video control. `LoadedDataVersion` and the two channel counts are equal in both games and are not told from
  exchanged ones.
- **Verified** on the final tree (the test file alone changed): `engine_full_test` in the tree without whole-program
  optimisation, 325 passed and 3 skipped of 328 (the fuzz seeds' writer and two script tests, skipped before too);
  `prepush.py --auto --quick` (it compares with the pushed branch, so the 20 local commits are in it): `format`,
  `helpers`, `layers`, `buildlists`, `tidy`, `build`, `headers`, `emscripten`, `linux` (GCC 13: 1462 of 1462),
  `msbuild`. The 101 runs were made on this test file, with the committed `game_exchange.cpp` plus the switches.
- **Not verified:** `libcxx` (left by `--quick` for the run before a push); the sanitizers; the test with Clang's or
  libc++'s standard library beyond what the stages above build; macOS, Android, the builder image's GCC 8.

### 5.8 step 1: Common's save code into the engine

*Definition:* PLAN.md 5.8 step 1: the `...Savegame` methods of six `Common/game` files go to
`Engine/game/save/savegame_components.cpp`, first as they are (a `[move]`), then as functions of that file with
their declarations out of the Common headers. *Done when* (of step 1): no `Savegame` method is left in
`Common/game`.

**Status (2026-11-15): done**, 4 commits (`c61a37714` tests, `413a9ee3e` `[move]`, `c91c001cc` free functions,
`970aa19cf` `[move]` of the enums), not pushed. By Opus 5.5 alone, no subagents: each step was one script over a few known places.

- **Tests first** (ground rule 3): the save tests covered characters and inventory items only. Added to
  `Engine/test/savegame_components_test.cpp`: `DialogOptionsAreRestored` (flags of every option, the text only of
  one with `DFLG_TEXTSET`, the custom properties), `SaveWithFewerDialogOptionsIsRefused`,
  `MouseCursorsAreRestored`, `AudioTypesAreRestored` (the reserved channels are game data and stay),
  `GameSetupIsRestored` (options 0 to 39 and `OPT_LIPSYNCTEXT`, the player, the dialog bullet, the inventory
  cursor's marker colours and sprite, the default lip-sync frame). They pass before and after.
- **The `[move]`** (`.compare/helpers/move_58s1.py`, the 13 definitions verbatim before the file's namespaces):
  `compare_objects.py` says "NOT a purely mechanical change" for a reason it does not model: `tools_test`
  compiles five of the six Common sources itself, so 11 methods (and 6 unwind funclets) had two copies before and
  have one after. All 17 are listed as removed with the same code before and after (the script calls a
  difference of code "changed", and there is none); the two `GameSetupStruct` methods, with one copy before, are
  "moved". The tools stop compiling the save code, as the task meant.
- **Free functions** (`.compare/helpers/free_58s1.py` and `free_58s1_block.cpp`): `ReadCharacterInfo`,
  `WriteCharacterInfo`, `ReadInventoryItemInfo`... named after the record type, since `Tools/data/
  data_file_writer.cpp` has a `WriteInventoryItem` of its own; in an anonymous namespace before the component
  code. `CharacterInfo::LegacyFields` is the file's `CharacterLegacyFields`; the unused version parameters of
  the cursor and dialog option readers are gone. Three includes the moved code alone used leave
  `character_info.cpp` and `inventory_item_info.cpp`.
- **The save version enums leave Common** (`.compare/helpers/enums_58s1.py`, a `[move]`, objects identical):
  `CharacterSvgVersion` to `game/world/character_extras.h`, `GameStateSvgVersion` to `game/game_state.h` (both
  had a TODO saying so), `InvitemSvgVersion`, `DialogTopicSvgVersion` and `CursorSvgVersion` to
  `savegame_components.cpp`, their only user. At global scope, so no symbol changes. The dialog enum's comment
  said "RoomStatus runtime save format", a copy slip.
- **Verified:** `prepush.py --auto`, every stage passes except `tidy`, which found nine names on changed lines
  (CamelCase members for the test's `GameSetupFields` and `CharacterLegacyFields`, an unused `cmp_size`);
  after the fixes `format`, `build` (with `ctest`) and `tidy` pass again, the other stages were not rerun for
  three renames and a commented parameter name. `linux`: 1216 tests. Auto-test game 2414 of 2414 on Software,
  D3D9, D3D11 and OpenGL. The fixes are in the commits they belong to (the `refs/wip/5.8s1/*` snapshots were
  patched with `.compare/helpers/resnap_58s1.sh` before the commits were cut from them).
- **Left in Common:** the eight `Common/gui` classes' save methods and `GuiSvgVersion`, until 5.1a step 5 (private
  members). No file was added; the engine's and Common's file counts are unchanged.
- **Lesson:** the working tree is CRLF and the repository LF; a script that writes files must keep each file's
  line ending (the first run of `move_58s1.py` left one lone CR and git saw the whole file as rewritten).

### 6.7a The old-game import deleted

*Definition:* PLAN.md 6.7a: delete the old compiled-game import (`ImportOldGameFile`, `import_compiled_game_dta`,
`load_dta_file_into_thisgame`, `init_game_after_import`, the SCI font import) and its menu entries, so that 5.1
step 3 and 5.1a step 5 do not have to keep it building.

**Status (2026-11-15): done**, 1 commit (`79f6369fc`), not pushed. By Opus 5.5 alone.

- **It was dead code already.** Upstream removed the menu entries, the wizard page and `OldGameImporter.cs` in
  `a39e6cfc6` ("Editor: remove support for importing 2.* games", 2025); the SCI font import lost its last caller
  in upstream's Fonts/FontFiles split (`3a3b96dfb`). Nothing called what was left, so the task deletes and
  changes no behaviour; no test was needed first (ground rule 3 is about code that runs).
- **C#:** `NativeProxy.ImportOldGame`, `ImportSCIFont`, `LoadSpriteDimensions`; the `ImportedOldGame` event,
  its raiser, handler and `ComponentController.NotifyImportedOldGame`; `ImportExport.ImportOldEditorDatFile`
  (the 2.72 `editor.dat` reader) with `ReadGlobalScriptAndScriptHeader`, `ImportRoomList`,
  `GetRoomNumberFromFileName`, `ImportSpriteFolders`, the fixed-length string reader and
  `EDITOR_DAT_LATEST_FILE_VERSION`. `ReadNullTerminatedStringAsBytes` loses its fixed-length parameter, which
  only the sprite-folder reader used.
- **Native:** `NativeMethods::ImportOldGameFile`, `ImportSCIFont`, `LoadAllSpriteDimensions`; in
  `agsnative.cpp` the functions above, `load_sprite_dimensions`, `free_old_game_data`, the old-game globals
  (`dialog`, `guis`, `newViews`, `thisgamePlugins`), `loaded_game_file_version` and `game_compiled_version`
  (only the import set them; Common does not use them), the unused `GetCharacterScriptName`, and three includes
  (`dialog_topic.h`, `main_game_file.h`, `plugininfo.h`). The GUI control vectors stay: the GUI preview uses
  them. `LoadRoomScript` stays: the rooms component uses it. 920 lines out; `thisgame` is named on 73 lines of
  `agsnative.cpp` instead of 189 (fonts, sprites, palette, GUI preview).
- **Docs:** 6.7c and EDITOR-SPLIT.md no longer list a SCI import or `LoadAllSpriteDimensions` for the C library.
- **Left:** `Common/test/common_stubs.cpp` still defines `loaded_game_file_version` and `game_compiled_version`,
  which nothing in Common uses (harmless; for a Common change).
- **Verified:** `prepush.py --auto --base HEAD` picks `format` and `msbuild` for these files; both pass (5
  solutions with `AGS.Native` and the editor, the editor's NUnit tests). Not run: opening a project in the editor
  (no code path that runs changed), the other stages (no file they verify changed).

### 5.9: the design and step 1, field tables for the character

*Definition:* PLAN.md 5.9: one row per field of a struct, from which comparison, dump and the new save format
are written once. The task opened with the question the design of 2026-11-15 left: how far to take data-driven
code (what a row carries beyond name and member, whether a row drives behaviour, whether a schema file
generates the rows), to be decided against the real `CharacterDef` and `CharacterState`.

**Status (2026-11-16): designed with the user and step 1 built** (`a206fefde`, `0a8a21b54`; not pushed). By Fable 5.2 alone (the
precompiled header of 2.10b ran beside it in a worktree, Sonnet 5.5). The design is RUNTIME-SPLIT.md 6; the
steps left are in PLAN.md 5.9.

- **Decided** (four questions put to the user with the measurements below; all four as recommended): a row is
  a name, a member and a role, with no default, range or script name; no change hook, the live class
  computes its derived fields again in one function; no schema file, the rows are C++ and the compiler counts
  the struct's members against them; the script properties that only read or write a member or a flag bit
  are bound from the member in the binder, the exact forms only.
- **Named "field", not "property":** the game's custom properties own that word (`PropertyDesc`,
  `Character.GetProperty`). The plan's "property rows" are `FieldRow`s.
- **Built:** `Common/util/field_table.h` (header only: `FieldRow`, `FieldTable`, `Field`, `OpaqueField`,
  `BaseFields`, `FieldsCoverStruct`, `FieldsAreDistinct`, `DiffFields`, `PrintFields`, `AlterFields`, and
  `FieldValue<V>` for numbers, enums, `String`, points, vectors, maps, arrays and structs with a table); the
  tables of `CharacterDef` (32 rows, `character_def.cpp`), `CharacterState` (52, `character.cpp`),
  `AnimFlowParams` and `ViewAnimateParams` (`object.cpp`, beside `CycleViewAnim`). `CharacterDef` became an
  aggregate: `_events` is the public member `Events` (the accessors stay until step 2), its five defaulted
  special members are gone.
- **Measured:**
  - *The count works on the real structs* with MSVC 19.4x, GCC 13 (WSL) and Clang 20 with libc++ (emsdk), and
    a dropped row fails the build on all three. GCC 8.3 too, checked after the commits in the Debian 10
    builder image (`ghcr.io/alandrake/ags-draconian-linux-builder-image:ags4-amd64`, run with Docker in the
    WSL distro: `-fsyntax-only` on `character_def.cpp` and on a scratch struct, whole and one row short).
  - *Where the table goes:* a file that includes only `character.h` compiles in 0.85 s, with `field_table.h`
    in 0.89 s, with both tables as `inline constexpr` in 0.98 s (MSVC Release flags, the fastest of 7, on a
    machine that was building beside it: rough). 35 files include `character.h`, so the tables are in the
    source files.
  - *The script properties of the character:* 142 functions behind 152 rows; 35 return a member, 16 test a
    flag, 14 assign a member, 12 set a flag (77 exact forms); 5 return a view number plus one, 6 clamp, 5 call
    an update after the write; 46 do more. One of the 77 is called by engine code by name
    (`Character_GetDiagonalWalking`), seven by plugins through the name lookup. All types have 1,015 property
    rows.
  - *Generated against hand-written* (MSVC `/O2`, a scratch file with both): the same instructions for a
    getter, a setter and a flag getter of a `CharacterDef` member. For a `CharacterState` member (the second
    base of `Character`) `obj->*Member` and `(*obj).*Member` compile to a null test of the object and a
    conditional move before the load, four instructions more; `static_cast<CharacterState &>(*obj).*Member` is
    the hand-written `mov eax,[rcx+190h]`.
- **Found by the first table-driven test:** nothing lost. `SavegameContent.EveryCharacterFieldIsRestored` sets
  every saved field of a character (73 of the 84), saves, restores and compares: today's save code returns all
  of them. The test was then shown to fail: with `SpriteWidth` marked saved it reports `SpriteWidth: 1 != 0`.
  The hand-written `CharactersAndItemsAreRestored` checks 20 fields.
- **Seen and left:** five of the seven derived fields (`SpriteWidth`, `SpriteHeight`, `FrameOffsetX`,
  `FrameOffsetY`, `OffsetZoom`) are set by the next update of the character, not by the restore; whether
  anything reads them in between is for step 2's test. The script event tables have no comparison, so their
  two rows are opaque. The member-pointer trait exists twice (`xml_fields.h`).
- **Verified:** `prepush.py --auto`, all eleven stages (`format`, `helpers`, `layers`, `buildlists`, `build`
  with `ctest`, `tidy`, `headers`, `libcxx`, `emscripten`, `linux` with 1,226 tests on GCC 13, `msbuild` with
  five solutions and the editor's NUnit tests); the auto-test game, 2414 of 2414 on Software, D3D9, D3D11 and
  OpenGL. Not verified: the macOS, Android and iOS compilers on the member count;
  `compare_objects.py` was not run (the commits are not mechanical: `CharacterDef` lost its declared special
  members and gained a static function).
- **Helpers kept** in `.compare/helpers/59`: `classify.py` (the forms of a type's property functions),
  `cc.py` (one source with the build's own command line, timed), `cl.py`, `disasm.py`, `getter.cpp` (the
  generated accessors beside the hand-written ones), `mkprobe.py` (the header-cost probes).

### 5.9 step 2: the character whole

*Definition:* PLAN.md 5.9 step 2, as it stood: `Character::_graphicSpace` into `CharacterState` (the live class
declares no data), `GetEvents()` replaced by the member (a `[rename]`), a `FieldValue` for the two event tables so
that they are compared, and the one function that computes the `Derived` fields again, with a test that compares
them after a restore.

**Status (2026-11-24): done**, `b3a9b4fbd` (the graphic space), `ebb3e3662` (the event tables), `74b0ce710` (the
derived fields); not pushed. Fable 5.2 `high` for the design and the review, three subagents: Sonnet 5.5 `medium` (the graphic
space), Opus 5.5 `medium` (the event tables), Opus 5.5 `high` (the derived fields).

- **The graphic space is a member of the state:** `Space`, the last member of `CharacterState` and of
  `RoomObjectState`, an `Opaque` row as `GUIObjectState::Space` (a `GraphicSpace` is two matrices and a box, without
  a comparison); `Character` and `RoomObject` declare no data. In each state and not once in the shared
  `GraphicState`, which is the first base: there it would put 144 bytes between the graphic fields and the view
  animation's. `compare_objects.py` against the parent: "NOT a purely mechanical change", 14 objects, 51 functions
  changed, 23 added, 8 removed, and why: the constructors, copies, moves and the `std::vector` helpers of both
  classes build the member in the state's constructor; six functions of the character (`GetGraphicSpace`,
  `UpdateGraphicSpace`, `GetCharIDAtRoom`, `prepare_characters_for_drawing`, `Character_GetGraphicPosition` and
  `GetGraphicBoundBox`) read it 4 bytes earlier, since it fills the padding after `OffsetZoom` (offset 740 of 888
  bytes, MSVC x64; the size is the same); `RoomObject`'s is where it was (528 of 672) and no function of the object
  but its constructors changed.
- **The event tables are compared:** one `FieldValue` for every type derived from `ScriptEventsBase`
  (`Common/game/script_event_fields.h`, 93 lines, the one new file; in a header of its own because four table
  sources need it and `scripteventtable.h`, which nearly every file includes, must not bring `field_table.h`). The
  value is the script module and the handlers' function names in order, compared, printed and stored through the
  operations of a list of strings; `Enabled` and `Checked` are the engine's cache of whether the script has the
  function (`script.cpp`) and no part of it. The eleven rows (`Interactions` and `Events` of `CharacterDef`,
  `InventoryItemDef`, `RoomHotspotDef`, `RoomObjectDef` and `RoomRegionDef`, `Events` of `GUIObjectDef`) went from
  `Opaque` to `FromDefinition`, each checked in the code: the engine writes no event table during play but that
  cache and `RoomObject::RebindDefinition`. No save holds them, so the format and `save_schema.txt` did not change.
  Every test that alters or compares by role now reaches them; none found a difference. Changed expectations: the
  two row counts of `field_table_test.cpp` and the printed dump `kStartedGame` (six lines).
- **`Character::UpdateDerivedValues(const Game &)`** computes the effective offset and anchor, `OffsetZoom`, the
  sprite's size, the frame's offsets and the graphic space; `update_character_scale` calls it in place of its five
  assignments, a restore for every character (`UpdateRestoredCharacters`, from `EnterRestoredGame`), and
  `restore_characters()`, which gave `OffsetZoom` alone, is gone. Before, a restored character had a new game's
  sprite size, frame offsets and graphic space until the first update, and one outside the displayed room until it
  was shown.
- **Only the running game can compute them**, which was not in the plan: a game aside holds no sizes of the sprite
  file's sprites (the exchange carries them over, `CopyAssetInfos`). So neither `StartGameValues` nor the read into
  the second game calls the function; both keep `UpdateEffectiveValues`, and a new game's character has the rest
  from its first update, as before.
- **Behaviour that changed** besides the restore: a frame whose sprite the game does not have (out of range, or a
  deleted dynamic sprite) gives sprite 0's size, where `update_character_scale` read past the table or took 0 by 0;
  the scaled size beside it was sprite 0's already (`update_object_scale`). Needed because the "Views" block's
  reader checks no saved sprite number (OPEN.md) and the restore now reads the size for every character.
- **The cost in `update_character_scale`**, once per character of the room per frame, counted and not timed (no
  hot path, D10): one call, the view frame found again (four comparisons), the sprite's validity (four), the
  effective pair assigned again (two flag tests, two assignments).
- **The test** `GameEntities.RestoreComputesTheCharactersDerivedFieldsAgain`: two characters of the displayed room
  get their derived fields from the update, every `Derived` row of both is expected to differ from a new
  character's (a row added later that the fixture leaves alone fails by name), and after a save, a read aside and the
  exchange `UpdateRestoredCharacters` gives the saved game's derived fields and graphic space; a character outside
  the room gets its frame's, one without a view zeros. Proven by taking out, one at a time, the seven statements of
  the function and the loop: each fails the test. Not caught: the zeros of a character without a view (a new game's
  are zero already) and the call in `EnterRestoredGame`, which no unit test reaches (it loads the room file and
  needs the platform driver): the loop is a function for that reason, declared by the test as `RegisterAudioObjects`
  is.
- **Not done: `GetEvents()` replaced by the member.** The game file's reader of the event tables is one template
  over the definitions and the GUI classes (`ReadScriptEventsTablesForObjects`), and a GUI class holds `Events` in a
  record that is a protected base: the accessor is the interface they share. Decided by the supervisor; the user
  can overturn it.
- **Found, not fixed** (OPEN.md): the "Views" reader's unchecked sprite number; a room object's derived fields in
  two places, a restore giving `SpriteWidth` and `SpriteHeight` the scaled size.
- **Verified** on the final tree: `prepush.py --auto`, every stage: `format`, `helpers` (the new `FieldValue`'s
  `Equal` and `Shape` listed in `KNOWN`, as `game_state.cpp`'s), `layers`, `buildlists`, `tidy`, `build` (MSVC
  Release with whole-program optimisation, 1468 of 1468 tests, `restore_flow` among them), `headers`, `libcxx`,
  `emscripten`, `linux` (GCC 13, 1465 of 1465), `msbuild` (five solutions, the editor's NUnit tests).
- **Not verified:** the sanitizers and the fuzz target (no save reader changed); GCC 8 and 11, macOS, Android; the
  auto-test game on the four renderers (not run); a restored character's derived fields in a real
  restore beyond `restore_flow` passing; no performance reading.

*PLAN.md's text of this task, moved here when the docs were trimmed (2026-12-06):*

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

### 2.10b item 2: a precompiled header of stable content, kept local

*Definition:* PLAN.md 2.10b item 2: lower the fixed cost of a file (about 2.4 s of its 2.7 s) with a
precompiled header of what does not change, CMake targets only, with the guards built without it.

**Status (2026-11-16): done.** By Sonnet 5.5 `medium` in a worktree beside 5.9 (CMake files, the scripts and
the workflows; 162 tool calls), then carried onto the tree after 5.9's commits and checked by Fable 5.2. The
user kept it local and took the readings of a busy machine as good enough.

- **Built:** `CMake/PrecompiledHeaders.cmake`, `ags_precompile_headers(<target> [ENGINE] [GTEST])`, called for
  `common`, `engine`, `libtools`, `compiler` and the five test targets; `PRIVATE`, C++ only (the C files of a
  mixed target get none), one header per target (their definitions differ, so none is reused): nine, 27 s to
  build, 540 MB. The tool executables and the vendored libraries have none.
- **The content came from counts and parse times** (`ninja -t deps` over 551 objects, `/Zs` per candidate):
  the standard headers (521 to 538 objects include them, 0.45 s), `platform.h`, `types.h`, `util/string.h` and
  `debug/assert.h` (495 to 518); glm for the engine (121 of its 248, 0.29 s); gtest for the tests (0.86 s).
  Left out: Allegro (0.04 s) and `SDL.h` (33 of the engine's 248), 2% more on a sample of ten files and their
  macros in files that do not include them; `stream.h`, `bbop.h`, `geometry.h` and the like (328 to 427), which
  change more often than they save; every game header.
- **Kept local** means: on for MSVC, and for GCC 11+ or Clang on Linux, when no compiler launcher is set. Off
  for Emscripten, Android, Apple (the Objective-C++ source), FreeBSD, GCC 8, and with ccache: MSVC's `/Yu`
  objects cannot be cached, and GCC's need ccache settings that nobody tested. `compare_objects.py`,
  `prepush.py`, `linux_jobs.sh`, `verify.yml` and `analysis.yml` pass `-DCMAKE_DISABLE_PRECOMPILE_HEADERS=ON`.
  So no CI job builds with it, by choice: the alternative was to lose the Windows job's cache.
- **Two build directories where there was one.** clang-tidy cannot read the compile database of an MSVC build
  with the precompiled header (`is not a valid precompiled PCH file`, every file), and the batch builds shared
  `.tidy/build` with `tidy_fix.py`. That directory is now configured without it, and the batches build in
  `.tidy/dev` (`.compare/helpers/build_dev.py`), which has it.
- **Found: a header the file did not include changes its code.** `Plugins/ags_snowrain` calls `floor(x)` and
  `sin(x)` unqualified on floats; with `<cmath>` from the precompiled header MSVC takes the float overloads
  where it took the double ones. The built-in plugins' sources are left out of the header
  (`SKIP_PRECOMPILE_HEADERS`). After that the disassembly of all 558 objects was compared with the build
  without: 481 the same, the 77 others differ in generated names only (numbered statics and
  anonymous-namespace names in five product objects, a gtest path string in 72 test objects).
- **Found in CMake:** `$<$<COMPILE_LANGUAGE:CXX>:<vector>>` ends at the first bare `>` when the condition is
  false and gave the C header `#include ">"`; the module writes `$<ANGLE-R>`. A build directory configured
  before this change turns the header on at its next configure and rebuilds everything, unless it is given
  the switch.
- **Measured** (BASELINE.md "With the precompiled header"; all on a busy machine): compile time of the
  first-party objects -17% (MinSizeRel), the median per object 2.69 to 2.08 s, `Engine` -30%, `Common` -7%;
  twelve single compiles -32%; the rebuild after a change to `game_context.h` 44 to 49 s down to 28 to 37 s;
  the wall-clock of a clean build did not move in the one pair there is.
- **Verified:** with it, MSVC Release in `.tidy/dev`, 1,226 of 1,226 tests; GCC 13 as Release with warnings
  as errors, 1,218 of 1,218 (on the tree before 5.9's commits). Without it, on the final tree: every prepush
  stage, whose logs say "Precompiled headers: off"; `actionlint` on the two workflows. Not run: Clang with
  libc++ with it, the Visual Studio generator; the workflow edits run in CI only.
- **Seen and left:** `refactor_metrics.py --ninja-log` refuses to run in a git worktree (it looks for a
  `.git` directory, and a worktree has a file).

### 2.10: decisions, the order and the definition of item 2

Moved from PLAN.md 2.10 on 2026-11-23 (what it said when it was a plan).

- **2.10 as first written (2026-11-15, RUNTIME-SPLIT.md 9):** a first reading of the ninja log of a full MSVC
  MinSizeRel build: a file of `Engine/game` costs about 2.4 s plus 1.3 ms per line (no precompiled header, no unity
  build), so the 46 small files of `script_api/` take 122 s of the directory's 446 s (2.10a: 1.06 ms per line).
- **(b) as first written:** a precompiled header for the engine targets, unity builds where `compare_objects.py` does
  not need one object per file (it compares per file, so not in its build). Measured both ways; the user decides.
  First a trace of what the fixed cost is made of (`-ftime-trace`, `/d1reportTime`): standard and SDL headers argue for
  a precompiled header (stable content only: std, SDL, gtest for the tests; one CI job built with
  `CMAKE_DISABLE_PRECOMPILE_HEADERS=ON` so missing includes still fail; phase 5's readings taken without it), game
  headers for the `game.h` design of 5.1 step 3. Unity builds only for `script_api/`, after phase 5 and against the
  precompiled header's result.
- **Not pursued** (the user, 2026-11-15): C++20 modules (the Debian 10 image's GCC 8, the hand-written projects,
  include-based tools and ports), ThinLTO (Clang only and already CMake's choice there; the slow links are MSVC `/GL` and
  GCC, which runs `-flto=auto` on 11+), a precompiled header for the vendored libraries (almost all C, built once,
  ccache).
- **The order, from what 5.1 step 3 measured** (2026-11-16; BASELINE.md "After 5.1 step 3": the step cost 2.4% of
  the build, median per object +5%, which the user accepts; the front end alone parses the standard headers in 0.38 s,
  `game_def.h` or `game_state.h` in about 1.0 s, the three contexts in 1.18 s, of a context user's 3.7 s median).
- **Item 2 as specified** (Opus 5.5, `high`, before the long series of 5.1a or beside step 1 in a worktree; CMake files
  only): the precompiled header, stable content only: the standard headers, SDL, Allegro, and the `Common/util` and
  `platform` basics that every file includes (the trace chooses), gtest for the test targets. Not the game headers: they
  change in every step of phase 5 and would rebuild everything. CMake targets only (`target_precompile_headers`); the
  hand-written solutions stay as they are. Guards: one CI job and `prepush.py`'s `headers` stage build without it, so a
  missing include still fails; `compare_objects.py` and phase 5's BASELINE.md readings are taken without it; GCC 8,
  Emscripten and the libc++ check must accept it or be excluded, said which. Judged by two clean builds each way on an
  idle machine (the total and the median against "After 5.1 step 3", and an incremental build after a change to
  `game_context.h`); the user decides on the numbers. Done 2026-11-16, kept local (the user took the readings of a busy
  machine as good enough; none was taken on an idle one); see the section above.
- **Decided against, for compile time** (2026-11-16): holding `Game`'s parts (`Play`, `Viewports`) through reference
  members to keep `game_state.h` out of the context header. At best it gives back the 26 s that step 3 added (1.5% of
  the build), for one more pointer load at every use, and item 2 removes more than that for every file. The cost of
  step 3 is concentrated: 42 of the 95 context users did not see both big headers before and now do; a file that already
  saw both pays 0.08 s.

### RUNTIME-SPLIT.md: the design history that 0.8 took out of it

RUNTIME-SPLIT.md states the design as built since 2026-11-23. What it held besides (the studies and inventories
behind each design, the proposals that were replaced, measurements, who decided what and when) is here, as the
old file had it, where no task entry above already held it.

Each item is as the old file had it, dates included, grouped under the task it belongs to. Items LOG.md already holds
(checked by grep of a distinctive phrase) are not repeated.

**5.1 (the design study of 2026-11-15, "PLAN.md Next up item 2", reviewed with the user the same day)**

- Sources of the study: the fork's tree at `698243cf2`, three inventory passes (the structs per entity, the save and restore
  flow, the field overlap between entity types), upstream issue #2058, the wiki draft "AGS 4 Draft: major engine refactor",
  and the ninja log of the last full MSVC build in `.compare/build`. Names were marked confirmed (the user, 2026-11-15) or
  proposed; the confirmed ones: the three words `XDef`, `X`, `XState`; fields declared once; the `Room` prefix; `Def` not
  `Info`; `GUI` for the live GUI class with the helper namespace `AGS::Common::GUI` (196 uses) renamed `GUIUtil` (never
  built: 5.1a step 5 part 3 is not built); `EngineConfig` for `GameSetup`; `GameState` for what is left of `GamePlayState`,
  "at the end of the sorting, not before"; `RoomDef` for `RoomData`; the accessors `Game::Current()`, `GameDef::Current()`
  (never built, not needed), `Room::Current()`, `EngineServices::Current()`.
- Uses in `Engine/` by a word count at the study: `game` about 1,860, `play` 1,540, `thisroom` 320, `gfxDriver` 270, `guis`
  265, `objs` 190, `dialog` 180, `charextra` 170, `views` 170, `spriteset` 160, `usetup` 140; `thisgame` in `AGS.Native` 189.
- The study found: 37 of `CharacterInfo`'s 40 data members change during play and are saved (all but `scrname` and the two
  event tables); the options and six more fields of `GameSetupStruct`; every frame of every view; dialog option flags and
  text; the whole of each GUI and control but the id, name, parent and events; in `thisroom` the region light and tint,
  walk-area scaling, masks and backgrounds. One hidden write: the sprite cache was constructed on a reference to
  `game.SpriteInfos` and updated it for dynamic sprites.
- Compile cost: a file about 2.4 s, a line 1.3 ms (MSVC MinSizeRel, fit over the 155 files of `Engine/game`; no precompiled
  header, no unity build); the 46 files of `script_api/` took 122 s of the 446 s of `Engine/game`. The count "`game/game.h`
  is included by about 335 files" was the word `game`, include paths counted in; it has 101 includers and 73 files are named
  `game` or `play`.
- `EngineServices` (done 2026-11-15) named the graphics driver, platform driver and asset manager by forward declaration;
  "services that describe the loaded game (the mounted packs, the voice and music flags, the text language) are set again by
  `RunAGSGame`" was true until `RunAGSGame` went (2026-11-17); the header comment of `engine_services.h` still says "set again
  when another game is run".
- The palette decision (2026-11-15): the three graphics drivers read the global palette to convert 8-bit bitmaps
  (`select_palette(palette)`); they are given a pointer once (`IGraphicsDriver::SetIndexedPalette`); the alternative, a call
  at each of the ten places that change the palette, was rejected.
- 5.1 step 3 (2026-11-15) was a transitional shape: `GameSetupStruct` and its base became one struct `GameDef`; `class Game :
  public GameDef` so that `game.chars[i]` and `game.options[...]` read as before and each use was converted once; the loops'
  rule (a function that uses a context once inside a loop takes the local; a helper called per entity takes the context as its
  first parameter) was applied to about 45 functions of the draw and update paths; `GamePlayState` lost the room fields
  (to `Room`, 2026-11-16) and the viewports and cameras (to `GameViewports`); the compiled scripts, which died at the end of
  `load_game_file`, are kept until `unload_game` (about 1.6 MB for the auto-test game).
- 5.1 step 3 compile probe (section 9): "the 120 sources that use the contexts made those files 28% slower to compile (+0.95
  s each; `Engine` +17%, the whole build +8%; the files without the forced include moved +4%, the noise)". The cost in the end
  (BASELINE.md "After 5.1 step 3"): 42 of the 95 sources did not see both `game_def.h` and `game_state.h` before and carry 21
  of the 26 s; a file that already saw both pays 0.08 s. Accepted by the user, 2026-11-16. 5.1a step 1 (2026-11-16) took
  `game/world/character.h` out of `game_state.h` and the definition's header out of `game_def.h`: of the 451 first-party
  translation units, 34 see `character.h` where 104 did, and 40 see `character_def.h` where 119 did.
- The `Def` suffix review: the first draft used `Info`; the review found `GameSetupStruct::GameInfo`. The engine's 557 uses of
  `CharacterInfo` became `Character` in 5.1a step 1 whatever the suffix; about 25 uses in Common and 5 in the Tools were left to
  rename.
- 5.1a's table of "definition today / live today" columns (the state before the split) is not kept: `Font` was the font
  module's `Font` inside `fonts.cpp`; the audio clip was the definition itself registered as the script handle; hotspot,
  region, walkable area and walk-behind lived as `HotspotState`, `region_enabled[]`, `WalkareaState`, `walkbehind_base[]`
  with values in `thisroom`.

**5.1a**

- Step 1 (2026-11-16): `CharacterDef` lost thirteen play-only fields that `ReadFromFile` had long skipped as unused slots
  (`prevroom`, `wait`, `idleleft`, `activeinv`, the three blink counters, `z`, `walkwait`, `walkwaitcounter`, `loop`, `frame`,
  `walking`) and three engine-defined methods; it gained `BlendMode`, `GraphicAnchor` and `GraphicOffset`, which the loader
  read into a side struct `CharDataEx` (gone). The starting values were still assigned in three places
  (`InitAndRegisterCharacters`, `engine_init_game_settings`, the member initializers: one constructor was 5.11 step 1). The
  three `[INTERNAL]` bits of `CHF_` stay in the definition's `Flags` because a save holds them there. Measured (MSVC x64 `/O2`):
  a character is 752 bytes as before (392 + 360 in two arrays, now one); every per-character update and draw function has the
  same or fewer instructions but `UpdateEffectiveValues` (11 to 12); the state's fields sit at offset 376 and up, so their
  accesses take a 4-byte displacement.
- Step 2 (2026-11-16): `RoomDef` went from 26,440 to 23,592 bytes when a walkable area and a walk-behind stopped carrying an
  empty `Events` table. The object's second copy of its definition's fields went (`x`/`X` `int`/`int32_t`, `num`/`Sprite`
  `uint16_t`/`int32_t`, `baseline`/`Baseline` `int16_t`/`int32_t`, four `blocking_` fields against a `Rect`); each narrowing is
  pinned by a test at the limit (the legacy save held 16 bits). With the lists of `RoomDef` made `const` in a scratch build the
  engine compiled: it did not write them. Shared parts: 24 of the 26 candidate fields went in. Measured: the per-frame
  functions that touch a room object gained 0 to 4 instructions (one pointer load); `sizeof(RoomObject)` 336 to 608 bytes and
  `sizeof(RoomState)` 7,136 to 30,608 (the four entity arrays moved into it); the order of the object's members costs nothing
  a timing run can see (LOG.md "5.1a step 3"). Regions and walkable areas have state structs (`RoomRegionState`,
  `RoomWalkableAreaState`); the old file said they had none.
- Step 3 (2026-11-17): proved by scratch builds with the members `const` that the engine wrote no `GameDef` member but the GUI
  lists (step 5); a live type that holds nothing is an alias; `OPT_GLOBALTALKANIMSPD` is split at start on the live options.
- Step 4 (2026-11-17): `GameState` has 154 rows: 134 `Saved` (three of them by other save components), 5 `Derived`, 15
  `Transient`; its eight formerly private members public, guarded by methods; the negative-name switches decision (the user,
  2026-11-17). `SavegameContent.EveryGameStateFieldIsRestored` alters every saved row, saves, resets, restores and compares.
- Step 4a (2026-11-17): the paragraphs "`class Game : public GameDef`" and "the live list hides the definition's by name" described
  the steps; step 4a ended it. 369 reads of the definition were converted, 277 through the local in 100 functions; the two the
  conversion script missed did not build. Measured (MSVC x64 `/O2`, ten sources, 107,000 instructions): +264 (+0.25%); 97
  functions grew, nearly all by 1 to 5; 6 shrank; `display_speech` +101 (inlining, once per spoken line); `sizeof(Game)` 76,880
  to 72,872.
- Step 5 (the design of 2026-11-22, from an inventory of every member of the GUI classes): the tools never write a GUI through
  the Common classes (`data_file_writer.cpp` writes the section from its own plain records; the classes only read it back in a
  test); the users are the engine, the C++/CLI bridge (which builds a `GUIMain` with setters and calls `DrawSelf` and
  `DrawControls`) and that test. Twelve functions and ten members are declared in Common and defined once per host
  (`draw_gui_sprite`, `wouttext_outline`, `GUIControl::MarkChanged`, `GUIInvWindow::Draw`...). Decisions of the user, 2026-11-22:
  the records are protected bases with the accessors kept; no separate definition type for the GUI; part 3 not built; the
  definition's property values as `Properties` of each `XDef` (character, inventory item, dialog, audio clip, GUI and
  controls). Three defects ended with the old bytes: the buttons' image offsets in no save, a control's rotation saved as an
  integer, a list box's top item read and then set to 0. Deleted with part 2: the classes' `...Savegame` methods,
  `GuiSvgVersion`, the remapping of a save's controls by ranges, `KeepAcrossRestore`'s copy of the buttons' offsets;
  `GUIMain::_focusCtrl` (nothing read or set it) and the second `_textToDraw` of the button and the list box.
- `RunAGSGame` removed (the user, 2026-11-17; an exception to C3). What was left of the reload (`ReloadGameForRestore`) served
  `RetryWithClearGame` alone and was deleted with it in 5.11 step 3.

**5.9**

- The design of 2026-11-16 (with the user), against the real `CharacterDef` (32 fields) and `CharacterState` (52), the tables
  written and measured first. `FromDefinition` was added with the room's tables (the user, 2026-11-16); until then such a row
  borrowed `Derived`. The roles were reworded 2026-11-17 (batch `roles`): until then `FromDefinition` and `Transient` each carried
  two or three meanings. `Transient` came with `GameState`'s table (5.1a step 4, 2026-11-17, the supervisor's proposal): its 15
  rows there were also the list of what 5.11's restore into a fresh `Game` had to settle, and `AudioClipState::PropertyOverrides`
  has it too (no save holds an audio clip's values and a restore clears them). Until the list rule (2026-11-17) the rows
  `ViewDef::Loops`, `ViewLoopDef::Frames` and `DialogDef::Options` were `FromDefinition` and hid their elements.
- The range policies of the character's setters, why a row holds no range: `AudioPanning`, `AudioSpeed`, the volume, the anchors
  and the rotation clamp silently; `Opacity`, `Transparency`, `BlinkInterval` and two flags quit; `Scaling` warns and clamps;
  `Frame`, `Baseline` and the blocking size check nothing.
- `CharacterDef` needed its event table public (`Events`) and its five defaulted special members deleted to be an aggregate.
  `FieldsCoverStruct` was checked with MSVC, GCC 13, Clang with libc++ and GCC 8.3.
- Header cost of the tables: in the header the two character tables cost about 0.13 s on each of the 35 files that include
  `character.h` (0.85 s without, 0.98 s with, the fastest of 7 compiles of a file that includes only it, MSVC); in the source
  file once.
- What the first test showed: the hand-written test checked 20 of the 84 fields; `SavegameContent.EveryCharacterFieldIsRestored`
  found today's save code loses none of the 73, and with a derived field marked saved it fails with `SpriteWidth: 1 != 0`.
- The binder's counts (5.9 step 3, not built): 142 property functions of the character, 152 binding rows, 1,015 for all types; 77
  exact forms (35 return a member, 14 assign one, 28 test or set a flag bit), one called by engine code by name; 65 stay named.

**5.11**

- Step 1 (2026-11-17): what was not yet part of a game's start and left for step 2: the palette (the hardware drivers hold the
  address of `game.Palette` and draw an 8-bit game's preload image before it is filled; now `SetStartingPalette`), the character
  fields that `InitAndRegisterCharacters` writes inside the registration, the room context's values, and two readings outside the
  game (the height of font 0 and the GUI module's colour depth, the same for every `Game` of one definition). A test starts three
  `Game` objects on one definition and compares them by their field tables.
- `RestartGame()` without a restart point failed (the automatic first restart point went with the pre-3.6.1 paths). Decided by the
  user, 2026-11-17: it starts a new game from the `GameDef`, with no save file, a behaviour change.
- Step 2 (the design of 2026-11-17, from two inventories of the code: what holds an address into `Game`, `Room` or the pool, and
  every path of a dynamic sprite): the choice of exchanging contents (2026-11-17, the user, of three ways shown as code: exchange
  the contents, switch the pointer, one game with an in-memory snapshot); the sprite target (the user, 2026-11-16, confirmed
  2026-11-17 against two smaller ways: the set staying the cache's, which was the first batch on the way, and holding the sprites
  aside during a restore): a sprite asset service in `EngineServices` for the static sprites alone, the dynamic sprites belonging to
  `Game`, one lookup in front of both. What was built keeps the cache as the one lookup with the game's set attached.
- What a restore kept from the running game as step 2 left it (`KeepAcrossRestore`, savegame.cpp, each line with its reason):
  the `Transient` rows of `GameState` whose comment said so (`RoomChanges`, `IsScreenFadedOut`, the wait's result, the location
  under the mouse, `DialogRequestResult`, `IsSpeechInPostState`), the gamma (saved, and dropped by the reader on purpose),
  `StandardGuiTextHeight` and `GameErrorText`, the options that no save held (40 to 98: a save had 0 to 39 and the lip-sync one), the
  buttons' image offsets (no save held them, a defect for 5.12), and the members of `Game` outside `Play` that no component wrote
  (`RoomChange`, `Speech`, `TextLayout`, `BuiltinDialogs`, the cursor's state, `Events`, the lip-sync position, the saved screen
  picture). `Paused`, `IfacePopped` and `MouseOnIface` were not among them: "Game State" held them.
- An audit of every restored type against its reader (2026-11-17) found one defect on both sides, fixed: the character reader added
  the saved inventory quantities to the ones the character had, so an item lost before the save came back if the character held it
  when the save was read (a new game's player starts with its starting items); the reader clears the quantities first.
- Step 3 (the design of 2026-11-18, from an inventory of every value a restore kept: its writers, readers, what a script sees of it,
  and what dropping the copy changes). Decisions of the user, 2026-11-18: the process's values leave `Game` (the other way shown was
  one function that copies them for good); everything else that the list held became a new game's value (shown as the copies and
  what each change lets a player or a script notice); the scripts' data of a module that the save lacks stays the running game's
  (against the compiled data); `RetryWithoutComponents` refuses the restore with a message. The supervisor's reading, not the
  user's words, of why the module data stays: a module added by a patch has the state `game_start` gave it.
- Step 3, copies that were defects and were fixed by dropping them: a pending `ChangeRoom`'s position and auto-position were applied
  in the restored game; the location `Mouse.SaveCursorUntilItLeaves` remembered replaced the restored cursor on the first frame;
  `Events.InLeavesScreen` only hid that `new_room` went on after its leave events with a game that a restore had replaced (it ran the
  restored game's leave events, wrote into the replaced game's `Room`, which was destroyed, and loaded the old target room; now it
  returns when `GameRestoredCount` changed). `Play.OverlayCount` went negative because the overlays all had draw index 0.
- Step 3, four changes a player or script can notice, accepted: `Game.BlockingWaitSkipped` read 0 after a restore until the next wait
  (since 5.12 step 3 `WaitSkippedBy` and `WaitSkippedByData` are saved); a restore asked for in a room's "before fade-in" event no
  longer runs `validate_restored_save` and `on_event` as if inside that event; an animated mouse cursor starts at its first frame;
  the built-in dialogs' row height follows font 0 as loaded now.
- What the reload deletion removed (5.11 step 3): `ReloadGameForRestore`, `SaveRestoreFeedback`, `RestoreGameStateOptions`,
  `kSaveRestore_ClearData`, `PreservedParams::GameOptions`, `DialogOptionDef::OriginalText`, `GameState::FreeProperties`. Retired
  with the split: the "is the game clear" checks, `walkareabackup` as a special case.
- Step 3's tests: a game exchanged in by a restart equals a newly started one; what `KeepAcrossRestore` left differed from a new
  game in the options and the buttons' offsets only; the restricted options and a dialog option's text against the definition; the
  overlays counted.

**5.12**

- The design of 5.12 (2026-11-18, the supervisor; the versioning decided with the user, who also asked about branches), from an
  inventory of what the seven components with field tables wrote against the rows (every `Saved` row was written but two; about
  thirty values a save held were members of `Game`, `Room` and the camera and viewport classes, which have no table) and of
  upstream's versioning: 67 version values in 16 enums, 69 version checks in the readers, 44 of which only read a field that was
  added, the same release repeated across enums (`_34` in four, `_26` and `_18` in five). The legacy reader kept its 16 enums frozen
  and a legacy save counted as revision 0; both are gone (step 5).
- What the rows changed or showed: `CharacterDef::ScriptName` was a `Saved` row that no save held (fixed); a dialog option's `Text`
  is stored only when a script set it; `HasSpeechVoice` was read as "any bit set" of the word it shares with
  `IsSpeechVoiceBlocking`; the music library switch and the gamma were written and dropped by the reader (not written any more); the
  reader ignored the errors of the three property lists.
- Step 1 (2026-11-18): the loop counter is given to `SavegameBlocks::WriteAll` by its caller (the game ring does not include
  `main/game_run.h`). Size, on two games with the same state saved by the last old engine and by this one, deflated: the fixture
  game's restart point 7,850 against 10,331 bytes, a private AGS 4 game's save in one room 26,244 against 28,084; the data shrank
  (144 KB to 120 KB inflated; the views 23 KB to 10 KB) and the names cost about 2 KB a save after deflate (the Game State block
  alone 410 to 1,925 bytes: 150 names).
- Step 2 (2026-11-21): the empty schema was 1.3% of the measured save. The six entity record types take nothing from the
  configuration, the translation, the fonts or the debug flag.
- Step 3 (2026-11-21), revision 2 `kSaveRev_ListNames`: became `Saved`: `GameState::WaitSkippedBy`, `WaitSkippedByData`,
  `LocationNameSaveCursor` (which gives `RestoreCursorModeTo` and `RestoreCursorImageTo`, saved, their meaning),
  `SwapPortraitLastLastCharacter` (its sibling was saved). `RandomSeed` deleted: it was saved and never applied, and applying it
  would give the same numbers after every restore of a save. The buttons' image offsets cannot be derived (a stopped button keeps no
  view, loop or frame). A whole save of revision 1 was made by the last engine that wrote one; the fixtures decision (the user,
  2026-11-21) keeps such saves on the developer's machine.
- Step 4 (2026-11-22), revision 3 `kSaveRev_RoomRecords`: the user dropped revisions 1 and 2, which held these blocks as the old
  format's bytes. The room-name check was measured on a game of 53 rooms: 32 ms with cold files, 6.5 ms afterwards. Corpus save size
  25,066 to about 25,870 bytes (the block inflated shrank, 6,117 to 4,467).
- Step 5 (2026-11-22): deleted with the old format: `savegame_components.cpp`, the structs' `ReadFromSavegame` methods and their
  version enums, the header without a file format block, the flags that said what an old save lacked (`HasOptions`,
  `HasLoopCounter`), the legacy half of `KeepAcrossRestore`. The "carried" blocks of the first design (the GUI, overlays,
  AnimatedOverlays, Room States, Loaded Room State, Move Lists as the legacy component's bytes, and the bytes blocks "carried" with
  their writers leaving the legacy file at the end) were replaced by records in steps 4 and 5 part 2.
- The first shape of 6a (proposed 2026-11-15, the user): "the current save format need not be kept; old saves are read by a legacy
  routine"; the legacy reader was the old code in one place (5.8 step 1), never extended, guarded by the `compat_restore` saves and
  by buffers of the old writers. "Only what differs from the definition needs writing" was first stated as: today every frame of every
  view and the whole of every GUI go into each save.

**5.13**

- Nothing cut that LOG.md lacks (the old file's 5.13 text is in "The format as it is now", kept).

**Section 11, defects found on the way (2026-11-15)**

Each read in the code on 2026-11-15; the first three were fixed the same day, a test each in
`Engine/test/savegame_components_test.cpp` (seen failing first; no stream byte changed):

- `CharacterExtras::ReadFromSavegame` read the animation volume into a member nothing else used and rebuilt the animation with a
  local fixed at 100: the volume was lost on load (`RoomObject` did it correctly); the dead member `cur_audio_volume` is gone.
- `AnimatedOverlay::ReadFromSavegame` read the wait counter into a local and never assigned `_wait`.
- `RoomStatus` wrote the counts as hotspots, regions, walk areas, walk-behinds and read them as hotspots, regions, walk-behinds,
  walk areas; no existing save loads differently: both limits are 16 and have been since the counts came (`ddc9d21b7`, 2024-02;
  `MAX_WALK_AREAS` went from 15 to 16 a month before), read in the history, not tried with saves.
- Checked, not defects or open: `init_object_states` assigned `flags` and `baseline` twice (`room.cpp`; the function is gone);
  `RoomStatus::ReadFromSavegame` did not check the four counts against its fixed arrays (the old reader is gone; the new reader
  checks every count, 5.13). Still open, and in OPEN.md: `move_object` and `GetObjectIDAtRoom`. Upstream `master` and `ags4` were not
  checked for these.

### 5.15: the script VM, bytecode decoded at load

*Definition:* PLAN.md 5.15, as it stood: the script decoded once when it is loaded (fixups resolved, the byte offsets
of locals rewritten as entry indexes, the kinds of the operands known), the bytecode on disk and the compiler
unchanged (C3), the unreachable `kScValStaticArray` branches removed, the VM's time per instruction recorded before
and after on the benchmark and the two games.

**Status (2026-11-27): done**, `f62b56f18` (the `[delete]`), `3213b26c3` (the narrow parameter), `c60b1a910`
(decoded at load), `3db5317d8` (the compares before the `switch`); not pushed. The design is in
`docs/performance/script-vm-decoded.md`; the user had the work committed. The design and the code are Fable 5.2 `high`, the
measuring tools a Sonnet 5.5 subagent, and the end (the removal, the checks, the measurements and the docs) Opus 5.5
`high` after a change of model.

- **The decoded form:** the loaded copy's own instructions (`DecodedScriptCommand`), written over compiled ones in
  the same cells, so no position in the code moves:
  - four forms of `SCMD_LITTOREG` by fixup type;
  - `SCMD_LOADSPOFFS` as a stack entry and an offset (`kScmd_LoadSpEntry`), and with the `SCMD_MEMREAD` after it as
    one instruction (`kScmd_LocalRead`);
  - `kScmd_Invalid` for what is no instruction, checked once at load. Release builds had no such check before
    (OPEN.md, 1.3).

  The stack is followed through each function at load (`DecodeStackOffsets`). A function it cannot follow stays as
  compiled; there was none in the two games. Plugins see no bytecode; the debugger reads positions, the stack and
  the TOC, which did not change.
- **The executor:**
  - arguments are read in place, no `RuntimeScriptValue` is built per instruction;
  - the program counter is a local that each instruction advances by a constant;
  - script variables are read and written without `ReadValue`/`WriteValue`;
  - the 14 most executed instructions are told apart by compares before the `switch`.
- **Why the compares** (not in the plan): on the user's machine (i7-4790K, Windows 10, Hyper-V on), the `switch`'s
  indirect jump was mispredicted at nearly every instruction. In a small dispatch benchmark, MSVC and clang-cl took
  4.4–6.9 ns per instruction with the `switch` and 1.1–2.9 ns with compares. In the WSL2 VM on the same machine,
  GCC and Clang took 0.6–1.7 ns with either. The cause on Windows is not established.
- **Measured** (MSVC Release with whole-program optimisation, a quiet machine, VM-exclusive time by the time stamp
  counter): the auto-test game went from 15.9–16.4 to 8.5–8.8 ns per instruction (−47%, 19.3M instructions, 3
  runs); the private game from 16.8 to 9.4 ns (−44%, 356M instructions, 53 rooms). The benchmark's loops over
  locals were 3.7× to 5.9× faster (the cost no longer grows with the locals declared before), globals, arrays,
  structs, floats and branches about 3.3×, calls into the engine 2.6×, calls into another script 2.0×. GCC 13
  (`-O3`, LTO, in WSL2 on the same machine, the benchmark only) was 2.0× to 5.6× faster. The compares before the
  `switch` measured −2% to +6% against the `switch` alone, within the noise. The tables are in the document.
- **Found and fixed:** assigning to a `short` or `char` parameter made its stack entry 1 or 2 bytes long, so the
  parameters after it were read from the wrong entries and the caller took one entry too many off its stack
  (`ScriptVM.AssigningToANarrowParameterKeepsTheStack`, which fails without the fix).
- **Deleted:** `kScValStaticArray`, `CCStaticObjectArray` and `cc_static_array.cpp` (the counting build saw no
  such value in either game).
- **Tests added:**
  - `ScriptVM.LocalVariablesAreFoundAtLoad`: every form of function the compiler gives; no `SCMD_LOADSPOFFS` is
    left, and the results are right;
  - the narrow-parameter test above;
  - three hand-assembled ones in `script_bytecode_test.cpp`: a jump into a decoded pair, a function whose stack
    cannot be followed, and a decoded offset before the stack;
  - the two bytecode tests that only debug builds ran now run in Release.
- **The safety net:** a Release build with `-DDEBUG_CC_EXEC=1` walks the stack as the compiled instruction would at
  every decoded access and fails on a difference. With it, the auto-test game gave 2414 of 2414 and the private
  game 53 of 53 rooms, with no difference.
- **Verified:**
  - `prepush.py --auto`, then `--rerun-failed` after three findings (an accessor named like `Error::Code`,
    `sccmd_info` left in `EXTERN_ALLOWED`, `FollowStack`'s nesting): every stage the change needs. Among them
    `build` (MSVC Release with whole-program optimisation), `linux` (GCC 13, 1470 of 1470), `emscripten`,
    `libcxx` and `msbuild`;
  - the auto-test game 3 times and the private game once with each VM, all passed.
- **Not verified:** the sanitizers; the D3D and OpenGL renderers with the new VM (the timing runs used the
  Software driver; the VM does not depend on the renderer); macOS (the Xcode project lost `cc_static_array.cpp`, no
  local build reads it); GCC 8 and 11; the games with GCC (only the benchmark).
- **Left open:** calls into the engine are as they were. Their VM side got the general speed-up; they are PLAN.md
  5.16, measured first.
- **Decided by the user (2026-11-27), PLAN.md D11:** the compares before the `switch` stay. They lose nothing measured anywhere,
  and gain a lot where the `switch` is mispredicted. The cause on Windows is still unknown; `disp_bench.cpp` on
  another machine would tell whether it is the Hyper-V setup.

### 5.16: the script VM, calls into the engine

*Definition:* PLAN.md 5.16: step 1 measures what a call costs between the script and the engine function's body
and its share of a game's script time; the user decides on step 2 (the call decided at load) from those numbers.

**Status (2026-11-27): step 1 done; a first change tried and rejected; step 2 not designed.** No code change is
left. The numbers and the method are in `docs/performance/script-vm-engine-calls.md`. The harness and the
timing build are a Sonnet 5.5 subagent's from a brief (`.compare/briefs/brief-516-step1.md`), the runs and the
change Opus 5.5 `high`, the review of both and this record Fable 5.2.

- **Measured** (MSVC with whole-program optimisation, i7-4790K): a call costs 27–122 ns in the benchmark, by kind
  and number of arguments (about 37 ns and 15 per argument for a static function). The path (`SCMD_CALLEXT` to
  the function's body and back) is 3–16 ns of it, the rest the instructions that prepare the call. The auto-test
  game makes 534k calls in 19.3M instructions, the private game 7.6M in 355M. The whole call is 18–19% of the
  auto-test game's script time and 10.6% of the private game's, both low estimates (the document says why); the
  path alone, measured in the games, is 6.8–8.0% and 5.7%.
- **A second machine** (the user's laptop: i7-9750H, Windows 10, reached over SSH; builds are copied to it, GCC is
  built in its WSL2): a call costs 18–69 ns there with MSVC and 7–29 ns with GCC 13.
- **Tried and rejected:** the five instructions of a call moved from the `switch` into the compare chain (D11).
  On the i7-4790K a call cost 30–43% less; but every other instruction became about 0.6 ns slower (15–25% in the
  benchmark's loops) with MSVC on both machines, and GCC showed no difference either way. The disassembly of the
  linked programs shows why: MSVC allocated the loop's registers differently, and what runs between two script
  instructions went from 8 machine instructions to 11 (the code pointer reloaded from the stack, a 64-bit
  constant, a second jump). The tests passed with the change (`ctest -R "Script|restore_flow"`, 122 of 122, and
  the auto-test game 2414 of 2414 with both builds on the laptop).
- **D11's open question, half answered:** the dispatch benchmark of 5.15 (`disp_bench.cpp`) gives 1.2–1.5 ns per
  dispatch through the `switch` on the laptop and 4.5–6.9 ns on the i7-4790K, both under Windows 10 with the
  hypervisor running. So the hypervisor alone does not cause the misprediction; the i7-4790K with its hypervisor
  off is not tested.
- **A check that stays:** `.compare/helpers/516/back_edge.py <exe>` prints that sequence for any linked program,
  without symbols. A change in `ScriptExecutor::Run`'s loop is looked at there before it is timed.
- **What was wrong in the measuring, found in the review:**
  - A clock read around each preparing instruction added about 15 ns per instruction, not the 6 ns of the read:
    kept as an upper bound only (24–33% for the auto-test game).
  - The timing build's VM is slower than the real one: it executes about 18 instructions between two script
    instructions (a counter in memory, a table lookup per instruction), the build without instrumentation 8. So
    the auto-test game ran 9.1–10.4 ns per instruction in it, against the 8.5–8.8 of 5.15's timing build, and the
    shares above are divided by too large a script time.
  - Game timings on the laptop are not used: its benchmark is faster than the desktop's and its game's VM slower
    (14.0 against 9.2 ns per instruction). Not explained (the runs were a scheduled task, below-normal priority
    by default; the processor may slow down between frames).
- **Not verified:** GCC and the games together (GCC ran the benchmark only); the private game on the laptop (run
  with the rejected change, of no use); `prepush.py` (no code change is left).
- **Not done:** step 2. A variant of the rejected change that keeps the loop's code was not tried.
- **For the user to decide:** whether step 2 is designed, later or not at all (PLAN.md 5.16).

**Step 2 (2026-11-27): done and committed, not pushed.** The user asked for a try and kept it after the numbers.
The design, the change and the runs are Fable 5.2's; no subagent. Numbers and method:
`docs/performance/script-vm-engine-calls.md` "Step 2".

- **The change:** a call of a function of the engine or of a plugin is one instruction, decided when the imports
  are resolved (`RuntimeScript::DecodeEngineCall`): `kScmd_CallStatic`, `kScmd_CallMethod`, `kScmd_CallPlugin`
  stand for the count, the import's load, the call and the drop of the arguments, `kScmd_CallObjMethod` also for
  `SCMD_CALLOBJ`. The function's address is in the code; the instructions under it keep their cells; a call
  that is not written as the compilers write it stays compiled. The binder is untouched. Files:
  `Engine/script/runtimescript.{h,cpp}`, `scriptexecutor.{h,cpp}`, `Common/platform/types.h` (`NOINLINE`), four
  tests in `script_vm_test.cpp` and `script_bytecode_test.cpp`.
- **The loop's code decided the form:** with the call's code in the `switch` the back edge had 12 machine
  instructions, as a function given the instruction's cells 11, as a function given the position 8 (HEAD's).
- **Measured on the i7-4790K** (a short set at the end, on the user's word; MSVC): a call 16–51% cheaper in the
  benchmark (20–33 ns; a method with two arguments 74.9 → 41.7 ns); the auto-test game's script time lower in
  every one of 5 pairs of runs (means −4.9%, medians −2.9%); **every other benchmark case 1–5% slower** (the
  loop over locals 3.21 → 3.35 ns per instruction) with the same eight instructions on the back edge: where
  the loop's code lies.
- **Measured on the second machine** (i7-9750H): MSVC, a call 13–35% cheaper in the benchmark (a method with
  two arguments 44.4 → 28.9 ns), the other cases unchanged; the auto-test game's script time −4.3% (6 pairs of
  runs, every pair) and the private game's −3.0% (one run each); instructions −10.6% and −7.7%. GCC: a call
  1–4 ns cheaper, a plugin's 0.5–1.5 ns dearer, **every other instruction 1.5–2% slower** (the same loop head;
  the handlers are placed in another order).
- **What was wrong in the measuring, found on the way:**
  - The timing build with a count in the loop gave +0.7% and +2.4% for the change: its hook kept a pointer to the
    instruction's cells in the changed engine only, one more step before every opcode's load. Reported to the
    user as "no change" before it was found, then withdrawn.
  - A clock around the whole run that stops in the binder's wrappers counts the bodies of about a hundred
    functions registered without the binder (`System.Log` writes to the console): 2.5 s for 0.2 s of script.
  - Used in the end: `AGS_VMOUTER`, no hook in the loop or in a wrapper (a thunk per registered function).
  - The second machine has a fast and a slow state (about 1.9 times apart) and changes between them within a
    set of runs; the priority class is not the cause. Pairs of runs are compared within one state.
- **Verified:** `ctest -R "Script|restore_flow"` 126 of 126; `prepush.py --auto --quick` (the build stage on a
  second run: the linker was out of memory in the first) and the `emscripten` stage; the auto-test game (2414 of
  2414) and the private game (53 of 53 rooms) with every engine built, and both with a `DEBUG_CC_EXEC` build;
  `prepush.py --auto`, once, before the commit.
- **Not verified:** the private game on the i7-4790K; a game with GCC; the sanitizers, the fuzz
  target; the private game's timing is one run per engine.
- **Left open** (OPEN.md): the 1–5% on every other instruction on the i7-4790K and GCC's 1.5–2%; the second
  machine's two states.

*PLAN.md's text of this task, moved here when the docs were trimmed (2026-12-06):*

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

### 5.9 step 3: the character's script properties bound from the member

*Definition:* PLAN.md 5.9 step 3: a script property that only returns a data member, assigns one, or tests or
sets one bit is bound from the member by a function template in the binder, and its hand-written function is
deleted; each binding proven identical to the function it replaces. The character first.

**Status (2026-11-28): done for the character and committed, not pushed; the other types wait for the user's
decision** (OPEN.md). The design, a probe of the forms, the review and the GCC checks are Fable 5.2's; the
templates, the tools and the conversion an Opus 5.5 subagent's from a brief
(`.compare/briefs/brief-59s3-character.md`); the survey of the other types a Sonnet 5.5 subagent's.

- **Built:** `FieldGetter`, `FieldSetter`, `FlagGetter`, `FlagSetter` in `Engine/script/script_binder.h` (a path
  of members reaches a member of a member; the result and the parameter are `int`, `float` or `bool`; a
  `static_assert` for an object that does not derive from the member's class and for a member a script cannot
  hold); five tests in `script_binder_test.cpp`. `Common/util/member_pointer.h` holds the member-pointer trait
  once, for the field tables, the tools' XML rows and the binder (5.9 item 6; `compare_objects.py`: mechanical).
- **The converter, `Script/bind_fields.py`:** recognises a candidate by the form of its body, compiles each
  candidate beside the row that would replace it with the API file's own compile command at `/O2` and at
  `/O1 /Ob1`, and converts only a pair with identical code; the function's definition and declaration go.
- **The character:** 139 property functions behind 149 rows; 78 candidates; **74 converted (78 rows)**;
  `character.cpp` 426 lines shorter, `character.h` 144, `character_api.cpp` 12 longer (wrapped rows). Not
  identical, so kept as functions: `Character_SetEnabled` and `SetVisible` (`set_enabled(bool)`),
  `SetTurnBeforeWalking` and `SetTurnWhenFacing` (an `if`/`else`: a conditional move where the template branches).
- **Two edits before the conversion, a commit of their own:** `Character_GetBlockingRectX/Y` and their setters
  read `ch->BlockingX` (they looked the character up again by its ID); `engine.cpp` asks `CHF_NODIAGONAL` where
  it called `Character_GetDiagonalWalking`.
- **Proof on the built engine** (`Script/compare_bindings.py`, extended: it now compares the function plugins
  call too, and pairs a member row through a probe of the row's own template arguments), base the tree before
  the binder:
  - MinSizeRel objects: `1526 of 1526 wrappers identical (0 converted), tables unchanged; 78 rows (74 functions)
    bound from members: plugin functions identical, wrappers identical for 0 rows, the call replaced by the
    inlined body for 78` (without link-time optimisation the old wrapper called into another object).
  - Release, LTCG, `ags.exe`: `1526 of 1526 wrappers identical; 78 rows (74 functions) bound from members: plugin
    functions and wrappers identical`.
- **GCC:** 13.3 at `-O2` and `-O3`, the converter's probe: 73 of the 74 converted pairs identical;
  `get_TurnWhenFacing` has `shr` where the hand-written function had `sar`, before the same `and $1`. GCC 8.3
  (the Debian 10 builder image) accepts the test and the probe (`-fsyntax-only`); no partial specialisation on an
  `auto` parameter is used.
- **What the brief had wrong, found on the way:**
  - The probe that preceded the brief compiled with `/permissive-`; the engine does not, and MSVC then deduces
    `auto Fn` from `&FieldGetter<...>` as a reference to a function: `StaticFunction` and `MethodFunction` have a
    specialisation for it.
  - Pairing rows by their order in the registration function does not work at `/O1` (the compiler hoists and
    shares the wrappers' loads); the comparison compiles a probe per file instead, cross-checked against the name
    pairing.
  - "Called by name anywhere" kept seven getters (`GetX`, `GetY`, `GetZ`, `GetFrame`, `GetLoop`, `GetRoom`,
    `GetScaling`) because two plugins have variables of those names. A plugin gets the function by its script
    name (`GetScriptFunctionAddress`), so `Plugins/` is not searched; 67 conversions became 74.
- **The other types, surveyed** (the converter in dry run on 51 types, and a text classifier of the bodies, 22 of
  24 right in its last spot check; `.compare/helpers/59/survey/REPORT.md`): 855 property functions, 9 candidates,
  6 would convert (`AudioClip`); 3 of `GUIControl` fail the probe (`GUIControlDef::Flags` is protected). The
  others resolve a handle or an id first (90), call an accessor of a class with private data (154), read a
  context without a script object (122), or do one of those after a validity check of the object (140); 92 return
  an object, a string or an array.
- **Verified:** `prepush.py --auto --quick` (`format`, `helpers`, `layers`, `buildlists`, `tidy`, `build` with
  its tests, `headers`) and the `emscripten` stage (`ags.wasm` linked); the subagent's `ctest` in the tree
  without link-time optimisation, 1482 passed, before the last seven conversions.
- **Not verified:** `libcxx`, `linux` and `msbuild` (left for the run before a push); a game run, the auto-test
  game included; a game with `agsflashlight` or `agspalrender`, which call seven of the converted getters;
  macOS, iOS, Android.
- **Left open** (OPEN.md): the decision on the other types; the four flag setters; the converter's limits.

### F.1: gamepad vibration

*Definition* (PLAN.md "Features", as it stood when the task ended):

**F.1 Gamepad vibration** (fork only: `upstream/ags4` at `ae63873d2` has none). Three members of the
script's `Joystick`, at the new script API level `v400_34`:

```c
/// true if the joystick reports rumble motors (a hint: some drivers report it for every device).
import readonly attribute bool HasRumble;
/// Vibrates the two motors, strengths 0.0 to 1.0, for duration_ms milliseconds;
/// 0 vibrates until StopRumble or the next Rumble call.
import void Rumble(float low_frequency, float high_frequency, int duration_ms);
/// Stops the vibration.
import void StopRumble();
```

Through `SDL_JoystickRumble` (SDL 2.30.11), so for every joystick and not only where `IsGamepad`; SDL 2 has no
joystick rumble on Android and in the browser, where `HasRumble` is false and the calls do nothing.
- **A command the device refuses is asked again** on the following updates, while the request lasts: SDL's raw
  input driver on Windows refuses a rumble until it has matched the pad to its XInput slot, which takes a button
  press ("Controller isn't correlated yet"). The first refusal of a request is logged.
- **A DualShock 4 or DualSense on Bluetooth** cannot rumble in the report mode SDL leaves it in, and reports no
  motors. The first time a script reads `HasRumble` or calls `Rumble`, the engine sets SDL's hint
  `SDL_JOYSTICK_HIDAPI_PS4_RUMBLE`, which switches such pads (open ones too) to extended reports. Not at engine
  start: the switch lasts until the pad is turned off and confuses DirectInput programs started after it, which a
  game without rumble should not cause. The environment variable of the same name, set to 0, keeps the simple mode.
- **A call never ends the game.** A strength is clamped to 0–1 (not a number: 0); a negative duration, both
  strengths 0, a joystick that is gone or has no motors: no vibration, and what was running stops. The last
  call wins: there is no mixing of two effects.
- **Time is real time** (milliseconds, as `AudioChannel.PositionMs`), not game loops.
- **What the script asked for is kept per joystick** (strengths, end time or none) beside the SDL handles, and
  the motors get it only while the game has the focus and no cutscene is being skipped:
  - focus lost (suspended or running in the background): the motors stop at once; focus back: what is still
    in progress goes on. While the game is suspended a timed rumble's clock stands still; while it runs in the
    background the clock runs.
  - a cutscene being skipped (`Play.FastForward`): `Rumble` with a duration counts as `StopRumble`; one without
    is kept and starts when the skip ends.
  - **the keep-alive:** a running request is sent again every 100 ms, each time for the time left (at most the
    65 535 ms that SDL keeps an effect; given duration 0, SDL would set no end and stop repeating the command
    that some pads need every 2 s), with the strengths a step of 2 in 255 off on every other command. Some pads
    (clones of the DualShock 4) rumble only for a moment after a command that changes the strength, and SDL
    passes on only a command whose strengths differ from the last. Measured by the user on such a pad through
    XInput alone, 2026-11-28: one call or the same call on every frame gives an impulse; a change every 16 to
    150 ms feels continuous, every 250 ms has gaps; a second pad was continuous in every case. The same
    strengths asked again by the script (a call on every loop) move the end and leave the keep-alive as it was.
- `PauseGame` changes nothing (the script stops its rumble). A successful restore and `RestartGame` stop every
  joystick's rumble. Nothing is saved: no save revision, no field row, nothing in `ExchangeContents`.
- Not in this task: the trigger motors (`SDL_JoystickRumbleTriggers`: Xbox One and Series pads only), a read-back
  of the state, a configuration key to turn it off, phone vibration.

*Done when:* the three functions are registered and declared under `SCRIPT_API_v400_34` (the level added to the
engine's enum, the name list, the editor's enum and their tests); a test without a device drives the kept
request through start, expiry, the keep-alive (which renews a request longer than SDL keeps one), a refusal, focus loss and return in both modes, and a skipped cutscene,
and reads the commands that would go to SDL; `prepush.py --auto --quick` passes. The vibration itself is tried
by the user on a controller: nothing here can feel one.

**Status (2026-11-28): done and committed, not pushed.** The comparison with Godot and Unity, the script API, the
review and the work with the user on the pads are Fable 5.2's (the first proposal Opus 5.5's); the first
implementation an Opus 5.5 subagent's from a brief.

- **Built:** `RumbleRequest` (`Engine/game/input/joystick.h`), one per joystick beside its SDL handles: what the
  script asked for, and a function that tells from the time, the focus and a skipped cutscene which command the
  motors need; `SDL_JoystickRumble` is one call under it. `UpdateJoystickRumble` runs at the end of
  `update_polled_stuff` (every loop that runs frames calls it) and inside the focus callbacks; a successful restore
  and a restart stop every joystick. The script API level `v400_34` in the engine's enum, the name list the compiler
  reads, the editor's enum and `agsdefns.sh`. 20 tests drive the request without a device.
- **What the user's pads showed** (a DualShock 4 and a clone of the DualShock 4 v2, both on Bluetooth through
  DS4Windows' virtual Xbox 360 pad; test programs in `.compare/rumbletest`, XInput alone and SDL 2.30.11):
  - The clone rumbles only for a moment after a command that changes the strength: one `XInputSetState` held for
    2 s, or the same call on every frame, gives an impulse; a strength that changes every 16 to 150 ms feels
    continuous, every 250 ms has gaps; a change of 2 in 255 is enough and is not felt. The other pad was continuous
    in every case. Hence the keep-alive, which replaced a renewal every 60 s (it renews a long request on the way).
  - SDL passes a command on to the device only if its strengths differ from the last one's: a script that asks again
    with the same strengths reached nothing on a pad that had stopped by itself.
  - SDL's raw input driver on Windows refuses a rumble until it has matched the pad to its XInput slot, which takes
    a button press; the engine took the refusal for a start. It now asks again and logs the first refusal.
  - `SDL_GameControllerRumble` is `SDL_JoystickRumble` on the same device. SDL repeats a running command every 2 s
    by itself (`SDL_RUMBLE_RESEND_MS`), which covers pads that end a rumble after some seconds.
  - On Bluetooth, SDL's own driver for the DualShock 4 reports no motors and refuses the command until the hint
    `SDL_JOYSTICK_HIDAPI_PS4_RUMBLE` switches the pad to extended reports. The user tried the hint as an
    environment variable, then set by the engine while the pad was open: both rumble.
- **Decided on the way:** a negative duration stops instead of counting as "until stopped" (a script that computes
  the time left would otherwise vibrate for ever); a timed rumble that a cutscene skip catches running is dropped;
  the level's name is "4.0.0.34 Draconian" in the editor and "4.0.0.34-drac" in the engine's log.
- **Verified:** `prepush.py --auto --quick` (`format`, `helpers`, `layers`, `buildlists`, `tidy`, `build` with its
  tests, `headers`, `emscripten`, `msbuild`); a script compiled with `agscc` at `v400_34` and refused at `v400_33`;
  the user's game with the MSBuild Release engine (the keep-alive through DS4Windows' virtual pad, the hint
  with the pad addressed directly on Bluetooth).
- **Not verified:** `libcxx` and `linux` (left for the run before a push); the branch for an SDL older than 2.0.18
  (the Debian build), never compiled; macOS, Linux and Android with a pad; a DualSense; the auto-test game.
- **Left open** (OPEN.md): `remove_joystick` never closes the SDL device; what no test covers.

### 5.9 step 4: the drift check of `agsdefns.sh`

*Definition:* PLAN.md 5.9 step 4: the imports the compiler reads from `agsdefns.sh` against the names the engine
registers (`Engine/test/data/script_exports.txt`): every import registered, a `readonly` attribute without a
setter, a registered name that no import declares listed with its reason.

**Status (2026-12-01): done**, `6244253e2` (not pushed; built while the user was away). The design and the
review are Fable 5.2's, the test a Sonnet 5.5 subagent's from a brief (`.compare/briefs/brief-n1-59s4-drift.md`).

- **Built:** `Compiler/test/script_api_header_test.cpp`, 13 tests `ScriptApiHeader.*` in `compiler_test` (and
  `Compiler.Lib.Test`); the three files' paths reach it as compile definitions. The header is compiled in 62
  configurations: the 23 script API levels each with its own compatibility level and the highest with the lowest,
  each with the switches (`STRICT`, `STRICT_STRINGS`, `STRICT_AUDIO`, `NEW_DIALOGOPTS_API`, `NEW_KEYINPUT_API`) all
  defined and all undefined, and seven made-up ones that reach the `#else` and `#ifndef` branches which only the
  levels that do not compile would reach. The import names are the compiler's own: a compile option,
  `SCOPT_KEEPUNUSEDIMPORTS` (off by default; `Common/script/cc_common.h`, one test in `cs_parser.cpp`), keeps the
  names that `Parse_BlankOutUnusedImports` empties. The checks are functions over sets of names, each with a test on
  made-up names; `TestedMacrosAreTheOnesTheConfigurationsSet` fails when the header tests a macro no configuration
  sets (246 conditionals test 24 macros; each of the 255 sides that hold code is compiled in some configuration).
- **Numbers:** 1,600 import names in the union, 1,648 registered names, 347 `readonly` attributes; the whole of
  `compiler_test` 612 tests (599 before), `ScriptApiHeader.*` 1.0 s in one process, 6.5 s under `ctest`.
- **The list, `Engine/test/data/script_api_drift.txt`** (exact: a name that stops failing must be taken out; every
  name under a reason with its evidence): 15 levels at which the header does not compile, 12 names declared and
  not registered, 1 `readonly` attribute with a setter, 61 names registered and not declared (old forms that the
  4.0.0.30 release exports and a later header dropped, names registered without `^N`, the compiler's own
  `__Builtin_DynamicArray` imports).
- **Found, not fixed** (each a script API change, OPEN.md): the header does not compile at the levels v321 to
  v399 (`agscc -A v321 -C v321` confirms it; a type used below the level that declares it); `Dialog`'s four
  property functions are declared after the struct's closing brace (also upstream); `Game.UseNativeCoordinates` is
  declared and not registered (also upstream); `Overlay.CreateGraphical` with three arguments below v360;
  `Object::set_LightLevel` registered for a `readonly` attribute.
- `Script/prepush.py` needed no row: a change of `agsdefns.sh`, of `script_exports.txt` or of the list selects
  `build` (whose `ctest` runs `compiler_test`) and `msbuild` under `--auto`.

### 5.8 step 2: the game file's writers into Common, views and audio

*Definition:* PLAN.md 5.8 step 2: the game file's missing writers into Common beside their readers, as methods on
the records; `Tools/data/data_file_writer.cpp` becomes the conversion from the project structs to a `GameDef`.

**The user's decision (2026-12-01): the step ends here.** The header, the GUIs and the extension blocks stay written by hand in the tools; a `GameDef` that is data only, which would let the tools link it and give the whole file one writer, is noted as PLAN.md L.5.

**Status (2026-12-01): done for views, audio clip types and audio clips**, `254ee4a1c` (not pushed). An Opus 5.5 subagent from a brief (`.compare/briefs/brief-n1-58s2-writers.md`), reviewed by Fable 5.2.

- **Built:** `ViewFrameDef`, `ViewLoopDef`, `ViewDef`, `AudioClipTypeDef` and `AudioClipDef::WriteToFile`, each
  `const` and directly after its reader, in its order and with its comments on padding and reserved slots;
  `MouseCursorDef::WriteToFile` is `const`. In the tools `WriteView`, `WriteAudioType` and `WriteAudioClip` are
  gone: `MakeViewDef`, `MakeAudioClipTypeDef` and `MakeAudioClipDef` return the record, `CompiledData::Views`
  holds one `ViewDef` per view ID (an empty one where no view has the ID), and the frame event names
  (`v400_viewevents`) are written from the same records. `data_file_writer.cpp` 1,593 lines before, 1,590 after.
  `view_def.cpp`, `audio_clip_def.cpp` and `audio_clip_type_def.cpp` moved from `tools_test`'s own list into
  `libtools` and into the two MSBuild projects that compile the writer (`agf2dta`, `crmbuild`). No file added.
- **Proof:** every `game28.dta` that `agf2dta` writes is byte for byte what the tool built before the first edit
  wrote, for eight projects: the tools' test `Game.agf`, the auto-test game, a private AGS 4 game, a private 8-bit
  game and four edge-case copies (short palette, 8-bit sprites in a hi-color game, no script module).
- **Tests:** seven `GameCompatRecord.*` from the field rows (every field altered, written, read back, compared
  with `DiffFields`; each names the fields the file part lacks), for the three records that already had a
  writer too; `GameCompat.RecordsAreWrittenAsTheyWereRead` walks the main data of the two released game files in
  `Common/test/data/compat` in `ReadGameData`'s order and expects each record's writer to give the bytes between
  the stream positions around its reader (inventory items, cursors, views, audio types; the characters by
  read-write-read-write, since those files hold the legacy inventory array). A reserved slot written as 1 made it
  fail on every view and audio type. The round-trip tests of `tools_test` keep their assertions.
- **Where it stopped:** the header's writer is `GameDef::ReadFromFile`'s twin, and the tools do not link a
  `GameDef`: `libtools` has no `game_def.cpp`, and `GameDef` holds the GUI classes by value. A probe (reverted)
  with `game_def.cpp` in `libtools` linked with MSVC Release but for `GetMainGameFileErrorText`; the GUI classes'
  virtual functions would bring `Common/gui`, fonts and bitmaps into every tool where the optimiser does not drop
  them (Debug and GCC not built). The comment above `WriteGui` in `data_file_writer.cpp` records the same wall.
- **Found:** since F.1 the parity run against the `pre-6.7d` reference editor cannot pass for a project at the
  script API level "Highest" (`OPT_BASESCRIPTAPI` 4000034 against 4000033: the only difference of the auto-test
  game and of the private 8-bit game, in all ten variants) nor build a project that calls `Joystick.Rumble`; the
  tool built before the first edit gives the same result for all 20 variants (OPEN.md).

*PLAN.md's text of this task, moved here when the docs were trimmed (2026-12-06):*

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

### 5.10 step 1: the inventory, the pins and the interaction dispatch

*Definition:* PLAN.md 5.10: one implementation each of the logic that the entity types repeat; each part starts
with tests that pin today's behaviour per type, and each difference removed is a behaviour commit the user
decides.

**Status (2026-12-01): the behaviour pinned and the interaction dispatch shared**, `3de35a7b2` (the tests) and `2107a6644` (the
dispatch), not pushed; the other parts waited for the user's decisions (step 2). Two Opus 5.5 subagents: a read-only inventory (`.compare/n1/510-inventory.md`, 540 lines, every statement
with `file:line`), then the tests and the code in a worktree, from briefs
(`.compare/briefs/brief-n1-510-inventory.md`, `brief-n1-510-pins.md`); design and review Fable 5.2's.

- **The inventory:** per operation a table of behaviour points by type, 23 numbered differences, the shared form
  with the lines it would replace, and what a test needs. Where RUNTIME-SPLIT.md 7 was wrong it is corrected: "not
  moving" is 0 for both types; the object's blocking rectangle is centred too and one row shorter; there is no
  `Character_SetBaseline`; `RunRegionInteraction` is no cursor dispatch; the setters' range checks are not all
  the same.
- **The pins, 74 tests** (`engine_full_test` 362 before, 436 after): `GameInteractions.*` (what a cursor mode runs
  on a character, an object, a hotspot and an inventory item, in the check-only mode and in real runs, in what
  order, `unhandled_event` with its arguments, a handler that changes the room), `GameAnimations.*`,
  `ObjectAnimation.*`, `OverlayAnimation.*` (start, wait, step, the ends of `Once`, `OnceAndReset` and `Repeat`,
  a one-frame loop's events), the tint, light, scale and flip rules per type, both blocking rectangles row by
  row, path moves forward and backward, degenerate paths, a second move, the end of a move. Fixtures in
  `Engine/test/test_game.h`: `RecordingScripts` (a global and a room script assembled by hand, whose exported
  functions record their name through an import; `save_fuzz` links the file without the compiler),
  `MakeAnimationView`, `MoveListsInUse`. `move_object` is declared in `object.h`; no other engine code changed
  for the pins.
- **The dispatch:** `RememberUsedInventory`, `RunModeInteraction` and `IsInteractionAvailableFor`
  (`Engine/game/event.cpp`, beside `AssertCursorValidForEvent`); the four callers keep their entity check, their
  `ObjectEvent` and, for the hotspot, the walk between the two calls: 116 lines before, 17 and 61 shared after. No
  expectation of the pins was edited for it.
- **Written and reverted:** the tint family of characters and objects as one implementation was longer than the
  copies (+95, −77 code lines: a getter is one line already, storing a tint needs a struct for its arguments);
  kept for reading as `refs/wip/n1/510-3-tint-reverted`.
- **The inventory against the code, found by the tests:** `Button.GraphicFlip` keeps the two low bits of any
  number (7 and -1 read back as both, 4 as none); a script cannot pass an empty path (`ResolveArrayOfPoints`
  refuses an empty array), the case that exists is a null one.
- **Found, not fixed** (OPEN.md): the defects of the inventory's list and two the tests met
  (`CharacterState::FullStepX` starts at 0 where "none" is `INVALID_X`; `move_character_impl` reads an empty path's
  ends before it tests for one).

**The three steps together (2026-12-01):**

- **Verified** on the three steps in one tree (2026-12-01): `prepush.py --auto --quick`, then the stages it leaves
  out (`--auto --skip` of the ones that had passed): `format`, `helpers`, `layers`, `buildlists`, `tidy`, `build`
  (`ctest` 1,598), `headers`, `libcxx` (349 headers), `emscripten`, `linux` (GCC in WSL, `ctest` 1,595), `msbuild`
  (5 solutions: `Compiler.Lib.Test` 612, `Common.Lib.Test` 226, `Engine.App.Test` 52, `Engine.Full.Test` 436,
  `Tools.Test` 268; the Editor's NUnit tests).
- **The first run failed on the commit before these steps** (`ed63b74cf`, the spelling "color"): two files left
  unformatted (`Common/game/main_game_file.cpp`, `Engine/game/render/drawing_surface.cpp`) and seven `tidy`
  findings on lines it touched (the parameter `fontNumber` of four `RenderText` declarations and definitions,
  renamed on those lines only, with the line of `Engine/test/data/plugin_api.txt`; the local
  `usingLinearFiltering` of the two Direct3D drivers; an unused `color` parameter in two functions of
  `AGSSpriteFont`). Fixed in two commits of their own, `cf33a1590` (`[format]`) and `b90939477` (`[rename]`), and in the steps'
  commits the steps' own eight findings (`emplace_back` in two test
  files, `NOLINTNEXTLINE(bugprone-exception-escape)` on three structs of the new compiler test).
- **Not verified:** the parity with the `pre-6.7d` reference editor (it cannot pass since F.1, above; the proof of
  5.8 step 2 is the unchanged bytes of eight projects); the auto-test game and the corpus run (no engine code but
  the interaction dispatch changed, which the ten `GameInteractions` tests cover; no game was run); `sanitizers`,
  `fuzz`; macOS, iOS, Android, FreeBSD and the Debian 10 builder's GCC 8, which only CI compiles.

### 5.10 step 2: the user's decisions, the animation tick and the blocking rectangle

*Definition:* PLAN.md 5.10: each difference between the entity types that is removed is a behaviour commit the
user decides; then one implementation of what the types do alike.

**Status (2026-12-01): done**, five commits, not pushed: `8a106913d` (D15, D7, D19, D9), `56e8f4a54` (D12, D14), `94704f6e6` (D6, D1,
D2 and the shared tick), `b127b2051` (D20, D21 and the shared rectangle), `fd0a27634` (D13); thirteen snapshots, one per step,
each built and tested, were grouped into them. The user decided D1, D2, D6,
D7, D9, D12 to D15, D19, D20 and D21 on the table of step 1 (PLAN.md 5.10 has the outcome); an Opus 5.5 subagent
made the changes from a brief (`.compare/briefs/brief-n1-510-decisions.md`, with D1, D13, D20 and D21 sent to it
as they were decided), Fable 5.2 reviewed.

- **Eleven behaviour changes**, each with the pin of step 1 turned to the new rule (renamed where its name said
  the old one) and a case added where the rule has an edge: `Object.SetLightLevel` clamps (D15);
  `Object.AudioSpeed` clamps below 0 (D7); `Button.GraphicFlip` goes through `ValidateFlip` (D19); the animation
  wait is an `int` on objects and buttons (D9: the save schema did not change, a row's integer is stored the
  same whatever its width); a backward path move of an object starts on the path's last point (D12); a move of
  an object that starts releases the one in progress, `RoomObject::OnStopMoving` (D14: its list is removed, its
  script `MotionPath` reads `Valid` false; a path made with `MotionPath.Create` is untouched; a list has one user,
  read in `move_object`, `move_character_impl`, `MotionPath_Create` and the two `...GetMotionPath`); a disabled
  character's and a character without a view's `Animate` warns and changes nothing (D6: the view is tested after
  the idle view is unlocked, which can give the normal view back); a button and an animated overlay show the
  frame where their animation stopped (D1); an object, a button and an overlay run a frame's sound and event only
  when the step changed the frame number, the character's condition (D2: it compares the number only, so a step
  into the next loop on the same number runs nothing; pinned for all four); an object's blocking rectangle has
  the character's rows, and its sprite's width before the object is first scaled (D20, D21: `get_width()`, also
  for the centre, so such an object's rectangle is under its sprite and no longer centred on X); a move request
  of an object that goes nowhere stops its move in progress (D13: a null or unresolvable array, a path of fewer
  than two points or of two equal ones, a destination where it stands; no route found is as before).
- **Two shared implementations**, no expectation changed for either: `StepViewAnim` and `ViewAnimStep`
  (`object.cpp`, beside `CycleViewAnim`) for the ticks of the object, the button and the overlay (41 code lines
  before, 37 after; the button's next wait is now set before its frame event runs, as the object's was); the
  character keeps its tick (its speech and lip-sync branches sit between the wait and the step, its wait takes
  the idle delay and is set at the end too). `BlockingRectAt` (`walkable_area.cpp`) for both rectangles (+17, -54
  code lines); `Character::get_blocking_top` and `get_blocking_bottom` are gone.
- **Numbers:** `engine_full_test` 437 tests before, 446 after; `script_exports.txt` and `save_schema.txt`
  unchanged.
- **Verified:** `prepush.py --auto --quick` (`format`, `helpers`, `layers`, `buildlists`, `tidy`, `build` with
  `ctest` 1,607, `headers`, `emscripten`, `msbuild`). **Not verified** at this step: `libcxx` and `linux` (run with
  the commits, below); no game was run (the auto-test game ran with step 3), so that a button, an overlay or an object in a real game shows and sounds as
  the tests say is not seen or heard; the auto-test game, which may hold a test of one of the eleven old
  behaviours.
- **For D17** (the user: "all scales in float, at least internally"): a read-only inventory of the zoom of
  characters and objects (`.compare/n1/zoom-float-inventory.md`, an Opus 5.5 subagent): where it is computed (the
  area formula truncates twice), its 26 consumers, the script and plugin side, the save rows, and two
  representations with their measured effect on whole percents (a float percent: none; a float factor: 769 of
  819,200 size and zoom pairs lose a pixel unless each consumer rounds back to a percent). Waiting for the user:
  the unit, and whether the area scaling becomes exact (OPEN.md).
- **Found, not fixed** (OPEN.md): `Object.DestinationX/Y` and `Character.DestinationX/Y` give a backward path
  move's start; a `MotionPath.Create` path never frees its list; `ABut_CheckViewFrame` keeps a reference across a
  frame event; `Character.IsCollidingWithObject` differs between the software and the hardware renderers.

*PLAN.md's text of this task, moved here when the docs were trimmed (2026-12-06):*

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

### 5.10 step 3: the scale of characters and room objects as a float factor

*Definition:* PLAN.md 5.10 D17, as the user decided it on 2026-12-01: "all scales in float, at least internally",
"1.0 is 100%"; the range of a manual scale is planned with a later step, and so is everything that would use a
fraction (positions as floats, a rounding switch per entity: F.2).

**Status (2026-12-01): done**, `d936d3830` (the `[rename]`) and `ad3b1560c`, not pushed. An Opus 5.5 subagent's inventory
(`.compare/n1/zoom-float-inventory.md`) and, from a brief (`.compare/briefs/brief-n1-scale-float.md`), the change;
design and review Fable 5.2's.

- **The inventory:** the zoom is computed every loop by `update_object_scale`; the area formula truncates twice
  (the position to 101 steps of the area's height, then the percent); 26 consumers, of which only the three
  hardware renderers draw at the exact `zoom/100`, the others go through the truncated `Width`/`Height`. Measured
  for whole percents: through a float percent 0 of 4,096,000 (size, zoom) pairs differ from today; through a
  float factor multiplied directly 769 of 819,200 lose a pixel (a 100 px sprite at 117% is 116 with `1.17f`).
  Hence the design: the factor is stored, and each consumer goes back to the whole percent.
- **A `[rename]` first:** `GraphicState::Zoom` to `Scale`, `CharacterState::OffsetZoom` to `OffsetScale`
  (`Script/rename_fields.py`: 37 and 6 references; `compare_objects.py`: "681 object(s) identical, 0 differ in
  bytes but not in code, 3 differ" (three test files, whose macros print the names), "RESULT: mechanical change:
  no code generation differences").
- **Then the type and the unit:** `float Scale = 1.f`, `float OffsetScale = 1.f`; `ScalePercent` (the nearest
  whole percent, `std::lround`) and `ScaleFromPercent` in `entity_state.h`; the scaled sprite size, the draw
  offsets, `GetEffectiveY`, the software cache key and the hardware ratio (`SetScaleRatio(percent, 100)`),
  `wantMoveNow`, the frame sound's volume and the debug print keep their integer arithmetic on
  `ScalePercent(...)`; the two `update_..._scale` functions convert where the field is written; the area side
  (`get_area_scaling`, `GetScalingAt`, `SetAreaScaling`, the plugin's `GetAreaScaling`) stays an `int` percent.
  `Character.Scaling` is a function again (`Character_GetScaling`: a plugin calls it as returning `int`, and a
  row bound from the member would return the float); `script_exports.txt` unchanged.
- **The save:** revision 5 (`kSaveRev_ScaleFactor`), the row `Scale: Float` in three tables of
  `save_schema.txt`; revision 4 is refused (`kSaveRev_LowestSupported` is 5: the user needs no save of it read).
- **Tests:** `EntityScale.EveryWholePercentComesBack` (-32768 to 32767), `SpriteScaledByAWholePercentHasTheIntegerSize`
  (1 to 1000 percent by 4,096 sprite sizes against the integer formula), `EffectiveYScalesZByTheWholePercent`; the
  5.10 pins of manual scaling pass with their expectations unchanged; `engine_full_test` 446 tests before, 449
  after.
- **One value differs:** an area scaling above 32767 percent, which only a room file can hold, wrapped in the
  `int16` field and is kept as it is now (OPEN.md).
- **Verified:** `prepush.py --auto --quick` (`format`, `helpers`, `layers`, `buildlists`, `tidy`, `build` with
  `ctest` 1,610, `headers`, `emscripten`, `msbuild`; the first run stopped at one `tidy` finding, a local
  constant's name in a new test); the auto-test game built with these tools and run with this engine on Software,
  Direct3D 9, Direct3D 11 and OpenGL: 2,414 of 2,414 on each (it also runs the eleven behaviour changes of step
  2 in a game); `prepush.py --only fuzz --fuzz-seconds 600`: no finding (3,042 inputs in the corpus).
- **Not verified** at this step: `libcxx` and `linux` (run with the commits, below); the corpus run of a private
  game;
  performance (one `std::lround` per entity per update and per draw, outside the hot paths of AGENTS.md, not
  measured); macOS, iOS, Android, FreeBSD and the Debian 10 builder's GCC 8, which only CI compiles.

### The commits of 2026-12-01: the series and what was verified under it

**Status (2026-12-01): committed, not pushed**: thirteen code commits, `cf33a1590` to `ad3b1560c`, and one of documents.

- **The branch had moved.** Between the last snapshot and the commits the branch gained the twelve upstream
  picks of 2026-12-01 (`59f456964` to `9da7fc5e0`) under the uncommitted work. Six files are both's
  (`Common/script/cc_common.h`, `Engine/game/render/draw.cpp`, `Engine/game/world/character.cpp`, `hotspot.cpp`,
  the two Direct3D drivers); the working tree held their three-way merge without a conflict (each compared
  with `git merge-file`'s result). Nothing verified at the steps had the picks under it, so the checks below were
  run again on the merged tree before the commits.
- **Cut from the snapshots** (`.compare/n1/cut_commits.py`): each commit is made on the snapshots' base
  `ed63b74cf` and then merged onto the tip (`git merge-tree --merge-base`, a cherry-pick without a working
  tree). Every merge was clean, each commit has the same list of files on both bases, and the last tree is the
  working tree but for the documents. **The commits in between were not built on the new base**: the
  snapshots were, on the old one.
- **The series:** `cf33a1590` `[format]` and `b90939477` `[rename]`, what `prepush.py` found in `ed63b74cf` (together
  against their parent, `compare_objects.py`: "683 object(s) identical, 0 differ in bytes but not in code, 0
  differ, 0 added, 0 removed", "RESULT: mechanical change: no code generation differences"); `6244253e2` the drift check
  (5.9 step 4); `254ee4a1c` the writers (5.8 step 2); `3de35a7b2` the pins and `2107a6644` the dispatch (5.10 step 1); `8a106913d`, `56e8f4a54`, `94704f6e6`, `b127b2051`
  and `fd0a27634` the user's decisions with the two shared implementations (5.10 step 2); `d936d3830` the `[rename]` and `ad3b1560c` the
  float scale (5.10 step 3).
- **Verified on the merged tree, before the commits:** `prepush.py --auto --quick` (`format`, `helpers`, `layers`,
  `buildlists`, `tidy`, `build` with `ctest` 1,611, `headers`, `emscripten`, `msbuild`), then the stages it leaves
  out (`libcxx`, 349 headers; `linux`, GCC in WSL, `ctest` 1,608; `msbuild`, 5 solutions and the Editor's NUnit
  tests); the auto-test game built with these tools and run with this engine on Software, Direct3D 9, Direct3D
  11 and OpenGL: 2,414 of 2,414 on each.
- **Not verified:** the commits one by one (above); the save fuzz target on the merged tree (600 s without a
  finding at step 3, before the picks, which add one derived value after a restore); the corpus run of a private
  game; the parity with the `pre-6.7d` reference editor (OPEN.md "To fix"); macOS, iOS, Android, FreeBSD and the
  Debian 10 builder's GCC 8, which only CI compiles.
- The snapshots `refs/wip/n1/*` are deleted, but `510-3-tint-reverted` (the tint attempt, kept for reading).

### The script API level floor: the five defects of 5.9 step 4, decided

*2026-12-01, not committed.* The user's answers to the five defects that the drift check found (OPEN.md "For the
user to decide" held them): "no header below v399", the `Dialog` property functions fixed,
`Game.UseNativeCoordinates` removed, the other unregistered imports removed, `Object.LightLevel` kept readonly.

- **A project is built at the level v399 or higher.** `agsdefns.sh` has no conditional on a lower level: every
  `SCRIPT_API_v321` to `v363` gate is resolved as defined, every `SCRIPT_COMPAT_` of those levels as undefined
  (4,129 lines to 3,773; `.compare/helpers/floor399/resolve_gates.py`). The proof of that step: the old and the
  new header, preprocessed by a second small evaluator, give the same lines in each of the 5,760 configurations
  left (9 levels by the compatibility levels at or below each by 7 switches). The level v399 did not compile
  either: `enum ColorFormat` lost its v400 gate and the `walkarea` and `walkbehind` arrays got one.
- **The compiler's macros are as before** for a script that tests one: `agscc` defines `SCRIPT_API_` of every
  level up to the project's, the lower ones included, and `SCRIPT_COMPAT_` from the compatibility level up. Only
  what `-A` and `-C` take changed: a level below v399 is refused with its own message, and so is a `Game.agf` that
  names one by `agsbuild`, before any task (`kLowestProjectScriptAPI` and `ScriptAPIFromSourceName` in
  `data_helpers.h`, which the data file writer's own lookup became). Run by hand: `agscc -A v350` and `agsbuild`
  on a copy of the tools' sample project with `ScriptCompatLevel` v350.
- **The Editor:** `ScriptAPIVersion` has no member below `v399`; a project that names one is read as `v399` by 14
  `DeserializeConvertValue` attributes, without a message (OPEN.md). `Game.SetScriptAPIForOldProject` is deleted
  with its call: it chose a level for a project older than 3.4.1, which the Editor cannot open.
- **The engine is not changed.** It registers what a game compiled at a lower level imports (C1, C3): the 30
  names that only the removed branches declared are in `script_api_drift.txt` under that reason (all in the
  4.0.0.30 exports). For a project whose compatibility level was v363 or lower the header no longer declares
  `SetGameSpeed`, `GetGameSpeed`, `PauseGame`, `UnPauseGame`, `IsGamePaused`, `UpdateInventory`,
  `Button.TextPaddingHorizontal` and `TextPaddingVertical`, `Object.AnimationVolume`, `Character.AnimationVolume`
  and `Character.IgnoreLighting`; the rest are older argument forms that an API level below v363 selected.
- **The other four:** `Dialog.GetProperty`, `GetTextProperty`, `SetProperty` and `SetTextProperty` are declared
  inside `struct Dialog` (they were global functions that linked to nothing); `Game.UseNativeCoordinates` is taken
  out of the header; `Overlay.CreateGraphical(x, y, slot)` went with the branch for the levels below v360, and no
  other import of the header is unregistered (the six entity arrays that stay in the list are registered when a
  game starts, not by `setup_script_exports`). `Object.LightLevel` stays readonly: `Character` and `Overlay`
  declare theirs readonly beside a `SetLightLevel` method, as `Object` does, and only `Region`, which has no such
  method, has a writable one; `Object::set_LightLevel` stays registered (4.0.0.30 exports) and listed.
- **The drift list** went from 89 names to 94: 15 levels that did not compile, 6 unregistered imports and the 4
  `Dialog` names out, the 30 names above in. `ScriptApiHeader.*` compiles the header in 24 configurations (the 9
  levels, the highest with the lowest compatibility level, two without the compiler's extensions, each with the
  switches on and off); the synthetic ones that left one old level's macro undefined are gone with the branches
  they reached.
- **Not done:** the autocompletion of a user's script still shows a block under `#ifndef SCRIPT_API_v350` or
  `#ifdef SCRIPT_COMPAT_v350`, which is never compiled (`ScintillaWrapper.ShouldShowThis` skips a level name it
  does not know); upstream's markers in the header (`#ifdef SCRIPT_API_v400 fixme!!!`, the `#endif` comments that
  name another level) are as they were.

### 5.9 step 3 and 5.10: the user's last two decisions of phase 5

*2026-12-01.* The binding of script properties from the member stops at the character: `AudioClip`'s 6
convertible functions stay functions, and no template for the other forms (a handle resolved, an accessor
called, a context read) is written. 5.10 is closed as it stands: the tint family, the two move starts and the
animation's start keep their copies (one implementation was not shorter); "5.10 defect 3" moved to OPEN.md.
What is left of 5.9 is step 5 (`RoomDef`, `GameDef`).

### 5.5 step 1: Allegro's includes, text, paths and blender setup; the software renderer's profile

*Definition:* PLAN.md 5.5. The user (2026-12-01): as many agents as needed, functions into `BitmapHelper` and the
other existing homes, a new class only after asking (none was needed).

**Status (2026-12-01): step 1 and the profile done**, `5a4665dde` (paths), `75db0b6d5` (text), `2a534eed0`
(blenders), `6cb673097` (includes and start-up), not pushed. Designed, reviewed and verified by Fable 5.2; six subagents from briefs
(`.compare/briefs/brief-55-*.md`, reports `.compare/55/handoff-*.md`): `unicode` and `paths` Opus 5.5 `high`,
`blenders`, `system` and `profile` Opus 5.5 `medium`, `includes` Sonnet 5.5 `medium`. Three batches ran in
worktrees with build trees of their own (`.compare/helpers/55/build_wt55.py`: the third-party sources of the main
tree's `.tidy/dev`, one lock for all builds), their diffs applied to the main tree after review.

- **The inventory first** (`.compare/55/alleg_inv.py`): 44 first-party files included an Allegro header, and 74
  outside `Common/gfx`'s own four files, the tests and the plugins used its identifiers, most through
  `gfx/bitmap.h`, which includes `allegro.h`. The plan's count of includes understated the use. So the step took
  what is not about pixels off Allegro for good (text, paths, the file-name encoding) and put the setup calls
  behind functions of `Common/gfx`; what uses `RGB`, `BITMAP`, the global palette, the color makers, `PACKFILE`
  and the FLIC decoder through `gfx/bitmap.h` is as it was: 60 files (the decision on an own backend, PLAN.md).
- **Includes:** 44 files to 5. `Common/gfx/bitmapdata.h` (the types and constants), `allegrobitmap.h` (`BITMAP`),
  `blender.cpp` (`allegro.h` and the internal blender header: two lines); left for the user,
  `Editor/AGS.Native/agsnative.cpp` (`allegro.h` and `winalleg.h`: it draws to GDI with Allegro, 8 calls) and
  `Tools/data/minallegro_inline.c` (out-of-line copies of `color.inl` for the tools' partial build of the
  library under GCC). `allegro.h includes` of `refactor_metrics.py`, which counts lines: 42 to 6.
- **Text** (`unicode`): the 55 calls of `unicode.h` in 7 files are calls of `Utf8`. `Utf8::GetChar` validates and
  gives U+FFFD where Allegro's decoder takes the bits as they come, and a script sees the difference (C3), so
  `utf8.h` got a group that reads as Allegro did: `ReadCharLenient`, `PeekCharLenient`, `LeadByteLength`,
  `CharCountLenient`, `SkipCharsLenient`, `CompareLenient`, `FindLenient`, `MapCharsInPlaceLenient`, and
  `IsSpace` and `ToUpper` (its table in `string_utils.cpp`); `usetc` and `ucwidth` are the existing `SetChar` and
  `Validate`. Proof, a temporary test beside Allegro's functions, 0 differences: decoding over every sequence
  of 1 to 3 bytes (16,843,008) and 272,435,456 longer ones, encoding and width over every `int32`, the case
  mappings and the white-space test over every code point, the ten string functions over 200,000 random texts
  with broken, overlong and surrogate forms. Kept tests: `script_text_test.cpp` (new: 17 of the script's string
  functions, 2 of the parser), 6 of the font text code, 10 of the new functions, the `%c` cases of
  `scsprintf_test.cpp`; all were seen passing on the code before the change.
- **Paths** (`paths`): `Path::MakeAbsolutePath` and `IsSameOrSubDir` without `canonicalize_filename` and
  `make_relative_filename` (a file-local `MakeCanonicalPath`); 8 pins, passing before and after on Windows and,
  run by the supervisor in WSL against the old and the new code, on Linux (8 of 8 each). Differences, all
  meant: a path longer than 1,024 bytes is not cut; `$HOME` and a user's directory are read as UTF-8, not
  Latin-1; a program that never set the file-name encoding reads the current directory as UTF-16.
- **Blender setup and the software driver** (`blenders`): six functions in `gfx/blender.h`
  (`SetOpacityBlender`, `SetTintBlender`, `SetColorizeBlender`, `SetColorizeDimBlender`,
  `SetGammaBrightenBlender`, `SetGammaDarkenBlender`), each the old call moved; 18 blender functions that only
  the engine's setup calls had named are no longer declared in the header; the driver's raw `BITMAP` over the
  screen texture is a `Bitmap` re-pointed by the new `Bitmap::RewrapPixels`; the color conversion flags around a
  copy are `BitmapHelper::CreateConvertedCopy`.
- **Start-up** (`system`): `set_uformat`, `set_filename_encoding` and the `allegro_errno` lines are gone (UTF-8
  is the library's initial format, and nothing first-party reaches a function that reads either setting: the
  list is in the batch's report); `BitmapHelper::StartBitmapLibrary`, `ShutdownBitmapLibrary`,
  `SetArgbPixelFormats` (seven copies of one `set_rgb_shifts` call and the engine's twelve assignments) and
  `SetColorConversionWithoutPaletteOrAlphaLoss`.
- **A cost found and removed** (`.compare/55/cmp_exe_funcs.py`, two builds with whole-program optimization and
  debug information): with the pixel formats set through `set_rgb_shifts(...)`, a dozen pixel functions were 2
  to 6 instructions longer and `_blender_masked_add32` called `_blender_add24` instead of holding it. The
  engine had assigned the shifts as literals; green and alpha get the value they start with, MSVC then treats
  them as constants in every blender, and a store of a parameter's value ends that. `SetArgbPixelFormats`
  assigns constants, with a comment; after it the 49 blender, color and blended-sprite-loop functions of the
  executable are instruction for instruction those of the build before the task (14 differ in an address or
  in a jump target's name only). Red and blue are not constants in either build: Allegro's initial values
  have them the other way round (OPEN.md).
- **The profile** (`profile`; D9; `.compare/55/profile/`, a sampler in Python over dbghelp, checked on a program
  with a known split; a build with whole-program optimization; each profile taken twice). Shares of the main
  thread's samples outside the frame limiter's sleep, Software driver: the private AGS 4 game (53 rooms) 56 to
  58% in the blenders called per pixel, about 4% in Allegro's loops, 16 to 17% in the copy to the texture and
  the present, 7 to 8% in the script VM; the auto-test game 0.2 to 0.5% in the blenders, 10 to 16% present,
  23 to 28% script VM; the private 8-bit game no blender sample (its main thread sleeps 97% of the time). Every
  blended sample takes one path, `GfxUtil::DrawSpriteBlend`, `Bitmap::TransBlendBlt`,
  `_linear_draw_trans_sprite32`, a blender: `_blender_mask_alpha32` (reached from a `_blender_masked_*32`),
  `_argb2argb_blender`, `_blender_masked_add32`. No sample in `draw_lit_sprite`, the translucent primitives or
  `Bitmap::BlendPixel`. The bound of what a loop per span could save there: 60 to 61% of the busy samples of
  that game. Shares of samples, taken while other builds ran: no timing.
- **Verified:** `prepush.py --auto` (the first run stopped at `tidy` with 20 findings: 19 on the 18 lines where a
  batch had added `static` to the blender functions, one in a new test; the keyword taken off again, the code is
  the same either way): `format`, `helpers`, `layers`, `buildlists`, `tidy`, `build`, `headers`, `libcxx`,
  `emscripten`, `linux` (1,659 tests), `msbuild` (5 solutions, the Editor's NUnit); `ctest` in the batch tree
  1,663; the auto-test game on Software, Direct3D 9, Direct3D 11 and OpenGL, 2,414 of 2,414 each; the private
  AGS 4 game through its 53 rooms on Software, all pass; the private 8-bit game 8 of 9 (the ninth is a room
  numbered 0, which `--startr 0` does not select: the runner's limit, OPEN.md).
- **Not verified:** `acpland.cpp`, `acplios.cpp` and `jni_helper.cpp` (Android, iOS: an include and five lines
  taken out, read only), macOS; the same comparison of the pixel functions with GCC's link-time optimization
  (the engine's stores are the statements it had, plus one that assigns alpha its initial value); the text
  functions were not timed (an inline function in place of two or three calls through pointers per character);
  `sanitizers` and `fuzz` not run (no save code changed).
- **Found, not fixed** (OPEN.md): ten defects of the script's string functions and the parser, four quirks of
  the two `Path` functions, three of the mobile and web platform files.

*PLAN.md's text of this task, moved here when the docs were trimmed (2026-12-06):*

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

### 5.5 step 3: the blenders' divisions by table; the loop per span measured and not taken

*Definition:* PLAN.md 5.5 "With it" (D9). The user (2026-12-01): the machine is free, try whether the loop per
span is worth doing and measure.

**Status (2026-12-01): done**, not pushed. Fable 5.2, no subagent. The experiment ran in a worktree with a build
with whole-program optimization (`.compare/55/span/`); only the table change went into the main tree.

- **The loop per span is not where the time is.** The experiment gave `blender.h` a function that blends a row
  of 32-bit pixels with the blender inlined per blend mode, and `GfxUtil::DrawSpriteBlend` a switch to it,
  proven equal to `TransBlendBlt` over 12.6 million pixels. Per pixel of a 256×256 sprite (MSVC, best of 7) it
  saved about 1 ns: 1 to 5% for the modes that blend, Multiply and Exclusion slightly slower, and only the
  three Copy modes gained (1.8 to 3.8 times, from 1.4 ns). A blender that blends costs 6 to 34 ns per pixel,
  and what it spends them on is integer division by a value that is not a constant: one in the Alpha blender
  (`0x10000 / alpha`), six in `_blender_mask_alpha32`, which every other mode ends in (each color twice by the
  final alpha).
- **The change** (`Common/gfx/blender.cpp`): two tables built at compile time, `0x10000 / d` for a d of 1 to
  256, and a reciprocal `2^32 / d + 1` for a d of 1 to 255, with which `(n * reciprocal) >> 32` is `n / d` for
  every n below 0x10000 (checked for every n and d; the dividends here are at most 255 × 255). The results are
  those of the divisions for every input.
- **One difference in behaviour:** a source and a destination pixel that both have alpha 0, in a mode other
  than Alpha and the Copy modes, divided by zero; the result is transparent black now.
- **Tests** (`bitmapdata_test.cpp`, `Blender.*`): Add drawn through `SetBlender` and `TransBlendBlt` against
  its definition with the divisions written out, for every pair of alphas and every channel value (16.7
  million pixels; every seventh pair at the other opacity); the Alpha blender against its definition for
  every pair of alphas at nine opacities; the result for two pixels without alpha. The first two passed on
  the blenders as they were, with MSVC and GCC, before the change.
- **Per pixel** (the main tree before and after, whole-program optimization, a 256×256 sprite onto a 32-bit
  bitmap through `TransBlendBlt`, ns per source pixel, best of 7 takes of 100 draws, opaque sprite; a sprite
  with an alpha gradient reads the same, one with a quarter of its pixels masked out about a quarter less):

  | Mode | MSVC before | after | | GCC 13 before | after | |
  |---|---|---|---|---|---|---|
  | Alpha | 7.60 | 5.08 | 1.50× | 7.80 | 4.98 | 1.57× |
  | Add | 25.15 | 14.68 | 1.71× | 26.94 | 13.07 | 2.06× |
  | Darken | 27.56 | 17.34 | 1.59× | 28.40 | 17.00 | 1.67× |
  | Lighten | 27.52 | 17.28 | 1.59× | 28.29 | 16.75 | 1.69× |
  | Multiply | 25.01 | 14.33 | 1.75× | 25.40 | 15.75 | 1.61× |
  | Screen | 28.33 | 16.34 | 1.73× | 27.65 | 16.06 | 1.72× |
  | Burn | 26.64 | 18.22 | 1.46× | 25.07 | 13.58 | 1.85× |
  | Subtract | 27.36 | 16.81 | 1.63× | 26.53 | 15.33 | 1.73× |
  | Exclusion | 27.53 | 17.14 | 1.61× | 29.10 | 16.11 | 1.81× |
  | Dodge | 34.36 | 24.35 | 1.41× | 35.40 | 24.48 | 1.45× |
  | Copy, CopyRGB, CopyAlpha | 1.40 | 1.39 | 1.0× | 1.41 to 1.65 | 1.44 to 1.47 | 0.98 to 1.12× |

- **In a game** (the private AGS 4 game on the Software driver, windowed, nothing else running; CPU time of
  the process per second of game, summed over 27 rooms, two takes each, the experiment's executables): as it
  was 4,633 and 4,804 ms; with the tables 3,259 and 3,459 (28.8% less); with the tables and the loop per span
  3,278 and 3,516 (28.0% less). Two takes of one build differ by 4 to 7%, so the loop per span adds nothing
  that can be read; a room gains between 6 and 49%.
- **Verified:** `prepush.py --auto` (`format`, `helpers`, `layers`, `buildlists`, `tidy`, `build`, `headers`,
  `libcxx`, `emscripten`, `linux` (1,662 tests), `msbuild`); the auto-test game on Software, Direct3D 9,
  Direct3D 11 and OpenGL, 2,414 of 2,414 each. GCC refused the first form (`-Werror=shadow`: a lambda's
  parameter named as the function's, which MSVC accepts).
- **Not verified:** the private game's rooms were not compared picture by picture after the change (the
  equality is proven on the blenders' inputs instead); no game was timed with GCC; Clang's code was not
  timed.
- **Left** (OPEN.md): a short way for opaque source pixels, Dodge's own divisions.

### 5.5 step 4: the Editor's GDI drawing and the tools' inline glue; the push

*Definition:* PLAN.md 5.5 step 4. The user (2026-12-01): of the decisions left, the small part now; then the
push with a full CI run.

**Status (2026-12-02): done and pushed.** Designed, reviewed and verified by Fable 5.2; one subagent from a brief
(`.compare/briefs/brief-55-gdi.md`, report `.compare/55/handoff-gdi.md`), Opus 5.5 `medium`, in the main tree.

- **The tools' glue** (`[move]`): `Tools/data/minallegro_inline.c`, which gives the tools' partial build of the
  library the out-of-line copies of its inline color functions, lies in `libsrc/allegro/src/` unchanged;
  `Tools/CMakeLists.txt` names its place.
- **The Editor's drawing:** `agsnative.cpp` called four functions of the library's `win/gdi.c` (eight calls).
  They are behind `BitmapHelper::CreateGdiPalette`, `SelectPaletteIntoGdi`, `DrawToGdi` and `StretchToGdi`,
  Windows only, declared in `gfx/bitmap.h` with `void *` for the device context and the palette handle and
  defined in `gfx/allegrobitmap.cpp`, which includes `winalleg.h` after its last existing function. No new
  class, no new source file. Each function holds the call the Editor made.
- **What the brief had wrong:** the palette the Editor passes is its own global, not the library's current
  one, so the two palette functions take it; the library copies a palette's channels to GDI unscaled (no step
  from 6 to 8 bits); Common's `platform/windows/windows.h` leaves Windows' `RGB` macro defined, which the
  first MSBuild run met as 16 errors in a Common header, so `agsnative.cpp` undefines it as `winalleg.h` did.
- **Tests** (`bitmapdata_test.cpp`, Windows only, `BitmapHelper.*Gdi*`, four): a 32-bit bitmap drawn at an
  offset and stretched to twice its size into a memory device context, read back pixel by pixel with the
  pixels around it; a GDI palette's entries; the palette selected into a device context and made current.
- **Hot path** (`allegrobitmap.cpp`): `ags.exe` of two builds with whole-program optimization, MSVC, before
  and after (`.compare/55/gdi/cmp_sections.py`, `cmp_disasm.py`): `.pdata` byte for byte the same; 1,519,510
  instructions, of which 15,077 differ in the address of a datum and none in anything else.
- **`allegro.h includes`:** 6 to 4. Three files include the library's headers (`bitmapdata.h`,
  `allegrobitmap.h`, `blender.cpp`, which has two lines: the library's internal header refuses to come before
  `allegro.h`), and `allegrobitmap.cpp` its `winalleg.h` on Windows. The target of 3 counts lines and is one
  short; no first-party file outside `Common/gfx` includes the library.
- **Verified:** `prepush.py --auto` (the first run stopped at `tidy` on a constant's name in the new test;
  then all of `format`, `helpers`, `layers`, `buildlists`, `tidy`, `build`, `headers`, `libcxx`, `emscripten`,
  `linux` with 1,662 tests, `msbuild` with the Editor's NUnit tests); `compare_objects.py` on the `[move]`.
- **Not verified:** the Editor's previews (sprites, GUIs, fonts, rooms) were not looked at on a screen.
- **The push:** `ags4draconianr21` from `ee047c058`, 60 commits (everything since 5.9 step 2), and one full CI
  run (`ci.yml` with `full=true`); its result is read at the next session.
- **Found, not fixed** (OPEN.md): a palette handle cut to an `int`; the library's current palette changed by
  every preview; the `RGB` macro left by Common's Windows header.

### 5.17 steps 1 to 3a: the screenshot comparison, the filters as data, D3D11's gamma and shaders

Planned and started 2026-12-02 (the user: retire D3D9, filters as data, gamma as in the other renderers). Agents
from briefs (`.compare/briefs/brief-517-*.md`): step 1 Opus 5.5 `high`, steps 2 and 3a Sonnet 5.5 `medium`; the
laptop (`ssh ags-laptop`, i7-9750H, UHD 630 and GTX 1660 Ti) built step 3a and took the second baselines
(`.compare/laptop/build_on_laptop.sh`, `cmake_job.cmd`, `msbuild_job.sh`).

- **Measured before** (function bodies compared by name): D3D9, D3D11 and OpenGL share 74 member functions, about
  5,850 lines in the three copies; 21 identical (about 390 lines), 616 lines at least 0.85 alike in all three,
  1,585 at 0.70; D3D9 and D3D11 alone 1,264 lines at 0.85; `RenderTexture` (about 300 lines each) 0.40 to 0.55.
- **Step 1, the screenshot comparison** (`.compare/render-matrix/`, references in `.compare/render-refs/`, local
  only): a game made from the auto-test project at `draconian-auto-test-3` with 82 scenes (the 13 blend modes on
  sprites, objects and GUIs; tint and light on overlays and objects, ambient tint and light; flips, rotation about a
  pivot, scaling up and down with smooth scaling on and off, opacity, GUIs, text, shaders with a second texture,
  render to texture through camera shaders, fades, `TintScreen`, gamma, camera zoom and rotation, the read-back
  functions), each shot natively and at screen resolution, on Software, D3D9, D3D11 and OpenGL with both filters:
  164 shots per hardware configuration, 128 on Software. Two runs identical on the desktop (RTX 4060) and on the
  laptop (UHD 630); a full run takes 72 to 80 s. Not reachable by a screenshot: the screen mid-fade, the final
  stretch in native mode, `Screen.Shader` and the gamma (drawn on the presented frame). The laptop's OpenGL
  screen-resolution shots are black while the laptop is locked or its display is off (OpenGL read the front buffer).
  Against Software (desktop, largest channel difference): D3D11's nine shader blend modes 3 or less (Dodge 65), D3D9
  and OpenGL 185 to 248; Copy and CopyAlpha 255 on all three; object tint D3D11 95, D3D9 and OpenGL 2.
- **Step 2, the filters as data** (`1a613cae1`): 15 files, 749 lines, to `gfxfilter.h`/`.cpp`; 37 files, +113
  -1,088. Screenshots identical on both machines.
- **Step 3a** (`f43e5efdf`): D3D11's fake gamma, by the user's choice, a display adjustment in D3D11 and OpenGL (drawn
  on the screen frame only, not in render textures nor read-backs). Found on the way: D3D9's and OpenGL's redraw flag
  kept the gamma off after the first fade-out until something rendered to a texture; OpenGL's gamma drew with no program
  bound; OpenGL read a re-rendered frame from the stale front buffer. Checked by capturing the window (`PrintWindow`):
  (79,128,0) gives (39,64,0) at gamma 50 and (118,192,0) at 150 on D3D11 and OpenGL. Screenshots identical on both
  machines but for OpenGL's two layer read-backs at screen resolution, now equal to D3D11's.
- **Found by step 1** (the agent's report): `DrawingSurface.SetPixels` wrote past the bitmap below `y` and divided by
  zero for a width of 0 (`da93e48e5`, with a test; upstream has it); the software renderer crashes on a tinted or lit
  screen overlay without a transform and draws no room under a rotated camera; the crash handler ignores
  `--no-message-box`; the UI-layer read-back is black on the hardware renderers; OpenGL ignores the Linear filter
  at screen resolution (it takes the filter only in `SetupViewport`). OPEN.md, PLAN.md 5.17 step 3c.
- **Verified:** `prepush.py --auto` (tidy, build, headers, libcxx, emscripten, linux 1,668 tests, msbuild);
  `engine_full_test`. **Not verified:** the Xcode project (CI only); macOS, Android, iOS.

### 5.17 step 3b: D3D11 recovers after a removed device, and returns to exclusive fullscreen

2026-12-03, Opus 5.5 `high` (no agent: the user tested at the laptop while the code was written). The user first
installed Windows' optional feature Graphics Tools on the laptop for `dxcap -forcetdr` (it needs an elevated
console: neither DISM nor `dxcap` works from the SSH session, which has no full administrator token).

- **The fullscreen checks of #3115 first**, by hand on the laptop (UHD 630) with a hold mode of the render matrix
  game (`.compare/render-matrix/hold.py`, `hold_laptop.sh`: a file `hold.txt` beside the game keeps one scene of a
  rotated camera with a shader, a GUI with a shader, a moving sprite and a frame counter on screen; G gamma, S screen
  shader, R render resolution, Esc). Alt+Enter worked. **Alt+Tab in exclusive fullscreen did not:** DXGI leaves
  exclusive fullscreen when the window loses the focus and nothing returned to it, so the game came back as a
  borderless window; the window also stayed on the desktop (moved to the top left) while alt-tabbed, and after a
  return Alt+Enter gave a window without its border (DXGI restores the style the window had when it last entered
  fullscreen, borderless after a return, while SDL believes it has its border). Fixed in the driver:
  `CheckDeviceState` puts the swap chain back into exclusive fullscreen when the window has the focus and
  `GetFullscreenState` says it left; an SDL event watch minimizes the window when it loses the focus in exclusive
  fullscreen, as Direct3D 9 does; going windowed, SDL is made to set the border again (`SDL_SetWindowBordered` off
  and on). Checked by the user: minimized on Alt+Tab, back in exclusive fullscreen from the taskbar, the border kept
  across Alt+Enter; Win+L in exclusive fullscreen leaves the game minimized after the login (the same focus loss);
  a DPI change has no effect. Remote Desktop skipped (the user: not a real scenario).
- **The recovery** (`ali3dd3d11.cpp`). Every `D3D11Texture` registers itself in a set the driver shares with it
  (`D3D11TextureSet`, through `shared_ptr`: a texture may outlive the driver) and keeps whether it is opaque; a game's
  shader keeps its bytecode (`ProgramData::Bytecode`, both creation paths) and is in a set the driver keeps. A call
  that fails because the device is gone (`OnDeviceRemoved`: `DXGI_ERROR_DEVICE_REMOVED`/`RESET`, or a failure while
  `GetDeviceRemovedReason` is not `S_OK`) marks the device lost and skips (a texture made then has no resources yet,
  a draw is not issued); `Present`'s removal no longer throws. `CheckDeviceState` at the start of a frame, and again
  after a frame that lost the device, runs `RecoverDevice`: `ReleaseDevice` (draw lists and their backups, which hold
  render target views; every tile's texture and views; the shaders' pixel shaders; the tint shader; the device
  objects, blend states and blend scratch textures; the backbuffer view; the swap chain, left windowed; the
  contexts; the device), then `RestoreDevice` (a new DXGI factory if `IsCurrent()` is false; the device and swap
  chain for the current mode; the device objects; the tint shader; the game's shaders from their bytecode; every
  registered texture's resources in place, zero-filled so that a holder the engine does not fill again, a
  letterbox or a fade, shows black; the swap chain's mode, windowed while the window has no focus since only a
  focused window may enter exclusive fullscreen; the native surface's backbuffer state; the viewport; the fx pool's
  colors forgotten, `VideoMemoryGraphicsDriver::InvalidateFxPool`). Two failed attempts, a second apart, end the game
  with `Ali3DException` and the reason. A shader instance's samplers no longer cache the texture's view.
- **The engine** (`draw.cpp`): the driver throws `Ali3DDeviceResetException` (`ali3dexception.h`) from the render
  loop's `Render`; `render_to_screen` drops what holds a texture (`DropTexturesAfterDeviceReset`:
  `clear_drawobj_cache(true)`, the texture cache emptied with every live texture detached from its sprite, as its
  weak references would hand the empty textures back, the shader instances' extra textures looked up again,
  `RestoreShaderTextures`) and marks changed what is made again only when changed: the background (with it the
  walk-behinds, whose textures `clear_drawobj_cache` drops; leaving it out crashed at the next frame), the GUIs and
  their controls, the overlays, the cursor. `render_graphics` then makes and draws the frame once more, as a
  screenshot of a frame not drawn read an empty screen; a plugin's PreRender hook runs twice in that frame. Fades,
  transitions and video draw their next frame as usual; a non-loop entry (`RenderToBackBuffer`, `Render(target)`)
  recovers and the engine is told at the next frame.
- **A switch for tests:** the environment variable `AGS_TEST_D3D11_DEVICE_RESET=<frame>[,<frame>...]` (frames of the
  render loop, from 1) sends the driver through the whole recovery at those frames, the old device dropped. No
  configuration key, command-line option or script reaches it, and it is logged as a warning when set.
- **Checked** (desktop, RTX 4060): the render matrix on D3D11 with both filters, 164 shots each, identical to the
  references (`render-refs/desktop/8be4ae911`) without the switch, with 7 resets and with 41 resets per run (a reset
  every 13 frames). Before the frame was drawn again, two shots taken right after a reset were black. `restore_flow`
  on Software and D3D11; the engine's tests. On the laptop, by the user: `dxcap -forcetdr` four times in exclusive
  fullscreen (reason `0x887A0007`, 17 or 18 textures and one shader made again), and the adapter (UHD 630, which
  drives the display) disabled and enabled with `pnputil` in a window and in fullscreen (reason `0x887A0005`, made
  again on the basic display adapter and back): the picture came back each time. A TDR while the console had the
  focus failed once with `DXGI_ERROR_NOT_CURRENTLY_AVAILABLE` from `SetFullscreenState` before the focus rule above.
  A windowed game with multitasking off stays white after a TDR until it has the focus, as it draws nothing while
  suspended. **How to run the real removal:** start the game (`hold_laptop.sh <label> D3D11 fullscreen desktop
  <engine>`), then in an elevated console `Start-Sleep 8; dxcap -forcetdr` and click back into the game; for the
  adapter `pnputil /disable-device <instance id>`, wait, `pnputil /enable-device <instance id>` (the id from
  `Get-PnpDevice -Class Display`).
- **Not measured:** the cost per frame (in exclusive fullscreen one `GetFullscreenState` and one SDL flag read) and
  per sprite (`RenderTexture` tests the result of its two constant uploads).
- **Verified:** `prepush.py --auto --quick` (format, helpers, layers, buildlists, tidy, build with its tests,
  headers, msbuild; libcxx and emscripten with `--emsdk`). **Not verified:** the `linux` stage (left for the run
  before a push); macOS, Android, iOS (the driver is Windows only; the engine side is shared).

### 5.17 step 3c: the renderers' own defects that the screenshot comparison found

2026-12-03, Opus 5.5 `high` (no agent). Each defect measured in the references first (`render-refs/*/8be4ae911`).

- **D3D11's tint** (`TintPixelShaderSrc` in `ali3dd3d11.cpp`): the shader written for D3D11 blended the tinted color
  with the pixel and then multiplied both by the light level; D3D9's `tintshader.fx` and OpenGL take the light level off
  the pixel's value before the HSV conversion and leave the pixel's own share alone. Now D3D9's formula: the five tint
  cases (033 to 038, up to 95 apart) are identical to D3D9's at both sizes and filters, on both machines.
- **OpenGL's Linear filter at screen resolution** (`ali3dogl.cpp`): the engine sets the filter after the display mode,
  and OpenGL read it only in `SetupViewport`, so all 82 screen-resolution shots were the same with both filters. An
  `OnSetFilter` that calls `SetupViewport`, as D3D9 and D3D11 set their screen's filter there: the Linear shots now
  equal D3D9's but for the blend-mode cases, which OpenGL approximates.
- **OpenGL's screen read-back** reads the back buffer of a frame drawn again (`RenderImpl(..., not for display)`)
  every time, never `GL_FRONT` (black while the session is locked or the display off; 79 of the laptop's 82 shots at
  screen resolution were); it is opaque, as D3D11's (the Intel driver's back buffer has an alpha channel, whose junk
  made the shots differ from the desktop's by up to 64 in alpha, and by up to 50 in color where the copy is drawn
  again, case 166).
- **The read-back of some layers** (`SaveScreenShot(..., layer)`, `DynamicSprite.CreateFromScreenShot`, a save's
  screenshot with `OPT_SAVESCREENSHOTLAYER`) on D3D9, D3D11 and OpenGL: the frame drawn again for it ended with
  `BackupDrawLists()`, so its filtered lists became the last frame, and a second layer read-back skipped everything
  (case 165, the UI layer after the room layer: black). `GraphicsDriverBase::_drawListsRestored`, set by
  `RestoreDrawLists` and cleared by `ClearDrawLists`, keeps a drawn-again frame out of the backup. A layer read-back
  also left its partial frame on the native surface or the back buffer, which a read-back that does not draw reads
  (case 167): it now draws the whole last frame again after its copy, one more render per layer read-back.
- **Checked** (desktop, RTX 4060; laptop, UHD 630, the build copied there): the render matrix, every configuration
  against the references; what changed is only the cases above. Two desktop runs identical; D3D11 with 41 device
  resets identical to it without them; on the laptop the read-backs equal the desktop's within 1 and no
  screen-resolution shot is black but the fade's. The software renderer still ignores the layers (OPEN.md).
- **Not measured:** the render a layer read-back adds (once per call; not on a path of every frame).
- **Verified:** `prepush.py --auto --quick` (format, helpers, layers, buildlists, tidy, build with its tests,
  headers, libcxx and emscripten with `--emsdk`, msbuild); the auto-test game, 2414 of 2414 on Software, D3D9, D3D11
  and OpenGL. **Not verified:** the `linux` stage (left for the run before a push; the OpenGL change is shared with
  Linux and GLES2, which emscripten compiled); macOS, Android, iOS.

### 5.17 step 4: D3D9 deleted

2026-12-03, Opus 5.5 `high` (no agent). Two commits and the docs.

- **`[delete]`** (26 files, about 3,400 lines): `ali3dd3d.cpp/.h`, `tintshader.fx/.fxo`, `CompileShader.bat`, the
  `TINT_PIXEL_SHADER` resource, the build lists (CMake, `Engine.App` and `Engine.Full.Test` with `d3d9.lib`, the
  filters, `OSX/xcode/AGSKit`), the factory's entries, `--help`. With them, what only D3D9 used: `D3DCompiler.lib`
  (D3D9 called `D3DCompile` statically; D3D11 loads `d3dcompiler_47.dll` itself, so `ags.exe` no longer imports
  it), `AGS_HAS_DIRECT3D`, `Ali3DFullscreenLostException` with its catch in `render_to_screen` (the loop around it
  became an `if`, every other path ended it), `IGraphicsDriver::ShouldReleaseRenderTargets` (false in the other
  three drivers) with `release_drawobj_rendertargets` and its three calls, an empty `namespace D3D` that step 2
  left. Proof (`compare_objects.py`, MSVC): 1,618 functions removed, 180 changed, 0 added; of the 180, 170 differ
  only by a virtual call one slot lower (the deleted virtual; `.compare/helpers/517/vtable_shift.py`), the other
  10 are the functions edited (`render_to_screen` and its two funclets, the factory's two, `main_print_help`,
  `display_switch_in_resume`, `engine_pre_gfxmode_driver_cleanup`, `graphics_mode_on_window_changed`, the
  resource script).
- **Behavior:** D3D11 is the default on Windows (`config_defaults`, the setup dialog's `WinConfig`; it was
  already first in `GetGfxDriverFactoryNames`). `D3D9`, any case, is read as `D3D11`: the engine in
  `load_common_config` (the config files, `--gfxdriver` and the setup dialog read through it), the Editor by a
  `DeserializeConvertValue` on `GraphicsDriver` (the enum value is gone), the tools in `MakeGfxDriverConfig`.
  Tests: `EngineConfig.*` (new, `engine_full_test`), `GameUtils.ConfigGraphicsDriver`,
  `RuntimeSetupTests.FromXml_ReadsAnOldGraphicsDriverAsItsReplacement`. CI's three Windows jobs run `D3D11`
  (`ci.yml`). `OPTIONS.md` lists D3D11.
- **Docs:** `docs/UPSTREAM.md` gains the status `not taken` and the rule for upstream's D3D9 commits; AGENTS.md
  the fact; OPEN.md the `compare_builds.py` difference against the reference editor (it writes `D3D9`, the tools
  `D3D11`) and loses the half-pixel branch (merged upstream as #3213, its code deleted here). `docs/context/`
  describes upstream and keeps D3D9.
- **Checked:** the render matrix on the desktop (RTX 4060) and on the laptop (UHD 630, the build copied there,
  two runs, its own engine put back): Software, D3D11 and OpenGL with both filters identical to
  `render-refs/*/6e3cd0072`, the D3D9 configurations missing. A config with `driver=D3D9`, `driver=d3d9` or no
  driver starts Direct3D 11 with no "driver not found" (`.compare/render-matrix/driver_probe.py`).
- **A mistake:** the git-ignored local `fxc` copies in `Engine/resource` were deleted with the leftovers; the user
  restored them from a backup (still needed for upstream). Their `.gitignore` lines stay.
- **Verified:** the auto-test game, 2414 of 2414 on Software, D3D11 and OpenGL (the D3D11 run's log: "Graphics
  driver set: Direct3D 11"). `prepush.py --auto`, run on the laptop for the first time
  (`.compare/laptop/prepush_on_laptop.sh`, the user: heavy runs go there): format, helpers, layers, buildlists, tidy,
  build with its tests, headers, libcxx, emscripten, `linux` (1675 of 1675 tests; never run for 3b and 3c) and the
  `msbuild` solutions but the Editor's, which needs the .NET Framework 4.7 Developer Pack the laptop lacks; the
  Editor's solution and its NUnit tests passed in the desktop's `prepush.py --auto --quick` after the tools' sample
  `Game.agf` took `D3D11` (`GameXmlRoundTripTests` saves what it loads). Stage times there, cold tree: tidy 176 s
  (desktop 354), build 342 (365), headers 31 (34), libcxx 52 (62), emscripten 380 (249, its first build there).
  CI on the probe branch `probe-5.17-4` (`ci.yml` full, run 47092510485, and `verify.yml`): every job passed; the
  three Windows jobs ran the auto-test on Direct3D 11 ("Graphics driver set: Direct3D 11", 0 failed, on the
  runners' adapter: no fallback to OpenGL). **Not verified:** macOS (`macos.yml` was not run), iOS.

### 5.17 step 5: the shared code of D3D11 and OpenGL

2026-12-03, Opus 5.5 `high` (Fable 5.2 checked the plan before the work; no agent). The user chose, from code shown
side by side: the bitmaps' common members in a template between `BaseDDB` and the two hardware bitmaps (not in
`BaseDDB`, which the software bitmap shares), and `RenderTexture`'s shared part as data the drivers read, with the
blend modes as one table. Work kept as snapshot refs (`refs/wip/517-5/1` to `6`), cut into commits on the user's word.

- **Upstream first:** no renderer commit since the last review on `ags4` or `master`, every earlier one in the ledger,
  no open PR but the fork's own #3119 (`docs/UPSTREAM.md`).
- **Measured before** (`.compare/helpers/517/alike.py`: member functions paired by name, the prefixes `D3D11` and
  `OGL` read as one, bodies compared line by line): 93 functions in both drivers, 2,707 lines in the two copies; 27
  identical (266 lines), 32 at least 0.85 alike (412), 41 at 0.70 (763); `RenderTexture` 0.25. After step 5: 67 in both,
  9 identical (68 lines, the shader classes' and two one-line functions), 19 at 0.70 (217).
- **OpenGL, behavior** (snapshot 1): `CreateDDB(txdata)` made a texture of the sprite's size and freed it at once (once
  per new DDB of a sprite whose texture the cache holds); `DestroyDDB` read the texture of a detached DDB without D3D11's
  null test. Upstream has both (OPEN.md).
- **Same output** (snapshot 2): OpenGL's texture tiles in a `std::vector`; OpenGL keeps its projection and surface size
  as members, as D3D11 does, so `SetRenderTarget`, `SetScissor`, `RenderSpriteBatch`, `RenderSprite` and
  `RenderTexture` have D3D11's signatures; `InitSpriteBatch` in D3D11's order of the same products (the flip matrix
  has only +-1 on its diagonal); the batches and backbuffer states give `GetTarget()`, the batches `ResetTarget()`; two
  hooks, `ResetScissor` and `GetStageCallbackData`. Then every function bound for the template read the same in both.
- **The proof tool** (snapshot 3): `compare_objects.py --alias <file>` undecorates the names in the function pools
  (dbghelp) and rewrites them by rules (`VideoMemoryDriverT<D3D11GraphicsDriver,...>::` read as
  `D3D11GraphicsDriver::`), so a function moved into a base compares with itself; two identical copies that became one
  are "merged"; `--mask-displacements` reads member offsets (memory displacements, `add`/`sub` of an immediate to a
  register) as one value. Self-tests added. In a funclet's name undname scopes the enclosing function's parameter
  types by its class: the alias file has rules for that spelling (`.compare/helpers/517/alias-517-5.txt`).
- **`[move]` layout** (snapshot 4): in each driver the members that move became its first data members in the bases'
  order (`_gamma` first, for `VideoMemoryGraphicsDriver`, which ends on a `size_t`), `OGLBitmap::_fbo` last.
  `compare_objects.py --mask-displacements`: only constructors, destructors, their unwind funclets and the functions
  that inline a constructor (`CreateDDB`, `CreateRenderTargetDDB`, `EnsureDriverCreated`) differ.
- **`[move]`** (snapshot 5): `Engine/gfx/videomemorydriver.h` with `VideoMemoryDDB<TTexture>` (the texture, render
  hint, resampler flag and their 10 accessors) and `VideoMemoryDriverT<TDriver, TBitmap, TBatch>` (the six draw-list
  members and `_nativeSurface`, 20 functions: the draw lists, their backups and filter, `InitSpriteBatch`,
  `RenderSpriteBatches`, `RenderSpriteBatch`, the DDB functions, the screen fade, tint and shader); the template
  reaches the driver through `static_cast<TDriver *>(this)` (the driver declares it its friend); bodies out of the
  class, so not inline under the compare build's `/Ob1`. `VideoMemoryGraphicsDriver` took `_gamma` and five functions
  of no driver type (`Render()`, `GetCompatibleBitmapFormat`, `GetDisplayDepthForNativeDepth`,
  `SupportsGammaControl`, `SetGamma`). `compare_objects.py --alias`: 73 functions renamed by the aliases, identical;
  5 merged (two identical copies to one); what differs is constructors and destructors (the bases' are new, the
  D3D11 driver's constructor has six fewer unwind funclets) and the six `CreateDDB` and two `CreateRenderTargetDDB`
  that inline a bitmap constructor (the same stores, the vtable pointer's last). A `TDriver &drv` local in
  `RenderSpriteBatch` changed its stack frame; the direct `static_cast` form compiles to the old code. 422 and 421
  lines left the two `.cpp`.
- **`RenderTexture`** (snapshot 6): `DescribeSprite` (alpha, tint as HSV and amount, light level, the blend mode's
  row, the linear sampler, the sprite's quad and its ratios) and `GetTileQuad` (one tile's position, signed size,
  rotation and pivot) in the template, the blend modes in `kBlendModeDraws` (blend functions in neither API's terms,
  the alpha test, the second draw of Dodge, the fade the blend state cannot do, D3D11's shader formula id), each driver
  with two lookup arrays of its constants (GLES2 without `GL_MIN`/`GL_MAX` keeps Darken and Lighten as Normal);
  `GetQuadArea` (gfxdriverbase) gives the area under a quad that D3D11's exact blend modes copy, for F.3's OpenGL.
  OpenGL's double divisions (`/ 360.0`, `/ 255.0`) became float ones: the same float result (a double rounding of
  a quotient of floats is harmless).
- **Generated code, Release with LTO** (MSVC `/O2`, `.compare/55/cmp_exe_funcs.py` and
  `.compare/helpers/517/exe_calls.py`; GCC 13 `-O3`, WSL, `.compare/helpers/517/gcc_render_fns.py`). With the shared
  description MSVC stopped inlining `BaseDDB::GetQuad` into `RenderTexture` (its one call was now in `DescribeSprite`):
  one call more per sprite; defined in its class it was still called (MSVC's choice, not visibility). The user asked
  for it inlined on this path, unmeasured as it was: `GetQuad` is `FORCEINLINE` in `gfxdriverbase.h`, and with it MSVC
  also inlines `GetSpriteQuadEdge` and `GetSpriteOriginTexel`, calls before. MSVC `RenderTexture`: D3D11 813 to 629
  instructions, 32 to 28 calls; OpenGL 834 to 650, 77 to 54 (the blend switch's inlined `SetBlendOpRGB`s);
  `RenderSpriteBatches` D3D11 441 both, OpenGL 416 to 337. GCC OpenGL `RenderTexture` 1,924 to 1,817 instructions
  (1,813 before `FORCEINLINE`), the same direct calls (`GetQuad` inlined before and after), 99 to 67 GL call sites. `DescribeSprite` and
  `GetTileQuad` are inlined by both compilers. No frame time measured: the per-sprite code is shorter with fewer
  calls on both compilers.
- **Checked:** the render matrix on the desktop (RTX 4060; D3D11 and OpenGL after snapshots 2 and 6, all three with the
  Release LTO build) and on the laptop (UHD 630, the snapshot-6 Release LTO build copied there, its own engine put
  back), both filters, identical to `render-refs/*/6e3cd0072`; the auto-test game, 2414 of 2414 on Software, D3D11 and
  OpenGL. `port.py where` on an old camera fix (`c64e3ed03`) names its hunks in `InitSpriteBatch` of both drivers.
- **Verified:** `prepush.py --auto` on the laptop (`.compare/laptop/prepush_on_laptop.sh`): format, helpers, layers,
  buildlists, tidy (its first run asked `using` for three typedefs and the `k` prefix for the six lookup arrays, both
  fixed), build with its tests, headers, libcxx, emscripten (GLES2), `linux` (1675 of 1675 tests), and `msbuild` (the
  5 solutions and the Editor's NUnit tests, 633 passed and 25 skipped of 658). The laptop builds the Editor's solution
  since this step: the user had its missing prerequisites installed (the .NET Framework 4.7 targeting pack and 4.8 SDK
  of the VS Build Tools, the NuGet packages restored, the irrKlang references copied from the desktop). **Not verified:** macOS, Android, iOS (OpenGL is shared with them; the `emscripten` stage
  compiles GLES2); CI (the user is asked for a probe branch).

### 5.17 step 6: what the software renderer shares

2026-12-03, Opus 5.5 `high` (read in the code; no agent, no code change). `GraphicsDriverBase` already holds what the
three drivers do alike with the draw lists: the batch descriptions, their sprite ranges, `BeginSpriteBatch`,
`EndSpriteBatch`, `ClearDrawLists`. Compared with `VideoMemoryDriverT` (`videomemorydriver.h`), `ali3dsw.cpp` has:

- **The same code:** `AddRenderEvent` (2 lines), `GetLastDrawEntryIndex` (1), `CreateDDB()` (1), each an override over
  `_spriteList` or the bitmap type, whose element type differs per driver (`SpriteDrawListEntry<ALSoftwareBitmap>`).
- **Alike, not the same:** `DrawSprite` (the left-top corner, not the origin), `ResetAllBatches` (keeps the batches,
  whose surfaces it caches), `DestroyDDB` (no backups), `SetScreenTint` (keeps the color, adds a `DRAWENTRY_TINT` entry),
  `SetScreenFade` (empty: `draw.cpp` adds the fade for the hardware drivers only), `InitSpriteBatch` (surfaces, not
  matrices).
- **The same loop with other bodies:** the walk over the batch tree in `RenderToBackBuffer` and `RenderSpriteBatches`
  (the same exit test and advance; what is done on entering and leaving a batch differs, and so does the test for
  entering one: `cur_bat == last_bat` against `cur_spr <= _spriteBatchRange[cur_bat].first`).

The user chose, from three options shown as code, to take nothing: the draw list in `GraphicsDriverBase` with a
`BaseDDB *` entry (about 15 lines fewer, one virtual fewer, five casts where the drivers draw) and a shared walk with
three lambdas (about 40 fewer, after the two entering tests are reconciled) were not worth their change.
Found on the way, read and not run: the software renderer's entering test misses an empty nested batch whose parent
has sprites after it (OPEN.md).

*PLAN.md's text of this task, moved here when the docs were trimmed (2026-12-06):*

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

### F.3: exact blend modes on OpenGL

2026-12-03, Opus 5.5 (no agent).

- **First, history rewritten** (the user: with D3D9 gone there is no reason to precompile shaders, and the mistake is
  not to stay in the history). 5.17 step 3a had made D3D11's built-in shaders precompiled bytecode (fxc, headers,
  a script and a test of their hashes) so that D3D11 ran without `d3dcompiler_47.dll` as D3D9 did. The 19 commits
  from that one on were replayed without it (`.compare/helpers/517/rewrite/`: `replay.py`, then `redocs.py`):
  3a keeps the fake gamma only, 3c's tint fix is in `TintPixelShaderSrc`, the docs and messages name the new hashes,
  the tag `pre-5.17-5` moved; the old tip is `refs/wip/pre-rewrite-517/old-tip`. The code differs from the old tip
  by the precompile only; D3D11 renders the matrix identical to `render-refs/*/6e3cd0072`, both filters;
  `prepush.py --auto --quick` on the laptop passed. Without the DLL (Windows 7 without its update) D3D11 does not
  start and the engine falls back to OpenGL.
- **The shared code:** `kBlendShaderSrc` (`videomemorydriver.h`, beside `kBlendModeDraws`, whose `ShaderFormula` it
  reads): `BlendColor` (the nine formulas) and `BlendWithDestination` (the destination unpremultiplied, the formula,
  the texel's alpha as `_blender_mask_alpha32` weights it), in GLSL's names; D3D11's standard pixel shader is compiled
  from `#define vec3 float3`, `vec4`, `mix lerp`, the shared code and its own `main`. D3D11 renders the matrix
  identical to the references.
- **OpenGL:** a "Blend" program (`CreateBlendShader`; null if it does not compile, and the modes keep their blend
  states and fade shaders) with the light level as D3D11 takes it; `CopyBlendDestination` copies the area under each
  tile (`GetQuadArea`, rows turned for GL) with `glCopyTexSubImage2D` into a scratch texture at the framebuffer's
  coordinates, on unit 4, read at `gl_FragCoord`; the scratch is RGB where a GLES2 framebuffer has no alpha (GLES2
  copies only into a format with no more channels); the blend state replaces the framebuffer's color and alpha. As
  on D3D11, a custom shader or a tint keeps the approximation. On GLES2 the program asks `highp` where the GPU has it
  (Burn and Dodge divide). Darken and Lighten no longer need `GL_MIN`/`GL_MAX` where the program draws them.
- **Checked:** the matrix (RTX 4060): OpenGL's 11 blend cases (011 to 019, 025, 026) identical to D3D11's at both
  filters and sizes, everything else of OpenGL identical to the references; the differences left between OpenGL
  and D3D11 are those of the references, pixel for pixel. Against Software: every mode within 3 but Dodge (65, as
  D3D11) and Copy, CopyAlpha (255, all hardware renderers, OPEN.md); before, OpenGL was 185 to 248 off. The
  auto-test game, 2414 of 2414 on Software, D3D11 and OpenGL. `engine_full_test`.
- **Generated code** (MSVC Release with LTO, `/O2`, `.compare/55/cmp_exe_funcs.py`, `.compare/helpers/517/exe_calls.py`,
  `rt_diff.py`, exes in `exe-f3-before/`, `exe-f3-after/`): OpenGL's `RenderTexture` 650 to 747 instructions, 54 to
  65 calls, every added call in the blend branch; a sprite without a formula pays four tests that choose the
  path, two tests per tile and two more XMM registers saved. D3D11's `RenderTexture` differs only in a constant
  table's address, OpenGL's `RenderSpriteBatches` in member offsets. Not compared: GCC. No frame time measured.
- **Not verified:** GLES2: the `emscripten` stage compiles the C++, nothing here compiles its GLSL (`#version 100`,
  the precision branch) or measures the copy per blended sprite on a tiled GPU (OPEN.md); macOS, iOS, Android.
- **Then, the user's question** (does D3D11 need less boilerplate?): not in general (more than D3D9 and OpenGL 2), but
  its quad needs no vertex data: D3D11's vertex shader makes the corners from `SV_VertexID` (shader model 4), and the
  vertex struct, the default vertices, the vertex buffer and the input layout went (97 lines out, 23 in, with
  OpenGL's default quad as a constant table; OpenGL keeps vertices: GLSL 1.20 and ES 1.00 have no `gl_VertexID`, and
  padded tiles and render targets need other texture coordinates). The matrix identical before and after on both
  drivers, D3D11 also through 13 forced device removals; the auto-test game 2414 of 2414 on all three renderers.

### 4.4: the graphics driver files renamed

2026-12-03, a Sonnet 5.5 `medium` agent, Opus 5.5 supervising.

- **What:** 18 files to snake_case after their main class, by `Script/apply_moves.py` with the new map
  `docs/refactor/moves-4.4.tsv`: 16 in `Engine/gfx` (`ali3dogl` → `ogl_graphics_driver`, `ali3dsw` →
  `sdl_renderer_graphics_driver`, `gfxdriverbase` → `graphics_driver_base`, `graphicsdriver.h` → `graphics_driver.h`,
  `videomemorydriver.h` → `video_memory_driver.h`, the `gfx*` files to `gfx_*`, `ali3dexception.h` →
  `ali3d_exception.h`) and the Direct3D 11 driver (`ali3dd3d11` → `d3d11_graphics_driver`). `ddb.h`, `display_setup.h`,
  `gfx_util.*` and `ogl_headers.h` keep their names. 83 includes in 53 files, `Engine/CMakeLists.txt`,
  `Engine.App.vcxproj` and its `.filters` (18 items each, filters kept), the Xcode project, `lsan.supp`; the living
  documents (AGENTS.md, STYLE.md, OPEN.md) follow, the history and `docs/context/` (upstream's names) do not.
  `port.py` maps upstream paths through `moves-5.3.tsv` then `moves-4.4.tsv`, and the 5.17 destinations through 4.4.
- **Checked:** `compare_objects.py HEAD --map docs/refactor/moves-4.4.tsv`: 674 objects identical, 6 moved with
  identical code (mechanical). `prepush.py --auto` on the laptop, every stage the files need, `msbuild` (5 solutions),
  `linux` (1677 tests), `emscripten` and `libcxx` included: all passed. Not compiled: macOS, iOS, Android.

### F.5: the player's preferred languages

2026-12-04, Opus 5.5; the research before and the review after by agents (a workflow each).

- **What:** `static String[] System.GetPreferredLanguages()` (`agsdefns.sh`, under `SCRIPT_API_v400_34`), for a game
  that picks its translation at the start. The user chose the list over a single value (a player whose first
  language the game lacks gets the next) and the strict order of priority. Nothing read the player's language
  before: `System.LocaleName` is the game's text language as a C++ collation locale, and no upstream issue or PR
  proposes such an API (searched 2026-12-04).
- **How:** `sys_get_preferred_languages` (`platform/base/sys_main.cpp`, beside the other SDL wrappers) asks the system
  at every call (no state: nothing to save or exchange) and gives each entry the form of a game's text language
  through `sys_make_language_name`: the language in lower case, a region of two letters or three digits in upper
  case; a script, a codeset, a modifier and an extension (`-u-`, `-x-`) left out; `C` and `POSIX` dropped; each name
  once. It is the form of the game file (`data_file_writer.cpp` writes the Editor's `en-US` as `en_US`) and of the
  translations (`en_US`). `System_GetPreferredLanguages` (`game/system.cpp`) gives the list to the script as a
  `String[]`, empty and never null when the system gives none. The start logs it beside the game's text language
  ("Player's preferred languages: ...").
- **What each system gives** (SDL 2.30's readers, read in its source): Windows the display languages
  (`GetUserPreferredUILanguages`), not the regional formats; macOS and iOS the Language & Region list; Android the
  device's one locale; a browser its own list. Linux and FreeBSD: SDL reads `LANG` before `LANGUAGE` and neither
  `LC_ALL` nor `LC_MESSAGES`, so KDE with the language French and the formats of the United States
  (`LANG=en_US.UTF-8`, `LANGUAGE=fr:en_US`) would give `en_US` first; the engine reads the environment itself there,
  in gettext's order (`sys_make_gettext_languages`: `LANGUAGE`, then the first set of `LC_ALL`, `LC_MESSAGES`,
  `LANG`; nothing in the `C` locale). The environment variable `SDL_PREFERRED_LOCALES` (`de_CH,fr`) replaces all of
  it on every system, which is how a game's choice is tried.
- **The review** (three angles, each finding given to a skeptic; 13 confirmed, 2 refuted) changed: Chinese with a
  script and no region of it gets the script's usual region (iOS adds the device's region: `zh-Hant-US` and
  `zh-Hans-US` both became `zh_US` and were merged; now `zh_TW` and `zh_CN`, as Windows names them); Android's
  withdrawn `iw`, `in`, `ji` become `he`, `id`, `yi`; an extension's subtags are no region; the Linux order above;
  comments that misdescribed SDL's split and when the list is empty. Kept: a name that SDL's 128-byte buffer cuts at
  its end (the hint, and Unix before this change) is taken as it is.
- **Tests:** `PreferredLanguages.NameHasTheFormOfAGameTextLanguage` (each system's way of naming a language, as SDL
  passes it on), `.UnixEnvironmentInGettextsOrder`, `PreferredLanguagesFromSDL.*` (the script's array through SDL
  with its hint: the order, each once, empty and not null); `ScriptExports`' snapshot; `ScriptApiHeader` compiles
  the declaration at `v400_34`. Tried by the user in a game on Windows (MSBuild Release x64, the Editor and the
  engine), with SDL_PREFERRED_LOCALES and without: "it works as expected".
- **Verified:** `prepush.py --auto --base 2a4a2120a` on the laptop (the desktop run was stopped at the user's
  request), every stage the files need: format, helpers, layers, buildlists, tidy, build with its tests, headers,
  libcxx, emscripten, linux (1706 tests under GCC, the Linux branch with them), msbuild (5 solutions, Editor NUnit).
- **Found on the way:** the `linux` stage failed `DataFileWriter.RoomNamesBlockOfReleaseBuildLeavesOutDebugOnlyRooms`
  (the debug rooms, `29eba856d`): it read from a `VectorStream` over a temporary vector, which the stream keeps by
  reference; MSVC's heap still held the bytes. Fixed in that commit (unpushed), the vector named.
- **Not verified:** the branch for an SDL older than 2.0.14 (a system SDL, `debian/rules`). SDL's readers on macOS,
  Android and the Web, and the environment on Linux: only Windows ran, with and without the hint.
- **Left open (OPEN.md):** a script cannot tell a player's choice of the game's own language in setup from no choice.

### F.6: script names for sprites

2026-12-04, planned by Fable 5.2, built by Opus 5.5.

- **What:** a sprite may have a script name, typed in the sprite manager's property grid; a named sprite is
  `#define <NAME> <slot>` in `_AutoGenerated.ash`, which replaces a game's hand-written lines and follows the sprite
  when it is renumbered. Editor and tools only: no engine change, no game data, no script API level.
- **How:** `Sprite.ScriptName` (`AGS.Types`): an identifier or empty, stored in upper case by the setter (the user:
  "auto uppercase"), written as `<ScriptName>` before `<Source>` only when set (a project without names saves as
  before; no project format version). `Game.IsScriptNameAlreadyUsed` looks at the sprites (`IsNameUsedBySprite`), so
  a sprite and a view, character, GUI or variable cannot share a name; the sprite manager refuses a name in use and
  puts the old one back, and its list shows a sprite's name under its number. The header: the Editor's
  `AppendSpritesToHeader` (`Tasks.cs`), the tools' `GameRef::NamedSprites` (filled in `ReadGameRef`, by slot) and
  `MakeGameAutoScriptHeader`, both after the views. `SpriteData::ScriptName` is the struct's last member: a test
  initializes it by position.
- **Tests:** `SpriteTests` (upper case, a refused name keeps the old one, the XML both ways, no element when
  empty), the new `GameTests` (a sprite against a view's macro both ways, a sprite in a subfolder),
  `AgfElementsTests` (`agf_elements.txt`: `Sprite: ScriptName Source`); `AGFReader.ScriptHeaderDeclaresNamedSprites`
  (the first test of `MakeGameAutoScriptHeader`: slot order, a lower-case name declared in upper case, no line for
  an unnamed sprite), `AGFReaderBlocks.Sprites`, `AGFReaderSample.ReadsWhatTheSampleHolds` (sprite 1 of the sample
  `Tools/test/data/Game.agf` is `SPR_CIRCLE`, so `GameXmlRoundTripTests` checks the Editor's round trip);
  `AgfexportHeaderTests` on the sample with `AGS_TOOLS_DIR` and `AGS_TEST_PROJECT`: the Editor's header and
  `agfexport`'s are the same.
- **Verified:** the tools' tests by name in `.tidy/dev`; the Editor's NUnit suite (680 tests: 676 passed, 1
  inconclusive, 3 failed, as they fail on the unchanged tree with the same variables: `AgsbuildRunTests` and
  `TemplatePackageTests` run the tools of `.tidy/prepush/msb/.build/x86/Release`, a local build of 2026-11-08);
  `compare_builds.py` on a copy of the auto-test game with sprite 1 named and `GlobalScript.asc` using the name:
  parity, 59 files identical, the Editor's saved `Game.agf` keeping the element before `<Source>`;
  `prepush.py --auto --quick` (format, helpers, layers, buildlists, tidy, build, headers, emscripten, msbuild with
  the Editor's NUnit tests); `libcxx` and `linux` are left for the run before a push.
- **Found on the way:** `AgfexportHeaderTests` took `agfexport.exe` from the default directory before
  `AGS_TOOLS_DIR`, so a stale local build there won over the one named; the variable comes first now.
- **Not verified:** the sprite manager by hand (the grid's upper case, the refusal message, the list's text), and a
  renumbered sprite's name in a build; left to the user's run.
- **Found in the user's run** (the same day, older than F.6 and in upstream too): a sprite renumbered twice came
  back black, and copying it to the clipboard threw "Memory stream is not expandable". `SpriteCache::RemoveSprite`
  gave no image for a sprite of the sprite file that was not in memory, so `change_sprite_number` set nothing and
  the slot was empty; it loads such a sprite now (test `SpriteCache.RemoveSpriteLoadsAnAssetNotInMemory`, which
  failed before). Both renumberings (`agsnative.cpp`) read the sprite's flags after `RemoveSprite` had cleared them
  (the alpha channel was lost); they read them first. "Assign sequential numbers" never set `spritesModified`, so
  a save could skip the sprite file. `BitmapHelper.SaveDIB` sized its buffer for a BITFIELDS header and no palette,
  so an 8-bit image overflowed it (tests `BitmapHelperTests`). `RemoveSprite` is in the sprite cache, a hot path,
  but is no drawing call: its dynamic sprites' branch is the same, and the engine calls it once per video frame.
  Confirmed by the user in the Editor; `prepush.py --auto --quick` passed on the laptop (every quick stage,
  emscripten and msbuild with the Editor's NUnit tests included).

*PLAN.md's text of this task, moved here when the docs were trimmed (2026-12-06):*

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

### F.8: event handlers linked at a build

2026-12-06 (decided by the user on 2026-12-05, during the design of the MCP server's second slice): designed
and reviewed by Fable 5.2, built by one Opus 5.5 agent (`high`) in a worktree, run on the laptop by a second.

- **What:** at a build the editor writes into every empty event the function of its default name when the
  object's script has it, where it used to warn ("looks like an event handler, but is not linked"). The user
  first asked for a link by convention; resolved when the game data is written it would have left the Events
  tab empty for an event that runs, unlinked every handler at a rename of its object and needed the suffixes
  in the C++ tools; the user's second proposal, to store the name when the build finds the function, has none
  of the three and is what was built. Editor only: the tools are as they were.
- **One rule in place of three.** The "..." button of the Events tab (`ScriptFunctionUIEditor`), the GUI
  editor's double-click and the build's scan each built the default name themselves, and disagreed: the scan
  looked for `Object<ID>_`, `Hotspot<ID>_` and `Region<ID>_` where the button makes nothing for an unnamed
  object and `region<ID>_` or the script name for a region. The rule is now in `GameObjectEvents` (`AGS.Types`:
  `HandlerPrefix`, `HandlerScriptFile`, `DefaultHandlerName`, and `GetFunction` / `SetFunction` of one event by
  its name, a fixed event's property or a cursor event's entry, which an empty function removes), and all of
  them call it. The scan's four overloads became one; its texts changed where the overloads had dropped a
  part (a control's warning names its GUI again, an inventory item is "Inventory", the script always shows
  `.asc`).
- **What the scan never saw:** `GameObjectEvents.GetScriptFunctions` gives a cursor event only when the object
  has an entry for it, so a "Look at" that was never set was not checked at all. `EventLinks.Find` (core) goes
  over every event of the object.
- **Stale function lists.** A script read again from disk had its autocomplete data made again; a pane's text
  copied into its script, and a room script, could keep the data of the old text. `ScriptAutoCompleteData`
  remembers the text it was made from and `AutoComplete.ConstructCacheIfStale` makes it again when the script
  holds another (the build's linking, `RunGameScriptChecks`, the room pass, the scan at a room's save).
- **The build** (`AGSEditor.LinkEventHandlers`, before `SaveGameFiles`): the game's objects (characters,
  inventory items, normal GUIs and their buttons, list boxes, sliders and text boxes) and the room loaded in
  its pane as one `LinkHandlersCommand` on the stack, which marks the room modified so that the save writes
  it; the grid and the panes follow (`McpServerHost.Changes_CommandRun`). The other rooms in
  `RoomsComponent.LinkAndCheckEventHandlersOfAllRooms`, the pass that loaded every room once for the scan and
  still does: linked directly and **only `data.xml` written**, since `SaveRoomData` also writes the component's
  image caches, which are the loaded room's (read at `SaveImages`; not run). The lines that write a
  `data.xml` existed four times in `RoomsComponent`; they are `ProjectRooms.WriteDataXml` (core). A room that
  cannot be written is a warning and the build goes on; the first build showed a message box there in the
  window (`AttemptToGetWriteAccess`), which the pass no longer calls.
- **The "not linked" warning stays** for the two cases that still reach it: the scan at a room's own save
  outside a build, and a room whose `data.xml` could not be written at a build.
- **Tests:** 27 new, 1242 in the editor's suite (1217 passed, 25 skipped). The rule for every kind of object,
  named and unnamed, and the button's generated name equal to it for more than 30 events; every empty event
  of every kind linked, a second run links nothing, a cursor event without an entry, another name left, a
  function that is another event's handler left, no prefix, another file, another case; the command: `Do`,
  `Undo` and `ProjectFile.GameFileIsCurrent`, its documents, on the stack with a save; the stale data; the
  room pass's model part on the sample's `data.xml`. Four deliberate wrong changes, each caught by two to
  four tests.
- **On the laptop** (`.compare/mcp64/runs-laptop/E*`, the build `.compare/mcp64/builds/evlink2`): `/compile` of
  the untouched test game links nothing and leaves the same project and built files as the build of
  `66a4a1e1a`; with handlers appended to `GlobalScript.asc` and two room scripts, 14 links on every kind of
  object, one line each, none for a name in another case, an event with another name, a function that is
  another event's handler and an unnamed hotspot, the names in the built game data, and a second `/compile`
  changes no file; the MCP `build` with a room in its pane: 16 information lines, `succeeded`, "Link 13 event
  handlers" as the last change and nothing unsaved, an `undo` and `save_all` empty the 13 events in the files
  again while the room that was not loaded keeps its three, a second `build` links them again; Build EXE from
  the window: the lines in the output panel, the names in the Events tab; a read-only `data.xml`: a warning,
  the build goes on; the 62 images under `Rooms` unchanged in every case; a room of XML version 4.0.0.27 that
  gets a link is written in the current form and builds. Parity against the editor of `pre-6.3`: the seven
  projects identical. `prepush.py --auto --quick` on the worktree's diff: the one selected stage passed
  (msbuild: the tools, `AGS.Editor.Full`, the editor's tests).
- **Size:** about 710 lines added and 200 removed in the product (15 files changed, 4 new: `EventLink`,
  `EventLinks`, `LinkHandlersCommand`, `ProjectRooms`), 745 of tests.
- **Not run, found and not fixed:** OPEN.md "F.8".

*PLAN.md's text of this task, moved here when the docs were trimmed (2026-12-06):*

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

### 6.3: the second slice's inventories and probes

2026-12-05, for the design of the MCP server's second slice (PLAN.md 6.3's note; the design report is with
the user, nothing of the slice is built): four read-only inventories and two probes, each by an Opus 5.5
agent, the design by Fable 5.2. Local: `.compare/mcp64/` (the model probes in `model/`, the window probe's runs
in `runs-laptop/`, its driver `probe64.py`).

- **A sprite's size is in the model.** `Sprite.Width` and `Height` of `Game.agf` against `sprindex.dat` and
  every sprite's header in `acsprset.spr`: no difference in the test game (70 sprites) and the two private
  games (1086 and 412). The native call the button resize uses returns the stored size without scaling.
- **A room's `data.xml` through a load and a save** (`new Room(node)`, `ToXmlDocument`, with and without the
  editor's fix-ups): byte-identical for 63 of the 64 rooms of the private games; the other loses an event
  entry without a function, which the writer leaves out. The test game's rooms are XML version 4.0.0.27 and
  are rewritten by the upgrade.
- **A room's `data.xml` changed on disk** (15 window cases on the laptop). *Not loaded:* safe: nothing lists
  it, `save_all` leaves it, opening the room shows it, a build compiles it. *Loaded:* the watcher's reload
  (`RoomsComponent.RefreshData`, `SerializeUtils.DeserializeFromXML` on the loaded room) assigns the room's
  own properties only; the objects, hotspots and areas are get-only lists that it does not visit, so a changed,
  added or removed object never arrives, and the room is not marked modified. The outside edit stays on disk
  until the next edit of the room, whose save writes the old lists over it without a word; answering No, or
  the preference "never", ends the same way. Through the server `save_all` and `build` raise the question
  during the call, answer it No and write over the file when the room is modified; `get_state` shows neither
  the change on disk nor a room modified in its pane. One write with the editor active asks twice.
- **The inventories** (read, not run): what each component does at a create and a delete (the pure kinds:
  characters, inventory items, GUIs, controls, views with loops and frames, cursors, audio types, room objects;
  with files or native code: dialogs, fonts, font files, audio clips, translations, rooms; a delete renumbers
  the others for every kind but views and rooms); the Events tab and custom properties; the room model and
  pane (the model part of a room is XML only; no model setter marks a room modified; the pane's layers cache
  their items); a dialog's rename, a button's image, the properties hidden by an object's state, folders, the
  menus. What they found wrong: OPEN.md "6.3 MCP, the second slice's inventories".

### 6.3: the MCP server's second slice

2026-12-06, PLAN.md 6.3's note: designed and reviewed by Fable 5.2 (the design report with eight choices as
code, each with a line range and a "stop here"; the user took the recommendations after F.8 was built first),
built by Opus 5.5 agents (`high`), one per cut, in the worktree of F.8; a second Opus 5.5 agent ran the window
cases, the parity and the probes on the laptop, a third played a client on a copy of a private game.

- **Cut 0, the small refusals.** A `set` that hid one of its own properties (`{MovementSpeed,
  UniformMovementSpeed: false}`) looked the property up again after the command was on the stack and threw:
  `PropertyAccess.Named` is the one lookup, whatever the object's state shows. `describe` lists a property
  that the state hides (`hiddenNow`), `get` returns it, `set` takes it, and writes such values after the
  others, so that the switch and its value can come in one call in any order (X speed before "uniform off"
  had left the Y speed at 0). A button's `Image` gives the button the sprite's size from the model
  (`EditRules.Applied`; the GUI editor's handler calls it in place of the native call: with several buttons
  whose old images differed the old handler threw a null reference, run on the laptop; now nothing is
  resized there). A `list` entry of a folder-based kind has its folder. `TestProject` copies the sample's room.
- **Cut 1, rooms as documents.** `ProjectRooms` (core): `Open` (one instance per number in `Game.HeldRooms`;
  the load's model fix-ups, moved from `RoomsComponent`), `SaveData` (the pre-save checks and the name check,
  moved), `RefreshFromDisk`, `Conflicts`, `Drop`. The pane adopts the held instance
  (`LoadNewRoomForEditing`); "No" at the pane's save question drops a modified room and cuts the stack's
  history (`CommandStack.ForgetHistory`). `Room.Modified` is the one mark: a command sets it at `Do` and
  `Undo`, the pane as before, **a read never** (the first build of the cut marked a room whose file was in
  another form, so a `get` would have made `save_all` rewrite it: reversed by the supervisor; the upgrade of an
  older room is computed again at each read and reaches the file when the room is saved for a reason). The
  save writes the held rooms that are modified. `EntityPaths`: `Rooms/<n>` and its five lists; a room's
  description names `Game.agf` and the room, `DebugOnly` `Game.agf`. `EditRules`: the number and the mask
  resolution refused, an object's and a hotspot's script name checked at the edit, for the grid too (it took
  a duplicate and the save refused), the description into the game's room entry. The watcher's reload reads
  the whole room into the pane; the server's refresh reads an unmodified room again and lists a modified one
  whose file changed as a conflict; a watcher's question is not asked while a server call runs. The server's
  `build` refuses what `save_all` refuses (it saved over a `Game.agf` changed on disk since the first slice).
  A cursor's name and event fields change what every held room would write: that command marks them. **Not
  done, by the builder's reasons:** F.8's links of the rooms that are not held stay written at once, since
  linking them in the build's command would turn a read-only room into a failed build and rewrite every older
  room at the first build of a session.
- **Cut 2, events and custom properties.** One enumeration of an object's events
  (`GameObjectEvents.EventsTabProperties`; the Events tab, the build's scan and `PropertyAccess` read it); a
  cursor event's row writes by the event's UID and an empty text removes the entry, in the grid too (it stored
  an empty entry that the next load dropped: `Game.agf` differed across a save, a load and a save). `describe`
  gives each event's signature, default name, script file and whether the script has the function (a room's
  script is read for it and not kept); `event:<name>` reaches an event named like a property. Custom
  properties: `<entity>/Properties`; the command's undo restores the stored entry itself; a Boolean whose
  default is the empty text no longer stores "0" for false (the grid alike). `set`'s result has `alsoChanged`.
- **Cut 3.** A dialog's script name: the file move is the core's (`ProjectDialogs.MoveFilesToCurrentNames`,
  the names on disk kept with the dialog), `EditRules` refuses a name whose files are on disk and a leftover
  `.bkp` before anything moves, a move that fails part-way is put back; the old handler, with a file in the
  way, deleted both of the dialog's files and threw (run with its code, and in the window with the build of
  `66a4a1e1a`: only the two `.bkp` copies stay). "Undo: ..." and "Redo: ..." in the File menu, without a
  shortcut; an undo or redo is refused when a property no longer holds what the command wrote. F.8's links
  hold their event's row (an undo after a cursor's rename threw). A room back at its saved state is not
  modified any more, except the pane's room.
- **What the laptop found in cut 1 and its fix:** a reload started by a file change while the editor was
  the active window left the editor without its room pane and deaf to Ctrl+S and close, 4 of 4 runs: the
  watcher's thread waited (`Invoke`) for a reload that disposes that watcher. It now posts the reload
  (`GUIController.BeginInvoke`) and drops the further events of one write: 6 of 6 runs on the final build, one
  question each. The fix was made on that reading; no dump of the stuck process was taken.
- **A client's session** (an Opus 5.5 agent with a command line MCP client, on a copy of a private game of 54
  rooms and 1086 sprites, from the server's texts only; 225 calls, 7 to 60 ms each, a build 2 to 5 s): no
  crash, and what it used in earnest worked; rooms it only read stayed byte-identical, the room it changed
  differs where it changed it. What it found, fixed the same night: one edit of `Game.agf` put back to the
  same bytes blocked every save and build for the session (a stamp is length and write time): a file whose
  stamp differs but which holds what a save would write is not changed (`FileStamp.ChangedSince`, for
  `Game.agf`, a dialog's `.xml`, a room's `data.xml`, scripts); a room read again cut the undo history without
  a word: results have `roomsReadAgain` and `historyCut`; the texts did not say that a build links across the
  whole project (its first build linked 13 events in 8 rooms it had not touched, written at once); a kind's
  note was repeated on every row of `describe` (a room's `describe` on the sample: 15,197 characters before,
  10,531 after); reading one room took about 90 calls: `list` takes `properties` and gives those values per
  entry (the supervisor's addition, not among the user's choices). With it: a room in an older form was never
  "back at its saved state" (seen on the laptop): a held room keeps a hash of what it would have been written
  as when it was read or saved.
- **Tests:** 1429 in the editor's suite (1404 passed, 25 skipped; 1242 after F.8). The sweep sets 2573
  properties, events and custom properties on 417 objects, the room's among them: set, undo: the files are
  current; the walks got an abandon step and an outside write of a room; grid parity on each room entity
  type, the Events tab's rows and custom property sub-rows, under `en-US` and `it-IT`. Each cut's tests were
  checked by deliberate wrong changes (three or four a cut).
- **On the laptop** (`.compare/mcp64/runs-*-laptop`): after every cut the parity against the editor of
  `pre-6.3` on the seven projects, identical each time, and the cut's window cases: every pair of the grid
  with Ctrl+S against `set` with `save_all` left byte-identical folders (a button's image, also against the
  old build's grid; a room property, an object, a hotspot, the room in its pane and not loaded; events;
  custom properties; a dialog's rename, also against the old build); the fifteen outside-edit cases of the
  probe again: Yes and "always" bring the whole room back, the server reads an unmodified room again without
  a question and refuses a conflict; F.8's build cases unchanged. `prepush.py --auto --quick` after cut 1,
  after cut 3 and after the fixes: the selected stage passed (msbuild with the editor's tests). On the last build with the fixes: the put-back of `Game.agf` and of a room in both orders, the older-form room after a set and its undo, `list` with values, a touched script, one regression case of each cut and the parity, all as expected; the client's second session on that build confirmed its findings fixed but one: a file put back while the editor holds an unsaved change of that document stays "changed" (the texts now say when a put-back clears; three strings changed after the last window run).
- **Behavior that changed in the window:** a duplicate script name in a room is refused at the edit; a
  cleared event cell leaves no entry; after "No" to the reload question (or with the preference "never") the
  next save reads an unmodified room from disk anyway, so the outside edit is kept, where a later save
  destroyed it; a dialog's rename onto existing files is refused.
- **Size:** about 2,780 lines added and 680 removed in the product (cut 0: 162, cut 1: 970, cut 2: 591,
  cut 3: 721, the fixes: 428), 3,940 of tests; the estimate was 1,270 to 2,200, with a stated reserve 1,650 to
  2,850. Cuts 2 and 3 came out above their own ranges (the one enumeration of events and the texts; the
  put-back of a dialog's failed move).
- **The user's client on the real game (2026-12-06) and round 3.** Their Claude Code session ran ten steps on
  the real game with the final build. Its conversation still held the first slice's tool texts (the bridge
  served the new ones: an example it quoted exists only in builds before the first slice's commit), so part
  of what it reported as untold is said by the texts: a room's script that is not named among the scripts
  read again, `nullable`, a value kept in its range, the other controls of a z-order change. Fixed from its
  report and from the user's notes on the cost in tokens (`refs/wip/mcp2/r3`; 201 lines added and 110
  removed in the product, 293 of tests; 1440 tests, 1415 passed, 25 skipped): the sentence of a history cut
  is a member of the structured result (`historyCutNote`: Claude Code showed the structured result alone); a
  `set` that links an event says whether the script has the function, one of a property that the object's
  state hides after the call marks it `hiddenNow`, one that changes nothing gives what the properties hold
  (`values`); every result names the documents in conflict while there are some (`conflicts`); an event that
  runs no function is `null` in every result (the model's null or empty text stays as stored); the refusal of
  a file changed on disk gives the order: the old bytes back first, then undo and redo (the client had undone
  first: the room, then without changes, was read again, the history cut, and an unrelated unsaved change
  could no longer be undone). `describe` takes `properties` in place of `property` (a single name gives its
  whole list of allowed values), a kind's note is one sentence (1355 characters to 730 for all kinds), and
  `list` leaves out an empty name and folder and gives the entries' type once (`entryType`; the entries became
  the rows of a table in round 5): 1000 sprites
  with two values on the copy of the real game went from 121,078 characters to 95,766. Three deliberate
  wrong changes were each caught by a test. Run in a real editor on the copy of the game (each fix's call;
  the put-back in the order the refusal gives clears the conflict and leaves the file as it was);
  `prepush.py --auto --quick` on the laptop passed and the parity against the editor of `pre-6.3` is identical on the seven projects.
- **The client's rerun in a new conversation, and the texts under a client's cut.** With the current texts every
  result told the client what it needed, and the put-back worked. Claude Code had cut the server's instructions
  at 4,096 characters (they were 4,120 after round 3; the last sentence was lost): the instructions are 3,764
  characters now and `set`'s description 3,871 (it was 4,590), and a test keeps every text under 4,000. Made
  exact: the undo and redo after a put-back are needed only while `get_state` still lists the file (a put-back
  that restores the file's time clears at once, as the client's did); a history cut counts a change already
  undone; `scriptHasFunction` looks for the name and does not compare the parameters; `get` without
  `properties` is the short way to an object's names, the events too (`refs/wip/mcp2/r4`; 1441 tests, 1416
  passed; `prepush.py --auto --quick` on the laptop passed; no parity run: texts and one test). A third run of
  the client on that build, again in a new conversation: no text arrives cut, every step works as the texts
  say (the put-back with a new file time needs the undo, as told; a room read again cuts the history only
  when the history holds a change of it), and nothing it needed is missing. What it still finds costly: a
  whole `get` of an object (half of it events) and a long `list` with values, about 45 tokens an entry.
- **The cost round (round 5; the user: "commit after a cost round").** The client had measured where the
  tokens go: the texts a client loads at its start, a whole `describe`, a long `list` with values. `list`
  returns a table (`columns`, and one array per child in `rows`; `type` is a column only when the children
  differ, `id`, `name` and `folder` only when a child has one; `entries` is gone): 1000 sprites with two
  values on the copy of the real game are 50,992 characters (121,078 before round 3, 95,766 after it). The
  instructions and every description were written again, each rule said once and where a client reads it
  when it needs it: the instructions 2,391 characters (3,764), the descriptions 11,468 together (16,038),
  the whole tool list 15,694 (20,435); a test holds the instructions under 2,600, a description under 3,000
  and all of them under 11,500. The steps to clear a file changed on disk are in the refusal alone, with one
  clause in the instructions; `get_state` no longer says that a room brought back to its saved state is
  unsaved no more (it still is so). 1446 tests (1421 passed, 25 skipped), two deliberate wrong changes
  caught; run in a real editor on the copy of the game; `prepush.py --auto --quick` on the laptop passed and
  the parity is identical on the seven projects. The user's client then ran once more on that build, in a new
  conversation: the shorter texts and the table served every step and it misread no cell; what still costs
  is a whole `describe` and a long page of a list (a page of 200 sprites is about 10,200 characters).
- **Left, found and not run:** OPEN.md "6.3 MCP, the second slice".
- Local: the design `.compare/mcp64/design.md`, the briefs `.compare/briefs/brief-mcp2*.md`, a patch and a
  snapshot ref per cut (`.compare/mcp64/cuts/`, `refs/wip/mcp2/*`), the laptop drivers and the client's log
  in `.compare/mcp64/`.

### 6.3: the MCP server's tool `compile`

*2026-12-06.* The server's `build` is the editor's Build EXE: it packs every selected build target and deletes
the last built game first. A client that only wanted to know whether the game compiles had nothing lighter;
the user asked whether a normal compile was missing, and it was. `compile`, a tenth tool, is what Run (F5)
does before it starts the game, without starting it (`AGSEditor.BuildGameForRun`, through
`IProjectFrontEnd.BuildForRun`): the same steps before the build tool (the links of event handlers, the
save, the checks), then `agsbuild --data-only` into `_Debug`; the scripts and rooms that changed are
compiled again, nothing is packed and no build target is touched. `build` and `compile` are one function in
`ProjectTools` with the front end's call and the words of the refusals given to it: the same result, the
same refusals (the game runs; a file changed on disk).

- 49 lines added and 17 removed in the product, 137 of tests (8 new; 1454 tests, 1429 passed, 25 skipped);
  two deliberate wrong changes caught (`compile` calling the Build EXE, `compile` not refusing a file changed
  on disk). The descriptions are 12,078 characters together (the bound is 12,200 with the tenth tool).
- In a real editor on the copy of a private game of 54 rooms: a compile with nothing changed took 2.8 s and
  left `Compiled` as it was; a script error put in from outside came back as an error with its file and
  line in 2.5 s, and the next compile, the script put back, succeeded. `prepush.py --auto --quick` on the
  laptop passed. No parity run: no load or save code changed.
- Left: OPEN.md "6.3 MCP, the tool `compile`".

*PLAN.md's text of this task, moved here when the docs were trimmed (2026-12-06):*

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

### 6.3: the MCP server's third slice

Pictures and sprites (2026-12-06; rules: EDITOR.md "Sprites"; open items: OPEN.md "6.3 MCP, the third slice").

**Measured before the design.** A client (Claude Code) shows a picture of up to 1932 pixels a side as sent, shrinks
a larger one without a word, re-encodes a PNG over about 500,000 bytes lossy, shows transparency as white, and
drops a result's text when the result has `structuredContent`; about 200 numbered cells read well, a 6x10 digit
font reads cleanly. In a real editor: an import is memory only until a save; undo by removing the sprites leaves
the saved files equal but the 4-byte file ID; putting a sprite's old pixels back through the replace call was
lossless on every sprite of three games, but a 32-bit alpha sprite imported with a corner's color as transparent.

**The sprite file against outside writes.** The editor reads sprites by the offsets of its load, through a
buffer, and `fopen` let another program write into the file. Measured: a sprite read while a foreign file was on
disk stayed in the cache after the old bytes were put back, and the next save wrote it into the project; reading
every sprite then crashed the editor twice of two tries; a save with the foreign file still there wrote 67 empty
slots in one run and a 21.6 GB file from a 13 KB one in another, each reported as saved. Decided: the editor's
open denies write sharing (no stamp guard: it would refuse the save, not the poisoned cache). With the hold every
write from outside is refused; reads, copies, the editor's save, reload, recreation from sources, the load of a
16-bit game, `build`, `compile` and Run work as before, and a second editor refuses the project by itself.

**Built**, each its own commit:
- `[delete]` and `[move]`: `SpriteSheet.cs` to the core, without its one method that named `Bitmap`.
- The hold (`reset_sprite_file`); a file that another program has open for writing at the load is read without
  it, since a failed load replaces the sprite file by an empty one.
- The save's fallback to temporary files could never reopen its file (`OpenAsset` takes no full path): fixed.
- `Common`: `SaveSpriteFile` returns the error of a sprite it cannot read instead of writing an empty slot, and
  `LoadRawData` refuses a size or an offset past the file's end; the editor deletes its half-written temporary
  files. Upstream has the same code.
- The store, `acsprset.spr` in `get_state`'s `unsaved`, `picture`; `import_sprites` and `replace_sprites` with
  their commands; `LoadNewSpriteFile` clears the native "modified" flag.

**Verified.** The editor's suite (1528 tests); the full `prepush.py --auto` on the `Common` change; in a real
editor on the test game and a private game: every outside write refused with the hold, the three callers of
`ReplaceSpriteFile` the same with and without it, a cut sprite file refused by a save that names the sprite, and
with the tools: import, undo and save equal to the files before; redo and save equal to the first save; replace,
undo and save equal to before; a 56-sprite page in 170 to 335 ms.

**Not verified:** the picture in a real client; the sprite manager's pane during a command; an 8-bit sprite of a
32-bit game through an undo; the in-use refusal in a window.

### 6.3: the MCP server's `create` and `delete`

2026-12-06; rules: EDITOR.md "Making and deleting elements" and "The MCP server"; open items: OPEN.md "6.3 MCP,
`create` and `delete`" and "6.3 MCP, a command whose object was deleted in the window".

**Before it: a command's object deleted in the window.** A window delete is no command, so an undo wrote into an
object the game no longer held. A command now checks `EntityPaths.Holds` (by reference, in the path's lists) before
an undo or a redo writes, and throws `ObjectGoneException`; `CommandStack` cuts its history and the error says so.

**Decided by the user:** the window's New and Delete call the same core functions for the model part and stay off
the undo stack (the other option, the window's edits as commands, is not built).

**Built**, one cut:
- The list rows of `EntityPaths` got `New`, `Insert` and `Remove` (renumbering inside, `ListPlace` for the place)
  for characters, inventory items, GUIs, a GUI's controls, views, loops, frames and a room's objects. Moved into
  them from the components: the IDs of the others, a control's z-order, a view's ID kept and freed, the three GUI
  settings that name a GUI by its ID, the view usage report, a new frame's image; the color remap functions went
  from `ColorMapper` to `GameColors`.
- `ListChangeCommand`: a create makes each element as the editor's New does and writes its values through a
  `SetPropertiesCommand`, a refused value takes every element of the call out again; a delete is refused for the
  player character and a view in use; an undo puts the same objects back at their places and IDs.
- The tools `create {path, type?, folder?, values}` (one element or a list of them, one undo step) and
  `delete {path}` (the result names what was renumbered and which settings changed). Their texts were paid for from
  `set`'s description and the instructions: the bounds of `NoTextIsLongerThanAClientShows` did not move.
- The window: the components' New and Delete call the rows; `BaseComponent.ListChangedByCommand` lets the tree and
  the panes follow a command. New in the window: the player character's delete is refused.

**Verified.** The editor's suite (1,575 tests; on the laptop through `prepush.py --auto --quick`, with the tools); wrong changes made on purpose were caught (two for the liveness check, five for the lists). In a real
editor on the laptop, by saved folders: the window's New against the tool's `create` for a character, an inventory
item, both GUI types, a view, a loop, a frame, a drawn button and a room object; the window's delete against the
tool's and against the editor of `pre-6.3`, the GUI settings included; the refusals; the tree, the panes, the
General Settings pane and the room pane's layers after `create`, `delete`, `undo` and `redo`; the history cut after
a window delete; a user's session with a reopen.

**Not verified:** OPEN.md's "Not run" of the two lines above.

### The push of 2026-12-05 and the start of phase 6

- **Pushed:** `949e2eaf6..770dfa6f3` (39 commits: 4.4 for the graphics drivers, 4.5 batch 10, the debug-only
  rooms, F.4, F.5, F.6) after `prepush.py --auto` on the laptop: every stage passed (996 s; Linux 1710 tests,
  five solutions and the Editor's NUnit). The tag `pre-phase-6` is on `770dfa6f3` (local).
- **CI on it:** the full run (`ci.yml`, `full=true`) passed, 26 jobs; `macos.yml` passed, the engine and the
  arm64 tools, the first macOS build since 5.11 (2026-11-16). `verify.yml` failed in "Linux (GCC)", in the
  step "clang-tidy on changed lines": batch 10 changed comment lines of `Common/util/smart_ptr.h`, which
  includes `<unknwn.h>`, and clang-tidy with the GCC database could not analyse it (the other 236 files were
  clean). The local tidy stage runs with the MSVC database, and `linux_jobs.sh` leaves clang-tidy to it: a
  header of another platform is what the two differ in.
- **Fix** (`6f1d21cdf`, not pushed: the user had asked for one push): `tidy_diff.py` leaves out, and lists, a
  header without a source of its own for which the build's header check has no stub although it checks the
  header's directory. Tried on the MSVC database and two copies of it (without the stub, without any stub);
  not run with a GCC database.
- **Corpus:** the two private AGS 4 games resaved with the editor of `pre-6.3`, twice each: `Game.agf` is
  rewritten with the same bytes as the input, nothing else changes.

### The docs trimmed for agents: history moved out

2026-12-06: `AGENTS.md`, `STYLE.md`, `OPEN.md` and PLAN.md's finished tasks were trimmed of history, dates and
repeated facts; the editor's rules went into a document of their own, `docs/refactor/EDITOR.md`. History that no
other entry held was moved here:

- **Shared helpers** (STYLE.md "Shared helpers", `Script/check_helpers.py`): four reviews of upstream PR #3190 asked
  for the same thing: a private `UnescapeText` next to `StrUtil::Unescape`, `EscapeText` and `EscapeUnescapedQuotes`
  that belonged in `StrUtil`, a second `WriteTRA` next to the first.

*PLAN.md's "Next up" as it stood before the trim (its introduction and rows 0, 1 and 1a):*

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

| 0 | **Phase 6, the editor.** Done 2026-12-05: 6.0 step 1, 6.6 (the tests, `/resave`, `compare_projects.py`), 6.3 cuts 1 to 4 (`AGS.Editor.Core`: the upgrade, the load and the save run in the core, 908 editor tests, parity with the editor of `pre-6.3` on the test games and the private corpus). **By the user:** a run of the editor by hand (open, the upgrade wizard on an old project, a save). **No push yet** (the user, 2026-12-05): phase 6 goes further first, since its local history may still be rewritten; `6f1d21cdf`, the tidy fix for the red Verify run, is the first of the local commits. **Decisions waiting** (each written out where named): 6.0 step 2, abstract or move the plugin surface (PLAN.md 6.0); the unreachable upgrade steps, delete or move (OPEN.md "3.4-2"); 6.1's `net48`, the laptop's .NET SDK component and a probe branch for the CI steps (PLAN.md 6.1); what the editor does with a file it cannot read (PLAN.md 6.5); the rooms' optional upgrade step (OPEN.md "6.6"). 6.10 (the save question only when a save would change something). **The three dialog defects of OPEN.md "6.10 inventory" were run (2026-12-05): all confirmed, in the fork and in upstream's editor, and fixed here the same day by the user's decision (LOG.md "The dialog defects of the 6.10 inventory"; `b21ca22b9`, `7f4efbe20`, `5dd8d4e91`); upstream is U.11; a speech numbering that ends with an error stays as it is.** **Done 2026-12-05: the first slice of the MCP server** (PLAN.md 6.3's note, LOG.md "6.3: the MCP server's first slice"): the pipe and the stdio bridge (`AGSEditor.exe /mcp <project folder>`), `get_state`, `list`, `describe`, `get`, `set`, `undo`, `redo`, `save_all`, `build`, a command stack that a save marks, the scripts read again from disk. Two sessions of a real client (Claude Code in VS Code, on a private AGS 4 game) were run the same day and what they found is fixed. **Built 2026-12-06: F.8** (the editor links event handlers by their default names at a build, PLAN.md F.8) **and the server's second slice** (PLAN.md 6.3's note, LOG.md "6.3: the MCP server's second slice"): rooms as documents, events and custom properties, a button's image, a dialog's script name, hidden properties, undo and redo in the File menu. The user's own client ran on the real game (2026-12-06, with the first slice's texts in its conversation); its findings and the user's notes on token cost are fixed (round 3, LOG.md). Two reruns of the client in new conversations confirmed them. A cost round followed (`list` is a table, the texts are about a third shorter), and the commits. **Decided by the user (2026-12-06):** a Build EXE that fails behaves as the editor's does. **Next:** the server's third slice, design first: pictures and sprites (a sprite and a contact sheet of sprites as pictures, an import from a file or from a sheet's rectangles, a replace from a file: OPEN.md "6.3 MCP, the second slice"), then `create` and `delete`. The tool `compile` followed the same day (what Run builds before it starts the game, without the build targets: LOG.md "6.3: the MCP server's tool `compile`") | The safety net exists and the first moves hold; the load and the save are in the core | Fable 5.2 designs and reviews; Opus 5.5, `high`, builds in a worktree (`.compare/helpers/60/` has the build, parity and smoke helpers) |
| 1 | **4.5 + 3.6 on what had no comment pass**: batches 9 and 10 are done (2026-12-02 and 2026-12-03, LOG.md "Batch 9", "Batch 10": every file outside the compiler, the tests and `Plugins/agspalrender`, under the new comment rules; findings OPEN.md "4.5 batch 10"). The tests get no pass of their own (STYLE.md "Tests", 2026-12-03: their comments are fixed when a test is edited; their TODO/FIXMEs, stale names and camelCase locals were cleaned the same day). Left: `Plugins/agspalrender` (after 7.2), `Engine/gfx/ogl_headers.h` (50 lines), and the compiler (`Compiler/`), which waits for a plan by function groups. Files without a pass: `.compare/helpers/b10/untouched.py`; brief `.compare/briefs/brief-45-batch10.md` (agents never run `prepush.py`) | Comments that say what a declaration's signature does not, nothing for the obvious (STYLE.md "Comments", 2026-12-02) | Sonnet 5.5, `medium`, parallel subagents, Opus 5.5 supervises; the compiler's plan Fable 5.2 |
| 1a | **F.4 Directional walking** (the user, 2026-12-04): steps 1 and 2 done and committed 2026-12-04 (not pushed); left: a run in a game, the auto-test case with the test game's next release | A game played with a stick; the design is done (WALK-DIRECTION.md) | Opus 5.5, `high` |

### Open items from finished tasks

The open items are kept in [OPEN.md](OPEN.md) since 2026-11-23, the one list of them. The items that this section held
(moved from PLAN.md "Next up" on 2026-11-07 and grown by the tasks up to 5.12 step 3) were checked against the code
that day: the open ones are in OPEN.md, the closed ones are recorded in their tasks' entries above ("Closed since"
lines, with the commit or the test).
