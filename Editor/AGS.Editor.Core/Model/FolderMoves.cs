using AGS.Types;
using System;
using System.Collections.Generic;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// Moves within the folders of a list kept in folders, as a drag in the project tree moves: an element or a folder
    /// goes to an index among the elements or the subfolders of a folder (the index it has once it is there). The
    /// folders' change notifications are off for the move, so no ID changes and the list's flat order
    /// (FolderListHybrid) stays. MoveCommand runs them, and so do the project tree's drops.
    /// </summary>
    public static class FolderMoves
    {
        /// <summary>
        /// The folder that holds the element, or null.
        /// </summary>
        public static TFolder FolderOf<TItem, TFolder>(TFolder root, TItem item)
            where TItem : IToXml
            where TFolder : BaseFolderCollection<TItem, TFolder>
        {
            if (root.Items.Any(i => ReferenceEquals(i, item)))
            {
                return root;
            }
            return root.SubFolders.Select(sub => FolderOf(sub, item)).FirstOrDefault(found => found != null);
        }

        /// <summary>
        /// The folder whose subfolder the folder is, or null (the root, a folder of another tree).
        /// </summary>
        public static TFolder ParentOf<TItem, TFolder>(TFolder root, TFolder folder)
            where TItem : IToXml
            where TFolder : BaseFolderCollection<TItem, TFolder>
        {
            if (root.SubFolders.Contains(folder))
            {
                return root;
            }
            return root.SubFolders.Select(sub => ParentOf<TItem, TFolder>(sub, folder)).FirstOrDefault(found => found != null);
        }

        // The action on the folder with its change notifications off
        private static void Quietly<TItem, TFolder>(TFolder folder, Action<TFolder> action)
            where TItem : IToXml
            where TFolder : BaseFolderCollection<TItem, TFolder>
        {
            bool skip = folder.ShouldSkipChangeNotifications;
            folder.ShouldSkipChangeNotifications = true;
            try
            {
                action(folder);
            }
            finally
            {
                folder.ShouldSkipChangeNotifications = skip;
            }
        }

        /// <summary>
        /// Moves the element out of its folder to the index among the elements of the target folder.
        /// </summary>
        public static void MoveItem<TItem, TFolder>(TFolder root, TItem item, TFolder target, int index)
            where TItem : IToXml
            where TFolder : BaseFolderCollection<TItem, TFolder>
        {
            TFolder source = FolderOf(root, item);
            if (source == null)
            {
                throw new AGSEditorException("The element to move is in no folder of its list.");
            }
            // By reference: an element may equal another (ScriptAndHeader.Equals)
            int at = Enumerable.Range(0, source.Items.Count).First(i => ReferenceEquals(source.Items[i], item));
            Quietly<TItem, TFolder>(source, folder => folder.Items.RemoveAt(at));
            Quietly<TItem, TFolder>(target, folder => folder.Items.Insert(Math.Max(0, Math.Min(index, folder.Items.Count)), item));
        }

        /// <summary>
        /// Why the folder is not moved into the target folder, or null: the root folder is not moved, and a folder does not
        /// go into itself or into a folder below it.
        /// </summary>
        public static string FolderMoveRefusal<TItem, TFolder>(TFolder root, TFolder folder, TFolder target)
            where TItem : IToXml
            where TFolder : BaseFolderCollection<TItem, TFolder>
        {
            if (ParentOf<TItem, TFolder>(root, folder) == null)
            {
                return "The root folder of a list is not moved.";
            }
            return IsWithin<TItem, TFolder>(folder, target) ? "A folder cannot be moved into itself or into one of its folders." : null;
        }

        // The target is the folder or one below it
        private static bool IsWithin<TItem, TFolder>(TFolder folder, TFolder target)
            where TItem : IToXml
            where TFolder : BaseFolderCollection<TItem, TFolder>
        {
            return folder == target || folder.SubFolders.Any(sub => IsWithin<TItem, TFolder>(sub, target));
        }

        /// <summary>
        /// Moves the folder, with what it holds, out of its parent to the index among the subfolders of the target folder.
        /// Throws an AGSEditorException where FolderMoveRefusal refuses.
        /// </summary>
        public static void MoveFolder<TItem, TFolder>(TFolder root, TFolder folder, TFolder target, int index)
            where TItem : IToXml
            where TFolder : BaseFolderCollection<TItem, TFolder>
        {
            string refusal = FolderMoveRefusal<TItem, TFolder>(root, folder, target);
            if (refusal != null)
            {
                throw new AGSEditorException(refusal);
            }
            Quietly<TItem, TFolder>(ParentOf<TItem, TFolder>(root, folder), parent => parent.SubFolders.Remove(folder));
            Quietly<TItem, TFolder>(target, parent => parent.SubFolders.Insert(Math.Max(0, Math.Min(index, parent.SubFolders.Count)), folder));
        }

        /// <summary>
        /// Moves the element before or after another element, in that element's folder (a drop on an element).
        /// </summary>
        public static void MoveItemBeside<TItem, TFolder>(TFolder root, TItem item, TItem besides, bool after)
            where TItem : IToXml
            where TFolder : BaseFolderCollection<TItem, TFolder>
        {
            TFolder target = FolderOf(root, besides);
            List<TItem> others = target.Items.Where(i => !ReferenceEquals(i, item)).ToList();
            MoveItem(root, item, target, others.FindIndex(i => ReferenceEquals(i, besides)) + (after ? 1 : 0));
        }

        /// <summary>
        /// Moves the element to the end of the folder (a drop on a folder).
        /// </summary>
        public static void MoveItemInto<TItem, TFolder>(TFolder root, TItem item, TFolder target)
            where TItem : IToXml
            where TFolder : BaseFolderCollection<TItem, TFolder>
        {
            MoveItem(root, item, target, target.Items.Count(i => !ReferenceEquals(i, item)));
        }

        /// <summary>
        /// Moves the folder before or after another folder, among that folder's siblings (a drop on a folder's edge).
        /// </summary>
        public static void MoveFolderBeside<TItem, TFolder>(TFolder root, TFolder folder, TFolder besides, bool after)
            where TItem : IToXml
            where TFolder : BaseFolderCollection<TItem, TFolder>
        {
            TFolder parent = ParentOf<TItem, TFolder>(root, besides);
            if (parent == null)
            {
                throw new AGSEditorException("A folder is not moved beside the root folder of its list.");
            }
            List<TFolder> others = parent.SubFolders.Where(f => f != folder).ToList();
            MoveFolder<TItem, TFolder>(root, folder, parent, others.IndexOf(besides) + (after ? 1 : 0));
        }

        /// <summary>
        /// Moves the folder to the end of the target folder's subfolders (a drop in the middle of a folder).
        /// </summary>
        public static void MoveFolderInto<TItem, TFolder>(TFolder root, TFolder folder, TFolder target)
            where TItem : IToXml
            where TFolder : BaseFolderCollection<TItem, TFolder>
        {
            MoveFolder<TItem, TFolder>(root, folder, target, target.SubFolders.Count(f => f != folder));
        }
    }
}
