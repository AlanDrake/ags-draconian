# Upstream ledger

This repository is a **hard fork** of [adventuregamestudio/ags](https://github.com/adventuregamestudio/ags)
(branch `ags4`). The fork point is tagged `fork-point` (`4cd88beba`). Upstream is no longer merged
wholesale: refactors in `docs/refactor/PLAN.md` rename, move and reformat code, so merges would
conflict everywhere.

The `upstream` remote stays configured for reading only.

## Taking an upstream change

1. `git fetch upstream` and look at the change: `git log fork-point..upstream/ags4`.
2. Apply it with `git cherry-pick -x <hash>`. Adapt by hand if the touched code has been
   renamed, moved or reformatted.
3. Add a row below. Skipped changes get a row too, with the reason, so nobody reviews them twice.

Since 5.3 (2026-11-14) 278 files have another path in the fork than in upstream: `docs/refactor/moves-5.3.tsv` is the
map (old path = upstream's, new path = the fork's), and `.compare/helpers/port.py` reads it, so `apply`, `check` and
`rows` find the upstream file of a fork path; `port.py where <upstream commit or range>` is a dry run that lists each
file's fork path. Two cases the map cannot answer are reported for porting by hand: a script binding (`Sc_*`,
`Register*API`) of an `Engine/ac/<type>.cpp` lives in `Engine/game/script_api/<type>_api.cpp` (pairs: `API_FILES` in
`Script/split_bindings.py`), and a function of one of the 13 `Engine/ac/global_*.cpp` files went into a domain file
(`docs/refactor/fold-5.3.tsv`).

Since 5.1 and 5.1a (2026-11-15 to 17) about 400 struct fields and 40 types have other names in the fork than in upstream:
`docs/refactor/fields-5.1a.tsv` maps each field of upstream's `CharacterInfo`, `CharacterExtras`, `GamePlayState`,
`RoomObject`, `RoomStatus`, `ViewFrame`, `GameSetupStruct` and the other renamed structs to the fork struct that
declares it now and its name there (`CharacterInfo::walking` is `MoveState::MoveListID`, `GamePlayState::bg_frame` is
`Room::BgFrame`; `-` where the field is gone), and `docs/refactor/types-5.1a.tsv` the types (`CharacterInfo` is
`CharacterDef`, `CharacterState` and `Character`; upstream's `GameState` is the fork's `GameLoopState`, the fork's
`GameState` is `GamePlayState`) and the globals that became context members (`play` is `Game::Play`, `croom` is
`Room::State`). A field that kept its name in the struct its type became is not listed. `port.py where` prints, under
each file, the names on the change's added and removed lines that these maps know, as hints to place a hunk (a short
field name only when its struct's type or a variable of that type is on the line or in the hunk); nothing is
rewritten. `.compare/helpers/51a5/check_namemap.py` checks both files against `upstream/ags4` and the working tree.

