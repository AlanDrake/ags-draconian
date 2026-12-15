# The editor's core and its MCP server

The rules for code that changes the editor's model: the command stack, property edits, rooms and dialogs as
documents, the MCP server, and the links of event handlers at a build. Read when changing editor code (`Editor/`)
or the MCP server. The plan of the editor's split is PLAN.md phase 6 (6.3 has the server's note), that of the
Avalonia front end [AVALONIA.md](AVALONIA.md); how each slice
went is in LOG.md ("6.3: the MCP server's first slice", "... second slice", "... third slice", "... `create` and
`delete`", "F.8"); its open
items are in OPEN.md ("6.3 MCP").

## Where things are

- `Editor/AGS.Editor.Core/Changes`, `Model` and `Mcp` with `Editor/AGS.Editor/Mcp`: the command stack, the paths
  and rules, the MCP server.
- `Editor/AGS.Types.WinForms`: what the WinForms editor shows to its components and plugins (the pane base
  `EditorContentPanel`, `ContentDocument`, `MenuCommand`, the templates, `IEditorComponent`, `IAGSEditor` and the
  controller interfaces), in the namespace `AGS.Types`. `AGS.Types` and `AGS.Editor.Core` reference neither it
  nor `System.Windows.Forms`, and of `System.Drawing` they use `Color`, `Point`, `Size` and `Rectangle` only
  (`CoreAssemblyTests`): a type that needs a control, a key, an icon or a bitmap goes there or into the editor.
- **A build is the core's** (`Editor/AGS.Editor.Core/Build/`, `BuildTargets/`, `Scripts/`, `TextProcessing/`). A
  game is built by the C++ tools (`agsbuild`), the editors' builds too (AGENTS.md "Facts that differ from
  upstream"): `Build/` holds the tool runners (`BuildToolRunner`, `ToolProcess`; a tool's file name is
  `ToolFiles.FileName`, so they run off Windows) and **`ProjectBuild.Build` and `BuildForRun`, the build's steps
  for every front end**, over an `IBuildHost` (the tools' folder, the open rooms, the save, the progress display,
  what a front end adds before the tools run: the WinForms editor's components and plugins); `TestRun` is the
  run's command line and start. `BuildTargets/` holds the targets Data, Debug (the run's layout in `_Debug`),
  Linux and Web over a `BuildSite`; Windows and Android stay in the WinForms editor (`AGS.Native`, the Android
  tools), and a front end registers the targets it has, a build leaving out a selected one that is not
  registered, with a warning. A target's `acsetup.cfg` is written by `agfexport game-cfg` (`--gfx-driver` for
  the target's driver). `Scripts/`: the scripts' parsing (`AutoComplete`), **the completion list, the call tip
  and "go to definition" as rules over `IScriptText`** (`ScriptCompletion`: what a pane shows of its text, a
  position in the pane's own unit; `ScintillaWrapper` and the program's script pane both call it), the
  generated headers (`GeneratedHeaders`; `agsdefns.sh` is embedded once, in the core, from
  `Editor/AGS.Editor/Resources`), `ScriptImports`, `ScriptGeneration`. `TextProcessing/`: the text processors
  without UI, and the pass over all game texts with its generators (`TextProcessingHelper.ProcessAllGameText`
  takes the rooms' pass: the WinForms editor's handler, or `ProjectRooms.ProcessAllRoomTexts`, which marks rooms
  modified and saves nothing).
- **What a pane did to the game beyond one property is a core function** beside the project's other ones:
  `ProjectTranslations` (Update, Compile, Make default language), `ProjectAudio` (a source file's checks, the
  clips made for files, the reimport, the replaced source paths), `ProjectSettings` (the GUIs resized, the
  scripts converted to a new text format), `ProjectCustomProperties` (the schema's changes on the objects'
  values). **Update, Make default and the conversion are no commands:** they save the project (a `Func<bool>`
  of the caller; false stops them) and cannot be undone, so the caller asks first and forgets the history
  (`CommandStack.Clear`).
- **The C library `ags_editor_native`** (`Editor/Native`; PLAN.md 6.7): images, sprite files, the conversion of an
  imported sprite, fonts and the GUI preview, for both editors; no editor code calls it before 6.7e. Section "The C
  library" below.
