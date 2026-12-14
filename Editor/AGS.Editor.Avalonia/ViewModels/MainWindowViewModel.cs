using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.Linq;
using AGS.Editor.Panes.Room;
using AGS.Types;

namespace AGS.Editor.ViewModels
{
    /// <summary>
    /// What the main window shows: the title with the game's name, and a text where there is no project
    /// (none was named, or the one named was not opened); with a project, its tree (ProjectTreeNodes), the
    /// documents open on it, the property grid of what was selected last (in the tree, or in a room document),
    /// undo and redo of the project's commands, the save, and the question at close when changes are not saved.
    /// The list of documents and the active one are the truth: the window's docking shows them (decision 12).
    /// After every command (CommandStack.CommandRun) the model's statics are filled again, the tree is made
    /// again, each document and the grid are refreshed. It owns the open project.
    /// Scripts open as documents (ScriptDocumentViewModel): the Edit menu's Undo and Redo are the active script
    /// document's own, its text goes into the script at a save, at a refresh of the scripts and when it closes
    /// (CopyIntoScript), the files changed on disk are read again before a save and when the window is activated
    /// (RefreshFromDisk), and the Script menu acts on the active one. The Build menu, the output panel and the status
    /// area are MainWindowViewModel.Build.cs's, the MCP server MainWindowViewModel.Mcp.cs's.
    /// </summary>
    public sealed partial class MainWindowViewModel : ViewModelBase, IDisposable
    {
        public const string NoProjectMessage = "No project is open. Start the editor with a game file: AGSEditor <Game.agf>";
        public const string UNSAVED_QUESTION = "The project has changes that are not saved. Save them before the editor closes?";
        public const string SAVE = "Save";
        public const string DONT_SAVE = "Don't save";
        public const string CANCEL = "Cancel";

        public const string NAME_NEEDED = "You must give this object a name before creating scripts for it. Set the Name property on the main properties page.";
        public const string GO_TO_LINE = "Go to line:";

        private DocumentViewModel _activeDocument;
        private IReadOnlyList<ProjectTreeNode> _treeRoots = Array.Empty<ProjectTreeNode>();
        private readonly ScriptHeaders _scriptHeaders;

        private MainWindowViewModel(OpenProject project, string message, string toolsDirectory, bool mcpServer = false)
        {
            Project = project;
            _toolsDirectory = toolsDirectory;
            Message = message;
            Title = TitleOf(project);
            Documents = new ObservableCollection<DocumentViewModel>();
            Documents.CollectionChanged += DocumentsChanged;
            RebuildTree();
            if (project != null)
            {
                Properties = new PropertyGridViewModel(project.Game, project.Changes)
                {
                    EventFunction = MakeOrOpenEventFunction,
                    CommitOverride = SettingsCommit,
                    TakesRefused = TakesRefusedProperty,
                };
                _scriptHeaders = new ScriptHeaders(project.Game);
                // the targets a build takes, which the grid's build targets' cell lists and marks
                ProgramBuildHost.RegisterTargets(() => Project.Game, () => _toolsDirectory);
                UndoCommand = new StackCommand(Undo, () => CanUndo);
                RedoCommand = new StackCommand(Redo, () => CanRedo);
                SaveCommand = new StackCommand(() => Save(), () => !IsBuilding);
                MakeBuildCommands();
                MakeMcpServer(mcpServer);
                GoToLineCommand = new StackCommand(() => _ = GoToLine(), () => ActiveScript != null);
                ToggleLineCommentCommand = new StackCommand(() => ActiveScript?.ToggleLineComment(), () => ActiveScript != null);
                GoToDefinitionCommand = new StackCommand(() => GoToDefinition(), () => ActiveScript != null);
                SwitchScriptCommand = new StackCommand(() => SwitchToMatchingScript(), () => ActiveScript != null);
                project.Changes.CommandRun += (sender, e) => AfterCommand();
                project.Changes.Changed += (sender, e) => UndoRedoChanged();
            }
        }

        /// <summary>
        /// The property grid of the selection; null without a project.
        /// </summary>
        public PropertyGridViewModel Properties { get; }

        /// <summary>
        /// Where the messages and questions go; the main window gives its own when none is set.
        /// </summary>
        public IUserDialogs Dialogs { get; set; }

        private UndoRedoMenuItems UndoRedo
        {
            get { return new UndoRedoMenuItems(Project != null ? Project.Changes : new CommandStack()); }
        }

