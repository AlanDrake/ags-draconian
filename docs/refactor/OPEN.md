# Open items

What finished tasks left undone, one line each, with the task that left it. Details are in [LOG.md](LOG.md)
(search the task's name; its "Found, not fixed" and "Left open" lines). An item that a later task closed is
deleted from here. "Not re-checked" marks an item taken from LOG.md as it was written, not looked at in the code
since. Decisions that are settled are rules, in [PLAN.md](PLAN.md) "Decisions" or `AGENTS.md`, not
items. [PLAN.md](PLAN.md) "Next up" says which tasks are next.

## For the user to decide

- 5.15: whether the compares before the script VM's `switch` stay. On the one machine measured, the `switch`
  mispredicted on Windows and not in the Linux VM; the compares cost nothing measurable with GCC
  (docs/performance/script-vm-decoded.md).
- 5.15: a decoded call into the engine as the next step. The import's function is written into the code at load,
  and the push, count, call and drop sequence runs as one instruction; about 12–18% of executed instructions
  prepare such calls.

- 5.1: `NoMultiLoopRepeat` is a `CHECKME`: retire the script variable (still `GameState::NoMultiLoopRepeat`, script offset 72)?
- 5.1a: the blocking rectangle's shape.
- 5.11 step 1: whether an 8-bit game's preload image is meant to be drawn with the all-black palette that the Direct3D and OpenGL drivers hold at the first start (`SetStartingPalette` runs after `show_preload` in `engine.cpp`; read in the code, not run).
- 5.12 step 2: the 0.25 ms that starting the baseline game adds to a save is kept and waits for a review (PLAN.md L.4).
- 2.10b: the header moves that the two compile-time trims proposed (small, each frees about 80 translation units): `CursorRole` out of `mouse_cursor_def.h` (80 translation units would lose it through `game_def.h`), the `HGameFileError` typedefs out of `main_game_file.h` (77; it also frees `guimain.h` and `cc_script.h` from `game_def.h`), `QueuedAudioItem` held by value in `GameState` (it brings `soundclip.h`), `util/keycode.h` in `game_state.h` for one inline helper (131), `screen.h`'s include of `game_state.h`; `game_context.h` still includes `game_def.h` for `MAX_OPTIONS`, `RGB`, `COLOR_MAP`, `SpriteInfo`, `GameDataVersion` and the GUI types (29 units see both headers and name no definition member).
- 5.2: the signature fixes that the tags of 5.2 step 2 mark (each a behaviour change).
- 3.4-4: a script API level floor for 4.0 projects (the editor and `agscc` refuse levels below v399 or v400); it frees the gated registration, four runtime switches and the `SCRIPT_API_v3xx` gates in `agsdefns.sh` (298 mentions below v399, 324 below v400), costs a C3 change and needs a clear error for an existing project; the way up is L.2.
- 3.4-2: the editor's project upgrade steps below the 3.99.99.01 floor are unreachable and kept for L.1 (`UpgradeGameCommonTask`, `ScriptsComponent`'s `SetRestartPoint()` step).
- 0.4: the CodeQL setting, `D3DCOMPILER_47` on Windows 7, the macOS 10.9 deployment target.
- 2.9: whether the `_deps` caches of `analysis.yml` go (not re-checked).
- 3.1: the local branch `ags4-framescript` (`5fb51ad7d`, an experiment on frame sounds, on no other branch): delete it?
- Sprite placement (long-term testing by the user): the software renderer's scaling, hit tests on the truncated scaled size, truncated frame offsets, a camera stretch by integer maths.
- 5.11 step 3: the script data of a module that the save lacks stays the running game's, so its pointers hold handles of the replaced pool.

## To fix (the task that takes it)

