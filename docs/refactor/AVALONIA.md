# The Avalonia front end: plan of 6.8

The plan of PLAN.md 6.8: a second front end over `AGS.Types` and `AGS.Editor.Core`, written with Avalonia,
that runs on Windows, Linux and macOS and replaces the WinForms editor when it does all that editor does
(D4). Read when working on 6.8 or on a move of editor code into the core. The rules of the core are
[EDITOR.md](EDITOR.md); the evidence behind the split is [EDITOR-SPLIT.md](EDITOR-SPLIT.md).

Counts are of the commit `2780b3450` and come from the commands of section 8. "Measured" is a run or a
count; "read" is a page or code that was read and not run.

## 1. Decisions

| # | Question | Decision | What follows |
|---|---|---|---|
| 1 | The property grid's attributes | **The strings stay.** The model keeps `[Editor(EditorTypeNames.X, ...)]`; the new front end never reads them: it chooses a cell from `PropertyDescription.Kind` | `PropertyAccess.KindsOfEditors` has a row for each of the three editors that had no kind (`fontsize`, `resolution`, `buildtargets`: slice 2). The strings go with the WinForms editor, as a plain attribute swap (section 6) |
| 2 | Target framework | **Avalonia 12, the program built for `net10.0` alone**, on every system: on Windows it needs Windows 10 or later (the user, after step 0: nobody uses 8.1, and Windows 7 stays with the WinForms editor until the switch). `AGS.Types`, `AGS.Editor.Core` and their tests are built for `net48;net10.0`, `net48` for the WinForms editor | D6 (Windows 7+) holds for the engine and the WinForms editor, not for the new one. The libraries' `net10.0` target compiles with C# 8, `net48` with C# 7.3, so their source stays C# 7.3 (step 0a); the two new projects compile as C# 14, .NET 10's own, set in their project files (the user): code that is to move into the core is written as C# 7.3. Step 0 built the program for `net48` too; the commit after it took that target out. Step 0 was on Avalonia 11.3.23, the last line with a .NET Standard 2.0 build, which .NET Framework needed; with `net48` gone the user moved it to 12 (12.2.1) before slice 1, with no source change (LOG.md "6.8 step 0") |
| 3 | Stored paths | **Converted at load, in the model:** a relative path is held and written with `/` | `ProjectPaths.MakeSourcePathsRelative` and `agfreader` (step 0b). An older project's `Game.agf` changes at its first save |
| 4 | Where it lives | **On the default branch, two projects:** `Editor/AGS.Editor.Avalonia` (the program; view models in a folder) and `Editor/AGS.Editor.Avalonia.Tests` (NUnit 4, which `Avalonia.Headless.NUnit` 12 asks for) | Built by `dotnet build`, outside the MSBuild solution; tested on Windows and Linux (step 0c). Not in the installer until the user says so |
| 5 | The WinForms editor and moved code | **It calls what a slice moves into the core** where a body becomes one call; where the structure differs (`RePopulateTreeView`, the filters) it keeps its own | One definition of the tree's labels, the masks' colors and the rectangles (section 6) |
| 6 | Editor plugins | **A new plugin interface, designed for the new editor.** WinForms plugins are not loaded | Designed in slice 8, over what the core has by then (commands, the rows of `EntityPaths`, a pane as an Avalonia control), and put to the user as a plan of its own |
| 7 | Icons | **Drawn new as vector pictures** (XAML drawings, one resource per icon key), sharp at any scale. The 175 `.ico` files stay with the WinForms editor | Each slice draws the icons its views need; the user sees them as a sheet at 100% and 200% before the slice ends |
| 8 | The reference editor of `compare_projects.py` | **The build of the tag `pre-6.8-1`**, the commit of step 0b | The tag `pre-6.3` stays; its build is no longer compared with |
| 9 | The program's name | **As today:** "AGS Editor", `AGSEditor` (`AGSEditor.exe` on Windows) | Built into an output folder of its own while both editors exist |
| 10 | macOS | **A CI job from step 0c on** that builds the program and runs the headless tests; it does not fail the run (`continue-on-error`), and is left out with a line in OPEN.md if it cannot be made to build | A new job, changed blind: one run on a probe branch first (AGENTS.md) |
| 11 | The script editor | **`Avalonia.AvaloniaEdit`** (12.0.0), not Scintilla: Scintilla builds for GTK and Cocoa, but as a native widget it needs a host per system, a new wrapper and cannot be drawn headless | Slice 3 has its completion list (`CompletionWindow`) and call tips over the core's rules (decision 18); folding and the breakpoint margin: slice 8, not tried |
| 12 | Docking | **`Dock.Avalonia` with `Dock.Model.Mvvm`, from slice 1**, in the shape `ags-for-mac` has: fixed tools (project, properties, output) around one document area; the program's own document list is the truth and a bridge mirrors it into the dock's tabs | The Dock types are in the bridge only, so that a fixed layout (splitters and a tab control) can take its place should the package fail the program (12.2.0; its static layout was drawn on Avalonia 12, nothing more). Drag, float and pin are tried by hand on Windows and on Linux before slice 1 ends (3.3). The arrangement is saved from slice 8 on (preferences) |
| 13 | The property grid | **A grid of the fork's own**, of the shape and size of `ags-for-mac`'s (403 lines: rows as view models, a template per kind) and none of its code: rows from `PropertyAccess.Describe`, a cell from `PropertyDescription.Kind`, an edit as a `SetPropertiesCommand` on the stack, a refusal shown in the row | Slice 2. It has what the WinForms grid has and that one lacks: several objects selected, nested properties (two model classes use `ExpandableObjectConverter`), the list of the pane's objects above the grid, the description of the selected row |
| 14 | The audio preview | **The engine is the player:** a mode of the engine program (a file to play, commands on its input, the position on its output), started by a class of the core. It plays what a game plays, with the engine's decoders (`Engine/media/audio`, SDL_sound), on every system | Slice 8; about 100 lines in the engine and 120 in the core, a process while a pane plays. The WinForms editor can call the same class, which ends irrKlang and `mciSendString` there. Not taken: the C library (it would link SDL2, SDL_sound and MojoAL), a .NET audio package (its own formats), no player |
| 15 | Windows 7 and 8.1 | **Not the new editor's systems** (the user, after step 0): its floor is Windows 10 | No run in a virtual machine. The WinForms editor runs there until the switch (section 6); after it the editor needs Windows 10 |
| 16 | Builds for the user | **Each slice ends with a build the user tries**, to see that the direction is right, before the next slice starts | A release to others stays the user's word (decision 4) |
| 17 | The program's font | **Inter, embedded** (`Avalonia.Fonts.Inter`, `WithInterFont` in `Program.cs`), not each system's own font | Text has the same widths on every system, so a layout is checked once |
| 18 | The script completion's rules | **One definition, in the core** (the user, slice 3): the list, the call tip and "go to definition" moved out of `ScintillaWrapper` into `ScriptCompletion`, over what a pane shows of its text (`IScriptText`) | Both panes call it. The move kept every answer (a recording of each position of three games' scripts before and after), the rules' defects included (OPEN.md "6.8 slice 3"): one is fixed once, for both |
| 19 | The program's build targets | **Data, the run's layout, Linux and Web** (the user, slice 3); Windows and Android stay the WinForms editor's (native code, the Android tools) | A project that names another target is built without it, with a warning. When the two come: section 7 |
| 20 | The MCP server's switch | **A check item, Tools > MCP server, off at each start, and `--mcp-server`** (the user, slice 3) | Nothing is stored before slice 8's preferences |
| 21 | The script pane's commands | **Slice 3:** find and replace in the document, go to line, toggle line comment, go to definition, switch between script and header, a build message opens its line (the user). **Slice 8:** find and replace across scripts, find all usages, folding, breakpoints | A script's text is the document's own history, not a command of the stack |
| 22 | An element's files | **A command changes the model only; a save makes the project's folder match it** (the user, slice 4): a create, a delete or a rename of a dialog, a script module, a translation or an audio clip owes its file changes (`Game.OwedFileChanges`); a file that a save removes is kept in a holding folder outside the project while an undo can reach it | Closing without a save leaves the folder as it was. A dialog's rename still moves its files at once, and the WinForms editor's own menus change files at once, as before |
| 23 | A delete in the program | **Asks nothing** (the user, slice 4): it is one undo step. Only what cannot be undone asks: a translation's Update and Make default language | A refused delete is a message |
| 24 | Global variables, parser words, schema items | **One list pane; the selected row is edited in the property grid**, each edit an undo step (the user, slice 4). No modal editor | A list of this shape is a row of `ListDocumentViewModel`'s table |
| 25 | A room's images | **Held by the core, with the room** (`RoomImages`; slice 5, taken by the supervising session while the user was away, as 26 to 31: for review): the four masks as palette images that commands change in place, a changed background as its PNG bytes; the save writes those that changed | The WinForms pane keeps its own bitmaps and its own save for the room it holds |
| 26 | A room edit | **Every one is a command on the one stack:** a stroke of an area tool (`MaskChangeCommand`: the changed rectangle before and after), a drag at its release, an arrow key. No mask undo of its own | During a gesture the document shows a preview and writes nothing; Escape cancels. A lock refuses for the area drawn with and for the selected area, an erase too |
| 27 | The mask drawing | **One definition, in the core** (`MaskDrawing`: line, rectangle, fill, scaling), which the WinForms editor calls | A fill outside the mask fills nothing |
| 28 | A room's mask resolution | **`set` still refuses it; the program's grid changes it through `MaskResolutionCommand`**, which scales the three masks by `crmbuild`'s rule | A coarser one asks first, as in the pane |
| 29 | Rooms made and deleted | **Through the `Rooms` row, their files at the save** (decision 22); a delete asks nothing (decision 23), the characters that start there start in no room, and an undo puts that back | Not in slice 5: a room's new number (refused), a room from a template or a `.crm` file (6.7c's reader) |
| 30 | Backgrounds | **Commands** (`BackgroundCommand`: set, add, delete). A front end decodes a true color picture to RGBA, the core reads a palette PNG itself; an 8-bit game takes a palette PNG only, remapped to the background slots; a main background of another size asks once what becomes of the masks | The core writes PNG itself (`PaletteImage.Write`, `TrueColorPng`): the pixels are promised, not the bytes |
| 31 | A room's design data (`.crm.user`) | **Read when the room opens; written when a mark or the selection changed, at the project's save and when the document closes, without a question.** No undo step, and it never marks the room modified | The pane writes it with the room, and "No" at close drops it |