        /// <summary>
        /// The active document when it is a script's, or the script part of the active dialog document while it has the
        /// focus; null otherwise.
        /// </summary>
        public ScriptDocumentViewModel ActiveScript
        {
            get
            {
                return _activeDocument as ScriptDocumentViewModel ??
                    (_activeDocument is DialogDocumentViewModel dialog && dialog.ScriptFocused ? dialog.ScriptPart : null);
            }
        }

        /// <summary>
        /// The script documents and the dialog documents' script parts: their text goes into their scripts at a save, a
        /// build, a refresh and a close.
        /// </summary>
        private IEnumerable<ScriptDocumentViewModel> ScriptDocuments
        {
            get
            {
                return Documents.OfType<ScriptDocumentViewModel>().Concat(Documents.OfType<DialogDocumentViewModel>().Select(d => d.ScriptPart));
            }
        }

        /// <summary>
        /// A script document is active: the Script menu is shown.
        /// </summary>
        public bool IsScriptActive
        {
            get { return ActiveScript != null; }
        }

        // The Edit menu's Undo and Redo: the active script document's text, else the project's commands
        public string UndoText
        {
            get { return ActiveScript != null ? UndoRedoMenuItems.UNDO : UndoRedo.UndoText; }
        }

        public string RedoText
        {
            get { return ActiveScript != null ? UndoRedoMenuItems.REDO : UndoRedo.RedoText; }
        }

        public bool CanUndo
        {
            get { return ActiveScript != null ? ActiveScript.Document.UndoStack.CanUndo : UndoRedo.UndoEnabled; }
        }

        public bool CanRedo
        {
            get { return ActiveScript != null ? ActiveScript.Document.UndoStack.CanRedo : UndoRedo.RedoEnabled; }
        }

        /// <summary>
        /// The menu's Undo and Redo, enabled as CanUndo and CanRedo say; null without a project.
        /// </summary>
        public StackCommand UndoCommand { get; }

        public StackCommand RedoCommand { get; }

        /// <summary>
        /// The menu's Save; null without a project.
        /// </summary>
        public StackCommand SaveCommand { get; }

        /// <summary>
        /// The Script menu's commands, which act on the active script document; null without a project.
        /// </summary>
        public StackCommand GoToLineCommand { get; }

        public StackCommand ToggleLineCommentCommand { get; }

        public StackCommand GoToDefinitionCommand { get; }

        public StackCommand SwitchScriptCommand { get; }

        /// <summary>
        /// Saves the project, the script documents' text put into their scripts and the files changed on disk read
        /// again first (RefreshScripts); the save's messages are shown as one. Returns whether it was saved.
        /// </summary>
        public bool Save()
        {
            if (Project == null)
            {
                return false;
            }
            RefreshScripts();
            var told = new System.IO.StringWriter();
            bool saved = Project.Save(new TextUserMessages(told));
            foreach (ScriptDocumentViewModel script in ScriptDocuments)
            {
                script.ScriptStateChanged();
            }
            // The rooms' design data, after the save that made a new room's folder
            foreach (RoomDocumentViewModel room in Documents.OfType<RoomDocumentViewModel>())
            {
                room.SaveDesign();
            }
            string text = told.ToString().Trim();
            if (text.Length > 0)
            {
                Dialogs?.ShowMessage(text);
            }
            return saved;
        }

        /// <summary>
        /// Puts every script document's text into its script (CopyIntoScript), then reads again the rooms whose data.xml
        /// changed on disk (ProjectRooms.RefreshFromDisk; a room document of one dropped is opened again on the room read
        /// again, as the WinForms editor's room pane is) and the scripts (RefreshFromDisk), whose functions are made again
        /// (AutoComplete.ConstructCache), as AGSEditor.RefreshScriptsFromPanesAndDisk does: before a save, a build, and a
        /// call of the MCP server. The result has the rooms read again and whether that cut the history.
        /// </summary>
        public ScriptRefresh RefreshScripts()
        {
            foreach (ScriptDocumentViewModel script in ScriptDocuments)
            {
                script.CopyIntoScript();
            }
            if (Project == null)
            {
                return null;
            }
            IReadOnlyList<int> dropped = ProjectRooms.RefreshFromDisk(Project.Game, Project.Changes, out bool historyCut);
            ReopenRooms(dropped);
            ScriptRefresh refresh = RefreshFromDisk();
            foreach (Script script in refresh.ReadAgain.OfType<Script>().OrderBy(s => s.IsHeader ? 0 : 1))
            {
                AutoComplete.ConstructCache(script, _scriptHeaders.ModuleOf(script) != null ? _scriptHeaders.ImportedFor(script, null) : null);
            }
            return refresh.WithRooms(dropped, historyCut);
        }