The readers of `Game.agf` and room `data.xml` (`Tools/data/agfreader.cpp`, `room_xml.cpp`) do not
cherry-pick in either direction since 2026-11-08: upstream reads one `ValueParser` line per property
(ericoporto's review of #3187), the fork reads through tables (`xml_fields.h`) with the drift guard, a
deliberate difference (AGENTS.md "Facts that differ from upstream"). A property upstream adds there is
ported as a table row: `.compare/helpers/port.py rows Tools/data/agfreader.cpp <upstream commit or range>`
prints the rows to add and the defaults to move into the structs' initializers. The other way,
`port.py plain <file>` prints a fork file with its rows as plain reads, and `port.py apply` converts
them while porting a commit (`.compare/helpers/xmlrows.py`).

Status values: `picked` (applied unchanged), `adapted` (applied with changes), `present` (the
change was already in the fork: own work sent upstream, a PR branch taken before upstream merged
it, or a `master` commit that came in with a local branch), `skipped`, `not taken` (code the fork has
deleted since). Merge commits get no row.

**Direct3D 9 is not taken** (PLAN.md 5.17 step 4, 2026-12-03): the fork deleted the driver
(`Engine/platform/windows/gfx/ali3dd3d.*`, `Engine/resource/tintshader.*`). An upstream commit that changes
only those files gets a `not taken` row; one that changes D3D9 and another driver is ported to the other
driver alone; a D3D9 fix that D3D11 needs as well is ported to `ali3dd3d11.cpp`.

Reviewed through `2d5b4c97b` on `ags4` (the merge of `master` at `7f0396fcb`, 2026-12-01). Start the next
review at `git log 2d5b4c97b..upstream/ags4` and `git log upstream/ags4..upstream/master`. The
`master` commits not yet merged into `ags4` are listed in their own rows (status as of this review);
upstream's next master merge brings them into `ags4`, where they are reviewed again only if the
merge resolved them differently. The picked lines go through the fork's clang-tidy gate: the
2026-11-07 review's findings (braces, local names, a using-directive) were fixed in five mechanical
commits after the picks (`9fb5ad0c3` to `33e85fb26`, objects identical by `compare_objects.py`).

The renderer files (`Engine/gfx`, `Engine/platform/windows/gfx`, `Engine/resource`) are reviewed through `165b08e78` on
`ags4` and `cfb132e96` on `master` (2026-12-03, before PLAN.md 5.17 step 5): no commit since `2d5b4c97b` touches them,
every earlier one has a row, and the only open PR that does is the fork's own #3119. Step 5 moved the functions the
two hardware drivers shared into `Engine/gfx/videomemorydriver.h` and `gfxdriverbase.cpp` (tag `pre-5.17-5` for the
tree before): `docs/refactor/moves-5.17.tsv` lists them, and `port.py where` names an upstream hunk that falls in one.

A change that touches files the fork has reformatted is taken as a 3-way merge rather than a
cherry-pick (2026-11-11, #3184): clang-format upstream's file at the last reviewed commit and at the
tip with the fork's `.clang-format`, then `git merge-file` the fork's file against the two; the
formatting drops out and only the fork's own edits can conflict (two hunks out of twelve files for
#3184). `.compare/helpers/merge3.py --base <reviewed> --theirs <commit> <files>` (local, git-ignored)
does the formatting and the merge; the merged files are copied into the tree and resolved by hand.

| Upstream commit | Status | Local commit | Notes |
|---|---|---|---|
| `9ecb9f1ad`, `c64e3ed03` | adapted | `b6fdc5f28` | D3D/OGL camera fixes, one commit: the camera's scale moves from the viewport's batch to the camera's (an offset camera position has to be multiplied by it), the batch pivot loses the scale, and a batch drawn to a texture uses the texture's size where it used the screen's (a camera with a shader). `InitSpriteBatch` of the three drivers equals upstream's but for whitespace; `draw.cpp`'s hardware path only, as upstream. Auto-test 2414 of 2414 on Software, D3D9, D3D11, OpenGL; no test shows the fault itself |
| `aa0037f9c`, `71f046e99` | adapted | `671ec2257` | built-in dialogs, one commit: controls and windows in vectors of `unique_ptr` (no limit of 20 controls, 5 windows), `String` texts in the controls, `ags_strncpy_s` for the texts given back (`GUI_GETTEXT_BUFFER_LEN`), and the layout scaled from 320x200 to the game's resolution and centred (`CSCISetScreenRes`), which the fork had dropped unscaled in `735c11f61`; the dialogs' text height follows the normal font (`Game_SetNormalFont`, `ApplyTranslation`). Fork forms: `BuiltinDialogs` members for upstream's globals, `make_unique`, `AdjustResolution`, `kDefaultRes`; upstream's unused `CSCISetRealResolution` and its legacy multiplier left out. The fork's own, where upstream has a defect: the save dialog's button is created after its caption is chosen (upstream creates it first and "Replace" of a full save folder is never shown); `ags_strncpy_s` resolves `SIZE_MAX` before its overlap test adds the count to a pointer; the text height is computed again after a restore (`LoadRestoredRoom`). Left as upstream has it: control ids start at 0 while 0 still means "no text box" in `savegamedialog` (harmless: a message to a button answers -1), `vobjs` keeps a null per deleted control, `CSCIEraseWindow` erases by index (right only for the last window opened). Seen in a 640x400 probe game (save, restore and quit dialogs, before and after) |
| `70b1ffb8d`, `e27a6f98f` | adapted | `f38f700e8` | the `ext_parsersrcref` block of a TRA (the game's words of each translated parser word ID, for turning a TRA back into its source): `ReadTraBlock` reads it into `Translation::ParserDictSourceRef` (before, the fork's engine refused a translation that has it, which upstream's Editor writes), `po2tra` writes it as upstream's Editor does, `WritePO` uses it for the `msgid` in place of the `??? (word n)` placeholder. Not applicable: the TRS reader and writer (gone from the fork), `String::Join` (`b412f9633` removes it again). Tests in `tra_utils_test.cpp`, `WritePOWithoutParserSourceRef` added. A TRA with translated parser words now differs from the reference editor's of the tag `pre-6.7d` by this block |
| `4d999d662` | adapted | `59f456964` | `\|` and `&` between comparisons: the 14 lines the fork still has (`speech.cpp`, `gui.cpp`, `gui_dialog.cpp`, `my_list_box.cpp`, `new_control.cpp`, `character.cpp`, `hotspot.cpp`, `room.cpp`); the rest is in code the fork deleted or fixed with `74db161d4`'s origin |
| `3dbc20acb` | picked | `15528abb3` | `RuntimeScript::ResolveImports` returns what `ResolveImportFixups` returns |
| `08c834d17` | picked | `1d9c1a0f6` | two errors of `ccScript::Read` are internal errors, not "!" user errors; a comment on `cc_error` |
| `0ee1b8e31` | picked | `696ecbe3d` | #3203 (Dominik Mierzejewski): `ReadArrayOfUInt24` called a function that does not exist, big-endian only |
| `fc4c47a7f` | adapted | `3c9bad3d7` | big-endian `WriteAndConvert*` loops lose their `!EOS()` test. Not taken: the `!EOS()` upstream adds to the `ReadAndConvert*` loops, with which an array read up to the end of its stream stays unconverted (a defect upstream has now). The fork's own in the same commit: `ReadAndConvertArrayOfUInt24` swapped byte 0 with byte 3 instead of byte 2 (upstream has this one too). No build of the fork is big-endian: not compiled |
| `4ea0b2593`, `404148f3e` | picked | `b1a967b1f` | Allegro, one commit: `create_bitmap_userdata` records the data size it was given; `select_palette` and the palette expansion table keep the palette's alpha (SDL_ttf). `dde6f05ae` is the first one's `master` twin |
| `03062653d` | picked | `de3806395` | `drawGUIAt` in AGS.Native draws its rectangle with `GetStandardColorForBitmap(14)`, not the raw index |
| `4888edc04` | picked | `7df2a58da` | the room editor listened for the deprecated `Description` of objects, hotspots and characters: `PROPERTY_NAME_DISPLAYNAME`, `PROPERTY_NAME_SCRIPTNAME`, `OnCharacterDisplayNameChanged` (11 Editor files, applied without conflict) |
| `f0f340875`, `d664398fe` | skipped | — | #3208: upstream removes the automatic walk to a hotspot's walk-to point and deprecates `Settings.WalkInLookMode`, `OPT_WALKONLOOK` and `game.auto_use_walkto_points`. A removal of behaviour that the fork implements and tests (`game_entities_test.cpp`): **not decided** (2026-12-01), the user's choice whether the fork follows 4.0 here |
| `55406d055`, `9a17cd6ef`, `2642a14fd` | skipped | — | #3199: the debugger implementations tidied, the file-based debugger improved, `--debugger <type>[=config]` in place of `--enabledebugger`. The fork deleted the file-based debugger (`f059d27a4`) and its Editor starts its own engine. **Not decided** (2026-12-01): needed only if the fork's engine and upstream's Editor are to start each other |
| `56fb195e3`, `cc50db38d` | skipped | — | refactors with no behaviour the fork lacks: `play_audio*` renamed and tidied (`AudioPlaySetup`, `play_audio_clip_direct`), the `AsStream<T>` helper (#3206). Taking them only brings the names closer for later ports |
| `deb944d72`, `e42e2bd4a`, `593e6abd7` | skipped | — | `IniUtil::WriteToString` with the platform's line ends and `agfexport` through it: follow-ups to the fork's own `41955511e`, `6fd85295a`; the fork's `agfexport` writes through `IniUtil::Write` |
| `a0551c0ed`, `7f0396fcb`, `99c2aa362`, `ae63873d2` | skipped | — | tool version numbers, `Changes.txt` (3.6.3 notes), the filters of upstream's `Tools.Test` project, the Editor's "Multi-threaded script compilation" preference (the fork's Editor compiles through `agsbuild`) |
| `8ff3dfa31`, `585b27182`, `5a3e756ed`, `5ebbc4364`, `f5845203e`, `097148bbf`, `8e675ecc3` | skipped | — | 3.6 only, or `master` versions of changes the fork has in its own form: `MoveListOp`, `scriptgen`'s `_AutoGenerated.ash`, 3.6.3 project fields in `agfreader`, the legacy compiler's macros, a test corrected for 3.6, the list box item limit for games before 3.5.0, the import of `UseLowResCoordinatesInScript` |
| `be9f21c45`, `ab8622a90`, `b412f9633` | present | — | `String::WriteCount` writes the whole count; `AutoTranslateParserSaid=OFF` in a translation source clears the option (the fork's tag reader does); the duplicate `String::Join` removed (the fork has none) |
| #3186, #3187, #3188, #3190, #3209, #3212, #3213 (the other commits of these pull requests, e.g. `0c58504a3`, `751b81bfe`, `7ec5cb115`, `74db161d4`, `c4585d2d7`, `48486e221`) | present | — | the fork's own work as upstream merged it, 65 commits with the ones named in the rows above: the tools (`agfreader` for the AGS 4 project format, `agf2dta` game data as the Editor writes it, `agscc`, `po2tra`, `agfexport`, `compare_builds.py`), the 4.1 bug fixes on `master`, the Direct3D 9 half-pixel offset, the CI image name. Checked by content: the lines these commits remove are gone from the fork. From the review of #3212, `6c31c32d8` (five Editor field initializers) is in the fork already |
| `0aa0c8e8d`, `ff38d03ac`, `efbeb3a54`, `b0fac321e`, `bf32091c4` | adapted | `ae9dc935d` | #3184, 4-bit WFN fonts (Gal Shemesh): the extended `WGT Font File 2` format with a glyph table and a sparse character table, shaded rendering in 32-bit (RGB steps of 17 per shade) and 8-bit (hue-matched palette entries, `set_wfn_palette_eligibility` from `game.paluses`), the stencil mode shared by the renderers for auto-outlines (`wouttextxy_stencil` replaces the `AGS_FONTOUTLINE_MOREOPAQUE` block), `WFNFont` behind `unique_ptr`, the Editor's font preview in 32-bit for WFN. Taken as one 3-way merge of the five commits; the two conflicts were the fork's 3.5 deletion of `woutprintf` (`ac1b2e4bd`) below `wouttextxy`, where upstream appends `wouttextxy_stencil`. Adaptations: `RenderChar` is a template on the glyph depth, dispatched once per glyph, so the 1-bit loop stays the old one where upstream tests `BitsPerPixel` for every pixel (STYLE.md "Performance"); the two readers are split along their documented steps (`ReadExtCharacterMap`, `CollectExtGlyphOffsets`, `ReadExtGlyphs`; `CollectClassicOffsets`, `ReadClassicGlyphs`) for the 120-line limit, the classic one because its rename made it a new function to the tidy gate; fork names (`kWfnExtCharEntrySize`, `glyph` for a `WFNChar`, `text`, `font_number` in the new methods). Added `Common/test/wfnfont_test.cpp` (7 tests: extended and classic reads, shared glyphs, flags, duplicate codes, bad offsets, truncated pixels), upstream has none. Left as upstream has it: `RenderChar`'s `BlendPixel` branch draws `text_color`, not the shaded `pixel_color`, so a 4-bit font loses its shades under a blend mode |
| `0f979b256`, `156d6adaf` | picked | `ae9dc935d` | TTF font preview text and outline colours in `agsnative.cpp`; part of the same merge |
| `d171879df`, `1c00f79ff` | present | `bb363c1b5`, `2c1749b13` | the fork's Allegro fixes sent upstream: `fade_interpolate` weights add up to 64, `create_rgb_table` on 8-bit components; the fork's copies keep a comment on the table's cells and a whitespace fix |
| `1592a73ef` | skipped | — | upstream README on the ags3/ags4 plans; the fork's README is its own |
| `7b9f8f906` (`master`) | adapted | `969fabe62` | a dialog whose script changed the room is stopped (`schedule_dialog_stop`), `_doRunDialog` starts at `RUN_DIALOG_STAY`; the fork's braces |
| `e936449ac` (`master`) | skipped | — | `FixupCharacterLoopAndFrame` kept for <= 3.6.2.12 games; the fork loads 3.99+ only (3.4-1) |
| `7e829ab3f`, `a2541e42e` | present | `ea1e94ae3` | `ScriptUserObject` leaked on restore; the fork's 1.5b-5 fix (`globalDynamicStruct.Unserialize`) is the same change; the second hash is the `master` twin |
| `4d4b2c9cd` | present | `42a6f5c00` | `FT2_BUILD_LIBRARY` in Common.Lib's Debug x64 configuration came with the Windows 7 commit |
| `1fbb3d84e`, `33da6c2d0` | adapted | `650f1dbc8` | `TransformStream::EOS()` waits for the transform to report its end; the DeflateStream tests move from `stream_test.cpp` to the new `deflatestream_test.cpp` with 13 tests (CMake + `Common.Lib.Test.vcxproj`); the fork's formatting and standard includes. Upstream's `TestDeflateStream_SemiUniqueSeq` loops to `length % 4` (probably meant `/ 4`), left as upstream has it |
| `4cc80b597`, `fc993ca48` | adapted | `26507d01a` | debug log in the save components behind `DEBUG_SAVECOMPONENTS (0)`; fork formatting. The compiled-out printf formats do not match their argument types, left as upstream has it |
| `a84f4c6ce` | adapted | `396187a2d` | `OPT_GAMEFPS` defaults to 40 for 4.0 data before 4.0.0.14; the fork loads 3.99+ only, so only the 4.x check is added (3.4-1 removed the 3.x branch upstream patched) and `kGameVersion_351` is not added |
| `1c53c848a`, `d6b1fea08` | adapted | `5a94d2833` | no "compiled successfully" popup on a test run: the fork's `BuildGame(forceRebuild, forRun)` passes `!forRun` where upstream has `!createMiniExeForDebug` |
| `2ed795ebf` | skipped | — | version tag Alpha37; the fork's `version.json` is 4.00.00.34 "drac" |
| `e448e19ba`, `cc060f46d` | adapted | `d6e20972b` | Ivan's follow-up to #3193: the move-list operations leave `route_finder` (`Pathfinding`, Allegro `Bitmap` mask) for `movelist.cpp` as `MoveListOp`, so `movelist_test.cpp` links in `Engine.App.Test.vcxproj`; one `[move]` commit with the 19 call sites, `BitmapData::GetSize()` and the TODO comments; `FindRoute` calls `MoveListOp::CalculateMoveList` by name instead of a `using namespace`; the fork's `.vcxproj` already listed the test |
| `7695cc67f` | picked | `6f1dbd09f` | `GetPixelsCopy`/`SetPixels` declared under 3.6.3 in `agsdefns.sh` |
| `c4fc2dda8` | adapted | `569eda92c` | dialog folder created, new scripts saved at once, IDs resaved after a delete; the fork has no `CachedConvertedScript` resets (it reconverts dialog scripts on every build), the rest equals upstream's file |
| `de5508362`, `f0501a5d7` | adapted | `da2a4364b`, `aa1ff3c42` | 4.0.0.33 notes in `Changes.txt` (the fork keeps upstream's changelog); `f0501a5d7`'s month bumps in `version.json` and `AssemblyInfo.cs` left out, the fork has its own version stamp |
| `916fd2514` | present | `45d8aee73` | room backgrounds of 3.6.3.15+ rooms: the fork's 1.5a fix of the same never-true check; upstream's FIXME on the `kRoomVersion_399` ordering not taken |
| `a05a8b590` | picked | `d6d6decba` | "Linear" filter for the Software driver |
| `33bc8039a` | adapted | `be62a5caa` | `GraphicsDriver.D3D11` in the Editor's default setup, filters and Linux/Web fix-ups; the config IDs keep the fork's casing (`Software`, `D3D9`, `D3D11`, `OGL`, upstream lowercased them) because `Tools/data/game_utils.cpp` writes the same `acsetup.cfg` for `agsbuild` and gets `D3D11` in the same commit, with a `tools_test` case |
| `ef01354b3` | picked | `af604bbda` | `RegisterMissingManagedObjects` moved to `game_init.cpp`, registers GUI controls too |
| `69b38a467` | present | `8044b8ad5` | #3193: the 19 MoveList tests |
| `c0f8660ea`, `1da13db36` | present | `dfdca2ace` | #3193 and its `master` backport (#3194); upstream's version carries `Common/test/resourcecache_test.cpp` |
| `0be5a5b51` | present | `29c575b5d` | #3193; upstream's version carries `Common/test/characterinfo_test.cpp` |
| `4f82cbf69`, `6a2454410` | present | `ab44aeb70` | #3193 and its `master` backport (#3194) |
| `4e6e012d9` | present | `d7b6a4275` | #3193 |
| `50a582c18` | present | `c095e77cc` | #3193 |
| `28230f5b9` | present | `7ecac9047`, `db8be439f` | #3193, the two fork commits squashed at the review's request |
| `5ca3e45ce` | present | `d403d7236` | PR #3191 |
| `c5b97977b` | present | `c5b97977b` | PR #3176, same commit (the local branch `ags4-voidreturnvoid` was merged before the fork point) |
| `c13410d01` | adapted | `9daf5c317` | `--runfromide` paths quoted with escaped double quotes; all five of the fork's entries (debug rooms and fonts directories too) |
| `4bdabc986` | adapted | `ce558e377` | `StrUtil::SplitPreservingDoublequoted` and `parse_asset_dirs`; upstream's early return for an empty string lacks `return` (same result by fall-through), written with it |
| `6c03a29f4` | adapted | `76f1f4214` | Theora: warns about YUV 422/444 that APEG cannot decode; the apeg part unchanged, `theora_player.cpp` in fork formatting |
| `bb4b8e56e` | skipped | — | `master` only: save format of the 2.72 interaction lists, which `ags4` and the fork do not have |
| `51e032ae3`, `e1d952092` | skipped | — | `miniz_ex` split so a system miniz builds (`AGS_USE_LOCAL_MINIZ`); the fork's build with a system miniz has the same breakage (Debian builds use the bundled miniz). In `ags4` as of the 2026-12-01 review: still not taken, no build of the fork uses a system miniz |
| `497450361`, `b9911c7ac` | present | `e54f923d9`, `e217707d3` | `master` only: PR #3196, fork work |
| `6ba515a06` | picked | `07bf2fa82` | dialogs as separate files, broken since `6674e9b39` and `2e99ab58c`: files created, deleted and renamed with the dialog, XML saved from the Dialog editor, copy and paste, dialog files in game templates; dialog scripts are converted on every build for now (upstream TODO: file timestamps). `DialogEditor.cs`, `DialogScriptConverter.cs` and `Utilities.cs` conflicted as whole files, hunks re-applied with `git apply`, diff identical to upstream |
| `b9e8aeb0c` | picked | `06be6a1f0` | Dialog editor marked as modified; `DialogEditor.cs` as above |
| `d84e0aa54`, `2efc93ede` | adapted | `0e2937af5` | PR #3183, GUI previews composited with alpha before GDI draws them; replaces the fork's `ags-fixantialiaseditor` (reverted in `72e1af39b`); ags4's blender API as the merge `e709f84a0` resolved it |
| `35ad81db0` | present | `bef3b8dfc` | fork work sent upstream (`GetKeyValue`) |
| `ad38522e2` | adapted | `e0f775fed` | tests only: the writer change is the fork's `161d22ed9`; the expectations are the merge's (25-character item name, no old-style `\[`) |
| `14ea16de4` | present | `6f357014e` | fork work sent upstream |
| `10994b4d6`, `0cc58a798` | present | `17c44ffc0` | PR #3181 (fork) and its `master` backport |
| `fc59f7a92`, `20fb8d6f0` | present | `e348e5962` | PR #3181 and its backport |
| `95ec2c954`, `27878e351` | present | `3f239ff31` | PR #3181 and its backport; the fork had it from `agfexport: game-cfg command` |
| `576c5b411`, `557f2d41b` | present | `bc67e33ec` | PR #3181 and its backport |
| `fd22bff6a`, `1e01615a7` | present | `81ebb7067` | PR #3181 and its backport |
| `8356f7e1c`, `2b38ef183` | present | `12aae49ed` | PR #3181 and its backport |
| `a9cf72e09` | picked | `9eca84509` | PR #3181: the fork's Makefiles listed a file that does not exist and missed three |
| `f674bf3c2` | picked | `cdbcb1204` | PR #3181; needs `6148cb840` below, which the fork lacked |
| `0b42ce87f` | present | `cf00b31a9` | PR #3181 |
| `e62310bb9` | present | `78c7cd17b` | PR #3181 |
| `bd9a3c085` | present | `53cfd4335` | PR #3181 |
| `2822182da` | present | `f2db53b68` | the fork fixed the same test on its own |
| `a0add5761` | adapted | `18850bd82`, `f85750631` | PR #3166: the fork's copy predates the font file watcher; the rest (fonts of a replaced file updated through `UpdateAllFontsForFile`) applied by hand |
| `60f40b5fc` | picked | `45797dc15` | |
| `2f71f5b34`, `1eb7e103c` | adapted | `b76674658` | font file watcher (`ags4` commit and its `master` twin); `EditorEvents.cs` and `GUIController.cs` hunks re-applied by hand, usings as upstream |
| `e76b37906` | picked | `609e11f11` | |
| `eb7e8518b` | present | `4cd88beba` | the fork point commit itself, rebased copy in PR #3118 |
| `3eccc7c8d` | present | `9c54c9cae` | PR #3118, merged as `812cb84bb` |
| `ebbb2fd01` | present | `c49e031bd` | PR #3118 |
| `88227426d` | present | `d9599561e` | PR #3118 |
| `e745e25cc` | adapted | `fcb7e1eda`, `fe748a6a8` | PR #3118; upstream amended the commit after the fork took it: `DrawTriangleOutline` ends with `FinishedDrawingWithBrush()` |
| `e63d1b536` | present | `17fa211bb` | PR #3118 |
| `e5679342b` | picked | `68e4f361f` | |
| `6148cb840` | picked | `6b4669c67` | |
| `6a0591d7c` | present | — | `C_EXTENSIONS YES` was in `ags4` before the fork point |
| `00a0021bb` | present | `5485afaa5` | `master`, came in with `ags-fixantialiaseditor` (`b65ecf389`) |
| `3520ac6b6` | present | `488ccf636` | `master`, via `b65ecf389` |
| `63ebe34fd` | present | `947effd81` | `master`, via `b65ecf389` |
| `17c1b2490` | present | `5820ffe7b` | `master`, via `b65ecf389` |
| `c47930a1b` | present | `6c2b5bfff` | `master`, via `b65ecf389` |
| `cbba9a613` | present | `e85f7e0ee` | `master`, via `b65ecf389` |
| `6ef0f9e6f` | present | `885ada5ba` | `master`, via `b65ecf389` |
| `3d31f2e9a`, `381dce491`, `b0b8318e0`, `79df0de50` | skipped | — | upstream's `AGENTS.md`, AI policy and pull request template: the fork has its own `AGENTS.md` and process |
| `0accc4250` | present | `66d181ccb` | `ags4` had it before the fork point under another hash |
| `81f0a2cfd` | present | `fdbb09652` | `master`, via `b65ecf389` |
| `ec5ae9a8f` | present | `de38f0d6b` | `master`, via `b65ecf389` |
| `89a48f169` | present | `ce86c9fd6` | `master`, via `b65ecf389` |
| `6df90bfa5` | skipped | — | `freetype-2.1.3` does not exist in `ags4` |
| `137f9915e` | present | `959af3453` | `master`, via `b65ecf389` |
| `0ddc44b1a` | present | `693da40a8` | `master`, via `b65ecf389` |
| `ec86636a5` | present | `bb776e273` | `master`, via `b65ecf389` |
| `e5f9eab3a` | present | `83ae28a17` | `master`, via `b65ecf389` |
| `084932f02` | adapted | `2f3b574e5` | the comment points at `AGENTS.md` only |
| `eede11902` (#3213), the D3D9 halves of `9ecb9f1ad` and `c64e3ed03` | not taken | — | Direct3D 9 only: present until the driver was deleted (5.17 step 4, 2026-12-03); the D3D11 and OpenGL parts of the camera fixes stay |

## Changes merged before the fork point

These came in as merges up to `fork-point`, and are not ledger entries:

- Upstream PR #3166 (Editor: replace font file command)
- Upstream PR #3118 (DrawingSurface primitive drawing functions)
- Local branches `ags4-poenhancements`, `ags4-fullranges`, `ags-fixantialiaseditor` (reverted in
  `72e1af39b`, upstream PR #3183 replaces it), `ags4-voidreturnvoid`; `ags-fixantialiaseditor` was
  based on `master`, which is how the `master` commits marked `via b65ecf389` above got here

## Changes sent upstream

Fixes and features from this fork offered to `adventuregamestudio/ags`, on branches based on
`upstream/ags4` and written in upstream's style (see "Upstream contributions" in
`docs/refactor/PLAN.md`). Status values: `branch` (prepared, not yet a PR) and `open`; a row goes
once its PR is merged or closed (git history keeps it).

| Branch | Status | PR | Contents |
|---|---|---|---|
| `ags4-tools-4-crmbuild` | open | #3189 (on 3) | 3 commits: `crmbuild` with `room_xml.cpp` reading `data.xml` as plain reads per AGS.Types class, its MSBuild/make files, `Script/agsbuild_autotest.sh`. Round 3 (2026-11-12): the room object's blend mode is `Common::BlendMode`, limits from `game/roomdata.h`, `Utf8::GetChar` instead of a private `DecodeUtf8` (`Utf8ToCp1252` stays: `ConvertUtf8ToAscii` needs a CP-1252 locale). Whole stack 2026-11-12: `tools_test` 152, `common_test` 116, `compiler_test` 594, C++11 check, auto-test built by the tools 2380 of 2380, game output byte-identical to the previous version's; no Editor parity (upstream's Editor now packs scripts into `game28.dta`). Known difference against the Editor: the package's asset order |
| `ags4-save-roundtrip` | branch | — (#2814) | one commit: `savegame_test` target, 6 savegame round-trip tests (`play` state, 14 components, compressed, truncated); the script component is skipped (needs a loaded game); not pushed yet |
| `ags4-room-layer-tree` | branch | — | PLAN.md 6.9, 2 commits on `upstream/ags4` `140b7d7de`, 2026-11-13, worktree `../ags4-upstream`: the room editor's layer tree with the "Unused (n)" group (`a1922924b`), then `AddressBarExt` and its drop-down controls removed (`70a5fb097`). The fork's code as merged (`2c4cd7eef`), with fewer and shorter comments; each file keeps upstream's line endings (3 are CRLF). NUnit 444 of 444 at each commit (65 of them 6.9's); not checked in the running editor built from upstream; not pushed |
| `ags4-types-propertygrid` | open | #3192 (for #1092) | U.6, 3 commits on `de5508362`: the 10 `UITypeEditor` classes, `BuildTargetUIEditor`, `SpriteFileNameEditor`, `StringListUIEditorControl`, `PropertyTabEvents` + `event.bmp` and `PaintColorBlock` (on `ColorUIEditor`) move to `AGS.Controls/PropertyGridExtras`; 112 `[Editor]` and 11 `[PropertyTab]` attributes use the string constants `AGS.Types.EditorTypeNames`; upstream's static GUI delegates stay; `AGS.Types` loses its `System.Design` reference; 6 NUnit tests resolve every attribute through `TypeDescriptor` (382 of 382). Left for step 2: `EditorContentPanel`, `ContentDocument`, `MenuCommand`, `IDockingContainer`, `IScriptEditorControl`. Not yet checked in the running editor: the current version, the Debug build |