- **The projects** (PLAN.md 6.1): every C# project under `Editor/` is SDK-style, `net48` and C# 7.3 (but the Avalonia front end's two: `net10.0` and C# 14), and takes
  what the projects share from `Editor/Directory.Build.props`. A source file and a form's `.resx` need no
  entry; a file embedded in `AGSEditor.exe` that is no `.resx` is listed in `AGSEditor.csproj`. A form's
  resources are named after its class (`ResourceNamesTests`); the project names no resource generator, so
  `Properties/Resources.Designer.cs` is written by hand. MSBuild builds the editor
  (`msbuild /restore Solutions\AGS.Editor.Full.sln`); the tests run with `dotnet test` on the built
  `AGS.Editor.Tests.dll` and `AGS.Editor.Core.Tests.dll`. **The solutions build `net48` alone:** the .NET 10 SDK
  needs MSBuild 18, and Visual Studio 2022's `MSBuild.exe` takes an older SDK, which fails on `net10.0`
  (NETSDK1045). The frameworks of the three projects built for both are one property of
  `Editor/Directory.Build.props` (`AgsLibraryFrameworks`), `net48` under `MSBuild.exe`; `dotnet build
  Editor/AGS.Editor.Core.Tests/AGS.Editor.Core.Tests.csproj -f net10.0 -p:Platform=x64` builds the other into
  the folder `net10.0` beside the first (`prepush.py`'s `msbuild` stage and CI's Windows editor job do).
- **The tests are two projects.** `Editor/AGS.Editor.Core.Tests` (`net48` and `net10.0`; `Types/` for the model,
  `Core/` for the core) references `AGS.Types` and `AGS.Editor.Core` only: **a test that needs no other assembly
  goes there**, and runs on both frameworks. `Editor/AGS.Editor.Tests` (`net48`) references the editor, and
  compiles the three helpers both use (`TestProject`, `ProjectSamples`, `SweepValues`) from the other project.
  The first also runs on Linux (`ci.yml`'s `editor-core-linux`; `prepush.py`'s stage `editorcore`, which is
  `Script/linux_jobs.sh editor`): a test names a file with `/` or `Path.Combine`, roots a folder in
  `Path.GetTempPath()`, and where its system cannot make what it tests it ends with `Assert.Ignore`
  (`ProjectSamples.NeedsAnOpenFileToBeHeld`), never with `[Platform]`: NUnit 3.12 on .NET then leaves the whole
  fixture out, without a word.