        /// <summary>
        /// Makes the script's functions current (AutoComplete.ConstructCacheIfStale), a module's with the headers it
        /// imports (ScriptHeaders), as AGSEditor.MakeScriptDataCurrent: the MCP server's and the build's.
        /// </summary>
        public void MakeScriptDataCurrent(Script script)
        {
            AutoComplete.ConstructCacheIfStale(script, _scriptHeaders.ModuleOf(script) != null ? _scriptHeaders.ImportedFor(script, null) : null);
        }

        // The documents of the rooms dropped by a refresh, on the rooms read again, in their places
        private void ReopenRooms(IReadOnlyList<int> dropped)
        {
            foreach (RoomDocumentViewModel old in Documents.OfType<RoomDocumentViewModel>().Where(d => dropped.Contains(d.Number)).ToList())
            {
                bool active = ActiveDocument == old;
                var again = new RoomDocumentViewModel(Project.Game, ProjectRooms.Open(Project.Game, old.Number));
                Documents[Documents.IndexOf(old)] = again;
                if (active)
                {
                    ActiveDocument = again;
                }
            }
        }

        /// <summary>
        /// Reads again each unmodified script whose file changed on disk (ProjectScripts.RefreshFromDisk); its document
        /// shows the new text unless it is modified. When the window is activated, and in RefreshScripts.
        /// </summary>
        public ScriptRefresh RefreshFromDisk()
        {
            if (Project == null)
            {
                return null;
            }
            ScriptRefresh refresh = ProjectScripts.RefreshFromDisk(Project.Game);
            foreach (ScriptDocumentViewModel script in ScriptDocuments.Where(document => refresh.ReadAgain.Contains(document.Source)).ToList())
            {
                script.ScriptReadAgain();
            }
            if (refresh.ReadAgain.Count > 0)
            {
                _scriptHeaders?.Invalidate();
            }
            return refresh;
        }

        /// <summary>
        /// Whether a script holds what its file does not: a script document's text (a dialog document's script part's
        /// too), or a script modified in memory, a dialog's included.
        /// </summary>
        public bool ScriptsUnsaved
        {
            get
            {
                if (Project == null)
                {
                    return false;
                }
                return ScriptDocuments.Any(document => document.IsUnsaved) ||
                    Project.Game.RootScriptFolder.AllScriptsFlat.Any(script => script.Modified) ||
                    Project.Game.Dialogs.Any(dialog => dialog.Script.Modified) ||
                    Project.Game.RootRoomFolder.AllItemsFlat.Any(room => room.Script != null && room.Script.Modified);
            }
        }

        /// <summary>
        /// Whether the window may close: not while a build runs or the game the program started runs (which is told, as
        /// the WinForms editor tells it); yes when nothing is unsaved; else the user is asked, and Save closes when the
        /// save succeeds, Don't save closes, Cancel (or the question closed) keeps the window open.
        /// </summary>
        public async System.Threading.Tasks.Task<bool> CanClose()
        {
            if (GameIsRunning || IsBuilding)
            {
                if (GameIsRunning)
                {
                    Dialogs?.ShowMessage(CLOSE_WHILE_RUNNING);
                }
                return false;
            }
            if (Project == null || (!Project.Changes.UnsavedDocuments.Any() && !ScriptsUnsaved) || Dialogs == null)
            {
                return true;
            }
            string answer = await Dialogs.Ask(UNSAVED_QUESTION, new[] { SAVE, DONT_SAVE, CANCEL });
            if (answer == SAVE)
            {
                return Save();
            }
            return answer == DONT_SAVE;
        }

        /// <summary>
        /// Takes back the last command; a refusal, or the history cut for an object that is gone, is shown as a message.
        /// </summary>
        public void Undo()
        {
            if (ActiveScript != null)
            {
                if (CanUndo)
                {
                    ActiveScript.Document.UndoStack.Undo();
                }
                return;
            }
            RunOnStack(changes => changes.Undo(), CanUndo);
        }

        public void Redo()
        {
            if (ActiveScript != null)
            {
                if (CanRedo)
                {
                    ActiveScript.Document.UndoStack.Redo();
                }
                return;
            }
            RunOnStack(changes => changes.Redo(), CanRedo);
        }

