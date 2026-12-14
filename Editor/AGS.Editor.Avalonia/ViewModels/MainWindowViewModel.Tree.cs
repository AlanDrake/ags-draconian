using System;
using System.Collections.Generic;
using System.Linq;
using AGS.Types;

namespace AGS.Editor.ViewModels
{
    /// <summary>
    /// An entry of a tree node's context menu: its text, the key that runs it too (null for none; as KeyGesture.Parse
    /// reads it), and what it runs; a separator has no text.
    /// </summary>
    public sealed class TreeMenuEntry
    {
        public static readonly TreeMenuEntry Separator = new TreeMenuEntry(null, null, null);

        public TreeMenuEntry(string header, string gesture, Action run)
        {
            Header = header;
            Gesture = gesture;
            Run = run;
        }

        public string Header { get; }

        public string Gesture { get; }

        public Action Run { get; }

        public bool IsSeparator
        {
            get { return Header == null; }
        }
    }

    /// <summary>
    /// The project tree's commands (ProjectTreeCommands, the core's): a node's context menu, New, a new folder, the rename
    /// in place, the delete of the selection, a drop, a folder's Move up and Move down. Each runs as a command on the
    /// stack, after which AfterCommand makes the tree again; a refusal is a message. A delete asks nothing: it is one
    /// undo step.
    /// </summary>
    public sealed partial class MainWindowViewModel
    {
        public const string NEW_FOLDER = "New folder";
        public const string RENAME = "Rename";
        public const string DELETE = "Delete";
        public const string MOVE_UP = "Move up";
        public const string MOVE_DOWN = "Move down";

        private TreeRename _rename;
        private string _renamingNodeID;
        private string _renameText;
        private string _treeSelectionRequest;

        /// <summary>
        /// The ID of the node whose label is being renamed in place, or null.
        /// </summary>
        public string RenamingNodeID
        {
            get { return _renamingNodeID; }
            private set { SetField(ref _renamingNodeID, value); }
        }

        /// <summary>
        /// The text of the rename in place, which the node's text box edits.
        /// </summary>
        public string RenameText
        {
            get { return _renameText; }
            set { SetField(ref _renameText, value); }
        }

        /// <summary>
        /// The ID of a node that the tree is to select, its folders expanded (a node that New made); the view takes it.
        /// </summary>
        public string TreeSelectionRequest
        {
            get { return _treeSelectionRequest; }
            private set { SetField(ref _treeSelectionRequest, value); }
        }

        /// <summary>
        /// The context menu of the node, the selection being nodes (the node among them): its New entries, New folder,
        /// then Rename (F2), Delete (Del, of the selection), and a folder's Move up and Move down; an entry that cannot
        /// run now is left out (Del on such a node tells why); then what the node runs that is no command
        /// (ProjectTreeCommands.Actions: a translation's Update...). Empty for a node that has none.
        /// </summary>
        public IReadOnlyList<TreeMenuEntry> TreeMenu(ProjectTreeNode node, IReadOnlyList<ProjectTreeNode> selection)
        {
            var entries = new List<TreeMenuEntry>();
            if (Project == null || node == null)
            {
                return entries;
            }
            Game game = Project.Game;
            foreach (TreeNewEntry entry in ProjectTreeCommands.NewEntries(game, node))
            {
                entries.Add(new TreeMenuEntry(entry.Label, null, () => NewInTree(entry)));
            }
            if (ProjectTreeCommands.NewFolder(game, node) != null)
            {
                entries.Add(new TreeMenuEntry(NEW_FOLDER, null, () => NewFolderInTree(node)));
            }
            var edits = new List<TreeMenuEntry>();
            if (ProjectTreeCommands.Rename(game, node) != null)
            {
                edits.Add(new TreeMenuEntry(RENAME, "F2", () => BeginRename(node)));
            }
            IReadOnlyList<ProjectTreeNode> deleted = selection != null && selection.Contains(node) ? selection : new[] { node };
            if (ProjectTreeCommands.DeleteRefusal(game, deleted) == null)
            {
                edits.Add(new TreeMenuEntry(DELETE, "Delete", () => DeleteTreeNodes(deleted)));
            }
            if (ProjectTreeCommands.MoveUp(game, node) != null)
            {
                edits.Add(new TreeMenuEntry(MOVE_UP, null, () => MoveFolderInTree(node, true)));
            }
            if (ProjectTreeCommands.MoveDown(game, node) != null)
            {
                edits.Add(new TreeMenuEntry(MOVE_DOWN, null, () => MoveFolderInTree(node, false)));
            }
            if (entries.Count > 0 && edits.Count > 0)
            {
                entries.Add(TreeMenuEntry.Separator);
            }
            entries.AddRange(edits);
            IReadOnlyList<TreeActionEntry> actions = ProjectTreeCommands.Actions(game, node);
            if (entries.Count > 0 && actions.Count > 0)
            {
                entries.Add(TreeMenuEntry.Separator);
            }
            entries.AddRange(actions.Select(action => new TreeMenuEntry(action.Label, null, () => RunTreeAction(action.Action, node))));
            return entries;
        }