- **`AGS.Types` and `AGS.Editor.Core` are also built for `net10.0`**
  (`Solutions/.lib/<platform>/<configuration>/net10.0`; `dotnet build` builds the two; their source stays
  C# 7.3 and that target compiles as C# 8, which .NET's `ICustomTypeDescriptor` needs) **and build on Linux**
  (`ci.yml`, `editor-core-linux`): what only one framework or system has goes behind `#if NET`,
  `#if NETFRAMEWORK` or `OperatingSystem.IsWindows()`, as the pipe's access rule does
  (`Mcp/PipeTransport.cs`); a file is named with the case it has on disk.
- **The Avalonia front end** (AVALONIA.md; PLAN.md 6.8). `Editor/AGS.Editor.Avalonia` is the program `AGSEditor`
  for `net10.0` alone (Windows 10 and later, Linux, macOS), in the namespace `AGS.Editor` (a namespace `AGS.Editor.Avalonia` would hide
  `Avalonia`); of the editor's assemblies it references the model and the core only (`ProgramAssemblyTests`).
  `Editor/AGS.Editor.Avalonia.Tests` are its tests without a display (`Avalonia.Headless.NUnit`: a test marked
  `[AvaloniaTest]` makes the program's windows and reads what they hold), each on a copy of the sample project
  in the temporary directory, since a load makes the project's folder the current directory and creates folders
  in it. **No solution holds the two projects:** `dotnet build
  Editor/AGS.Editor.Avalonia.Tests/AGS.Editor.Avalonia.Tests.csproj -c Release -p:Platform=x64` builds both,
  the program into `Solutions/.avalonia/<platform>/<configuration>/<framework>` (the WinForms
  editor has the same name) and the tests into `Solutions/.test/<platform>/<configuration>/Avalonia/<framework>`.
  **`dotnet build` writes nothing into `Solutions/.build`:** the model and the core it builds go to
  `Solutions/.lib/<platform>/<configuration>/net10.0`, and to `net48` beside it when a build names no
  framework (`Editor/Directory.Build.props`); the WinForms editor's assemblies stay those that MSBuild.exe
  compiled. A project with one framework still names it in `TargetFrameworks`: that file reads
  `TargetFramework`, which such a project has there only then. `prepush.py`'s stage `avalonia`
  builds the two and runs the tests on Windows, `editorcore` on Linux; in CI
  the Windows editor job, "Editor (.NET, Linux)" and, in a full run only, "Editor (.NET, macOS)", which fails no
  run. **What both editors say or decide has one definition, in the model or the core**
  (`AGS.Types.Version.AGS_EDITOR_TITLE`, `ProjectVersion.IsOlderFormat`): the WinForms editor calls it.
- **The program's views** (`Editor/AGS.Editor.Avalonia`): a view is XAML with compiled bindings (`x:DataType`)
  over a view model of `ViewModels/`; its code-behind holds only what a binding cannot say. **The list of
  documents is the program's own** (`MainWindowViewModel.Documents`, `ActiveDocument`), and
  **`Docking/DockBridge.cs` is the one file that names a `Dock.*` namespace** (`ProgramResourcesTests`): it
  mirrors the list into the dock's tabs and the active and the closed tab back (in another C# file a bare
  `Dock.Top` binds to the package: write `Avalonia.Controls.Dock.Top`). An icon is a `DrawingImage` of
  `Icons/ProjectIcons.axaml` whose `x:Key` is the icon key the core gives (`IconImages.Converter`; a key of
  `ProjectTreeNodes.IconKeys` without a drawing fails a test). The tests draw with Skia
  (`TestApp`: `UseHeadlessDrawing = false`), so `CaptureRenderedFrame` gives real pixels: a test compares
  pixels of a picture area, never a whole frame, reads both `Rgba8888` (Windows) and `Bgra8888`, and runs
  `Dispatcher.UIThread.RunJobs()`, `AvaloniaHeadlessPlatform.ForceRenderTimerTick()` and `RunJobs()` again
  before it reads a layout or a frame.
- **The project tree and a room's layers have one definition, in the core.** `Model/ProjectTreeNodes.cs`: the
  tree's 20 roots as data, and the ID, label and icon key of each kind of node, which the WinForms components
  call (their `RePopulateTreeView` and the tree's structure stay their own). `Rooms/`: `RoomLayerTree` and
  `IRoomLayer` (the layer tree's model), `RoomLayers` (the seven layers of a room with their items, names and
  states, and the item IDs and names that the WinForms filters take from it), `RoomMaskColors`,
  `RoomItemBounds` (the size of a sprite comes from a function: the model's list, or the WinForms editor's
  native sprite set), `PaletteImage` (an 8-bit palette PNG as indices and palette: Avalonia's and GDI+'s
  decoders give colors). Opening a room in the program reads and never writes: a missing image is shown as
  empty and named in the document (its close writes the design data when that changed: below).
- **A room's images and edits have one definition, in the core** (`Rooms/`, `Changes/`; AVALONIA.md, decisions
  25 to 31). `RoomImages.Of(game, room)` holds the room's four masks as `PaletteImage`, read at their first use,
  and the backgrounds that commands changed as PNG bytes; **a mask or a background changes through a command
  alone** (`MaskChangeCommand.Between`, `MaskResolutionCommand`, `BackgroundCommand`), which marks the image, and
  `ProjectRooms.SaveModifiedRooms` writes the marked images before `data.xml`. `MaskDrawing` draws (line,
  rectangle, fill, scaling; the WinForms `IndexedGraphics` calls it), `MaskStroke` is an area tool's gesture
  (`Begin`, `MoveTo`, `Finish` gives the command, `Cancel`; `Refusal` for a lock), `RoomThings` the hit tests
  and the moves of objects, characters, edges and baselines as commands, `BackgroundPalette` the 8-bit
  background's remap, `RoomDesignData` the `.crm.user` file over a `RoomLayerTree`, `RoomList` a new room
  (`NewRoom`, `FirstFreeNumber`, `NumberRefusal`). `PaletteImage.Write` and `TrueColorPng.Write` write PNG
  without a library: **a test compares pixels, never a PNG file's bytes** (the deflate differs per framework).
  The WinForms room pane holds its room's images as its own `Bitmap`s and saves them itself
  (`IProjectSaveHost.SavesRoom`): no core command changes an image of that room.
- **The program's room editor** (`RoomDocumentViewModel.Editing.cs`, `.Backgrounds.cs`, `.Design.cs`).
  `RoomPicture` turns the pointer and the keys into the document's calls in room coordinates
  (`PointerPressed`, `PointerMoved`, `PointerReleased`, `KeyPressed`, `MenuAt`), which the tests call too.
  **A gesture is one command, run at its release** through the window's stack (`RunCommand`); until then the
  document holds the preview (a stroke draws into the held mask, and `Finish` or `Cancel` puts it back); a
  refusal is the status line under the picture, never a message box. A room's mask resolution, which `set` refuses, has a cell through
  `PropertyGridViewModel.TakesRefused` and `CommitOverride`. The design data is read at the open and written at
  the project's save and at the close (`SaveDesign`). After every command `AfterCommand` calls
  `ProjectRooms.ClearModifiedWhereCurrent`, so that a command and its undo leave the room unmodified.
- **The program's grid, undo and save.** `OpenProject` holds the game, its `CommandStack` (`Changes`) and what
  a save needs (`Save`). `PropertyGridViewModel` shows what was selected last, the tree's nodes or a room's
  layer item (`MainWindowViewModel.SelectTreeNodes`, `SelectFromRoom`): its rows are
  `PropertyAccess.Describe`'s, those that every selected object has, and a row's cell is chosen from the
  description (`PropertyRowViewModel.CellKindOf`). **A cell writes through `PropertyRowViewModel.Commit`
  alone**: a `SetPropertiesCommand` per object (its path from `EntityPaths.PathOf`), a `CommandGroup` for
  several, run on the stack; a refusal stays in the row. **After every command, an undo and a redo included,
  `MainWindowViewModel.AfterCommand` makes the statics, the tree, the room documents and the grid again**: a
  view never patches itself after its own edit. The grid then keeps its row objects when the same rows are
  listed (focus and scroll offset stay) and builds them again otherwise. **General Settings and Default Setup
  open as documents** (`PropertySheetDocumentViewModel`: a grid of its own over the one object, the same view),
  as the WinForms editor's `BigPropertySheet` panes, and the side grid leaves them out; another object that is
  to open so needs its line in `PropertySheetDocumentViewModel.IsSheet` alone. The names' column of a grid is
  a share of its width (`NameShare`, half; `NameWidth` is computed). A question or a message goes through
  `IUserDialogs`, which a test replaces. `AGSEditor --resave <Game.agf>` (`/resave` too) loads and saves
  before Avalonia starts, so it needs no display: `compare_projects.py` runs it as the editor.
- **The program's scripts, build and run.** A script opens as a document (`ScriptDocumentViewModel` over an
  AvaloniaEdit `TextDocument`; `ScriptText` is its `IScriptText`, in UTF-16 units). **A script edit is no
  command of the stack:** the document has its own undo, and its text goes into `Script.Text` through
  `CopyIntoScript` alone, at a save, a build, a refresh of the scripts and a close. `MainWindowViewModel.Build.cs`
  holds Build, Rebuild, Run and Stop over `ProjectBuild` with the program's host (`ProgramBuild`: no components,
  no plugins), the progress view (the window's content is disabled under it) and the output panel
  (`OutputViewModel`), whose message opens its script at the line. **The tools and the engine are looked for
  beside the program, or in the folder `--tools-dir` names.** `AGSEditor --compile <Game.agf>` (`/compile` too)
  builds without a window and prints as the WinForms editor's batch mode: `compare_builds.py` runs it as the
  editor. A test builds with a stand-in tool (`AGS.Editor.Avalonia.Tests/FakeTool`), never the real ones.
- **The program's tree, lists and dialogs.** `MainWindowViewModel.Tree.cs` makes a node's menu from
  `ProjectTreeCommands` (an entry that cannot run is not shown), renames in place (F2; a refusal keeps the box
  open), deletes without a question and drops nodes (`DropTreeNodes`: the pointer's code-behind of
  `ProjectTreeView` calls it, and so do the tests). **After a command a document whose object the game no
  longer holds is closed** (`CloseDocumentsOfGoneObjects`, `DocumentViewModel.IsHeldBy`); an undo does not open
  it again. Global variables, the text parser and the custom property schema open as one list pane
  (`ListDocumentViewModel`: a list's columns, order and extras are a row of its table; the selected rows are the
  grid's objects), the lip sync as a sheet. A dialog opens as `DialogDocumentViewModel`: its options are edited
  in place through the grid's commit, its script in the script pane's editor, with the script documents' rule
  for its text. A translation's Update and Make default ask, run under the build's progress view, save and
  forget the history (`MainWindowViewModel.Translations.cs`). **A setting whose change asks first** (the color
  depth, the resolution) is taken by `PropertyGridViewModel.CommitOverride` (`MainWindowViewModel.Settings.cs`):
  "No" writes nothing.
- **What a save writes for the components** (`ProjectSections`, core): the 26 `<Component>` sections of
  `Game.agf` and `DebugLog` of `Game.agf.user`, with what the WinForms components write into them, for a
  front end that has no such component. A component that starts to write something is added there.
- **One answer on every framework and system** (`AGS.Types/Utilities.cs`, `RuntimeDifferencesTests`): text
  without a named encoding is read with `Utilities.AnsiEncoding`, never `Encoding.Default` (UTF-8 on .NET); an
  encoding is found with `Utilities.EncodingFromName`, and a file that may be in a code page is read after
  `Utilities.RegisterCodePages()` (.NET knows none without it); the encoding in an XML declaration is written
  with `Utilities.XmlEncodingName` (.NET's names are lower case, .NET Framework's `Windows-1252` is not); a
  file name or a path is checked against `Utilities.InvalidFileNameChars` and `InvalidPathChars`, never
  `Path.GetInvalid...Chars()` (off Windows they name NUL and `/`), so that a project made on one system opens
  on another. **A save writes the system's line end** (`Environment.NewLine`: CRLF on Windows, LF on Linux and
  macOS; decided, DONE.md 6.0 step 3); a script is written as it is held. A test compares saved text with the
  line ends made the same, or bytes with a file the same system wrote. **Off Windows a file that a program
  holds open can be deleted and moved**: a check that rests on such a failure opens the file without sharing
  there, as the lock file's does (`ProjectFile.CheckNotOpenInAnotherEditor`; .NET's lock is advisory).