        private void RunOnStack(Action<CommandStack> run, bool can)
        {
            if (!can)
            {
                return;
            }
            try
            {
                run(Project.Changes);
            }
            catch (AGSEditorException ex)
            {
                Dialogs?.ShowMessage(ex.Message);
            }
        }

        private void UndoRedoChanged()
        {
            OnPropertyChanged(nameof(UndoText));
            OnPropertyChanged(nameof(RedoText));
            OnPropertyChanged(nameof(CanUndo));
            OnPropertyChanged(nameof(CanRedo));
            UndoCommand?.Refresh();
            RedoCommand?.Refresh();
        }

        // What follows a command, its undo and its redo: the statics, the title, the tree, the documents (a script's whose
        // module is gone closed; a renamed one's title) and the grid
        private void AfterCommand()
        {
            // A room back at its saved state is no longer modified, its images' marks cleared: a save writes nothing for it
            ProjectRooms.ClearModifiedWhereCurrent(Project.Game, Project.Changes, room => false);
            GameStatics.Fill(Project.Game);
            Title = TitleOf(Project);
            RebuildTree();
            CloseDocumentsOfGoneObjects();
            foreach (RoomDocumentViewModel room in Documents.OfType<RoomDocumentViewModel>())
            {
                room.Refresh();
            }
            foreach (PropertySheetDocumentViewModel sheet in Documents.OfType<PropertySheetDocumentViewModel>())
            {
                sheet.Grid.Reload();
            }
            foreach (ListDocumentViewModel list in Documents.OfType<ListDocumentViewModel>())
            {
                list.Refresh();
            }
            foreach (DialogDocumentViewModel dialog in Documents.OfType<DialogDocumentViewModel>())
            {
                dialog.Refresh();
            }
            // the game's names may have changed: the generated header is made again
            _scriptHeaders.Invalidate();
            foreach (ScriptDocumentViewModel script in ScriptDocuments)
            {
                script.HeadersChanged();
                script.ScriptStateChanged();
            }
            Properties.Reload();
        }

        /// <summary>
        /// What is selected in the project tree, which the grid shows: each node's object, a room's node the room
        /// held in memory; a room that is not held is not opened for it, and the grid says that its properties are
        /// shown once it is open.
        /// </summary>
        public void SelectTreeNodes(IReadOnlyList<ProjectTreeNode> nodes)
        {
            if (Properties == null)
            {
                return;
            }
            var targets = new List<object>();
            string roomLine = null;
            // General Settings, Default Setup and the lip sync are shown by their documents (OpenNode), not by this grid
            nodes = nodes.Where(node => !PropertySheetDocumentViewModel.IsSheet(Project.Game, node.Item)).ToList();
            foreach (ProjectTreeNode node in nodes)
            {
                object item = node.Item;
                // A list's node is its root folder, shown where it has a property to set (the audio's defaults)
                if (item is IProjectFolder folder && folder.IsRoot && !PropertyAccess.Describe(item).Any(p => p.Settable))
                {
                    item = null;
                }
                if (item is IRoom room && !(item is Room))
                {
                    Room held;
                    if (!Project.Game.HeldRooms.TryGetValue(room.Number, out held))
                    {
                        roomLine = roomLine ?? RoomNotOpenLine(room.Number);
                        continue;
                    }
                    item = held;
                }
                targets.Add(item);
            }
            if (roomLine != null && !targets.Any(target => target != null && EntityPaths.PathOf(Project.Game, target) != null))
            {
                Properties.ShowNothing(roomLine);
                return;
            }
            Properties.Select(targets, null, nodes.Count == 1 ? nodes[0].Label : null);
        }

        /// <summary>
        /// The grid's line for a room that is not in memory.
        /// </summary>
        public static string RoomNotOpenLine(int number)
        {
            return "Room " + number + "'s properties are shown once it is open";
        }

        // A room document's selection, which the grid shows: the object of the selected layer item, else the room;
        // the list above the grid holds the room and the objects of its layers' items
        private void SelectFromRoom(RoomDocumentViewModel document)
        {
            if (Properties == null)
            {
                return;
            }
            RoomLayerNode node = document.SelectedNode;
            object target = null;
            if (node != null && node.Kind == RoomLayerNodeKind.Item && node.Layer is RoomLayer layer)
            {
                target = layer.GetItemObject(node.ItemID);
            }
            var objects = new List<object> { document.Room };
            objects.AddRange(document.Layers.SelectMany(l => l.Items.Keys.Select(l.GetItemObject)).Where(o => o != null));
            Properties.Select(new[] { target ?? document.Room }, objects);
        }

