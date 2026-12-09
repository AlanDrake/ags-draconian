using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.Linq;
using AGS.Types;

namespace AGS.Editor.ViewModels
{
    /// <summary>
    /// What the main window shows: the title with the game's name, and a text where there is no project
    /// (none was named, or the one named was not opened); with a project, its tree (ProjectTreeNodes) and the
    /// documents open on it. The list of documents and the active one are the truth: the window's docking
    /// shows them (decision 12). It owns the open project.
    /// </summary>
    public sealed class MainWindowViewModel : ViewModelBase, IDisposable
    {
        public const string NoProjectMessage = "No project is open. Start the editor with a game file: AGSEditor <Game.agf>";

        private DocumentViewModel _activeDocument;
        private IReadOnlyList<ProjectTreeNode> _treeRoots = Array.Empty<ProjectTreeNode>();

        private MainWindowViewModel(OpenProject project, string message)
        {
            Project = project;
            Message = message;
            Title = project == null ? Types.Version.AGS_EDITOR_TITLE
                : project.Game.Settings.GameName + " - " + Types.Version.AGS_EDITOR_TITLE;
            Documents = new ObservableCollection<DocumentViewModel>();
            Documents.CollectionChanged += (sender, e) => RebuildTreeIfRoomsChanged();
            RebuildTree();
        }

        /// <summary>
        /// The open project, or null.
        /// </summary>
        public OpenProject Project { get; private set; }

        public string Title { get; private set; }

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
            set { SetField(ref _activeDocument, value != null && Documents.Contains(value) ? value : null); }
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
        /// (a node without children that holds the room) opens the room as a document, or brings its document to
        /// the front. Returns the document, or null for a node that opens nothing yet.
        /// </summary>
        public DocumentViewModel OpenNode(ProjectTreeNode node)
        {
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