        // What a node runs that is no command
        private void RunTreeAction(TreeAction action, ProjectTreeNode node)
        {
            if (Project != null)
            {
                RunTranslationAction(action, node);
                RunAudioAction(action, node);
            }
        }

        // Runs the command that make gives on the stack: a refusal (thrown while it is made or while it runs) is a
        // message; a command that changes nothing is no step. Returns the command run, or null
        private IProjectCommand RunTreeCommand(Func<IProjectCommand> make)
        {
            if (Project == null)
            {
                return null;
            }
            try
            {
                IProjectCommand command = make();
                if (command != null)
                {
                    Project.Changes.Execute(command);
                }
                return command;
            }
            catch (NothingChangedException)
            {
                return null;
            }
            catch (AGSEditorException ex)
            {
                Dialogs?.ShowMessage(ex.Message);
                return null;
            }
        }

        // The node of the tree made again that stands for the object, or null
        private ProjectTreeNode NodeOf(object item)
        {
            return item == null ? null : AllNodes(TreeRoots).FirstOrDefault(n => ReferenceEquals(n.Item, item) && n.Path != null);
        }

        private static IEnumerable<ProjectTreeNode> AllNodes(IEnumerable<ProjectTreeNode> nodes)
        {
            return nodes.SelectMany(n => new[] { n }.Concat(AllNodes(n.Children)));
        }

        // The node of the object made: selected, and put into rename where it has one
        private ProjectTreeNode SelectMade(object item)
        {
            ProjectTreeNode node = NodeOf(item);
            if (node != null)
            {
                TreeSelectionRequest = null;
                TreeSelectionRequest = node.ID;
                BeginRename(node);
            }
            return node;
        }

        /// <summary>
        /// Runs a New entry of a node's menu: the element made, its node selected and put into rename. Returns the node,
        /// or null when the create was refused (told).
        /// </summary>
        public ProjectTreeNode NewInTree(TreeNewEntry entry)
        {
            if (entry.ListPath == "Rooms")
            {
                _ = NewRoomInTree(entry);
                return null;
            }
            var command = RunTreeCommand(() => entry.Command(Project.Game)) as ListChangeCommand;
            return command != null ? SelectMade(command.Items.FirstOrDefault()) : null;
        }

        /// <summary>
        /// New folder in a list's or a folder's node: the folder made, its node selected and put into rename.
        /// </summary>
        public ProjectTreeNode NewFolderInTree(ProjectTreeNode node)
        {
            var command = RunTreeCommand(() => ProjectTreeCommands.NewFolder(Project.Game, node)) as FolderChangeCommand;
            return command != null ? SelectMade(command.Folder) : null;
        }