        // A list document's selection, which the grid shows: the selected rows' elements (the properties they share);
        // the list above the grid holds every row's
        private void SelectFromList(ListDocumentViewModel document)
        {
            if (Properties != null)
            {
                Properties.Select(document.SelectedItems, document.Rows.Select(row => row.Item).ToList());
            }
        }

        private void DocumentsChanged(object sender, System.Collections.Specialized.NotifyCollectionChangedEventArgs e)
        {
            foreach (ScriptDocumentViewModel added in (e.NewItems ?? new object[0]).OfType<ScriptDocumentViewModel>())
            {
                added.UndoChanged += (s, args) =>
                {
                    if (ActiveDocument == added)
                    {
                        UndoRedoChanged();
                    }
                };
            }
            foreach (DialogDocumentViewModel added in (e.NewItems ?? new object[0]).OfType<DialogDocumentViewModel>())
            {
                added.ScriptPart.UndoChanged += (s, args) =>
                {
                    if (ActiveScript == added.ScriptPart)
                    {
                        UndoRedoChanged();
                    }
                };
                added.PropertyChanged += (s, args) =>
                {
                    if (args.PropertyName == nameof(DialogDocumentViewModel.ScriptFocused) && ActiveDocument == added)
                    {
                        ActiveScriptChanged();
                    }
                };
            }
            foreach (ListDocumentViewModel added in (e.NewItems ?? new object[0]).OfType<ListDocumentViewModel>())
            {
                added.SelectionChanged += (s, args) =>
                {
                    if (ActiveDocument == added)
                    {
                        SelectFromList(added);
                    }
                };
            }
            foreach (RoomDocumentViewModel added in (e.NewItems ?? new object[0]).OfType<RoomDocumentViewModel>())
            {
                // its edits run on the stack, its files and its clipboard are the window's
                added.RunCommand = RunRoomCommand;
                added.DialogsOf = () => Dialogs;
                added.PropertyChanged += (s, args) =>
                {
                    if (args.PropertyName == nameof(RoomDocumentViewModel.SelectedNode))
                    {
                        SelectFromRoom(added);
                    }
                };
            }
            RebuildTreeIfRoomsChanged();
        }

        /// <summary>
        /// The open project, or null.
        /// </summary>
        public OpenProject Project { get; private set; }

        private string _title;

        /// <summary>
        /// The window's title: the game's name with the editor's, which follows a change of the name.
        /// </summary>
        public string Title
        {
            get { return _title; }
            private set { SetField(ref _title, value); }
        }

        private static string TitleOf(OpenProject project)
        {
            return project == null ? Types.Version.AGS_EDITOR_TITLE : project.Game.Settings.GameName + " - " + Types.Version.AGS_EDITOR_TITLE;
        }

        /// <summary>
        /// Why there is no project; empty with one.
        /// </summary>
        public string Message { get; private set; }

        public bool HasMessage
        {
            get { return Message.Length > 0; }
        }

        /// <summary>
        /// The project tree's roots, made again when the set of rooms with a document changes (their icons do).
        /// </summary>
        public IReadOnlyList<ProjectTreeNode> TreeRoots
        {
            get { return _treeRoots; }
            private set { SetField(ref _treeRoots, value); }
        }

        /// <summary>
        /// The open documents, in the order they were opened.
        /// </summary>
        public ObservableCollection<DocumentViewModel> Documents { get; }

        /// <summary>
        /// The document shown in front; one of Documents, or null.
        /// </summary>
        public DocumentViewModel ActiveDocument
        {
            get { return _activeDocument; }
            set
            {
                if (!SetField(ref _activeDocument, value != null && Documents.Contains(value) ? value : null))
                {
                    return;
                }
                ActiveScriptChanged();
                if (_activeDocument is RoomDocumentViewModel room)
                {
                    SelectFromRoom(room);
                }
                else if (_activeDocument is ListDocumentViewModel list)
                {
                    SelectFromList(list);
                }
                else if (_activeDocument is PropertySheetDocumentViewModel && Properties != null)
                {
                    // the sheet shows its object: the side grid shows nothing
                    Properties.Select(Array.Empty<object>());
                }
            }
        }

