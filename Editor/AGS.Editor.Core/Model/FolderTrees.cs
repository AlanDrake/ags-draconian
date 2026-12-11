using AGS.Types;
using System;
using System.Collections.Generic;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// The folder tree of a list kept in folders, for the paths of folders (EntityPaths), FolderChangeCommand and
    /// MoveCommand, whatever its types of element and folder: a folder's item is the list's element, or holds the
    /// elements (a dialog's reference, a script and its header).
    /// </summary>
    internal interface IFolderTree
    {
        /// <summary>
        /// The list's name, as EntityPaths' root of the list is named.
        /// </summary>
        string List { get; }

        object Root(Game game);

        IReadOnlyList<object> SubFolders(object folder);

        IReadOnlyList<object> Items(object folder);

        // The elements of the list that the folder's item is
        IEnumerable<object> ElementsOf(object item);

        // The folder's item of the list's element, or null
        object ItemOf(Game game, object element);

        bool IsFolder(object value);

        // A new folder to be a subfolder of the parent (its defaults: an audio folder's), not put in yet
        object NewFolder(object parent, string name);

        // The folder that holds the item or the subfolder, with its index there; null for none
        object ParentOf(Game game, object itemOrFolder, out int index);

        void InsertFolder(object parent, int index, object folder);

        void RemoveFolder(object parent, object folder);

        // Moves the item or the folder to the index of the target folder (FolderMoves)
        void Move(Game game, object itemOrFolder, object target, int index);

        // Why the folder is not moved into the target, or null (FolderMoves.FolderMoveRefusal)
        string MoveRefusal(Game game, object folder, object target);
    }

    /// <summary>
    /// The folder trees of the lists kept in folders, in the order of EntityPaths' roots: characters, inventory items,
    /// GUIs, views, dialogs, audio clips, rooms, scripts. The sprites' folders are another type.
    /// </summary>
    internal static class FolderTrees
    {
        private sealed class Tree<TItem, TFolder> : IFolderTree
            where TItem : class, IToXml
            where TFolder : BaseFolderCollection<TItem, TFolder>
        {
            private readonly Func<Game, TFolder> _root;
            private readonly Func<TItem, IEnumerable<object>> _elementsOf;

            public Tree(string list, Func<Game, TFolder> root, Func<TItem, IEnumerable<object>> elementsOf = null)
            {
                List = list;
                _root = root;
                _elementsOf = elementsOf ?? (item => new object[] { item });
            }

            public string List { get; }

            public object Root(Game game)
            {
                return _root(game);
            }

            public IReadOnlyList<object> SubFolders(object folder)
            {
                return ((TFolder)folder).SubFolders.Cast<object>().ToList();
            }

            public IReadOnlyList<object> Items(object folder)
            {
                return ((TFolder)folder).Items.Cast<object>().ToList();
            }

            public IEnumerable<object> ElementsOf(object item)
            {
                return _elementsOf((TItem)item);
            }

            public object ItemOf(Game game, object element)
            {
                return _root(game).AllItemsFlat.FirstOrDefault(item => _elementsOf(item).Any(e => ReferenceEquals(e, element)));
            }

            public bool IsFolder(object value)
            {
                return value is TFolder;
            }

            public object NewFolder(object parent, string name)
            {
                return ((TFolder)parent).CreateChildFolder(name);
            }

            public object ParentOf(Game game, object itemOrFolder, out int index)
            {
                TFolder root = _root(game);
                TFolder folder = itemOrFolder as TFolder;
                TFolder parent = folder != null ? FolderMoves.ParentOf<TItem, TFolder>(root, folder) : FolderMoves.FolderOf(root, (TItem)itemOrFolder);
                index = parent == null ? -1 : folder != null ? parent.SubFolders.IndexOf(folder) :
                    Enumerable.Range(0, parent.Items.Count).First(i => ReferenceEquals(parent.Items[i], itemOrFolder));
                return parent;
            }

            public void InsertFolder(object parent, int index, object folder)
            {
                IList<TFolder> subFolders = ((TFolder)parent).SubFolders;
                subFolders.Insert(Math.Max(0, Math.Min(index, subFolders.Count)), (TFolder)folder);
            }

            public void RemoveFolder(object parent, object folder)
            {
                ((TFolder)parent).SubFolders.Remove((TFolder)folder);
            }

            public void Move(Game game, object itemOrFolder, object target, int index)
            {
                TFolder folder = itemOrFolder as TFolder;
                if (folder != null)
                {
                    FolderMoves.MoveFolder<TItem, TFolder>(_root(game), folder, (TFolder)target, index);
                }
                else
                {
                    FolderMoves.MoveItem(_root(game), (TItem)itemOrFolder, (TFolder)target, index);
                }
            }

            public string MoveRefusal(Game game, object folder, object target)
            {
                return FolderMoves.FolderMoveRefusal<TItem, TFolder>(_root(game), (TFolder)folder, (TFolder)target);
            }
        }

        public static readonly IFolderTree[] All =
        {
            new Tree<Character, CharacterFolder>("Characters", game => game.RootCharacterFolder),
            new Tree<InventoryItem, InventoryItemFolder>("InventoryItems", game => game.RootInventoryItemFolder),
            new Tree<GUI, GUIFolder>("GUIs", game => game.RootGUIFolder),
            new Tree<View, ViewFolder>("Views", game => game.RootViewFolder),
            new Tree<DialogRef, DialogFolder>("Dialogs", game => game.RootDialogFolder, reference => new object[] { reference.Dialog }),
            new Tree<AudioClip, AudioClipFolder>("AudioClips", game => game.RootAudioClipFolder),
            new Tree<IRoom, UnloadedRoomFolder>("Rooms", game => game.RootRoomFolder),
            new Tree<ScriptAndHeader, ScriptFolder>("Scripts", game => game.RootScriptFolder, scripts => new object[] { scripts.Header, scripts.Script }),
        };

        /// <summary>
        /// The tree of the list, or null for a list not kept in folders.
        /// </summary>
        public static IFolderTree Of(string list)
        {
            return All.FirstOrDefault(tree => tree.List == list);
        }

        /// <summary>
        /// Every folder of the tree, the root first, each with its path below the root as list gives an element's folder
        /// (the names joined with '/', empty for the root), in the tree's order, depth first.
        /// </summary>
        public static List<KeyValuePair<object, string>> FoldersWithPaths(IFolderTree tree, Game game)
        {
            var folders = new List<KeyValuePair<object, string>>();
            Action<object, string> walk = null;
            walk = (folder, path) =>
            {
                folders.Add(new KeyValuePair<object, string>(folder, path));
                foreach (object sub in tree.SubFolders(folder))
                {
                    string name = ((IProjectFolder)sub).Name;
                    walk(sub, path.Length == 0 ? name : path + "/" + name);
                }
            };
            walk(tree.Root(game), string.Empty);
            return folders;
        }

        /// <summary>
        /// The message that refuses the name for a folder in the parent, or null: another folder of the parent has it
        /// (compared as paths compare, ordinal), which a path could not tell apart. folder is the folder that is to have
        /// the name (null for a new one), which is not compared with itself.
        /// </summary>
        public static string SiblingNameRefusal(IFolderTree tree, object parent, object folder, string name)
        {
            return tree.SubFolders(parent).Any(other => !ReferenceEquals(other, folder) && ((IProjectFolder)other).Name == name) ?
                "The folder " + ((IProjectFolder)parent).Name + " has a folder named " + name + " already: two folders of one name in one " +
                "folder would have one path. Give it another name." : null;
        }

        /// <summary>
        /// The tree that the folder is in, or null.
        /// </summary>
        public static IFolderTree OfFolder(Game game, object folder)
        {
            return All.FirstOrDefault(tree => tree.IsFolder(folder) && FoldersWithPaths(tree, game).Any(f => ReferenceEquals(f.Key, folder)));
        }
    }
}