        /// <summary>
        /// Puts the node's label into rename in place (F2), with its text; false for a node without a rename.
        /// </summary>
        public bool BeginRename(ProjectTreeNode node)
        {
            TreeRename rename = Project != null && node != null ? ProjectTreeCommands.Rename(Project.Game, node) : null;
            if (rename == null)
            {
                return false;
            }
            _rename = rename;
            RenameText = rename.Text;
            RenamingNodeID = node.ID;
            return true;
        }

        /// <summary>
        /// Runs the rename of the text typed (Enter): a text that changes nothing ends the rename without a command; a
        /// refusal is told and the rename stays open, with the text typed. Returns whether the rename ended.
        /// </summary>
        public bool CommitRename()
        {
            if (_rename == null)
            {
                return true;
            }
            object item = NodeOfID(RenamingNodeID)?.Item;
            try
            {
                SetPropertiesCommand command = _rename.Command(Project.Game, RenameText ?? string.Empty);
                EndRename();
                if (command != null)
                {
                    Project.Changes.Execute(command);
                    ProjectTreeNode renamed = NodeOf(item);
                    if (renamed != null)
                    {
                        TreeSelectionRequest = null;
                        TreeSelectionRequest = renamed.ID;
                    }
                }
                return true;
            }
            catch (AGSEditorException ex)
            {
                Dialogs?.ShowMessage(ex.Message);
                return false;
            }
        }

        /// <summary>
        /// Leaves the rename in place without a command (Escape).
        /// </summary>
        public void CancelRename()
        {
            EndRename();
        }

        private void EndRename()
        {
            _rename = null;
            RenamingNodeID = null;
        }

        private ProjectTreeNode NodeOfID(string id)
        {
            return id == null ? null : AllNodes(TreeRoots).FirstOrDefault(n => n.ID == id);
        }

        /// <summary>
        /// Deletes the nodes (Del, the menu's Delete), without a question: one command, which Undo takes back; a refusal
        /// is told and nothing is deleted. Returns whether they were deleted.
        /// </summary>
        public bool DeleteTreeNodes(IReadOnlyList<ProjectTreeNode> nodes)
        {
            if (Project == null || nodes.Count == 0 || !nodes.All(n => ProjectTreeCommands.CanDelete(Project.Game, n)))
            {
                return false;
            }
            return RunTreeCommand(() => ProjectTreeCommands.Delete(Project.Game, nodes)) != null;
        }

        /// <summary>
        /// Why the nodes are not dropped on the target there, or null: the tree asks while the pointer moves.
        /// </summary>
        public string TreeDropRefusal(IReadOnlyList<ProjectTreeNode> nodes, ProjectTreeNode target, TreeDropSide side)
        {
            return Project == null ? "No project." : ProjectTreeCommands.DropRefusal(Project.Game, nodes, target, side);
        }

        /// <summary>
        /// Moves the nodes dropped on the target (before, into, after it): one command; a refusal is told. Returns whether
        /// they moved.
        /// </summary>
        public bool DropTreeNodes(IReadOnlyList<ProjectTreeNode> nodes, ProjectTreeNode target, TreeDropSide side)
        {
            return RunTreeCommand(() => ProjectTreeCommands.Drop(Project.Game, nodes, target, side)) != null;
        }

        /// <summary>
        /// A folder's Move up or Move down.
        /// </summary>
        public bool MoveFolderInTree(ProjectTreeNode node, bool up)
        {
            return RunTreeCommand(() => up ? ProjectTreeCommands.MoveUp(Project.Game, node) : ProjectTreeCommands.MoveDown(Project.Game, node)) != null;
        }

        // After a command: a document whose object the game no longer holds (DocumentViewModel.IsHeldBy: a deleted script
        // module or dialog) is closed, a script's text put into its script first, so that an undo brings the module or
        // the dialog back with it; the undo does not open it again
        private void CloseDocumentsOfGoneObjects()
        {
            foreach (DocumentViewModel document in Documents.Where(d => !d.IsHeldBy(Project.Game)).ToList())
            {
                CloseDocument(document);
            }
        }
    }
}