        // The Edit menu's Undo and Redo and the Script menu follow the active script
        private void ActiveScriptChanged()
        {
            UndoRedoChanged();
            OnPropertyChanged(nameof(ActiveScript));
            OnPropertyChanged(nameof(IsScriptActive));
            GoToLineCommand?.Refresh();
            ToggleLineCommentCommand?.Refresh();
            GoToDefinitionCommand?.Refresh();
            SwitchScriptCommand?.Refresh();
        }

        /// <summary>
        /// The numbers of the rooms that a document shows.
        /// </summary>
        public IReadOnlyCollection<int> OpenRooms
        {
            get { return new HashSet<int>(Documents.OfType<RoomDocumentViewModel>().Select(document => document.Number)); }
        }

        /// <summary>
        /// The window's contents for the program's arguments (ProgramOptions): the project of the game file they name,
        /// or the reason why it was not opened; the tools' folder of --tools-dir, else the program's.
        /// </summary>
        public static MainWindowViewModel ForCommandLine(string[] args)
        {
            ProgramOptions options = ProgramOptions.Parse(args);
            if (options.Error != null)
            {
                return new MainWindowViewModel(null, options.Error, options.ToolsDirectory);
            }
            if (options.GameFile == null)
            {
                return new MainWindowViewModel(null, NoProjectMessage, options.ToolsDirectory);
            }

            try
            {
                return new MainWindowViewModel(OpenProject.Load(options.GameFile), string.Empty, options.ToolsDirectory, options.McpServer);
            }
            catch (Exception ex)
            {
                // A file that cannot be read, or a project that the editor refuses (AGSEditorException)
                return new MainWindowViewModel(null, "The project " + options.GameFile + " was not opened." +
                    Environment.NewLine + Environment.NewLine + ex.Message, options.ToolsDirectory);
            }
        }

        /// <summary>
        /// Opens what a node of the tree stands for, as a double click or Enter does: a room's "Edit room" leaf
        /// (a node without children that holds the room) opens the room as a document, General Settings, Default
        /// Setup and the lip sync open as sheets (PropertySheetDocumentViewModel), the global variables, the text
        /// parser and the custom property schema as lists (ListDocumentViewModel), a dialog as its document
        /// (DialogDocumentViewModel); an open one's document comes to the front; the audio's Speech node shows its
        /// message. Returns the document, or null for a node that opens nothing (yet).
        /// </summary>
        public DocumentViewModel OpenNode(ProjectTreeNode node)
        {
            if (node != null && node.ID == ProjectTreeCommands.SPEECH_NODE_ID)
            {
                Dialogs?.ShowMessage(ProjectTreeCommands.SPEECH_HELP);
                return null;
            }
            if (node != null && Project != null && node.Item is Dialog dialog)
            {
                return OpenDialog(dialog);
            }
            if (node != null && Project != null && ListDocumentViewModel.IsList(Project.Game, node.Item))
            {
                DocumentViewModel list = Documents.FirstOrDefault(d => d.Id == node.ID);
                if (list == null)
                {
                    list = new ListDocumentViewModel(Project.Game, node, RunTreeCommand, () => Dialogs);
                    Documents.Add(list);
                }
                ActiveDocument = list;
                return list;
            }
            if (node != null && Project != null && PropertySheetDocumentViewModel.IsSheet(Project.Game, node.Item))
            {
                DocumentViewModel sheet = Documents.FirstOrDefault(d => d.Id == node.ID);
                if (sheet == null)
                {
                    var made = new PropertySheetDocumentViewModel(Project.Game, Project.Changes, node);
                    made.Grid.CommitOverride = SettingsCommit;
                    sheet = made;
                    Documents.Add(sheet);
                }
                ActiveDocument = sheet;
                return sheet;
            }
            if (node != null && Project != null && node.Children.Count == 0 && node.Item is Script script)
            {
                return OpenScript(script);
            }
            int? roomOfScript = node != null && Project != null ? ProjectTreeNodes.RoomOfScriptNode(node.ID) : null;
            if (roomOfScript.HasValue)
            {
                return OpenRoomScript(roomOfScript.Value);
            }
            IRoom room = node?.Item as IRoom;
            if (room == null || node.Children.Count > 0)
            {
                return null;
            }
            return OpenRoom(room.Number);
        }