## The MCP server

The server is behind the preference "MCP server" (off by default): a client starts
`AGSEditor.exe /mcp <project folder>`, which speaks MCP on stdin and stdout and passes each tool call to the
running editor over a named pipe (the current user's only, named after the project's folder; on Linux and macOS a
Unix domain socket in the temporary folder, where the folder's case counts, .NET refuses a client of another
user and the bridge a server of another user: `PipeTransportTests`, whose two tests with another user need `sudo`
without a password, as a CI runner has, or a run as root). A call runs on the main form's thread, never opens a dialog and is refused while
one is open or a build runs.

**The Avalonia program has the same server** over a front end of its own (`ProgramFrontEnd`, an
`IProjectFrontEnd`; `MainWindowViewModel.Mcp.cs`): on by the check item Tools > MCP server (off at each start,
nothing stored yet) or `--mcp-server`; `AGSEditor --mcp <project folder>` is its bridge, which loads no Avalonia
assembly. It has no sprite store (`IProjectFrontEnd.Sprites` is null: the sprite tools answer that this editor
cannot read or change sprites yet). A message or a question of the program during a call goes to the call's
capture (`WindowDialogs`: a question is answered No).

- **A tool is a row in `ProjectTools` over core functions that the editor calls too, never a second
  implementation.**