- 1.5: 87 narrowing conversions in `Common` (MSVC's C4244 and C4267 are off there); the other directories are not warning-free.
- 1.4: the `ReadAllData` wrappers drop `ReadFields`' error, so an invalid value or an unknown element under `UnknownElements::Fail` goes unreported there.
- 1.3: `Pathfinding::FindNearestWalkablePoint`'s 3.6.2 search misses the bottom row of a square that the mask's top cuts (disabled test `NearestWalkablePoint.DISABLED_FindsTheClosestPixelNearTheTopEdge`; a fix moves characters in existing games); the script's `String.Format` accepts `*` in a placeholder and passes it to `snprintf` (`script_api.cpp`); `GUIControl::IsOverControlImpl` adds the leeway to the left and top only; `GraphicSpace::WorldToLocal` truncates; the Repeat flow of a `MoveList` never shows its last point (pinned by `MoveList.RepeatStartsOverAtTheEnd`).
- 1.3, not re-checked: the joint RTTI matches types without a layout check and never resets; a scaled graphic's bounding box spans the corner pixels' origins; `ccCompileText`'s section-name condition is inverted (also upstream).
- 1.5: `Memory::ReadInt64`'s strict-alignment branch (`Common/util/memory.h`; compiled only where `MEMORY_STRICT_ALIGNMENT` is set) sign-extends bit 31.
- 2.3: `Engine/game/world/character.cpp`, `Engine/main/update.cpp`, `Common/gui/guiinv.cpp`, `Compiler/script/cc_compiledscript.cpp` and three plugins stay on `<math.h>`/`<stdlib.h>`, because `<cmath>` picks other `abs` overloads.
- 2.9d: `Windows/setup_ags_build_deps.bat` still builds the x86 libraries and downloads the x86 redistributable.
- 2.5 (the `format` stage): nothing checks `#pragma once` (the two `resource.h` files of Visual Studio's resource editor lack it).
- 2.10b item 1: `tools_test` links `common`, any time.
- 3.4-1: constants left behind: `GUI::DataVersion`, always-on behaviour switches, three dialog option offsets, `FindNearestWalkablePoint`'s old method.
- 3.5: `stream.h`'s big-endian branch does not compile; the `DEBUG_SPRITECACHE` and `DEBUG_PATHFINDER` builds fail; `= delete` or keep the unused copy/move members (`RoomDef` and `RoomStruct`'s conversions from it, `OpenAlSource`, `SDLDecoder`, `Bitmap::operator=`); leftovers that are constant now (`RunEventInModules`' last parameter, the write-only `SPRCACHEFLAG_LOCKED`, `DebugManager::_freeGroupID`).
- 5.2: `Walkbehind_SetBaseline` does not set `Room::WalkBehindBaselinesChanged`, its older twin `SetWalkBehindBase` does; six script API methods only forward to a flat function (`Game_Pause`, `Game_Resume`, `Game_GetSpeed`, `Game_SetSpeed`, `Character_SayAt`, `Walkarea_SetScaling`; only `Game_Pause` re-read); `GUIControl.OwningGUI` is bound with `ScManagedBy<ccDynamicGUIControl>` where it returns a `ScriptGUI *` (probably a defect, kept by its tag).
- 5.3: the host half of `asset_helper.h`; the layering baseline still holds 92 includes (`main/game_run.h`, `plugin/plugin_engine.h`, some `debug` and `util` files), which later tasks take.
- 5.1: `util/timer.cpp` is frame pacing that needs the host (five lines of the layers baseline) and belongs in the host ring.
- 5.1: `Game_ChangeSpeechVox` and `ResourcePaths::VoiceAvail` keep two meanings of "voice available" (`EngineServices::VoiceAvail` is the one the game reads).
- 5.1: `debug/debugger.h` brings its `DBG_*` macros to the includers of `engine_services.h`.
- 5.1: `move_object` on an object that is already moving leaks its move list and leaves `Object.MotionPath` on the earlier path; `GetObjectIDAtRoom` tests against the scaled size.
- 5.1: `UpdateOverlayState` calls `ScreenOverlay::SetSpriteNum` for every animating overlay on every frame (resets its image, marks it changed).
- 5.1: `Game::LoadedDataVersion` is not the data version that the pre-read already holds (TODO in `game_context.h`) only because `--tell data` prints it after the pre-read, when it is still undefined.
- 5.1 step 3: `GameDef`'s private members (`_gameResolution`, `_relativeUIMult`) sit in the middle of the struct, kept so that the fold of the old base changed no offset.
- 5.1a step 2: `WriteMainBlock` (`Common/game/room_file.cpp`) writes an uninitialised 4x4 stand-in buffer for a room without images, so two writes of such a room differ; `walkbehinds_cropout` indexes the walk-behinds' 16 entries with a mask value up to 255, unchecked; `Walkarea_GetScalingMin/Max` return the stored `ScalingFar`/`ScalingNear` as they are (to look at when the scaling is next touched); `check_build_lists.py --build` on a tree with the precompiled header may report its `cmake_pch.cxx` entries (not re-checked).
- 5.1a steps 3 and 4: `AudioClipDef::IsRepeatingByDefault` is a `char` used as a boolean; `GameDef::IsSpriteValid` has no caller but tests (`Game::IsSpriteValid` is the one used); the comment of `RunAGSGame` in `Editor/AGS.Editor/Resources/agsdefns.sh` still says it transfers gameplay into another game (the header is edited with a script API change only); `Script/use_context.py --check` reads a function template with default template arguments as "use outside a function" (not re-checked).
- 5.1a step 4a: every room of a private AGS 4 game logs `ResolveScriptPath: failed to find a match for: $SAVEGAMEDIR$/...` in the corpus run; not compared with an older build, not re-checked.
- 5.11 step 2: a forced dispose of `ScriptDynamicSprite` leaves its sprite in the set (`unload_game` relies on the cache's reset, `EndGame` frees the set); `ScriptVideoPlayer::Dispose` ignores `force`.
- 5.11 step 2: the inventory items' sprite callback runs under the item's index; a text-window GUI is registered with the plain GUI manager when the save's pool lacks it; the script shader names are never made unique; the engine's exit code is 0 after an error; both Direct3D drivers log "Not all of the Direct3D resources have been disposed" (reference count 1) at the end of every run, the auto-test game's included (the log lines are in `ali3dd3d.cpp` and `ali3dd3d11.cpp`; the count is not re-checked).
- 5.11 step 3: two `SetGameOption` values change nothing; no save holds a non-blocking video; `StandardGuiTextHeight` at the first start is computed in `StartGameValues`, before the configured translation's font override is loaded; a restore keeps the save's `NormalFont`, `SpeechFont` and alignments, so a save made under one translation has the first one's under another (the last two not re-checked).
- 5.12 step 1: a whole save (`kSaveCmp_All` holds `kSaveCmp_ObjectSprites` too) appears to write the "Dynamic Sprites" block twice, 19 bytes in the measured saves (read in the code, not run with sprites); `AddRecordType<T>` on a schema that holds T as a part returns the part, so a nested whole record of that type would be written against the part's schema (no block does it); no list of all the field tables exists, `SaveSchema.NoTwoTablesShareAName` checks the blocks' tables only.
- 5.12 step 2: `SaveGameState` returns nothing, so `SaveGame` reports success when a block's writer failed (`SavegameBlocks::WriteAll`'s error is dropped); the one view of 84 that differs from a new game's in the measured save was not looked into.
- 5.12 step 3: an 8-bit game's palette background slots are replaced by a restore's room load (`SetPalRGB` or `CyclePalette` on them is lost; needs an 8-bit fixture); the plugins' "enter room" event runs during a restore's room load; a disabled object keeps its last frame offset for `Object.GraphicPosition`.
- 5.12 step 5: values still kept within 16 bits for the old format's sake (`StartObjectsFromDefinitions` and `StartEntitiesFromDefinitions`, `room.cpp`); `RoomRegionState::IsEnabled` is a `char`; `RestoredData::RoomLightLevels` and the two zoom arrays are `short` where the room's fields are `int`.
- 5.13: `MoveList::Stage` is unsigned, so `NextStage` and `RevertStage` test `Stage < 0` in vain and a finished backward move can leave it at `UINT32_MAX` (reasoned, not run); `CalculateMoveList` doubles a one-point path but sizes `StageSpeeds` and `StageFlags` for the original one stage.
- 5.13: a saved enum's number is kept whatever it is (only `BlendMode`'s uses were read); two pool entries with one handle register twice; a plugin's reader that registers nothing leaves the handle unregistered.
- 5.9 step 2: the "Views" block's reader checks no saved frame's sprite number against the game's sprites (`ReadViewsBlock`, `savegame_blocks.cpp`; a room object's own sprite is checked); `Character::UpdateDerivedValues` takes sprite 0 for one that the game lacks, the other readers of a frame's sprite were not looked at.
- 5.9 step 2: a room object's derived fields are computed in two places: a restore gives `SpriteWidth` and `SpriteHeight` the scaled size and leaves the frame offsets at 0 until the first update (`FinishRestoredRoomObject`, `update_object_scale`; read in the code, not run); one function as the character's `UpdateDerivedValues`, with 5.10.
- 4.1: lip-sync and the dialogs' push button need a run in a game; the reader gives `RunGameLoopsWhileDialogOptionsDisplayed` true for an absent element where `Settings.FromXml` gives false (no effect on 4.0 projects).
- 4.1 (comment pass, LOG.md "Batch 8"), also on upstream: `GameViewports::DeleteRoomViewport` and `DeleteRoomCamera` renumber with `[index]` for `[i]`; `get_room_bg_surface` never finds background 0; the dialog options' text-input key runs the key-press handler instead of `dialog_options_text_input` (`DialogOptionsState::RunKey`); `MakeSaveGameDir`'s empty "remapped to" path; smaller ones are in LOG.md.
- 6.7d: `BuildTargetBase.DeleteCommonGameFiles` (`Editor/AGS.Editor/BuildTargets/`) deletes `filename` instead of the loop's `fileName`, so old split parts are never removed in `Compiled/Windows`; `File::DeleteFile` on Windows tests `errno` after `DeleteFileW`, which does not set it, so most failures look like success; `String::FindAnyChar(const String &)` searches for the whole string.
- 6.7d, not re-checked: `Path::IsSameOrSubDir` takes a parent without a trailing slash for a file; on POSIX the tools still inherit every descriptor and `PipedProcess` reads stdout to EOF before stderr (a child filling stderr could deadlock it); `po2tra` accepts any text as a `.po` (an unterminated string gives exit code 0); `NativeRoom(Room)`, `SetBackground`, `SetAreaMask` and `convert_room_to_native` have no caller outside `NativeRoomTests`, `AGS.Native` no longer needs the `Compiler_md.lib` link and include path, and `AGS.CScript.Compiler` outside `FastString` has no user outside its project.
- 7.1c: `agf2dta` indexes a character's and an item's interaction events by the XML `Index` (`ReadInteractions`, `Tools/data/agfreader.cpp`) instead of the cursor schema.
- 7.1g: `spriteimport` does not re-import as 8-bit for a sprite's `ImportColorDepth` 8 (the reader and the writer carry the value; read in the code, not run).
- 7.3: the macOS Xcode project's `HEADER_SEARCH_PATHS` still name `freetype-2.1.3`, `alfont-2.0.9` and a misspelled `Common/lbsrc/aastr-0.1.1` (needs a Mac).
- 0.8: the comment of `EngineServices` (`Engine/platform/base/engine_services.h`) says that `ResPaths`, `VoiceAvail`, `SeparateMusicLib`, `Assets`, `TextLanguage` and `TextLocaleName` "are set again when another game is run", which is untrue since `RunAGSGame` went.
- Tooling: `refactor_metrics.py` and `prepush.py`'s `linux` and `msbuild` stages fail in a git worktree (`.git` is a file there; the `linux` stage cannot fetch from one and its `refs/prepush/worktree` ref is shared with the main checkout; the `msbuild` stage needs the git-ignored NuGet packages, irrKlang DLLs and googletest submodule that a fresh worktree lacks).
- `CMake/FetchGoogleTest.cmake` keeps a pin for GCC < 5; the comment at `Common/test/directory_test.cpp:111` ("Not GTEST_SKIP: the googletest of the MSBuild projects is older than it") is stale: `Common/libsrc/googletest`, which those projects build, has `GTEST_SKIP`, and `Engine/test/movelist_test.cpp` and `game_entities_test.cpp` use it.