        /// <summary>
        /// Opens the dialog as a document, or brings its document to the front.
        /// </summary>
        public DialogDocumentViewModel OpenDialog(Dialog dialog)
        {
            DialogDocumentViewModel document = Documents.OfType<DialogDocumentViewModel>().FirstOrDefault(d => d.Dialog == dialog);
            if (document == null)
            {
                document = new DialogDocumentViewModel(Project.Game, Project.Changes, _scriptHeaders, dialog, RunTreeCommand);
                Documents.Add(document);
            }
            ActiveDocument = document;
            return document;
        }

        /// <summary>
        /// Opens a module's header or script as a document, or brings its document to the front.
        /// </summary>
        public ScriptDocumentViewModel OpenScript(Script script)
        {
            return OpenScript(script, null);
        }

        private ScriptDocumentViewModel OpenScript(Script script, int? roomNumber)
        {
            ScriptDocumentViewModel document = Documents.OfType<ScriptDocumentViewModel>().FirstOrDefault(d => d.Script == script);
            if (document == null)
            {
                document = new ScriptDocumentViewModel(Project.Game, _scriptHeaders, script, roomNumber);
                Documents.Add(document);
            }
            ActiveDocument = document;
            return document;
        }

        /// <summary>
        /// Opens the room's script as a document, the script loaded first as the WinForms editor loads it
        /// (RoomsComponent.TryLoadScriptAndCreateMissing: UnloadedRoom.LoadScript, and an empty file made for a missing
        /// one, which is told); the room held in memory gets the same script.
        /// </summary>
        public ScriptDocumentViewModel OpenRoomScript(int number)
        {
            Script script = RoomScript(number);
            return script == null ? null : OpenScript(script, number);
        }

        // The room's script, loaded once
        private Script RoomScript(int number)
        {
            UnloadedRoom listed = Project.Game.FindRoomByID(number);
            if (listed == null)
            {
                return null;
            }
            if (listed.Script == null)
            {
                try
                {
                    listed.LoadScript();
                }
                catch (System.IO.FileNotFoundException)
                {
                    listed.Script.SaveToDisk(true);
                    Dialogs?.ShowMessage($"The script file '{listed.ScriptFileName}' is missing. An empty script file has been created instead.");
                }
                RebuildTree();
            }
            if (Project.Game.HeldRooms.TryGetValue(number, out Room held) && held.Script == null)
            {
                held.Script = listed.Script;
            }
            return listed.Script;
        }

        /// <summary>
        /// Asks for a line and puts the active script's caret there (Ctrl+G).
        /// </summary>
        public async System.Threading.Tasks.Task GoToLine()
        {
            ScriptDocumentViewModel script = ActiveScript;
            if (script == null || Dialogs == null)
            {
                return;
            }
            int current = script.Document.GetLineByOffset(script.CaretOffset).LineNumber;
            string answer = await Dialogs.Prompt(GO_TO_LINE, current.ToString(System.Globalization.CultureInfo.InvariantCulture));
            if (int.TryParse(answer, System.Globalization.NumberStyles.Integer, System.Globalization.CultureInfo.InvariantCulture, out int line))
            {
                script.GoToLine(line);
            }
        }

        /// <summary>
        /// Opens the declaration of the name at the active script's caret (F12): its script's document, the caret at the
        /// declaration. Returns the document, or null when there is none to open (a name of the script API's header).
        /// </summary>
        public ScriptDocumentViewModel GoToDefinition()
        {
            var found = ActiveScript?.DefinitionAtCaret();
            if (found == null)
            {
                return null;
            }
            ScriptDocumentViewModel document = OpenScriptOfFile(found.Value.Script);
            document?.Select(Math.Clamp(found.Value.Position, 0, document.Document.TextLength));
            return document;
        }

        // The document of a game's module script or header, or of a loaded room's script
        private ScriptDocumentViewModel OpenScriptOfFile(Script script)
        {
            if (_scriptHeaders.ModuleOf(script) != null)
            {
                return OpenScript(script);
            }
            IRoom room = Project.Game.RootRoomFolder.AllItemsFlat.FirstOrDefault(r => r.Script == script);
            return room != null ? OpenScript(script, room.Number) : null;
        }

        /// <summary>
        /// Opens the header of the active module script, or the script of the active header (Ctrl+M).
        /// </summary>
        public ScriptDocumentViewModel SwitchToMatchingScript()
        {
            ScriptAndHeader module = ActiveScript != null ? _scriptHeaders.ModuleOf(ActiveScript.Script) : null;
            if (module == null)
            {
                return null;
            }
            return OpenScript(ActiveScript.Script == module.Header ? module.Script : module.Header);
        }

