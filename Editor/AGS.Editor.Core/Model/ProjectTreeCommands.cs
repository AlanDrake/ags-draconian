using AGS.Types;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// Where a node is dropped on another: before it, into it (a folder, a list's node), after it.
    /// </summary>
    public enum TreeDropSide
    {
        Before,
        Into,
        After,
    }

    /// <summary>
    /// An entry of New of a node of the project tree: its label ("New character") and the create it runs, an element of
    /// the list made with its defaults in the node's folder (ListChangeCommand.Create).
    /// </summary>
    public sealed class TreeNewEntry
    {
        private static readonly IList<IList<KeyValuePair<string, object>>> WithDefaults =
            new List<IList<KeyValuePair<string, object>>> { new List<KeyValuePair<string, object>>() };

        internal TreeNewEntry(string label, string listPath, string type, string folder)
        {
            Label = label;
            ListPath = listPath;
            Type = type;
            Folder = folder;
        }

        public string Label { get; }

        public string ListPath { get; }

        /// <summary>
        /// The type of a list of several (NormalGUI, TextWindowGUI), else null.
        /// </summary>
        public string Type { get; }

        /// <summary>
        /// The folder as list gives an element's (empty for the root), null for a list without folders.
        /// </summary>
        public string Folder { get; }

        public ListChangeCommand Command(Game game)
        {
            return ListChangeCommand.Create(game, ListPath, Type, Folder, WithDefaults);
        }
    }

    /// <summary>
    /// The rename of a node of the project tree: the property that its label shows, its text now, and the set of a new
    /// text.
    /// </summary>
    public sealed class TreeRename
    {
        internal TreeRename(string path, string property, string text)
        {
            Path = path;
            Property = property;
            Text = text;
        }

        public string Path { get; }

        public string Property { get; }

        public string Text { get; }

        /// <summary>
        /// The set of the text (SetPropertiesCommand): null when it is the text the property has; throws an
        /// AGSEditorException with the refusal (EditRules) for a text that is refused.
        /// </summary>
        public SetPropertiesCommand Command(Game game, string text)
        {
            return SetPropertiesCommand.Create(game, Path, new[] { new KeyValuePair<string, object>(Property, text) });
        }
    }

    /// <summary>
    /// What a node of the project tree runs that is no command of the stack (a translation's Update...): the front end
    /// runs it, with its questions and its progress view.
    /// </summary>
    public enum TreeAction
    {
        /// <summary>ProjectTranslations.Update of the node's translation.</summary>
        UpdateTranslation,
        /// <summary>ProjectTranslations.Compile of the node's translation.</summary>
        CompileTranslation,
        /// <summary>ProjectTranslations.MakeDefault of the node's translation.</summary>
        MakeDefaultLanguage,
        /// <summary>ProjectTranslations.Update of every translation.</summary>
        UpdateAllTranslations,
        /// <summary>ProjectTranslations.Compile of every translation.</summary>
        CompileAllTranslations,
        /// <summary>Audio files chosen by the user made clips of the node's folder (AddAudioFiles).</summary>
        AddAudioFiles,
        /// <summary>The clips' sources under a base the user gives moved to another (ProjectAudio.ReplaceSourcePaths).</summary>
        ReplaceAudioSourcePaths,
        /// <summary>Every clip's source copied over its cache file (ProjectAudio.ReimportAll).</summary>
        ReimportAllAudio,
        /// <summary>The node's clip's source copied over its cache file (ProjectAudio.Reimport).</summary>
        ReimportAudioClip,
        /// <summary>The message of how speech is imported (SPEECH_HELP).</summary>
        SpeechHelp,
    }

    /// <summary>
    /// An entry of a node's menu that runs a TreeAction: its label, as the WinForms menus have it, and the action.
    /// </summary>
    public sealed class TreeActionEntry
    {
        internal TreeActionEntry(string label, TreeAction action)
        {
            Label = label;
            Action = action;
        }

        public string Label { get; }

        public TreeAction Action { get; }
    }

    /// <summary>
    /// What a node of the project tree (ProjectTreeNodes, with its Path) can do, as commands of the stack: what New makes
    /// under it, a new folder, the rename of its label, the delete of nodes, the move of nodes dropped on another, a
    /// folder's Move up and Move down; and what it runs that is no command (Actions). A front end shows and runs what
    /// this gives; nothing here runs a command.
    /// </summary>
    public static class ProjectTreeCommands
    {
        public const string NEW_FOLDER = "New folder";
        private const string TRANSLATIONS = "Translations";
        private const string AUDIO_CLIPS = "AudioClips";

        /// <summary>
        /// The ID of the audio's fixed Speech node (ProjectTreeNodes).
        /// </summary>
        public const string SPEECH_NODE_ID = "DummySpeechNode";

        /// <summary>
        /// The WinForms editor's message of the Speech node.
        /// </summary>
        public const string SPEECH_HELP = "You create voice speech files by placing them in the Speech sub-folder in explorer, and they must have special names corresponding to the line of text that they represent.\n\nPlease look up 'Voice Speech' in the help file for details.";

        // What New makes in each list that the tree shows as a node, with the WinForms menus' labels; the audio clips
        // (a file to choose) and fonts are not made here; a room is made blank, its number the first free one
        private static readonly Dictionary<string, KeyValuePair<string, string>[]> NewOfList = new Dictionary<string, KeyValuePair<string, string>[]>
        {
            { "Characters", new[] { new KeyValuePair<string, string>("New character", null) } },
            { "InventoryItems", new[] { new KeyValuePair<string, string>("New Inventory Item", null) } },
            { "GUIs", new[] { new KeyValuePair<string, string>("New GUI", typeof(NormalGUI).Name),
                new KeyValuePair<string, string>("New Text Window GUI", typeof(TextWindowGUI).Name) } },
            { "Views", new[] { new KeyValuePair<string, string>("New View", null) } },
            { "Dialogs", new[] { new KeyValuePair<string, string>("New Dialog", null) } },
            { "ScriptModules", new[] { new KeyValuePair<string, string>("New script", null) } },
            { "Cursors", new[] { new KeyValuePair<string, string>("New Cursor", null) } },
            { "AudioClipTypes", new[] { new KeyValuePair<string, string>("New audio type", null) } },
            { "Translations", new[] { new KeyValuePair<string, string>("New translation", null) } },
            { "Rooms", new[] { new KeyValuePair<string, string>("New room", null) } },
        };

        // The lists without folders that the tree shows as a node of their own
        private static readonly string[] ListsWithoutFolders = { "Cursors", "AudioClipTypes", "Translations" };

        // The property that an element's label shows, by its type
        private static readonly KeyValuePair<Type, string>[] LabelProperties =
        {
            new KeyValuePair<Type, string>(typeof(Character), nameof(Character.ScriptName)),
            new KeyValuePair<Type, string>(typeof(InventoryItem), nameof(InventoryItem.ScriptName)),
            new KeyValuePair<Type, string>(typeof(GUI), nameof(GUI.ScriptName)),
            new KeyValuePair<Type, string>(typeof(View), nameof(View.ScriptName)),
            new KeyValuePair<Type, string>(typeof(Dialog), nameof(Dialog.ScriptName)),
            new KeyValuePair<Type, string>(typeof(AudioClip), nameof(AudioClip.ScriptName)),
            new KeyValuePair<Type, string>(typeof(MouseCursor), nameof(MouseCursor.Name)),
            new KeyValuePair<Type, string>(typeof(AudioClipType), nameof(AudioClipType.Name)),
            new KeyValuePair<Type, string>(typeof(ScriptAndHeader), nameof(ScriptAndHeader.Name)),
            new KeyValuePair<Type, string>(typeof(Translation), nameof(Translation.Name)),
            new KeyValuePair<Type, string>(typeof(IProjectFolder), nameof(IProjectFolder.Name)),
        };

        private static string[] Segments(ProjectTreeNode node)
        {
            return node.Path.Split('/');
        }

        // A folder's node (a list's root folder too): the folder's tree, else null
        private static IFolderTree FolderTreeOf(ProjectTreeNode node)
        {
            if (node == null || node.Path == null || !(node.Item is IProjectFolder))
            {
                return null;
            }
            string[] segments = Segments(node);
            return segments[0] == EntityPaths.FOLDERS && segments.Length > 1 ? FolderTrees.Of(segments[1]) : null;
        }

        // An element's node: the element's list's name, else null
        private static string ListOfElement(ProjectTreeNode node)
        {
            if (node == null || node.Path == null || node.Item is IProjectFolder)
            {
                return null;
            }
            string[] segments = Segments(node);
            return segments.Length == 2 && segments[0] != EntityPaths.FOLDERS ? segments[0] : null;
        }

        /// <summary>
        /// What New makes under the node: for a list's node and a folder's node, each kind of element of the list, made
        /// in that folder (the root folder for a list's node); for the node of a list without folders (Mouse cursors, the
        /// audio's Types, Translations), its elements. None for an element's node and any other node.
        /// </summary>
        public static IReadOnlyList<TreeNewEntry> NewEntries(Game game, ProjectTreeNode node)
        {
            string list = null;
            string folder = null;
            IFolderTree tree = FolderTreeOf(node);
            if (tree != null)
            {
                list = tree.List;
                folder = string.Join("/", Segments(node).Skip(2));
            }
            else if (node != null && node.Path != null && ListsWithoutFolders.Contains(node.Path))
            {
                list = node.Path;
            }
            KeyValuePair<string, string>[] entries;
            if (list == null || !NewOfList.TryGetValue(list, out entries))
            {
                return new TreeNewEntry[0];
            }
            return entries.Select(e => new TreeNewEntry(e.Key, list, e.Value, folder)).ToList().AsReadOnly();
        }

        /// <summary>
        /// What the node runs that is no command, with the WinForms menus' labels: a translation's Update, Compile and Make
        /// default language; the translations' node's Update all and Compile all, when there is a translation; the audio's
        /// node's and a folder's Add audio file(s)..., Replace source paths for audio clips... and Force reimport all
        /// file(s); a clip's Force Reimport; the Speech node's How do I import speech?. Empty for another node.
        /// </summary>
        public static IReadOnlyList<TreeActionEntry> Actions(Game game, ProjectTreeNode node)
        {
            var actions = new List<TreeActionEntry>();
            if (node != null && node.ID == SPEECH_NODE_ID)
            {
                actions.Add(new TreeActionEntry("How do I import speech?", TreeAction.SpeechHelp));
                return actions;
            }
            if (node == null || node.Path == null)
            {
                return actions;
            }
            if (FolderTreeOf(node)?.List == AUDIO_CLIPS)
            {
                actions.Add(new TreeActionEntry("Add audio file(s)...", TreeAction.AddAudioFiles));
                actions.Add(new TreeActionEntry("Replace source paths for audio clips...", TreeAction.ReplaceAudioSourcePaths));
                actions.Add(new TreeActionEntry("Force reimport all file(s)", TreeAction.ReimportAllAudio));
                return actions;
            }
            if (ListOfElement(node) == AUDIO_CLIPS)
            {
                actions.Add(new TreeActionEntry("Force Reimport", TreeAction.ReimportAudioClip));
                return actions;
            }
            if (node.Path == TRANSLATIONS && game.Translations.Count > 0)
            {
                actions.Add(new TreeActionEntry("Update all", TreeAction.UpdateAllTranslations));
                actions.Add(new TreeActionEntry("Compile all", TreeAction.CompileAllTranslations));
            }
            else if (node.Item is Translation && ListOfElement(node) == TRANSLATIONS)
            {
                actions.Add(new TreeActionEntry("Update", TreeAction.UpdateTranslation));
                actions.Add(new TreeActionEntry("Compile", TreeAction.CompileTranslation));
                actions.Add(new TreeActionEntry("Make default language", TreeAction.MakeDefaultLanguage));
            }
            return actions;
        }

        /// <summary>
        /// Add audio file(s)... of an audio folder's node (the audio's node for the root): a clip for each file that is a
        /// source (ProjectAudio.NewClipsForFiles: its path made relative to the project's folder where it is inside it), put
        /// into the folder by one ListChangeCommand.Insert; the files that are no source are left out, each with its
        /// refusal (ProjectAudio.SourceRefusal) in refused. Returns the command, or null when no file is a source.
        /// </summary>
        public static ListChangeCommand AddAudioFiles(Game game, ProjectTreeNode node, IEnumerable<string> files,
            out IReadOnlyList<string> refused)
        {
            IFolderTree tree = FolderTreeOf(node);
            if (tree == null || tree.List != AUDIO_CLIPS)
            {
                throw new AGSEditorException((node?.Label ?? "The node") + " is no folder of the audio clips.");
            }
            var refusals = new List<string>();
            var sources = new List<string>();
            foreach (string file in files)
            {
                string source = Path.IsPathRooted(file) ? ProjectPaths.GetRelativeToBasePath(file, game.DirectoryPath) : file;
                string refusal = ProjectAudio.SourceRefusal(source);
                if (refusal != null)
                {
                    refusals.Add(refusal);
                }
                else
                {
                    sources.Add(source);
                }
            }
            refused = refusals;
            if (sources.Count == 0)
            {
                return null;
            }
            IList<AudioClip> clips = ProjectAudio.NewClipsForFiles(game, sources, (AudioClipFolder)node.Item);
            return ListChangeCommand.Insert(game, AUDIO_CLIPS, clips.Cast<object>().ToList(), string.Join("/", Segments(node).Skip(2)));
        }

        /// <summary>
        /// The first name of "New folder", "New folder 2"... that no subfolder of the folder has.
        /// </summary>
        public static string FreeFolderName(IEnumerable<string> siblings)
        {
            var names = new HashSet<string>(siblings, StringComparer.Ordinal);
            for (int number = 1; ; ++number)
            {
                string name = number == 1 ? NEW_FOLDER : NEW_FOLDER + " " + number;
                if (!names.Contains(name))
                {
                    return name;
                }
            }
        }

        /// <summary>
        /// New folder on a list's node or a folder's node: a subfolder of the first free name (FreeFolderName); null for
        /// any other node.
        /// </summary>
        public static FolderChangeCommand NewFolder(Game game, ProjectTreeNode node)
        {
            IFolderTree tree = FolderTreeOf(node);
            if (tree == null)
            {
                return null;
            }
            return FolderChangeCommand.Create(game, node.Path,
                FreeFolderName(tree.SubFolders(node.Item).Select(f => ((IProjectFolder)f).Name)));
        }

        /// <summary>
        /// The rename of the node: the settable property that its label is (a folder's Name, an element's script name or
        /// name, a script module's and a translation's Name); null where the label is no such property (a root, a room,
        /// the global script, a node of no element).
        /// </summary>
        public static TreeRename Rename(Game game, ProjectTreeNode node)
        {
            if (node == null || node.Path == null || (FolderTreeOf(node) == null && ListOfElement(node) == null))
            {
                return null;
            }
            string property = LabelProperties.Where(p => p.Key.IsInstanceOfType(node.Item)).Select(p => p.Value).FirstOrDefault();
            System.ComponentModel.PropertyDescriptor descriptor = property != null ? PropertyAccess.Named(node.Item, property) : null;
            if (descriptor == null || EditRules.Refusal(node.Item, descriptor) != null)
            {
                return null;
            }
            return new TreeRename(node.Path, property, descriptor.GetValue(node.Item) as string ?? string.Empty);
        }

        /// <summary>
        /// Whether the node can be deleted at all: a folder that is no root, an element of a list whose elements the editor
        /// deletes (EntityPaths.ChangeableLists). A refusal of the element itself (the player character) is the delete's
        /// (DeleteRefusal).
        /// </summary>
        public static bool CanDelete(Game game, ProjectTreeNode node)
        {
            if (FolderTreeOf(node) != null)
            {
                return !((IProjectFolder)node.Item).IsRoot;
            }
            string list = ListOfElement(node);
            return list != null && EntityPaths.ListTakesDelete(list);
        }

        /// <summary>
        /// The delete of the nodes, one command: an element's through ListChangeCommand.Delete, a folder's with what it
        /// holds (FolderChangeCommand.DeleteWithContents), several in a CommandGroup; a node in a folder that is deleted too
        /// is left out. Throws an AGSEditorException, before anything runs, for a node that cannot be deleted and with the
        /// refusal of an element or of a folder's contents (EntityPaths.RemoveRefusal).
        /// </summary>
        public static IProjectCommand Delete(Game game, IReadOnlyList<ProjectTreeNode> nodes)
        {
            ProjectTreeNode refused = nodes.FirstOrDefault(n => !CanDelete(game, n));
            if (refused != null || nodes.Count == 0)
            {
                throw new AGSEditorException(refused == null ? "Nothing to delete." : refused.Label + " is not deleted here.");
            }
            var folders = new HashSet<object>(nodes.Where(n => n.Item is IProjectFolder).Select(n => n.Item));
            var commands = new List<IProjectCommand>();
            foreach (ProjectTreeNode node in nodes.Where(n => !InDeletedFolder(game, n, folders)))
            {
                string refusal = node.Item is IProjectFolder ? null : EntityPaths.RemoveRefusal(game, node.Item);
                if (refusal != null)
                {
                    throw new AGSEditorException(refusal);
                }
                commands.Add(node.Item is IProjectFolder ? FolderChangeCommand.DeleteWithContents(game, node.Path) :
                    (IProjectCommand)ListChangeCommand.Delete(game, node.Path));
            }
            return commands.Count == 1 ? commands[0] : new CommandGroup("Delete " + commands.Count + " elements and folders", commands);
        }

        /// <summary>
        /// Why the nodes are not deleted now, or null when Delete takes them; runs nothing (a menu offers Delete only
        /// where it runs).
        /// </summary>
        public static string DeleteRefusal(Game game, IReadOnlyList<ProjectTreeNode> nodes)
        {
            try
            {
                Delete(game, nodes);
                return null;
            }
            catch (AGSEditorException ex)
            {
                return ex.Message;
            }
        }

        // The node's element or folder is in one of the folders (below it too)
        private static bool InDeletedFolder(Game game, ProjectTreeNode node, ICollection<object> folders)
        {
            IFolderTree tree = FolderTreeOf(node);
            object current = node.Item;
            if (tree == null)
            {
                string list = ListOfElement(node);
                tree = list != null ? FolderTrees.Of(list) : null;
                current = tree != null ? tree.ItemOf(game, node.Item) : null;
            }
            int index;
            for (object parent = current != null ? tree.ParentOf(game, current, out index) : null; parent != null;
                parent = tree.ParentOf(game, parent, out index))
            {
                if (folders.Contains(parent))
                {
                    return true;
                }
            }
            return false;
        }

        /// <summary>
        /// Why the nodes are not dropped there, or null when they are; runs nothing (the tree asks while the pointer
        /// moves).
        /// </summary>
        public static string DropRefusal(Game game, IReadOnlyList<ProjectTreeNode> nodes, ProjectTreeNode target, TreeDropSide side)
        {
            try
            {
                Drop(game, nodes, target, side);
                return null;
            }
            catch (AGSEditorException ex)
            {
                return ex.Message;
            }
        }

        /// <summary>
        /// The move of the nodes dropped on the target, in their order (MoveCommand, several in a CommandGroup): elements
        /// before or after an element, into a folder or a list's node (at its end); folders before or after a folder, into
        /// a folder or a list's node. No ID changes. Throws an AGSEditorException with the refusal: a node that is not
        /// moved (a root, an element of a list not kept in folders, a node of no element), another list, a folder into
        /// itself or below it, a folder where a folder of its name is, an element beside a folder or a folder beside an
        /// element, a node onto itself.
        /// </summary>
        public static IProjectCommand Drop(Game game, IReadOnlyList<ProjectTreeNode> nodes, ProjectTreeNode target, TreeDropSide side)
        {
            if (nodes.Count == 0 || target == null || target.Path == null)
            {
                throw new AGSEditorException("Nothing is dropped there.");
            }
            IFolderTree tree = FolderTreeOf(target);
            string targetList = ListOfElement(target);
            object anchor = null;
            object destination;
            if (tree != null)
            {
                anchor = target.Item;
                destination = side == TreeDropSide.Into ? target.Item : null;
            }
            else
            {
                tree = targetList != null ? FolderTrees.Of(targetList) : null;
                if (tree == null)
                {
                    throw new AGSEditorException(target.Label + " is in no list kept in folders.");
                }
                if (side == TreeDropSide.Into)
                {
                    throw new AGSEditorException(target.Label + " is an element, which holds nothing: drop before or after it.");
                }
                anchor = tree.ItemOf(game, target.Item);
                destination = null;
            }
            int unused;
            object anchorParent = tree.ParentOf(game, anchor, out unused);
            if (destination == null && anchorParent == null)
            {
                throw new AGSEditorException("Nothing goes beside the root folder of a list: drop into it.");
            }

            // The folders' contents as the moves leave them one after the other, so that each move's index is where the
            // element or folder goes at its turn
            var contents = new Dictionary<Tuple<object, bool>, List<object>>();
            Func<object, bool, List<object>> of = (folder, folders) =>
            {
                List<object> list;
                if (!contents.TryGetValue(Tuple.Create(folder, folders), out list))
                {
                    list = (folders ? tree.SubFolders(folder) : tree.Items(folder)).ToList();
                    contents[Tuple.Create(folder, folders)] = list;
                }
                return list;
            };
            var commands = new List<IProjectCommand>();
            object previous = null;
            foreach (ProjectTreeNode node in nodes)
            {
                IFolderTree nodeTree = FolderTreeOf(node);
                bool isFolder = nodeTree != null;
                object moved = node.Item;
                if (!isFolder)
                {
                    string list = ListOfElement(node);
                    nodeTree = list != null ? FolderTrees.Of(list) : null;
                    if (nodeTree == null)
                    {
                        throw new AGSEditorException(node.Label + " is not moved: it is in no list kept in folders.");
                    }
                    moved = nodeTree.ItemOf(game, node.Item);
                }
                if (nodeTree != tree)
                {
                    throw new AGSEditorException(node.Label + " is of " + nodeTree.List + ": it moves among the folders of " + nodeTree.List +
                        " only.");
                }
                if (ReferenceEquals(moved, anchor) && destination == null)
                {
                    throw new AGSEditorException(node.Label + " is not dropped beside itself.");
                }
                bool anchorIsFolder = anchor is IProjectFolder;
                if (destination == null && isFolder != anchorIsFolder)
                {
                    throw new AGSEditorException(isFolder ? "A folder goes beside a folder, or into one." :
                        "An element goes beside an element, or into a folder.");
                }
                object into = destination ?? anchorParent;
                List<object> source = of(nodeTree.ParentOf(game, moved, out unused) ?? into, isFolder);
                foreach (List<object> list in contents.Where(c => c.Key.Item2 == isFolder).Select(c => c.Value))
                {
                    list.Remove(moved);
                }
                List<object> there = of(into, isFolder);
                there.Remove(moved);
                int index = side == TreeDropSide.Into ? there.Count :
                    side == TreeDropSide.Before ? there.IndexOf(anchor) : there.IndexOf(previous ?? anchor) + 1;
                there.Insert(index, moved);
                previous = moved;
                string folderPath = EntityPaths.PathOf(game, into);
                if (folderPath == null)
                {
                    throw new AGSEditorException("A folder that a folder of its name before it hides is no place to drop.");
                }
                commands.Add(MoveCommand.Create(game, node.Path, folderPath, index));
            }
            return commands.Count == 1 ? commands[0] : new CommandGroup("Move " + commands.Count + " elements and folders", commands);
        }

        /// <summary>
        /// A folder's Move up: the move to the index before it among its parent's folders; null for the first, a root, any
        /// other node.
        /// </summary>
        public static MoveCommand MoveUp(Game game, ProjectTreeNode node)
        {
            return MoveFolderBy(game, node, -1);
        }

        /// <summary>
        /// A folder's Move down: the move to the index after it; null for the last, a root, any other node.
        /// </summary>
        public static MoveCommand MoveDown(Game game, ProjectTreeNode node)
        {
            return MoveFolderBy(game, node, 1);
        }

        private static MoveCommand MoveFolderBy(Game game, ProjectTreeNode node, int by)
        {
            IFolderTree tree = FolderTreeOf(node);
            int index = -1;
            object parent = null;
            if (tree != null)
            {
                parent = tree.ParentOf(game, node.Item, out index);
            }
            if (parent == null)
            {
                return null;
            }
            int to = index + by;
            string parentPath = EntityPaths.PathOf(game, parent);
            if (to < 0 || to >= tree.SubFolders(parent).Count || parentPath == null)
            {
                return null;
            }
            return MoveCommand.Create(game, node.Path, parentPath, to);
        }
    }
}