- **A change of the model made by a tool is an `IProjectCommand` run through `AGSEditor.Changes`** (`CommandStack`:
  undo, redo, the documents that differ from their files; `ProjectFile.Save` marks it).
- A command's undo checks that the object still holds what it wrote and restores exactly what was there (a missing
  entry as missing).
- **A command checks, before an undo or a redo writes, that the game still holds its object** (`EntityPaths.Holds`:
  by reference in the path's lists, so a rename or a new ID does not matter) and throws an `ObjectGoneException`
  when it does not: the stack then cuts its history, as `ForgetHistory` does, and the error says so. The window's
  deletes are not commands; this is how the stack learns of one.
- A new tool text is read as a client reads it: it says what the tool does to files and to the undo history.

## Property edits

- **The model part of a property edit is in `EditRules`**: what refuses a value (`CheckName` on the value asked
  for, `CheckHeld` on what the property holds after its setter), the follow-up (`Applied`) and what `set` does not
  take (`Refusal`).
- Every edit of the WinForms property grid passes `GridEdits.TakeBackRefused` before a component hears of it, and
  `set` passes the same rules: a check or a follow-up written into a component's handler is not seen by `set`.
  The Avalonia grid has no path of its own: its cells run `SetPropertiesCommand`.
- A value is what the property grid shows and takes (`PropertyAccess`); a cell's kind comes from
  `PropertyDescription.Kind` (`PropertyAccess.KindsOfEditors`: an `[Editor]` name without a row there has no
  kind).
- **A follow-up that a pane ran after its question is `EditRules.Applied`'s**, and the question stays the
  front end's, asked before the command runs: the colors remapped after `ColorDepth` (its undo writes back the
  values it recorded, since the remap loses bits), the compiled translations owed for removal after `GameName`.
  `CustomResolution` with the GUIs resized is a `CommandGroup` of the set and `ProjectSettings.ResizeAllGUIs`.
  `GameTextEncoding` stays refused: no command converts every script and saves.
