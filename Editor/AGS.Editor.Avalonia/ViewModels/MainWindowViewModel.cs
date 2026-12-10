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
    /// </summary>
    public sealed class MainWindowViewModel : ViewModelBase, IDisposable
    {
        public const string NoProjectMessage = "No project is open. Start the editor with a game file: AGSEditor <Game.agf>";
        public const string UNSAVED_QUESTION = "The project has changes that are not saved. Save them before the editor closes?";
        public const string SAVE = "Save";
        public const string DONT_SAVE = "Don't save";
        public const string CANCEL = "Cancel";

        private DocumentViewModel _activeDocument;
        private IReadOnlyList<ProjectTreeNode> _treeRoots = Array.Empty<ProjectTreeNode>();

        private MainWindowViewModel(OpenProject project, string message)
        {
            Project = project;
            Message = message;
            Title = TitleOf(project);
            Documents = new ObservableCollection<DocumentViewModel>();
            Documents.CollectionChanged += DocumentsChanged;
            RebuildTree();
            if (project != null)
            {
                Properties = new PropertyGridViewModel(project.Game, project.Changes);
                UndoCommand = new StackCommand(Undo, () => CanUndo);
                RedoCommand = new StackCommand(Redo, () => CanRedo);
                SaveCommand = new StackCommand(() => Save(), () => true);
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

        public string UndoText
        {
            get { return UndoRedo.UndoText; }
        }

        public string RedoText
        {
            get { return UndoRedo.RedoText; }
        }

        public bool CanUndo
        {
            get { return UndoRedo.UndoEnabled; }
        }

        public bool CanRedo
        {
            get { return UndoRedo.RedoEnabled; }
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
        /// Saves the project; the save's messages are shown as one. Returns whether it was saved.
        /// </summary>
        public bool Save()
        {
            if (Project == null)
            {
                return false;
            }
            var told = new System.IO.StringWriter();
            bool saved = Project.Save(new TextUserMessages(told));
            string text = told.ToString().Trim();
            if (text.Length > 0)
            {
                Dialogs?.ShowMessage(text);
            }
            return saved;
        }

        /// <summary>
        /// Whether the window may close: yes when nothing is unsaved; else the user is asked, and Save closes when the
        /// save succeeds, Don't save closes, Cancel (or the question closed) keeps the window open.
        /// </summary>
        public async System.Threading.Tasks.Task<bool> CanClose()
        {
            if (Project == null || !Project.Changes.UnsavedDocuments.Any() || Dialogs == null)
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
            RunOnStack(changes => changes.Undo(), CanUndo);
        }

        public void Redo()
        {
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

        // What follows a command, its undo and its redo: the statics, the title, the tree, the documents and the grid
        private void AfterCommand()
        {
            GameStatics.Fill(Project.Game);
            Title = TitleOf(Project);
            RebuildTree();
            foreach (RoomDocumentViewModel room in Documents.OfType<RoomDocumentViewModel>())
            {
                room.Refresh();
            }
            foreach (PropertySheetDocumentViewModel sheet in Documents.OfType<PropertySheetDocumentViewModel>())
            {
                sheet.Grid.Reload();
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
            // General Settings and Default Setup are shown by their documents (OpenNode), not by this grid
            nodes = nodes.Where(node => !PropertySheetDocumentViewModel.IsSheet(Project.Game, node.Item)).ToList();
            foreach (ProjectTreeNode node in nodes)
            {
                object item = node.Item;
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

        private void DocumentsChanged(object sender, System.Collections.Specialized.NotifyCollectionChangedEventArgs e)
        {
            foreach (RoomDocumentViewModel added in (e.NewItems ?? new object[0]).OfType<RoomDocumentViewModel>())
            {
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
                if (_activeDocument is RoomDocumentViewModel room)
                {
                    SelectFromRoom(room);
                }
                else if (_activeDocument is PropertySheetDocumentViewModel && Properties != null)
                {
                    // the sheet shows its object: the side grid shows nothing
                    Properties.Select(Array.Empty<object>());
                }
            }
        }

        /// <summary>
        /// The numbers of the rooms that a document shows.
        /// </summary>
        public IReadOnlyCollection<int> OpenRooms
        {
            get { return new HashSet<int>(Documents.OfType<RoomDocumentViewModel>().Select(document => document.Number)); }
        }

        /// <summary>
        /// The window's contents for the program's arguments: the project of the game file that the first one
        /// names, or the reason why it was not opened.
        /// </summary>
        public static MainWindowViewModel ForCommandLine(string[] args)
        {
            if (args == null || args.Length == 0)
            {
                return new MainWindowViewModel(null, NoProjectMessage);
            }

            try
            {
                return new MainWindowViewModel(OpenProject.Load(args[0]), string.Empty);
            }
            catch (Exception ex)
            {
                // A file that cannot be read, or a project that the editor refuses (AGSEditorException)
                return new MainWindowViewModel(null, "The project " + args[0] + " was not opened." +
                    Environment.NewLine + Environment.NewLine + ex.Message);
            }
        }

        /// <summary>
        /// Opens what a node of the tree stands for, as a double click or Enter does: a room's "Edit room" leaf
        /// (a node without children that holds the room) opens the room as a document, General Settings and Default
        /// Setup open as sheets (PropertySheetDocumentViewModel); an open one's document comes to the front. Returns
        /// the document, or null for a node that opens nothing yet.
        /// </summary>
        public DocumentViewModel OpenNode(ProjectTreeNode node)
        {
            if (node != null && Project != null && PropertySheetDocumentViewModel.IsSheet(Project.Game, node.Item))
            {
                DocumentViewModel sheet = Documents.FirstOrDefault(d => d.Id == node.ID);
                if (sheet == null)
                {
                    sheet = new PropertySheetDocumentViewModel(Project.Game, Project.Changes, node);
                    Documents.Add(sheet);
                }
                ActiveDocument = sheet;
                return sheet;
            }
            IRoom room = node?.Item as IRoom;
            if (room == null || node.Children.Count > 0)
            {
                return null;
            }
            return OpenRoom(room.Number);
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

        /// <summary>
        /// Takes the document out of the list; the one before it, or the first, comes to the front.
        /// </summary>
        public void CloseDocument(DocumentViewModel document)
        {
            int index = Documents.IndexOf(document);
            if (index < 0)
            {
                return;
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
            if (Project != null)
            {
                Project.Dispose();
            }
        }
    }
}