## Candidate for upstream

- The PR of `ags4-41-fixes` (the 4.1 bugs of AGS 4 features, rebased 2026-11-22, `docs/UPSTREAM.md`; the user opens it); it also holds the fix of `AGFReaderBlocks.GameSettingsDefaults`' wrong `EXPECT_FALSE(s.PixelPerfect)` (1.2).
- The comment-pass defects above (4.1, `master` after #3212, the user decides); `move_object` and `GetObjectIDAtRoom` (5.1) are not checked against upstream.
- Fixed in the fork and present in upstream `ags4`: the `SetAreaLightLevel` bound, `get_walkbehind_pixel`'s mask, `Object.DestinationX/Y`, a walkable area's `FaceDirectionRatio`, `ViewFrame.YOffset`, the GUI controls' property values kept by a restore (5.1a).
- Same code in upstream (5.12 step 3): the camera's shader, the region event after a restore, the frame offset.
- 5.11 step 3: `RestoredSaveInfo.RetryWithoutComponents` never worked upstream either: a bug report.
- 6.9, both also on upstream `ags4`: every loaded room's hotspots and regions subscribe to `InteractionSchema.Instance.Changed` and are never detached; `IRoomController.GetAreaMaskPixel` checks `x > mask.Width` and `y > mask.Height` (should be `>=`) and copies the whole mask for each pixel.
- The editor writes the last-opened room's colours into the game palette (`RoomsComponent.CopyGamePalette`, 7.1f): fixed in the fork only for build parity (`PaletteEntry.Clone`); upstream `ags4` has the same line, low priority.
- The D3D9 half-pixel fix, prepared as `ags4-d3d9-halfpixel` (`docs/UPSTREAM.md`).
- 1.2: the branch `ags4-save-roundtrip` (#2814) is not sent (`docs/UPSTREAM.md`).
- U.8 (PLAN.md "Next up" row 4): the fixes of 1.5b-2 (the sanitizer runs) offered upstream.

## Not covered by a test

- 5.11 steps 2 and 3: the translation's values on a started game; audio, plugin data and videos through a restart or a refused restore; script shaders; an 8-bit game's palette through a restart or a refused restore.
- 5.12 step 3: the entry edge and the background animation's wait across a restore.
- 5.9 step 2: the call of `UpdateRestoredCharacters` in `EnterRestoredGame` (no unit test enters a restored game: it loads the room file; the test calls the function after the exchange).
- 5.1a steps 1 to 4: no GCC Release comparison of the linked engine for those steps (step 4a's covers `defref` only; the 5.1 step 3 and 4a entries of LOG.md have the readings that exist; not re-checked).
- 1.1 and 1.2, as they stood: fake gamma, D3D11 pixel-shader blenders and the slider's focus outside the GUI's bounds had no check; the contract tests skipped the script component and non-default rooms for C2, the `game.*` and `system.*` offsets for C3 and a plugin that calls every method for C4 (not re-checked; the fork's test game and `restore_flow` may cover part).
- 1.5: the auto-test game reported 2414 tests on CI and 2345 in the local distro (same tag, not looked into; not re-checked).
- 2.9: no 32-bit build runs a test (the Linux i386 packages, wasm32, Android `armeabi-v7a` and `x86`; `debian/rules` has no `AGS_TESTS`).
- What only CI compiles: the last full run (every platform but macOS) was of 2026-11-24, on `4c5646936` (5.13 and its GCC fix; 5.14's test went after it, with the light run only); macOS last built on 2026-11-16, before 5.11 (the engine job passed, the arm64 tools job was cancelled): the runs of 2026-11-23 and 2026-11-24 got no arm64 runner. To try again: `gh workflow run macos.yml -R AlanDrake/ags-draconian --ref ags4draconianr21`; a first build since 5.11 may fail in the code (LOG.md "The push of 5.1a step 5 and 5.13").
