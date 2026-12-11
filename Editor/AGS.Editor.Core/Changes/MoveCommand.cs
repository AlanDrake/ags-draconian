using AGS.Types;
using System.Collections.Generic;

namespace AGS.Editor
{
    /// <summary>
    /// Moves an element of a list kept in folders, or a folder, to an index among the elements or the subfolders of a
    /// folder of the same list, as one undo step (FolderMoves, as a drag in the project tree moves): no ID changes and the
    /// list's order stays; the undo puts it back where it was. Its document is Game.agf. Refused: a folder of another list,
    /// a folder into itself or into a folder below it, the root folder, a folder into a folder that has one of its name;
    /// a move to where it is changes nothing
    /// (NothingChangedException). Before an undo or a redo writes, what the move moved or a folder it moved between that
    /// the game no longer holds is an ObjectGoneException, for which the stack cuts its history.
    /// </summary>
    public sealed class MoveCommand : IProjectCommand
    {
        private readonly Game _game;
        private readonly IFolderTree _tree;
        private readonly object _moved;
        private readonly object _target;
        private readonly int _index;
        private object _source;
        private int _sourceIndex;

        private MoveCommand(Game game, IFolderTree tree, object moved, object target, int index, string description)
        {
            _game = game;
            _tree = tree;
            _moved = moved;
            _target = target;
            _index = index;
            Description = description;
        }

        /// <summary>
        /// The command that moves the element (Characters/cEgo, Dialogs/dMerchant, Scripts/Shop.asc, Rooms/5) or the folder
        /// (Folders/Characters/Town) of the path to the index among the elements, or the subfolders, of the folder of
        /// folderPath (Folders/Characters/Town/Shops); an index past the end is the end. Throws an AGSEditorException,
        /// before anything moves, for a path that names neither, a folder of another list, and a folder's move into itself
        /// or a folder below it or of the root folder.
        /// </summary>
        public static MoveCommand Create(Game game, string path, string folderPath, int index)
        {
            IFolderTree tree;
            string canonical;
            object moved = EntityPaths.MovedAt(game, path, out tree, out canonical);
            IFolderTree targetTree;
            string targetPath;
            object target = EntityPaths.FolderAt(game, folderPath, out targetTree, out targetPath);
            if (targetTree != tree)
            {
                throw new AGSEditorException(targetPath + " is a folder of " + targetTree.List + ": " + canonical + " moves among the folders of " +
                    tree.List + " only.");
            }
            if (tree.IsFolder(moved))
            {
                string refusal = tree.MoveRefusal(game, moved, target) ?? FolderTrees.SiblingNameRefusal(tree, target, moved, ((IProjectFolder)moved).Name);
                if (refusal != null)
                {
                    throw new AGSEditorException(refusal);
                }
            }
            return new MoveCommand(game, tree, moved, target, index, "Move " + canonical + " to " + targetPath + " at " + index);
        }

        public string Description { get; }

        public IReadOnlyList<ProjectDocument> Documents
        {
            get { return new[] { ProjectDocument.Game }; }
        }

        private void CheckHeld(string run, params object[] folders)
        {
            int index;
            bool held = _tree.IsFolder(_moved) ? EntityPaths.Holds(_game, EntityPaths.FOLDERS + "/" + _tree.List, _moved) :
                _tree.ParentOf(_game, _moved, out index) != null;
            foreach (object folder in folders)
            {
                held &= EntityPaths.Holds(_game, EntityPaths.FOLDERS + "/" + _tree.List, folder);
            }
            if (!held)
            {
                throw new ObjectGoneException("What \"" + Description + "\" moves, or a folder it moves between, is no longer in the game " +
                    "(deleted in the editor since this change): the " + run + " cannot run, and nothing was changed.");
            }
        }

        // A folder does not go where a folder of its name is (since the command was made, for an undo or a redo)
        private void CheckName(string run, object target)
        {
            string taken = _tree.IsFolder(_moved) ? FolderTrees.SiblingNameRefusal(_tree, target, _moved, ((IProjectFolder)_moved).Name) : null;
            if (taken != null)
            {
                throw new AGSEditorException("The " + run + " of \"" + Description + "\" is refused, and nothing was changed: " + taken);
            }
        }

        public void Do()
        {
            bool redo = _source != null;
            CheckHeld(redo ? "redo" : "move", _target);
            CheckName(redo ? "redo" : "move", _target);
            int index;
            object source = _tree.ParentOf(_game, _moved, out index);
            _tree.Move(_game, _moved, _target, _index);
            int now;
            if (_tree.ParentOf(_game, _moved, out now) == source && now == index)
            {
                throw new NothingChangedException(Description + ": it is there already.");
            }
            _source = source;
            _sourceIndex = index;
        }

        public void Undo()
        {
            CheckHeld("undo", _source);
            CheckName("undo", _source);
            _tree.Move(_game, _moved, _source, _sourceIndex);
        }
    }
}