- **The model's statics of the open game** (the lists of eight type converters, the range of the mask
  resolutions, the color mode, the color mapper, the cursors of the interaction schema) **are set by
  `GameStatics.Fill(game)` and nowhere else**: a front end calls it after a load and after a change of a list
  it reads. A new static of the model gets its line there and in `GameStaticsTests`.
- **Several commands as one step are a `CommandGroup`:** a member that changes nothing is left out, a member
  that fails takes the others back.
- `ChangesAgainstFilesTests` sweeps every settable property (set, undo: the files are current),
  `PropertyGridSweepTests` runs the same sweep (`PropertySweep`) through the Avalonia grid's cells, and
  `GridParityTests` compares `set` with the same edit in a real `PropertyGrid`: a new property passes all
  three or is refused.

## Making and deleting elements

- **An element is made, put into its list and taken out through its list's row in `EntityPaths`** (`New`, `Insert`,
  `Remove`, with `PlaceAtEnd` and `RemoveRefusal`; a `ListPlace` is where the element is or was: folder, index, ID,
  z-order). The row renumbers the others and moves what names an ID (`Settings.TextWindowGUI`, `DialogOptionsGUI`,
  `ThoughtGUI`). The window's New and Delete call the rows, and so does `ListChangeCommand` (the tools `create` and
  `delete`): a rule written into a component's handler is not seen by a tool.
- The window's New and Delete are not commands: they keep their questions, panes and selection, and a window delete
  of a command's object cuts the history (`ObjectGoneException`).
- **A component follows a command through `BaseComponent.ListChangedByCommand(holder, item, removed)`**, which
  `McpServerHost` calls for each element after a `ListChangeCommand` ran (turned around for an undo): the project
  tree, the pane of a removed element, the GUI, view and room panes, the General Settings pane.
- The rows that have these functions: characters, inventory items, GUIs, a GUI's controls, views, loops, frames, a
  room's objects, cursors, audio types and clips, parser words, dialogs and their options, global variables, the
  custom property schema's items, script modules, translations, rooms (`RoomList.NewRoom` makes the room for `ListChangeCommand.Insert`; a delete sets the starting room of the characters there to -1, `CharactersWithoutRoom`, and its undo puts it back; a room's number does not change). A new kind is its row's functions and a case in the sweep of `ChangesAgainstFilesTests` (create,
  undo; delete, undo: the files are current).