What the decisions rest on:

- **1, measured:** 110 `[Editor]` attributes of 11 editors in 31 files and 11 `[PropertyTab]`; the core maps 7 of
  the 11 names to a kind and knows the custom properties by their type, and `PropertyAccess.Describe` gives
  a front end the kind and whether a row belongs to the Events tab. A host-side
  `TypeDescriptionProvider` over a semantic attribute does work (a scratch program, .NET Framework 4.8 and
  .NET 8, also for a class that implements `ICustomTypeDescriptor` as 12 model classes do), but it costs 121
  changed lines, three types and a change of the WinForms grid for an editor that gets bug fixes only.
- **2, measured:** `AGS.Types` does not compile for `net10.0` with C# 7.3: `ICustomTypeDescriptor` has four
  members with default implementations since .NET 9, and each of the 12 classes that implement it fails on
  each (48 errors, CS8706). With C# 8 for that target the model, the core and their tests build, and the
  tests pass on .NET 10 on Windows (882 passed and 2 skipped of 884, the count of `net8.0`). A scratch
  program on Avalonia 11.3.23 (the project's lists in a tree, a room's background and the global script in
  `AvaloniaEdit` 11.4.1, the three docked with `Dock.Avalonia` 11.3.11.22) draws the same 433 visual
  elements on .NET Framework 4.8 and .NET 10 on Windows 10, without a display and in a real window, and on
  .NET 8 in WSL without a display. **Read:** .NET 8 and .NET 9 are past their support (2026-11-10) and do
  not run on Windows 7 or 8; .NET 10 is supported until 2028-11-14. The packages of Avalonia 11.3 hold a
  .NET Standard 2.0 build, those of 12 `net8.0` and `net10.0` only; `Dock.Avalonia` dropped its own with
  11.3.12. Avalonia 11's page lists Windows 8.1, 10 and 11, and says of Windows 7 that programs run there
  with "limited support" and no fix for a defect of that system alone. Its last release is 11.3.23 of
  2026-11-09, seven months after 12.0.0; no end date was found. **Not run:** Windows 7 and 8.1 (no machine
  here).