        /// <summary>
        /// An event's button in the grid: an empty event gets the function of its default name (a command, which one Undo
        /// takes back; the function's text stays, as in the WinForms editor), which goes into the script's text (the open
        /// document's, else the script's) when the script has none; then the script opens at the function's body.
        /// </summary>
        public void MakeOrOpenEventFunction(PropertyRowViewModel row)
        {
            EventDescription description = row.Event;
            if (description == null)
            {
                return;
            }
            string function = row.Value;
            if (string.IsNullOrEmpty(function))
            {
                if (string.IsNullOrEmpty(description.DefaultName))
                {
                    Dialogs?.ShowMessage(NAME_NEEDED);
                    return;
                }
                row.Commit(description.DefaultName);
                if (row.HasError)
                {
                    return;
                }
                function = description.DefaultName;
            }
            Room room = ProjectRooms.RoomOf(row.Target);
            Script script = room != null ? RoomScript(room.Number) : Project.Game.ScriptsAndHeaders.GetScriptByFilename(description.ScriptFile);
            if (script == null)
            {
                Dialogs?.ShowMessage("The script " + description.ScriptFile + " is not in the project.");
                return;
            }
            ScriptDocumentViewModel open = Documents.OfType<ScriptDocumentViewModel>().FirstOrDefault(d => d.Script == script);
            if (open != null)
            {
                open.ReplaceText(ScriptGeneration.InsertFunction(open.Document.Text, function, description.Parameters));
            }
            else
            {
                script.Text = ScriptGeneration.InsertFunction(script.Text, function, description.Parameters);
            }
            ScriptDocumentViewModel document = OpenScript(script, room?.Number);
            int body = ScriptGeneration.FindFunctionBody(document.Document.Text, function);
            if (body >= 0)
            {
                document.Select(body);
            }
        }

        /// <summary>
        /// Opens the room as a document, or brings its document to the front.
        /// </summary>
        public RoomDocumentViewModel OpenRoom(int number)
        {
            RoomDocumentViewModel document = Documents.OfType<RoomDocumentViewModel>().FirstOrDefault(d => d.Number == number);
            if (document == null)
            {
                document = new RoomDocumentViewModel(Project.Game, ProjectRooms.Open(Project.Game, number));
                Documents.Add(document);
            }
            ActiveDocument = document;
            return document;
        }

        // A room document's command on the stack; a refusal goes on to the document (its status line)
        private void RunRoomCommand(IProjectCommand command)
        {
            try
            {
                Project.Changes.Execute(command);
            }
            catch (NothingChangedException)
            {
                // a command that changes nothing is no step
            }
        }

        /// <summary>
        /// Takes the document out of the list; the one before it, or the first, comes to the front; a room's design
        /// data is written first.
        /// </summary>
        public void CloseDocument(DocumentViewModel document)
        {
            int index = Documents.IndexOf(document);
            if (index < 0)
            {
                return;
            }
            if (document is ScriptDocumentViewModel script)
            {
                script.CopyIntoScript();
                script.Dispose();
            }
            else if (document is DialogDocumentViewModel dialog)
            {
                dialog.ScriptPart.CopyIntoScript();
                dialog.Dispose();
            }
            else if (document is RoomDocumentViewModel room)
            {
                // its design data, without a question: no undo step, no change of the room
                room.SaveDesign();
            }
            Documents.RemoveAt(index);
            if (ActiveDocument == document || ActiveDocument == null)
            {
                ActiveDocument = Documents.Count == 0 ? null : Documents[Math.Max(0, index - 1)];
            }
        }

        private IReadOnlyCollection<int> _treeRooms = Array.Empty<int>();

        private void RebuildTreeIfRoomsChanged()
        {
            IReadOnlyCollection<int> rooms = OpenRooms;
            if (!rooms.OrderBy(n => n).SequenceEqual(_treeRooms.OrderBy(n => n)))
            {
                RebuildTree();
            }
        }

        private void RebuildTree()
        {
            _treeRooms = OpenRooms;
            TreeRoots = Project == null ? Array.Empty<ProjectTreeNode>()
                : ProjectTreeNodes.Roots(Project.Game, _treeRooms.ToList());
        }

        public void Dispose()
        {
            StopMcpServer();
            if (Project != null)
            {
                Project.Dispose();
            }
        }
    }
}