- **Folders have paths and commands** (`Folders/<List>/<name>/...`; `FolderTrees`): `FolderChangeCommand` makes
  and deletes a folder (`DeleteWithContents`: with its elements, one step), `MoveCommand` puts an element or a
  folder into a folder at an index and changes no ID. Two sibling folders of one name are refused.
- **What a node of the project tree can do is `ProjectTreeCommands`** (core): New's entries, New folder, the
  rename of the property that the label shows, Delete, a drop before, into or after a node, a folder's Move up
  and down, each as a command or a refusal, and what a node runs that is no command (`Actions`). A front end
  shows and runs what it gives; the WinForms tree keeps its menus.

## Documents and their files

- A script unmodified in memory and changed on disk is read again (`ProjectScripts.RefreshFromDisk`: before a
  save, a build, a pass over all scripts, each call); a pass that reads every script's text calls
  `AGSEditor.RefreshScriptsFromDisk` first.
- **Rooms are documents** (LOG.md "6.3: the MCP server's second slice"): `ProjectRooms.Open(game, n)` gives the one
  `Room` instance of a number (`Game.HeldRooms`; read from `data.xml` with the load's model fix-ups), which the room
  pane adopts; never `new Room(...)` for a room of the project.
- **`Room.Modified` is the one mark that memory may differ from the file**: a command that changes a room or its
  entity sets it at `Do` and `Undo`, a pane edit sets it, **a read never does** (opening a room, `get`, `describe`,
  `list`), and a save writes the held rooms that carry it.
- A room dropped without a save (`ProjectRooms.Drop`: the pane's "No", a file changed outside) cuts the stack's
  history (`CommandStack.ForgetHistory`), since its commands hold objects that are gone.
- A file whose stamp differs is changed only if it does not hold what a save would write
  (`FileStamp.ChangedSince`).
- **A command changes no file of an element; a save does** (AVALONIA.md, decision 22). A create, a delete or a
  rename of a dialog, a script module, a translation or an audio clip by a command owes its file changes in
  `Game.OwedFileChanges` (remove, move, copy; not written to `Game.agf`) through `ProjectFileChanges`, and an undo
  before the save cancels what its command owed. `ProjectFile.Save` makes them (`ProjectFileChanges.Apply`)
  after the host's `BeforeSave` and before it writes a file; a change that cannot be made is reported, the save
  returns false, writes nothing more and still owes it. **A removed file is moved to the process's holding
  folder** (`<temp>/AGSEditor-held/<pid>`), so that delete, save, undo, save brings it back; the folder is
  emptied when the history is cut or forgotten (`CommandStack.HistoryForgotten`) and when the project closes.
  At once, as before: a dialog's rename (`EditRules.Applied`), `ProjectAudio.Reimport`, and the WinForms
  editor's own menus for these four kinds, which are outside the stack.
- **A room made or deleted by a command follows the same rule:** a new room is held (`Game.HeldRooms`) and
  modified, and the save writes its folder (`data.xml`, the script, a black background, four empty masks); a
  deleted room owes the removal of its files (`RoomList.Files`), and the save removes the emptied `Rooms/<n>`
  folder. The WinForms room pane opens a room that a command made only after a save.
- **A dialog's files are whole after a load, and a save writes them** (LOG.md "The dialog defects of the 6.10
  inventory"): `ProjectFile.Load` reads every dialog's `.xml` and `.dasc` (`ProjectDialogs.LoadDialogFiles`),
  `ProjectFile.Save` writes each dialog that differs from its files, with or without a pane. A dialog's custom
  properties are a `<Properties>` element in its `.xml`, written only when it has a value; upstream's editor neither
  writes nor reads it (PLAN.md U.11) and drops it when it saves.

## Sprites

- **The editor holds a project's `acsprset.spr` without write sharing** (`reset_sprite_file`, `AGS.Native`): it reads
  sprites by the offsets of its load, so another process may read and copy the file and may not write into it. A
  file that another program has open for writing at the load is read without the hold.
- **The sprite tools go through `ISpriteStore`** (core); the editor's `EditorSpriteStore` calls `SpriteTools` and
  `NativeProxy` as they are, the tests' `FakeSpriteStore` stands in. The core names no `Bitmap`
  (`CoreAssemblyTests`): pixels cross the store as `ISpritePixels`, a picture as PNG bytes.
- A sprite command (`ImportSpritesCommand`, `ReplaceSpritesCommand`) holds the pixels that are not in the sprite set
  at the time and puts back the same `Sprite` objects; its document is `Game.agf`. `get_state` lists `acsprset.spr`
  as unsaved while the native sprite set is modified, the window's imports too.
- The undo of an import refuses while one of its sprites is in use (`AGSEditor.SpriteDeletionRefusal`, which the
  editor's own delete asks too).
- `picture` answers content only (a text, the PNG, a legend) and no `structuredContent`, beside which a client
  drops the text. The sheet's limits (200 sprites, 1932 pixels a side, 500,000 bytes, every pixel opaque, the
  composer's own digits) are measurements of a client (LOG.md "6.3: the MCP server's third slice").
- The native library starts once in a process: a test that needs it goes into `NativeSpriteFileTests`.

## The C library

`Editor/Native/ags_editor_native.h` is the interface and documents each function; its C# wrapper is
`Editor/AGS.Editor.Core/Native`.

- **Rules of the interface:** `extern "C"`, `agsn_` names (`ags-for-mac`'s where the meaning is the same), UTF-8,
  `AGSN_OK` or a negative `AGSN_E_*` with the text in `agsn_last_error` (per thread), opaque handles with a free
  function each, buffers of the caller with a stride, 32-bit pixels as the bytes B, G, R, A. Every exported
  function runs in a guard (`agsn_internal.h`) that takes the process's lock and turns any exception, `quit()`
  included, into an error. Only `agsn_*` is exported (a test checks it).
- **It keeps one game** (`agsn_game_setup`: color depth, palette, font folder, two options) and its fonts, and no
  sprite: a GUI's sprites are given with the call, so a sprite that is not saved yet shows too.
- **The drawing exists once:** `editor_drawing.cpp` and `acgui_agsnative.cpp` are compiled by the bridge
  (`AGS.Native`) and by the library. Each is a host of Common's GUI code with a `thisgame`, a palette and a sprite
  set of its own.
- **A sprite's conversion is the tools'** (`DataUtil::ConvertSpriteForGame`), not the bridge's; where the two differ
  is the list `Known` of `NativeConversionComparisonTests`, with the reasons.
- **A new struct or field** goes into the header and into `NativeApi.cs`: `EditorNativeApiTests` compares the two. A
  new `.cpp` goes into `Editor/Native/CMakeLists.txt` and `Solutions/EditorNative.Lib`.
- **The tests:** `Editor/Native/test` (C++, the interface only), `Core/Native` of the core's tests (the wrapper, on
  Windows and Linux), and in `AGS.Editor.Tests` the comparison with the bridge, pixel by pixel
  (`AGS_NATIVE_COMPARE_PROJECTS`, folders separated by `;`, adds projects; `AGS_NATIVE_DRAWING_RECORD` writes the
  bridge's drawings to a folder). The bridge starts once in a process: a fixture takes it from `TestBridge`. The
  library is copied beside the tests from `AgsEditorNativeDir` (`Editor/EditorNativeLibrary.targets`).

## Events and custom properties

An object's events are read and written through `GameObjectEvents` (one enumeration for the Events tab, the build
and the server; a cursor event by its UID, an empty text removes the entry), its custom properties as the child
`<entity>/Properties`.

**The editor links event handlers at a build** (PLAN.md F.8): an empty event whose script has a function of its
default name (`GameObjectEvents.DefaultHandlerName`: `cEgo_Look`, `room_Load`, `btnOk_OnClick`) gets that name, in
the model and the project files, before the save that the tools read; upstream's editor warns instead. One command
on the stack for the game's objects and the pane's room (`LinkHandlersCommand`), the other rooms' `data.xml` written
at once. The tools link nothing: `agsbuild` alone builds what the files hold. The default name has one definition,
in `GameObjectEvents`; no other code builds it.
