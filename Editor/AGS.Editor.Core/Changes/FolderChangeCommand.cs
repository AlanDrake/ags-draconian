using AGS.Types;
using System.Collections.Generic;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// Makes a folder of a list kept in folders or deletes one, as one undo step; its document is Game.agf. Create puts a
    /// new child folder (the parent's CreateChildFolder: an audio folder takes its parent's defaults) after the parent's
    /// subfolders; Delete takes out an empty folder, whose undo puts the same object back at its index; DeleteWithContents
    /// deletes the folder's elements and folders first, as the project tree's Delete of a folder does. The root folder of a
    /// list is never deleted. Before an undo or a redo writes, a folder that the game no longer holds is an
    /// ObjectGoneException (EntityPaths.Holds), for which the stack cuts its history; a folder that holds something when
    /// it is to be taken out is refused, and nothing changes.
    /// </summary>
    public sealed class FolderChangeCommand : IProjectCommand
    {
        private readonly Game _game;
        private readonly IFolderTree _tree;
        private readonly object _parent;
        private readonly object _folder;
        private readonly bool _removes;
        private int _index;

        private FolderChangeCommand(Game game, IFolderTree tree, object parent, object folder, bool removes, string description)
        {
            _game = game;
            _tree = tree;
            _parent = parent;
            _folder = folder;
            _removes = removes;
            Description = description;
        }

        /// <summary>
        /// The command that makes a folder of the name in the folder of the path (Folders/Characters for the root folder of
        /// the characters). Throws an AGSEditorException, before anything is made, for a path that is no folder and a name
        /// that a folder does not take (EditRules.FolderNameRefusal) or that another folder of the parent has; the redo is
        /// refused when one has it since.
        /// </summary>
        public static FolderChangeCommand Create(Game game, string parentFolderPath, string name)
        {
            IFolderTree tree;
            string canonical;
            object parent = EntityPaths.FolderAt(game, parentFolderPath, out tree, out canonical);
            string refusal = EditRules.FolderNameRefusal(name) ?? FolderTrees.SiblingNameRefusal(tree, parent, null, name);
            if (refusal != null)
            {
                throw new AGSEditorException(refusal);
            }
            var command = new FolderChangeCommand(game, tree, parent, tree.NewFolder(parent, name), false,
                "Create the folder " + name + " in " + canonical);
            command._index = tree.SubFolders(parent).Count;
            return command;
        }

        /// <summary>
        /// The command that takes the folder of the path out of its parent. Throws an AGSEditorException for a path that
        /// is no folder and for a list's root folder; a folder that holds an element or a folder is refused by Do.
        /// </summary>
        public static FolderChangeCommand Delete(Game game, string folderPath)
        {
            IFolderTree tree;
            string canonical;
            object folder = EntityPaths.FolderAt(game, folderPath, out tree, out canonical);
            return Delete(game, tree, folder, canonical);
        }

        private static FolderChangeCommand Delete(Game game, IFolderTree tree, object folder, string canonical)
        {
            int index;
            object parent = tree.ParentOf(game, folder, out index);
            if (parent == null)
            {
                throw new AGSEditorException(canonical + " is the root folder of " + tree.List + ", which is never deleted.");
            }
            return new FolderChangeCommand(game, tree, parent, folder, true, "Delete the folder " + canonical);
        }

        /// <summary>
        /// One command (a CommandGroup) that deletes every element of the folder and of its folders through
        /// ListChangeCommand.Delete (the folder's elements the last first, then its folders' in turn), then the folders,
        /// the innermost first, and the folder. Throws an AGSEditorException, before anything is deleted, for a list's
        /// root folder, an element of a list whose elements delete does not take, and an element that the editor does not
        /// delete (EntityPaths.RemoveRefusal: the first refusal).
        /// </summary>
        public static IProjectCommand DeleteWithContents(Game game, string folderPath)
        {
            IFolderTree tree;
            string canonical;
            object folder = EntityPaths.FolderAt(game, folderPath, out tree, out canonical);
            FolderChangeCommand deleteFolder = Delete(game, tree, folder, canonical);
            var elements = new List<object>();
            var folders = new List<object>();
            Gather(tree, folder, elements, folders);
            if (elements.Count > 0 && !EntityPaths.ListTakesDelete(tree.List))
            {
                throw new AGSEditorException(canonical + " holds " + elements.Count + " of the " + tree.List + ", which delete does not take: " +
                    "delete them in the editor first, or delete the folder there.");
            }
            string refusal = elements.Select(element => EntityPaths.RemoveRefusal(game, element)).FirstOrDefault(r => r != null);
            if (refusal != null)
            {
                throw new AGSEditorException(refusal);
            }
            var commands = new List<IProjectCommand>();
            commands.AddRange(elements.Select(element => ListChangeCommand.Delete(game, EntityPaths.Entry(game, tree.List, element).Path)));
            commands.AddRange(folders.Select(f => Delete(game, tree, f, EntityPaths.PathOf(game, f) ?? canonical)));
            commands.Add(deleteFolder);
            return new CommandGroup("Delete the folder " + canonical + (elements.Count > 0 ? " and its " + elements.Count + " elements" : ""),
                commands);
        }

        // The elements of the folder, the last first, then those of each of its folders; the folders below it, the
        // innermost first
        private static void Gather(IFolderTree tree, object folder, List<object> elements, List<object> folders)
        {
            elements.AddRange(tree.Items(folder).Reverse().SelectMany(tree.ElementsOf));
            foreach (object sub in tree.SubFolders(folder))
            {
                Gather(tree, sub, elements, folders);
                folders.Add(sub);
            }
        }

        public string Description { get; }

        public IReadOnlyList<ProjectDocument> Documents
        {
            get { return new[] { ProjectDocument.Game }; }
        }

        /// <summary>
        /// The folder made or deleted.
        /// </summary>
        public object Folder
        {
            get { return _folder; }
        }

        public void Do()
        {
            if (_removes)
            {
                TakeOut("delete");
            }
            else
            {
                PutIn("redo");
            }
        }

        public void Undo()
        {
            if (_removes)
            {
                PutIn("undo");
            }
            else
            {
                TakeOut("undo");
            }
        }

        private string Gone(string what, string run)
        {
            return what + " is no longer in the game (deleted or moved in the editor since this change): the " + run + " of \"" + Description +
                "\" cannot run, and nothing was changed.";
        }

        private bool Holds(object folder)
        {
            return EntityPaths.Holds(_game, EntityPaths.FOLDERS + "/" + _tree.List, folder);
        }

        private void TakeOut(string run)
        {
            int index;
            if (!Holds(_folder) || _tree.ParentOf(_game, _folder, out index) != _parent)
            {
                throw new ObjectGoneException(Gone("The folder", run));
            }
            int holds = _tree.Items(_folder).Count + _tree.SubFolders(_folder).Count;
            if (holds > 0)
            {
                throw new AGSEditorException((run == "delete" ? "" : "The " + run + " of \"" + Description + "\" is refused, and nothing was " +
                    "changed: ") + "the folder " + ((IProjectFolder)_folder).Name + " holds " + _tree.Items(_folder).Count + " elements and " +
                    _tree.SubFolders(_folder).Count + " folders: delete them first, or delete the folder with its contents.");
            }
            _index = index;
            _tree.RemoveFolder(_parent, _folder);
        }

        private void PutIn(string run)
        {
            if (!Holds(_parent))
            {
                throw new ObjectGoneException(Gone("The folder that held the folder", run));
            }
            string taken = FolderTrees.SiblingNameRefusal(_tree, _parent, _folder, ((IProjectFolder)_folder).Name);
            if (taken != null)
            {
                throw new AGSEditorException("The " + run + " of \"" + Description + "\" is refused, and nothing was changed: " + taken);
            }
            _tree.InsertFolder(_parent, _index, _folder);
        }
    }
}