- **3, measured:** the editor writes `/` whenever it makes a path relative (`Uri.MakeRelativeUri`); `\` stays
  in a value it never rewrote. Of the 656 sprite, audio and font paths of three projects that name a folder,
  62 are relative with `\` (none of the test game's 73, 33 of 554 in a private AGS 4 game, all 29 of a
  private 8-bit game, its audio clips) and 4 are absolute Windows paths (font files). On Linux `ProjectPaths.ResolveSourcePath`, `File.Exists`
  and `Path.GetFileName` take a `\` for a letter of the name: the file is not found. The C++ tools do the
  same (`Path::FixupPath` converts on Windows only), so `agsbuild` on Linux does not find such a source.
- **4:** every slice moves code out of `AGS.Editor` into the core, which the WinForms editor then calls: on a
  branch of its own each move would land on the default branch first and the branch be rebased after it.

**On Windows the new editor is a .NET 10 program** and needs Windows 10 or later (decision 2); the WinForms
editor, a .NET Framework 4.8 program, keeps Windows 7 SP1 and 8.1 until the switch.

## 2. What the core gives a front end today

Measured with two scratch programs over the `net8.0` build of the model and the core, on Windows and in WSL
(Ubuntu 24.04), on copies of the test game and of two private games:

| | Test game | Private AGS 4 game | Private 8-bit game |
|---|---:|---:|---:|
| `ProjectFile.Load` with a host that does nothing | 0.18 s | 0.36 s | 0.24 s |
| Entries of twelve lists (`EntityPaths.Children`) | 212 | 1,490 | 546 |
| Rooms opened by `ProjectRooms.Open`, of the game's | 3 of 3 | 55 of 55 | 9 of 9 |
| Background files found, mask files found, missing | 3, 12, 0 | 87, 220, 0 | 13, 36, 0 |
| Room objects, and those whose sprite the model does not list | 8, 0 | 143, 0 | 16, 0 |
| Rooms marked modified by opening them | 0 | 0 | 0 |

The same numbers on both systems. A scratch Avalonia program put those lists into a `TreeView` and a
room's background into an `Image` and drew the window without a display: with Avalonia 12.2.1 on Windows
(.NET 8, .NET 10) and in WSL (.NET 8), then with 11.3.23 (decision 2). The frames of the two
frameworks on Windows are the same bytes; those of the two systems differ, so a test compares what a view
holds, or pixels of the picture area, never a whole frame.

What the runs showed that the plan has to answer:

- **A load is not read-only on disk:** it makes the current directory the project's, and creates the standard
  folders (`AudioCache`, `Compiled`, `Compiled/Data`, `Fonts`, `Speech`). "Read-only" below means no edit
  and no save.
- **The lists of the type converters are empty outside the WinForms editor:** a character's `StartingRoom`
  has no standard values. Eight converters of `AGS.Types/PropertyGridExtras` hold a static list that the
  components set (43 calls in 6 component files, and `ColorMode` in `SettingsComponent`). Slice 2 moved that:
  `GameStatics.Fill` (EDITOR.md "Property edits").
- **Avalonia's decoder is not enough for a palette image.** All 272 masks are 8-bit palette PNGs whose
  palette holds one color more than once, so an index cannot be read back from a color; 14 of the 15
  backgrounds of the 8-bit game carry a `tRNS` chunk, which Avalonia draws as holes. The core needs a
  reader that gives the indices (section 3.2).
- **One project per process:** the core reads rooms and scripts relative to the current directory, and the
  converters' lists are static. The new front end opens one project, as the WinForms editor does.

## 3. The first slice, read-only: the project tree and the room viewer

Done, but for the checks by hand of 3.3 (LOG.md "6.8 slice 1", OPEN.md "6.8 slice 1"). Where it was built
otherwise than planned below: the sample of `Tools/test/data` holds no PNG, so the tests of `PaletteImage`
make their files, and the comparison with GDI+ ran on the 377 room images of the three projects; the room
pane has seven layers (the eighth filter, "Nothing", is no layer); the rectangles are `RoomItemBounds`; the
viewer reads no `.crm.user`, so every layer starts hidden as the pane's do without that file, and selecting a
layer shows it; the views are XAML with compiled bindings (EDITOR.md "Where things are").

### 3.0 Step 0, before any view

Done, but for the runs in CI: nothing is pushed, and the macOS job has never run (LOG.md "6.8 step 0", OPEN.md
"6.8 step 0").

- **0a. The libraries to `net48;net10.0`.** `TargetFrameworks` of `AGS.Types`, `AGS.Editor.Core` and
  `AGS.Editor.Core.Tests`; `LangVersion` 8.0 under the condition `'$(TargetFramework)' == 'net10.0'` in
  `Editor/Directory.Build.props`; `dotnet-version: 10.0.x` in `ci.yml`'s `editor-core-linux`;
  `Script/linux_jobs.sh editor`; the texts that name `net8.0` (`prepush.py`, EDITOR.md, AGENTS.md); the
  .NET 10 SDK in the WSL of the desktop and the laptop. Visual Studio 2022's `MSBuild.exe` cannot build for
  `net10.0` (measured: NETSDK1045, it takes the .NET 9 SDK), so the solutions build `net48` alone and
  `dotnet build` the `net10.0` target (EDITOR.md "Where things are").
  *Done when:* the tests of the model and the core pass for `net48` and `net10.0` on Windows and for
  `net10.0` on Linux, and the `net48` assemblies have the public API they had (`.compare/helpers/60/s61/api6.sh`).
- **0b. Stored paths with `/`.** In `ProjectPaths.MakeSourcePathsRelative`, which runs at every load over the
  sprites, the font files and the audio clips: a relative path gets `/` for `\`; a path absolute on any
  system (`C:\...`, `\\server\...`, `/...`) stays as it is (`ProjectPaths.MakeStoredPath`). The same in
  `Tools/data/agfreader.cpp` for the sprites and the audio clips (`Path::MakeStoredPath`), since the tools
  read `Game.agf` themselves; they do not read a font's source file.
  *Done when:* a core test loads a sample with `\` values and finds them with `/`, in memory and in the
  saved file, on both systems; a tools test builds a project with such an audio path on Linux;
  `compare_builds.py` is unchanged; `compare_projects.py` is identical on the test game and differs on the
  two private games in those lines only, after which the reference editor moves (decision 8).
- **0c. The two projects**, for `net10.0` (for `net48` too as first built: decision 2). `AGSEditor <Game.agf>` loads the project through
  `ProjectFile.Load` and shows a window with the game's name; a project that needs an upgrade is refused
  with a message (the upgrade's wizard and six of its tasks are in `AGS.Editor`); it holds the project's
  lock as the WinForms editor does. `ci.yml`'s Linux job and a step of the Windows editor job build and
  test both projects, and a macOS job tries to in a full run (decision 10; section 7); in `prepush.py` a
  change under `Editor/AGS.Editor.Avalonia` needs `editorcore` (Linux) and the stage `avalonia` (Windows);
  two rule tests keep the program to the model and the core (`ProgramAssemblyTests`).
  No solution holds the projects and `dotnet build` writes nothing where MSBuild.exe builds the WinForms
  editor (EDITOR.md "Where things are").
  *Done when:* a headless test opens `Tools/test/data` and reads the window's title, on Windows and on
  Linux, in CI.

### 3.1 The project tree

**Calls in the core today:** `ProjectFile.Load`, the game's folder trees (`Game.RootCharacterFolder` and the
others), `EntityPaths.Children` (17 roots: three objects and 14 lists, an element with its ID, name and
folder).

**Still in `AGS.Editor`:**

| What | Where | Lines |
|---|---|---:|
| The tree's nodes: 20 roots (one per component, in the order `ApplicationController` adds them), the folders, the leaves, their IDs, labels and icon keys | 47 methods of 13 files in `Components/` (those that call `AddTreeRoot`, `AddTreeBranch` or `AddTreeLeaf`, and `GetNodeID`, `GetNodeLabel`, `RePopulateTreeView`), and one line of each of the 20 constructors | 405 |
| The tree control's wrapper: context menus, label edit, drag and drop, keys | `GUI/ProjectTree.cs`, `GUI/ProjectTreeItem.cs` | 584, 35 |
| Folders: new, rename, delete, move, with the tree | `Components/BaseComponentWithFolders.cs` | 689 |
| The icons: 127 `RegisterIcon` calls over 175 `.ico` files | `Resources/` of `AGSEditor.exe` | |

What the core's lists lack for the tree: four roots (custom properties, global variables, plugins,
translations), the fixed branches (a room's "Edit room" and "Room script", a script module's header and
script, "Font Files" and "Fonts", the audio's "Speech" and "Types") and the folders as nodes.

**Order:**

1. `ProjectTreeNodes` in the core: the nodes of a game as data (ID, label, icon key, greyed out, children),
   written from the 405 lines; a test lists the nodes of the sample. About 250 lines.
2. The WinForms components take their labels from it where a body becomes a call (decision 5).
3. The view and its view model in the new program; the tree's icons, drawn new (decision 7). No context
   menu, no rename, no drag: they come with the slice that edits the kind.

### 3.2 The room viewer

**Calls in the core today:** `ProjectRooms.Open(game, n)` (the room of `data.xml`, the one instance of its
number), `UnloadedRoom.GetBackgroundFileName` and `GetMaskFileName`, the room's lists (objects, hotspots,
regions, walkable areas, walk-behinds, edges), the game's characters, views and sprite sizes.

**Still in `AGS.Editor`:**

| What | Where | Lines |
|---|---|---:|
| The layer tree's model, the areas' use and the layer interface: no WinForms, no `Factory` | `Panes/Room/RoomLayerTree.cs`, `RoomAreaUsage.cs`, `RoomEditFilters/IRoomLayer.cs`, `DesignTimeProperties.cs`, `AreaDrawMode.cs` | 393, 120, 74, 31, 11 |
| Their tests | `AGS.Editor.Tests/Editor/Panes/RoomLayerTreeTests.cs`, `RoomAreaUsageTests.cs` | 357, 174 |
| The images of a room: load, the 8-bit remap, the cache | `Components/RoomsComponent.cs:2617-2671`, `2735-2752`, `2800` | 74 |
| The background and a mask over it: the mask's colors (gray for the others, the selected one bright, index 0 clear), its transparency | `RoomsComponent.cs:2423-2482` | 60 |
| The rectangle of an object and of a character (the size from the native sprite set) | `ObjectsEditorFilter.cs:110-115`, `CharactersEditorFilter.cs:69-90`, `Utils/Utilities.cs:577-580` | 32 |
| What each of the eight layers holds: its items, their names and states | `GetItemName`, `GetItemState`, `GetItemID`, `InitGameEntities` of the filters in `RoomEditFilters/` | about 100 |
| Painting, per layer | `Paint` of five filters, `DrawCharacter` | 216 |
| Room and window coordinates, zoom | `RoomEditorState`, `Panes/Room/RoomSettingsEditor.cs:1182-1280` | 99 |
| The pane, the filters' mouse and keys, the layer tree's control, the design data of `.crm.user` | the rest of `Panes/Room/` (6,211 lines in all), `Components/RoomDesignData.cs` | |

**Order:**

1. `[move]` the five files of the first row and their two tests into the core and its tests (629 and 531
   lines), namespaces kept.
2. `PaletteImage` in the core: reads an 8-bit palette PNG into its size, indices and palette (all five row
   filters; `tRNS` read and not applied). About 150 lines. *Proof:* a test in `AGS.Editor.Tests` compares
   its indices with GDI+'s for every PNG of a sample folder, and by hand for the 377 room images of the
   three projects.
3. `RoomMaskColors` in the core: the 256 colors a mask is drawn with, from `RoomsComponent.cs:2444-2470`.
4. The rectangles of objects and characters in the core, with the size of the model's `Sprite` (every
   room object of the three projects has its sprite in the model's list; not compared with the native
   sizes).
5. The layers' contents in the core: classes that implement `IRoomLayer` over a room and the game, without
   paint or mouse. About 150 lines. The filters keep theirs until slice 5.
6. The view: the background (the decoder's picture; for an 8-bit room `PaletteImage` with the room's
   palette), a mask over it, the edges, objects and characters as outlined rectangles with their names
   (their pixels wait for 6.7c), zoom and pan, the layer tree with its visibility marks.

### 3.3 Done when

Headless tests, on Windows and on Linux in CI: the tree of the sample shows the nodes of
`ProjectTreeNodes`; a room's view holds a picture of the room's size; a pixel inside a hotspot has the
mask's color with the hotspot layer shown and the background's without. By hand, once, on each system:
the program opens the test game and the two private games, every room opens, and the project's files are
the ones they were (`git status`, or a listing with hashes, but for the standard folders); on Windows and on
Linux a pane is dragged to another side, floated, docked again and pinned
(decision 12). Then the build goes to the user, who tries it (decision 16).

## 4. What waits for 6.7c

The library and its wrapper are there (LOG.md "6.7c"), but for `.crm` files; the first three rows wait for 6.7e.

| Waits for the C library (6.7c, 6.7e) | Does not |
|---|---|
| A sprite's pixels: the sprite manager, import and export; the previews of views, characters, inventory items and cursors; objects and characters drawn in a room | The project tree; a room's background, masks, edges and outlines |
| Fonts: the font pane's preview, a GUI's text | Properties, events, undo and redo, the save (the sprite file is not touched while nothing changes a sprite) |
| A GUI's preview: the GUI editor | Scripts and dialog scripts as text; the build and the run through the tools |
| `.crm` read: "Import existing room", room templates | Global variables, the text parser, lip sync, the custom property schema, translations, the audio clips' list, settings |
| | Painting masks, importing backgrounds, the 8-bit import's palette work (the core's since slice 5: it was no native code) |

41 functions of `NativeProxy` are called from 180 places in `AGS.Editor`; 112 of the calls are
`GetNativeConstant`, which 6.7b ports to C#. The sprite tools already cross `ISpriteStore`: 6.7e's implementation over the C
library serves both editors.

## 5. The later slices

In this order; each ends with its proof passing in CI on Windows and Linux. A slice moves what it needs
into the core first, as `[move]` commits where a file moves whole.

**Slice 2 is done**, but for a try in a real window (LOG.md "6.8 slice 2", OPEN.md "6.8 slice 2"). Where it
was built otherwise than its row says: `GridEdits` stays in the WinForms editor (it names `GridItem`; the
new grid writes commands, which pass `EditRules` themselves); the core's `ProjectSections` holds, beside the
sections' names and order, what the WinForms components write into them, so that the program's save is the
WinForms editor's; a load keeps the project's build targets, so a save no longer depends on the engine
files beside the editor; the program is `AGSEditor --resave`; several objects are edited at once, from the
tree (decision 13). A property that `set` refuses has a read-only row and no cell yet, and a color, a sprite
and a view are typed as numbers: their choosers come with the slices of their panes. After the user's try,
General Settings and Default Setup of row 4 open as documents with a full grid already; row 4 keeps what
their grids lack (a date cell, the refused properties' cells).

**Slice 3 is done**, but for a try in a real window (LOG.md "6.8 slice 3", OPEN.md "6.8 slice 3"). Where it
was built otherwise than its row says: the build's steps became one function for every front end
(`ProjectBuild` over `IBuildHost`), not moved bodies; the completion's rules moved too (decision 18), which
the row did not list; of `BuildTargets/` the targets Data, Debug, Linux and Web moved (decision 19), and the
editor's native writer of `acsetup.cfg` gave way to `agfexport game-cfg --gfx-driver`; of `TextProcessing/`
the three generators that raise the editor's "process all game texts" event stay with `TextProcessingHelper`;
the MCP server's tests moved whole but those of the sprite tools, and a front end may have no sprite store.
The program is `AGSEditor --compile` under `compare_builds.py`. The script pane has no hover tip, brace
matching, folding or breakpoints, and a build message about a dialog script opens nothing before slice 4.

**Slice 4 is done**, but for a try in a real window (LOG.md "6.8 slice 4", OPEN.md "6.8 slice 4"). Where it
was built otherwise than its row says: `BaseComponentWithFolders` did not move: folders became paths and
commands of the core (`FolderChangeCommand`, `MoveCommand`) and the WinForms components keep their handlers,
which for the four kinds that own files still change files at once (decision 22); what a tree node can do is
one core class for a front end (`ProjectTreeCommands`); the pass over all game texts, its three generators and
a translation's Update, Compile and Make default moved, which slice 3 had left; the follow-ups of the color
depth and the resolution are the core's, and the text format has no cell (the editors offer UTF-8 alone). Not
built: copy and paste, "Change ID", import and export, "Find all usages". The row's "the WinForms editor opens
the result unchanged" was not run: the core's tests save and load what the commands made.

**Slice 5 is done**, but for a try in a real window and the user's review of decisions 25 to 31 (LOG.md "6.8
slice 5", OPEN.md "6.8 slice 5"). Where it was built otherwise than its row says: the filters did not move:
what they do became functions and commands of the core (`MaskStroke`, `RoomThings`, `BackgroundCommand`,
`MaskResolutionCommand`), and the WinForms filters keep their mouse code and call the moved drawing, design
data and palette arithmetic; the core holds a room's images (decision 25); rooms are made and deleted through
their row, which the row did not list. Of the proof, "a room saved by both editors" cannot hold by bytes (the
core's PNG writer is not GDI+'s) and the pane's save needs a window: the room file that `crmbuild` builds from
a room saved by the program is byte for byte the one built from the same pictures written again by GDI+, and
the program's `--resave` is the WinForms editor's. Not built: the pane's tool keys, a room from a template or
a `.crm` file, a room's new number, objects and characters as pictures (slice 6).

| # | Slice | Moves into the core | Proof | Done when |
|---|---|---|---|---|
| 2 | **Properties, events, undo, save.** A grid over `PropertyAccess.Describe`, edits through `SetPropertiesCommand` and `CommandStack`, the Events tab from `GameObjectEvents`, `ProjectFile.Save` | The converters' lists as one function of the game (the 43 calls); `GridEdits` (53 lines); the names and order of the 26 `<Component>` sections of `Game.agf`, which a save writes although the program has no such component | The sweep of `ChangesAgainstFilesTests` through the new grid; `AGSEditor.Avalonia --resave` under `compare_projects.py` against the WinForms editor | Every settable property of the sample is set, undone and saved from the grid; the resaved folders are identical on Windows, and on Linux but for line ends |
| 3 | **Scripts, build, run, the MCP server.** A text editor with autocompletion and call tips, the output panel, build and run through `agsbuild`, `IProjectFrontEnd` implemented by the new program | `Build/` (11 files, 2,393 lines, no WinForms, no `Factory`), `AutoComplete.cs` (1,064), `Utils/ScriptParsing.cs` (589), the UI-free files of `TextProcessing/` and `BuildTargets/`, the build's steps of `AGSEditor.cs` and `Tasks.cs` | `compare_builds.py` with the new program as the editor; of the 252 tests that stayed in `AGS.Editor.Tests` for their fixtures, those that need `MessageCapture` and `AutoComplete` move to the core's tests and run on both frameworks (those that need the sprite sheet's picture wait for slice 6) | The test game builds and runs from the program on Windows and Linux, byte for byte what `agsbuild` builds; an MCP client drives it |
| 4 | **The panes without pictures:** dialogs, global variables, text parser, lip sync, custom property schema, translations, audio clips (list and import), general settings, default setup, new, delete, rename, folders and drag in the tree | What each component does to the model at its commands (`BaseComponentWithFolders` 689 lines, and the components' handlers) as rows of `EntityPaths` and commands | The sweep of create, undo, delete, undo for each new kind; headless tests per pane | Each of these kinds is made, edited, deleted and saved, and the WinForms editor opens the result unchanged |
| 5 | **Room editing:** masks painted, things moved, edges, backgrounds imported, the layers' lock and visibility in `.crm.user` | The filters' logic without paint (`BaseAreasEditorFilter` 861, `BaseThingEditorFilter` 581 and the six others), `RoomDesignData`, a writer in `PaletteImage`, the background's 8-bit remap (`PaletteUtilities.cs`, 298 lines over `System.Drawing`) | A mask painted in a headless test is the file `crmbuild` reads; `compare_projects.py` on a room saved by both editors | A room is made and edited whole in the program, and the engine's corpus run passes on it |
| 6 | **Sprites** (after 6.7e's sprite area): the sprite manager, import, the panes of views, characters, inventory items and cursors with their previews, objects and characters drawn in rooms | `SpriteTools.cs` (975) and the import's rules over `ISpriteStore`; the view loop's drawing is the UI's (PLAN.md 6.7) | The sprite commands' tests over the real store on both systems; a pixel comparison of previews with the WinForms editor's | The sprite file written by the program is byte for byte the WinForms editor's for the same imports |
| 7 | **Fonts and GUIs** (after 6.7e's font and GUI areas): the font pane, the GUI editor | `GUIEditor.cs`'s model part (1,521 lines) | The pixel comparison of GUI and font output that 6.7c owes, through the new program | Every GUI of the corpus draws as in the WinForms editor |
| 8 | **The rest:** preferences, color themes, the start page, a new game from a template (6.7b), the debugger (`Debugger/`, 983 lines, has a file-based channel beside the named pipes), help, the palette pane, the audio preview (decision 14), the plugin interface (decision 6) | `EditorPreferences.cs` (1,166, over `System.Configuration`), `Debugger/` | Headless tests; a debug session on Linux; a sample plugin built and loaded in a test | The list of the WinForms editor's menu commands has no entry without a counterpart or a written "dropped" |
| 9 | **Packages:** self-contained `net10.0` builds for Windows, Linux and macOS, with the engine and the tools beside the program; CI's release jobs | | A package of each system starts and builds the test game on a clean machine or container | The user releases it |

For scale, the WinForms side today: `AGS.Editor` 85,942 lines (panes 25,550, of which the script editor's
three files 4,558, the sprite panes 2,822, the GUI editor 1,521; components 13,055; `GUI/` 21,326),
`AGS.Controls` 21,031.

## 6. The WinForms editor

- **It stays the editor that is released** until slice 9 is done and the user says the new one replaces it.
- **It gets bug fixes, and calls into the core** (decision 5): when a slice moves a function into the core,
  the WinForms code calls it, so that there is one definition (EDITOR.md: a tool is a row over core
  functions that the editor calls too). No new pane, control or command.
- **Its proofs stay:** `AGS.Editor.Tests` in the `msbuild` stage, `compare_projects.py`, `compare_builds.py`.
  A core function that both editors call is tested in `AGS.Editor.Core.Tests`.
- **`AGS.Native` goes before it** (6.7f), whatever the new front end's state.
- **At the switch, deleted in one task:** `AGS.Editor`, `AGS.Controls`, `AGS.Types.WinForms`, `AGS.Editor.Tests`
  but what moved; `EditorTypeNames`, the 110 `[Editor]` and 11 `[PropertyTab]` strings (a `[ValueKind]`
  attribute in their place, which `KindOf` reads); the 175 `.ico` files; DockPanelSuite, `Editor/scintilla`,
  irrKlang, `Magick.NET.SystemDrawing`; the MSBuild editor solutions and their CI jobs. WinForms plugins
  end there (decision 6). The libraries' `net48` targets go with it: nothing runs on .NET Framework then, the
  editor needs Windows 10 (decision 2) and the model's and the core's source is no longer held to C# 7.3.
  L.1 (the import of 3.x projects) is built after it, on the new editor.

## 7. Not decided

- **The macOS job runs in a full run only** (a tag, the weekly schedule, `-f full=true`), as `macos.yml`'s
  jobs: `ci.yml` lets nothing wait on a hosted macOS runner. In every run instead it would keep a light run
  in progress while it waits for a runner. The job has never run: its probe (decision 10) is postponed by
  the user, so its first run is the next full run.

- **When the targets Windows and Android come to the program** (decision 19). Windows needs what `AGS.Native`
  does to the engine's `.exe` (its icon and version information), Android its tools; neither is
  in a slice's row. Slice 9's packages are the latest place.

Known and not a question: a project written on one system and opened on another has every line changed by
its first save (OPEN.md "6.0 step 3"), so a parity run across systems compares with line ends made the same.

## 8. How the counts were made

At `2780b3450`, from the repository's root, with Git Bash.

- Lines of a project: `git ls-files Editor/<project> | grep -E '\.(cs|cpp|h)$' | xargs -d '\n' cat | wc -l`;
  of a file: `wc -l`; of a folder with its subfolders: `find <folder> -name '*.cs' | xargs cat | wc -l`.
- `[Editor]` attributes: `grep -rhoE "\[Editor(Attribute)?\(EditorTypeNames\.[A-Za-z]+" --include=*.cs Editor/AGS.Types | sed 's/.*\.//' | sort | uniq -c`
  (110 of 11 names; files: the same with `-l`); `[PropertyTab]`: `grep -rcE "\[PropertyTab\(EditorTypeNames" --include=*.cs Editor/AGS.Types`;
  classes that describe their own properties: `grep -rlE "class [A-Za-z]+ *:.*ICustomTypeDescriptor" --include=*.cs Editor/AGS.Types`.
- The tree: `grep -c AddTreeRoot Editor/AGS.Editor/Components/*.cs` (20 files with one);
  `grep -rn "RegisterIcon(" --include=*.cs Editor/AGS.Editor | wc -l`; the 47 methods are those of
  `Components/*.cs` whose body calls `AddTreeRoot`, `AddTreeBranch` or `AddTreeLeaf` or whose name is
  `GetNodeID`, `GetItemNodeID`, `GetNodeIDForFolder`, `GetNodeLabel`, `GetItemNodeLabel`, `GetFolderIconKey`,
  `RoomNodeIcon`, `RePopulateTreeView...` or `PopulateTreeFor...`, counted from the signature to the
  closing brace by a local script; a file's range given as `file:first-last` is read with `sed -n`.
- The converters' lists: `grep -rEh "TypeConverter\.(Set|Refresh)[A-Za-z]*(List|Range)\(" --include=*.cs Editor/AGS.Editor | wc -l`.
- `NativeProxy`: `grep -rhoE "NativeProxy\.(Instance\.)?[A-Za-z]+" --include=*.cs Editor/AGS.Editor | sed 's/.*\.//' | sort | uniq -c`,
  without `Instance` and the four Win32 imports of the same file.
- Folders without WinForms and `Factory`: `grep -l "System.Windows.Forms\|Factory\." <folder>/*.cs`.
- `<Component>` sections: `grep -o '<Component Name="[^"]*"' Game.agf` on the test game (26, one with
  content).
- Stored paths: the elements of `Game.agf` whose text holds `\` or `/` and no space or `//`, by element
  name, on the test game (`AlanDrake/ags-test-games`, branch `ags4-draconian`, `ags4/auto-test`) and two
  private games. Room images: the `IHDR` chunk (bit depth, color type), the `PLTE` and `tRNS` chunks of
  every `Rooms/<n>/*.png`.
- .NET 10: `dotnet build Editor/AGS.Editor.Core.Tests/AGS.Editor.Core.Tests.csproj -c Release -p:TargetFrameworks=net10.0 -p:AgsSolutionsDir=<a scratch folder>/`
  fails with 48 errors, and with `-p:LangVersion=8.0` builds; `dotnet test` on the built
  `AGS.Editor.Core.Tests.dll` (.NET SDK 10.0.404).
- The scratch programs (local, under `.compare/s68/`, none of it in the repository): `probe` (the core's path
  functions; a load, the lists, every room), `provider` (a `TypeDescriptionProvider` over a semantic
  attribute), `ava` (Avalonia 12.2.1 over the core, drawn headless), `ava11` (the same on Avalonia 11.3.23
  with `Dock.Avalonia` and `AvaloniaEdit`, for `net48` and `net10.0`, drawn headless or in a window closed
  after a second); their runs in WSL through `.compare/helpers/68/`.
- A package's frameworks and release date: `https://api.nuget.org/v3-flatcontainer/<id>/<version>/<id>.nuspec`
  (`targetFramework`) and `https://api.nuget.org/v3/registration5-gz-semver2/<id>/<version>.json` (`published`).
- `ags-for-mac`: a shallow clone of `a-riddle-fan/ags-for-mac` at `3a5ba45`, outside the repository; its
  `.csproj` files, `wc -l` of the named files of `src/AGS.Editor.Avalonia`, `grep -rlE "Insight|Folding" src`.

**Not run:** Windows 7 and 8.1; .NET 10 on Linux (the WSL has the .NET 8 SDK); macOS; `AvaloniaEdit` and
`Dock.Avalonia` beyond one editor and one layout shown (no completion list, no drag of a pane); an audio
player; the model's sprite sizes against the native ones. **Read, not run:** Avalonia's pages on supported systems
and on the changes of version 12, the NuGet packages' version lists and dependencies, .NET's support dates.
The 252 tests of slice 3 are OPEN.md's count; the line estimates of new code ("about") are estimates.
