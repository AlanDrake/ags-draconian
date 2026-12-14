using AGS.Types;
using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Globalization;
using System.Linq;
using System.Text;

namespace AGS.Editor
{
    /// <summary>
    /// The paths of the game's objects: a root, which is an object (Settings) or a list (Characters),
    /// then an element of a list by its script name or by its ID, then a list of that element and so on
    /// (GUIs/gMain/Controls/btnOk, Views/VWALK/Loops/0/Frames/2); an element's custom properties are its
    /// child object Properties (Characters/cEgo/Properties). The roots and lists are a table of the
    /// game's collections, not a reflection over Game: what has no row is not reachable. A list's
    /// elements come in the order of their IDs, across folders. The folders of a list kept in folders
    /// are the last root's, Folders: Folders/Characters is the root folder of the characters,
    /// Folders/Characters/Town/Shops a folder below it, named as list gives an element's folder (where two
    /// sibling folders have one name, the first is meant: PathOf gives no path of the second).
    /// </summary>
    public static class EntityPaths
    {
        /// <summary>
        /// The type name of an entry that is a list.
        /// </summary>
        public const string COLLECTION_TYPE_NAME = "Collection";

        private abstract class Row
        {
            public string Name;
        }

        private sealed class Singleton : Row
        {
            public Func<Game, object> Get;
        }

        // An element's custom properties, its child object Properties, which has no children
        private sealed class PropertiesChild : Row
        {
        }

        private static readonly PropertiesChild CustomPropertiesRow = new PropertiesChild { Name = PropertyAccess.CUSTOM_PROPERTIES };

        /// <summary>
        /// The root of the folders' paths: Folders/&lt;list&gt;/&lt;folder&gt;/...
        /// </summary>
        public const string FOLDERS = "Folders";

        // The folders of the lists kept in folders (FolderTrees), the last root
        private sealed class FoldersRoot : Row
        {
        }

        private static readonly FoldersRoot FoldersRow = new FoldersRoot { Name = FOLDERS };

        // The custom properties of an object that has them (its property Properties), or null
        private static CustomProperties CustomPropertiesOf(object element)
        {
            PropertyDescriptor descriptor = element != null ? PropertyAccess.Named(element, PropertyAccess.CUSTOM_PROPERTIES) : null;
            return descriptor != null && descriptor.PropertyType == typeof(CustomProperties) ? (CustomProperties)descriptor.GetValue(element) : null;
        }

        // A list: its elements, read from the object that holds it (the game for a root), an element's
        // ID, its key (a script name or a file name; an element without one is named by its ID), the name
        // the scripts know it by where that differs from its key (ScriptName), its name for a list, the
        // lists of an element, and for a root list kept in folders, the folder of each element. The object
        // that a path to an element resolves to is Open's, the element itself where the list has none (a
        // room of the game's list is the whole room held in memory), with its type's name; Held's is that object
        // where it is in memory already, null where it is not (no room's file is read for it).
        // For a list whose elements the editor makes and deletes (null for the others): New (the game, the holder,
        // a type of Types, the type names of a list of several types), the place at the end of a folder of a list
        // kept in folders (FolderEnd: the folder's path, the ID), Insert (the place taken) and Remove (the place
        // of the Insert it takes back, or null; the place it had), what refuses a put-back (InsertRefusal, or null)
        private sealed class Collection : Row
        {
            public Func<Game, object, object> Held = (game, item) => item;
            public Func<object, IEnumerable<object>> Items;
            public Func<object, object, int?> ID = (holder, item) => null;
            public Func<object, string> Key = item => null;
            public Func<object, string> ScriptName = item => null;
            public StringComparison KeyComparison = StringComparison.Ordinal;
            // The property that the key is, whose name check (EditRules.CheckName) refuses a put-back
            public string KeyProperty = "ScriptName";
            // What a new element takes of the folder that a create puts it in (an audio clip: the folder's defaults)
            public Action<object, object> InFolder = (item, folder) => { };
            public Func<object, string> Label = item => null;
            public Collection[] Children = new Collection[0];
            public Func<Game, Dictionary<object, string>> Folders;
            public Func<Game, object, object> Open = (game, item) => item;
            public Func<object, string> TypeName = item => item.GetType().Name;
            public string[] Types;
            public Func<Game, object, string, object> New;
            public Func<Game, string, int, ListPlace> FolderEnd;
            public Func<Game, object, object, ListPlace, ListPlace> Insert;
            public Func<Game, object, object, ListPlace, ListPlace> Remove;
            public Func<Game, object, object, ListPlace, string> InsertRefusal = (game, holder, item, place) => null;
        }

        // --- the rows' Insert and Remove ---

        // The folders of a folder tree, each with its path as list gives a folder (empty for the root)
        private static Dictionary<object, string> AllFolders<TItem, TFolder>(TFolder root)
            where TItem : IToXml
            where TFolder : BaseFolderCollection<TItem, TFolder>
        {
            return FolderPaths(root, folder => folder.SubFolders, folder => folder.Name, folder => new object[] { folder });
        }

        // The place at the end of the folder of the path, for a list kept in folders; a folder that does not exist is
        // refused with the folders there are
        private static ListPlace FolderEnd<TItem, TFolder>(TFolder root, string listName, string path, int id)
            where TItem : IToXml
            where TFolder : BaseFolderCollection<TItem, TFolder>
        {
            const int LISTED = 30;
            Dictionary<object, string> folders = AllFolders<TItem, TFolder>(root);
            TFolder folder = (TFolder)folders.FirstOrDefault(f => f.Value == (path ?? string.Empty)).Key;
            if (folder == null)
            {
                List<string> names = folders.Values.OrderBy(f => f, StringComparer.Ordinal).Select(f => f.Length == 0 ? "\"\" (the root)" : f).ToList();
                throw new AGSEditorException(listName + " has no folder " + path + ". Its folders (" + names.Count + "): " +
                    string.Join(", ", names.Take(LISTED)) + (names.Count > LISTED ? " and " + (names.Count - LISTED) + " more." : "."));
            }
            return new ListPlace(folder, folder.Items.Count, id);
        }

        // The element into its folder at the place's index, with the place's ID: where renumber, the IDs at and above it
        // move up (an ID past the elements' count is their count); else the ID is the element's own
        private static ListPlace InsertInFolders<TItem, TFolder>(TFolder root, TItem item, ListPlace place, bool renumber)
            where TItem : class, IHasID, IToXml
            where TFolder : BaseFolderCollection<TItem, TFolder>
        {
            var folder = (TFolder)place.Folder;
            int index = Math.Min(place.Index, folder.Items.Count);
            int id = renumber ? Math.Min(place.ID, root.GetAllItemsCount()) : place.ID;
            if (renumber)
            {
                foreach (TItem other in root.AllItemsFlat.Where(other => other.ID >= id))
                {
                    other.ID++;
                }
            }
            item.ID = id;
            folder.Items.Insert(index, item);
            return new ListPlace(folder, index, id);
        }

        // The element out of its folder: where renumber, the IDs above it move down
        private static ListPlace RemoveFromFolders<TItem, TFolder>(TFolder root, TItem item, bool renumber)
            where TItem : class, IHasID, IToXml
            where TFolder : BaseFolderCollection<TItem, TFolder>
        {
            var folder = (TFolder)AllFolders<TItem, TFolder>(root).Keys.First(f => ((TFolder)f).Items.Contains(item));
            int index = folder.Items.IndexOf(item);
            folder.Items.RemoveAt(index);
            List<TItem> above = renumber ? root.AllItemsFlat.Where(other => other.ID > item.ID).ToList() : new List<TItem>();
            foreach (TItem other in above)
            {
                other.ID--;
            }
            return new ListPlace(folder, index, item.ID, null, false, above.Count);
        }

        // The refusal of a put-back into a folder that is no longer in the tree
        private static string FolderGone<TItem, TFolder>(TFolder root, ListPlace place)
            where TItem : IToXml
            where TFolder : BaseFolderCollection<TItem, TFolder>
        {
            return AllFolders<TItem, TFolder>(root).ContainsKey(place.Folder) ? null : "its folder is no longer in the project";
        }

        // The element into a list without folders whose IDs are the places of its elements: at the place's index, with
        // its ID, the IDs at and above it moving up
        private static ListPlace InsertInList<T>(IList<T> list, T item, ListPlace place) where T : class, IHasID
        {
            int id = Math.Min(place.ID, list.Count);
            foreach (T other in list.Where(other => other.ID >= id))
            {
                other.ID++;
            }
            item.ID = id;
            int index = Math.Min(place.Index, list.Count);
            list.Insert(index, item);
            return new ListPlace(null, index, id);
        }

        private static ListPlace RemoveFromList<T>(IList<T> list, T item) where T : class, IHasID
        {
            int index = list.IndexOf(item);
            list.RemoveAt(index);
            List<T> above = list.Where(other => other.ID > item.ID).ToList();
            foreach (T other in above)
            {
                other.ID--;
            }
            return new ListPlace(null, index, item.ID, null, false, above.Count);
        }

        // A new element's default colors are palette indexes, in the game's color depth
        private static T WithColorsOfTheGame<T>(Game game, T element, Action<T, GameColors.RemapColorProperty> remap)
        {
            remap(element, GameColors.ToGameDepth(game, GameColorDepth.Palette));
            return element;
        }

        // The settings that name a GUI by its ID, 0 for none, which follow the GUIs' IDs
        private sealed class GUISetting
        {
            public string Name;
            public Func<Settings, int> Get;
            public Action<Settings, int> Set;
        }

        private static readonly GUISetting[] GUISettings =
        {
            new GUISetting { Name = nameof(Settings.TextWindowGUI), Get = s => s.TextWindowGUI, Set = (s, v) => s.TextWindowGUI = v },
            new GUISetting { Name = nameof(Settings.DialogOptionsGUI), Get = s => s.DialogOptionsGUI, Set = (s, v) => s.DialogOptionsGUI = v },
            new GUISetting { Name = nameof(Settings.ThoughtGUI), Get = s => s.ThoughtGUI, Set = (s, v) => s.ThoughtGUI = v },
        };

        // A GUI out of its folder, as the editor's delete has always moved the settings: one that named it is 0 (none), one
        // above it moves down; the place names those made 0, with the values they had
        private static ListPlace RemoveGUI(Game game, GUI gui)
        {
            ListPlace had = RemoveFromFolders(game.RootGUIFolder, gui, true);
            var madeNone = new Dictionary<string, int>();
            foreach (GUISetting setting in GUISettings)
            {
                int value = setting.Get(game.Settings);
                int moved = value == had.ID ? 0 : value > had.ID ? value - 1 : value;
                if (moved == 0 && value != 0)
                {
                    madeNone[setting.Name] = value;
                }
                setting.Set(game.Settings, moved);
            }
            return new ListPlace(had.Folder, had.Index, had.ID, null, false, had.Renumbered, madeNone);
        }

        // A GUI into its folder: a setting at or above its ID moves up (0 stays none), and each that the place made 0
        // and that is 0 still gets back its value, from the ID the GUI takes now
        private static ListPlace InsertGUI(Game game, GUI gui, ListPlace place)
        {
            ListPlace taken = InsertInFolders(game.RootGUIFolder, gui, place, true);
            foreach (GUISetting setting in GUISettings)
            {
                int value = setting.Get(game.Settings);
                int had;
                if (value == 0 && place.SettingsMadeNone.TryGetValue(setting.Name, out had))
                {
                    setting.Set(game.Settings, had - place.ID + taken.ID);
                }
                else if (value > 0 && value >= taken.ID)
                {
                    setting.Set(game.Settings, value + 1);
                }
            }
            return taken;
        }

        /// <summary>
        /// The cursor as the editor's New makes it, from a new cursor or a pasted one: the next ID, the name Cursor and
        /// its ID, the event UID after the last one given (Settings.CursorEventIndexer, which Insert moves on to it).
        /// </summary>
        public static MouseCursor AsNewCursor(Game game, MouseCursor cursor)
        {
            cursor.ID = game.Cursors.Count;
            cursor.Name = "Cursor" + cursor.ID;
            cursor.EventUID = Game.CursorEventUID(game.Settings.CursorEventIndexer + 1);
            return cursor;
        }

        // A cursor into the list at the place's index and ID, those at and above it moving up; the counter of the event
        // UIDs goes on to the cursor's own where it is behind it (the create's first insert and its redo), and the
        // schema's events are made again
        private static ListPlace InsertCursor(Game game, MouseCursor cursor, ListPlace place)
        {
            ListPlace taken = InsertInList(game.Cursors, cursor, place);
            int number = Game.CursorEventNumber(cursor.EventUID);
            if (number > game.Settings.CursorEventIndexer)
            {
                game.Settings.CursorEventIndexer = number;
            }
            EditRules.SyncCursorEvents(game);
            return taken;
        }

        // A cursor out of the list, those above it moving down; the undo of its create (insertedAt) gives back the event
        // UID that the create took, when it was the last one given
        private static ListPlace RemoveCursor(Game game, MouseCursor cursor, ListPlace insertedAt)
        {
            ListPlace had = RemoveFromList(game.Cursors, cursor);
            if (insertedAt != null && Game.CursorEventNumber(cursor.EventUID) == game.Settings.CursorEventIndexer)
            {
                game.Settings.CursorEventIndexer--;
            }
            EditRules.SyncCursorEvents(game);
            return had;
        }

        /// <summary>
        /// The count of the built-in cursors, IDs 0 to 7 (walk to, look at, interact, talk to, use inventory, pick up,
        /// pointer, wait), which the engine's cursor modes are: never deleted.
        /// </summary>
        public const int BUILT_IN_CURSORS = 8;

        // Every audio clip folder of the game, the root's too
        private static List<AudioClipFolder> AudioClipFolders(Game game)
        {
            return AllFolders<AudioClip, AudioClipFolder>(game.RootAudioClipFolder).Keys.Cast<AudioClipFolder>().ToList();
        }

        // An audio type into the list with the place's ID (from 1): the types at and above it move up, and so does what
        // names a type by its ID, a clip's type and a folder's default type, within the types there are (a number past
        // them names no type, and stays); each folder that the delete gave the first type gets the type back
        private static ListPlace InsertAudioType(Game game, AudioClipType type, ListPlace place)
        {
            IList<AudioClipType> types = game.AudioClipTypes;
            int count = types.Count;
            int id = Math.Max(AudioClipType.FIRST_VALID_ID, Math.Min(place.ID, count + 1));
            Func<int, int> moved = value => value >= id && value <= count ? value + 1 : value;
            foreach (AudioClipType other in types)
            {
                other.TypeID = moved(other.TypeID);
            }
            foreach (AudioClip clip in game.RootAudioClipFolder.GetAllAudioClipsFromAllSubFolders())
            {
                clip.Type = moved(clip.Type);
            }
            foreach (AudioClipFolder folder in AudioClipFolders(game))
            {
                folder.DefaultType = place.FoldersMadeFirstType.Contains(folder) ? id : moved(folder.DefaultType);
            }
            type.TypeID = id;
            int index = Math.Min(place.Index, types.Count);
            types.Insert(index, type);
            return new ListPlace(null, index, id);
        }

        // An audio type out of the list: the types above it move down, and so does what names them; a delete (not the
        // undo of a create, insertedAt) gives each folder whose default type it was the first type, as no clip has it
        private static ListPlace RemoveAudioType(Game game, AudioClipType type, ListPlace insertedAt)
        {
            IList<AudioClipType> types = game.AudioClipTypes;
            int count = types.Count;
            int id = type.TypeID;
            int index = types.IndexOf(type);
            types.RemoveAt(index);
            Func<int, int> moved = value => value > id && value <= count ? value - 1 : value;
            int renumbered = types.Count(other => other.TypeID > id);
            foreach (AudioClipType other in types)
            {
                other.TypeID = moved(other.TypeID);
            }
            foreach (AudioClip clip in game.RootAudioClipFolder.GetAllAudioClipsFromAllSubFolders())
            {
                clip.Type = moved(clip.Type);
            }
            var madeFirst = new List<object>();
            foreach (AudioClipFolder folder in AudioClipFolders(game))
            {
                if (insertedAt == null && folder.DefaultType == id)
                {
                    madeFirst.Add(folder);
                    folder.DefaultType = AudioClipType.FIRST_VALID_ID;
                }
                else
                {
                    folder.DefaultType = moved(folder.DefaultType);
                }
            }
            return new ListPlace(null, index, id, null, false, renumbered, null, madeFirst);
        }

        // A word of the text parser into its list at the place's index, which is its ID; those after it move on
        private static ListPlace InsertWord(Game game, TextParserWord word, ListPlace place)
        {
            List<TextParserWord> words = game.TextParser.Words;
            int index = Math.Min(place.Index, words.Count);
            words.Insert(index, word);
            return new ListPlace(null, index, index);
        }

        private static ListPlace RemoveWord(Game game, TextParserWord word)
        {
            List<TextParserWord> words = game.TextParser.Words;
            int index = words.IndexOf(word);
            words.RemoveAt(index);
            return new ListPlace(null, index, index, null, false, words.Count - index);
        }

        /// <summary>
        /// A new word of the text parser in the word group of the word, of its type, with no text: a synonym, which Insert
        /// (or ListChangeCommand.Insert) puts at the end of the list.
        /// </summary>
        public static TextParserWord NewSynonym(TextParserWord word)
        {
            return new TextParserWord(word.WordGroup, string.Empty, word.Type);
        }

        // The word groups that the parser always needs a word of: ignore, any word, the rest of the input
        private static readonly KeyValuePair<int, string>[] SpecialWordGroups =
        {
            new KeyValuePair<int, string>(TextParser.WORD_GROUP_ID_IGNORE, "the words to ignore"),
            new KeyValuePair<int, string>(TextParser.WORD_GROUP_ID_ANYWORD, "any word (anyword)"),
            new KeyValuePair<int, string>(TextParser.WORD_GROUP_ID_REST_OF_LINE, "the rest of the input (rol)"),
        };

        // A dialog's option: a new one is numbered after the last and shows and says as the last does (both, for the
        // first). Its number is its place from 1, which the dialog's script names (@1, @2): only the last is taken out
        private static readonly Collection DialogOptions = new Collection
        {
            Name = "Options",
            Items = dialog => ((Dialog)dialog).Options,
            ID = (dialog, option) => ((DialogOption)option).ID,
            Label = option => ((DialogOption)option).Text,
            New = (game, holder, type) =>
            {
                List<DialogOption> options = ((Dialog)holder).Options;
                DialogOption last = options.LastOrDefault();
                return new DialogOption { ID = options.Count + 1, Say = last == null || last.Say, Show = last == null || last.Show };
            },
            Insert = (game, holder, item, place) =>
            {
                List<DialogOption> options = ((Dialog)holder).Options;
                int index = Math.Min(place.Index, options.Count);
                options.Insert(index, (DialogOption)item);
                for (int i = 0; i < options.Count; ++i)
                {
                    options[i].ID = i + 1;
                }
                return new ListPlace(null, index, index + 1);
            },
            Remove = (game, holder, item, insertedAt) =>
            {
                List<DialogOption> options = ((Dialog)holder).Options;
                int index = options.IndexOf((DialogOption)item);
                options.RemoveAt(index);
                return new ListPlace(null, index, index + 1);
            },
        };

        // An element into a list without IDs of its own, whose ID is its index (a global variable, an item of the custom
        // property schema), at the place's index; those after it move on
        private static ListPlace InsertAtIndex<T>(IList<T> list, T item, ListPlace place, Action<int, T> insert)
        {
            int index = Math.Min(place.Index, list.Count);
            insert(index, item);
            return new ListPlace(null, index, index);
        }

        private static ListPlace RemoveAtIndex<T>(IList<T> list, T item, Action<T> remove)
        {
            int index = list.IndexOf(item);
            int after = list.Count - index - 1;
            remove(item);
            return new ListPlace(null, index, index, null, false, after);
        }

        // The first name of the prefix and a number from 1 that no item of the schema has, compared without case
        private static string FirstFreeSchemaName(Game game, string prefix)
        {
            for (int number = 1; ; ++number)
            {
                string name = prefix + number;
                if (!game.PropertySchema.PropertyDefinitions.Any(p => string.Equals(p.Name, name, StringComparison.OrdinalIgnoreCase)))
                {
                    return name;
                }
            }
        }

        // --- the lists of elements that own files: the rows change the model, and owe the change of the files to the next
        // save (ProjectFileChanges): a removed element's files go (kept aside, for an undo after the save), an element put
        // back gets them back, a renamed one's files move ---

        // A dialog's two files, by its name and ID now
        private static string[] DialogFiles(Dialog dialog)
        {
            return new[] { dialog.DataFileName, dialog.ScriptFileName };
        }

        // The dialogs given a new ID, each with its files before: a dialog without a script name, whose files are named
        // after its ID (@dialog<ID>), owes their move, in the order given
        private static void MoveRenumberedDialogFiles(Game game, IEnumerable<KeyValuePair<Dialog, string[]>> renumbered)
        {
            foreach (KeyValuePair<Dialog, string[]> dialog in renumbered)
            {
                string[] now = DialogFiles(dialog.Key);
                for (int i = 0; i < now.Length; ++i)
                {
                    ProjectFileChanges.Move(game, dialog.Value[i], now[i]);
                }
                dialog.Key.Script.FileName = dialog.Key.ScriptFileName;
            }
        }

        // A dialog into its folder (a reference of it) and into the game's dialogs at the place's ID, those at and above it
        // moving up: their files first, from the highest, then the dialog's own back
        private static ListPlace InsertDialog(Game game, Dialog dialog, ListPlace place)
        {
            int id = Math.Min(place.ID, game.Dialogs.Count);
            List<KeyValuePair<Dialog, string[]>> above = game.Dialogs.Where(d => d.ID >= id).OrderByDescending(d => d.ID)
                .Select(d => new KeyValuePair<Dialog, string[]>(d, DialogFiles(d))).ToList();
            ListPlace taken = InsertInFolders(game.RootDialogFolder, new DialogRef(dialog), place, true);
            game.Dialogs.Insert(Math.Min(taken.ID, game.Dialogs.Count), dialog);
            MoveRenumberedDialogFiles(game, above);
            dialog.Script.FileName = dialog.ScriptFileName;
            foreach (string file in DialogFiles(dialog))
            {
                ProjectFileChanges.Restore(game, file);
            }
            return taken;
        }

        // A dialog out of its folder and of the game's dialogs: its files owed removed first, then those above it move
        // down, their files from the lowest
        private static ListPlace RemoveDialog(Game game, Dialog dialog)
        {
            foreach (string file in DialogFiles(dialog))
            {
                ProjectFileChanges.Remove(game, file);
            }
            List<KeyValuePair<Dialog, string[]>> above = game.Dialogs.Where(d => d.ID > dialog.ID).OrderBy(d => d.ID)
                .Select(d => new KeyValuePair<Dialog, string[]>(d, DialogFiles(d))).ToList();
            ListPlace had = RemoveFromFolders(game.RootDialogFolder, game.DialogFlatList.First(r => r.Dialog == dialog), true);
            game.Dialogs.Remove(dialog);
            MoveRenumberedDialogFiles(game, above);
            return had;
        }

        // A script module's two files
        private static string[] ModuleFiles(ScriptAndHeader module)
        {
            return new[] { module.Header.FileName, module.Script.FileName };
        }

        /// <summary>
        /// A new script module as the editor's New script makes it: a header and a script with their first texts, both
        /// modified (the next save writes them), named after the first of NewScript, NewScript1... that no module has
        /// (without case) and that no file on disk has.
        /// </summary>
        public static ScriptAndHeader NewScriptModule(Game game)
        {
            for (int attempt = 0; ; ++attempt)
            {
                string name = "NewScript" + (attempt > 0 ? attempt.ToString(CultureInfo.InvariantCulture) : string.Empty);
                if (game.RootScriptFolder.AllItemsFlat.Any(m => string.Equals(m.Name, name, StringComparison.OrdinalIgnoreCase)) ||
                    System.IO.File.Exists(name + Script.SCRIPT_EXTENSION) || System.IO.File.Exists(name + Script.HEADER_EXTENSION))
                {
                    continue;
                }
                var header = new Script(name + Script.HEADER_EXTENSION, "// new module header", true) { Modified = true };
                var script = new Script(name + Script.SCRIPT_EXTENSION, "// new module script", false) { Modified = true };
                return new ScriptAndHeader(header, script);
            }
        }

        private static ListPlace InsertScriptModule(Game game, ScriptAndHeader module, ListPlace place)
        {
            var folder = (ScriptFolder)place.Folder;
            int index = Math.Min(place.Index, folder.Items.Count);
            folder.Items.Insert(index, module);
            foreach (string file in ModuleFiles(module))
            {
                ProjectFileChanges.Restore(game, file);
            }
            return new ListPlace(folder, index, 0);
        }

        private static ListPlace RemoveScriptModule(Game game, ScriptAndHeader module)
        {
            foreach (string file in ModuleFiles(module))
            {
                ProjectFileChanges.Remove(game, file);
            }
            var folder = (ScriptFolder)AllFolders<ScriptAndHeader, ScriptFolder>(game.RootScriptFolder).Keys
                .First(f => ((ScriptFolder)f).Items.Any(m => ReferenceEquals(m, module)));
            int index = Enumerable.Range(0, folder.Items.Count).First(i => ReferenceEquals(folder.Items[i], module));
            folder.Items.RemoveAt(index);
            return new ListPlace(folder, index, 0);
        }

        // The first name of New Translation, New Translation2... that no translation has (without case)
        private static string FirstFreeTranslationName(Game game)
        {
            for (int attempt = 1; ; ++attempt)
            {
                string name = "New Translation" + (attempt > 1 ? attempt.ToString(CultureInfo.InvariantCulture) : string.Empty);
                if (!game.Translations.Any(t => string.Equals(t.Name, name, StringComparison.OrdinalIgnoreCase)))
                {
                    return name;
                }
            }
        }

        // An audio clip into its folder, those at and above its ID moving up: the counter of the audio indexes goes on to
        // its own where it is behind it (a create, an import, their redo); its cache file back, or, for a clip that never
        // had one in the cache (an import), its source owed copied there
        private static ListPlace InsertAudioClip(Game game, AudioClip clip, ListPlace place)
        {
            ListPlace taken = InsertInFolders(game.RootAudioClipFolder, clip, place, true);
            if (clip.Index > game.Settings.AudioIndexer)
            {
                game.Settings.AudioIndexer = clip.Index;
            }
            if (!string.IsNullOrEmpty(clip.CacheFileName) && !ProjectFileChanges.Restore(game, clip.CacheFileName) &&
                !System.IO.File.Exists(clip.CacheFileName) && System.IO.File.Exists(clip.SourceFileName))
            {
                ProjectFileChanges.Copy(game, clip.SourceFileName, clip.CacheFileName);
            }
            return taken;
        }

        // An audio clip out of its folder, those above it moving down: its cache file owed removed; the undo of its create
        // (insertedAt) gives back the audio index that it took, when it was the last one given
        private static ListPlace RemoveAudioClip(Game game, AudioClip clip, ListPlace insertedAt)
        {
            if (!string.IsNullOrEmpty(clip.CacheFileName))
            {
                ProjectFileChanges.Remove(game, clip.CacheFileName);
            }
            ListPlace had = RemoveFromFolders(game.RootAudioClipFolder, clip, true);
            if (insertedAt != null && clip.Index == game.Settings.AudioIndexer)
            {
                game.Settings.AudioIndexer--;
            }
            return had;
        }

        // The dialog that has the option, or null
        private static Dialog DialogOf(Game game, DialogOption option)
        {
            return game.Dialogs.FirstOrDefault(d => d.Options.Contains(option));
        }

        private const string TEXT_WINDOW_CONTROLS = "A text window GUI's controls are its eight edges, which it always has: create and " +
            "delete do not change them.";

        // The controls that a GUI's New makes, at 0, 0, 40 by 20, by type name
        private static readonly KeyValuePair<string, Func<GUIControl>>[] NewControls =
        {
            new KeyValuePair<string, Func<GUIControl>>(typeof(GUIButton).Name, () => new GUIButton(0, 0, 40, 20)),
            // Labels are not clickable by default
            new KeyValuePair<string, Func<GUIControl>>(typeof(GUILabel).Name, () => new GUILabel(0, 0, 40, 20) { Clickable = false }),
            new KeyValuePair<string, Func<GUIControl>>(typeof(GUITextBox).Name, () => new GUITextBox(0, 0, 40, 20)),
            new KeyValuePair<string, Func<GUIControl>>(typeof(GUIListBox).Name, () => new GUIListBox(0, 0, 40, 20)),
            new KeyValuePair<string, Func<GUIControl>>(typeof(GUISlider).Name, () => new GUISlider(0, 0, 40, 20)),
            new KeyValuePair<string, Func<GUIControl>>(typeof(GUIInventory).Name, () => new GUIInventory(0, 0, 40, 20)),
        };

        // The folder of each element of a folder tree: the names of its folders from the root down, joined
        // with '/', without the root's own name (empty in the root). One walk of the tree for a whole list,
        // since an element knows no parent folder
        private static Dictionary<object, string> FolderPaths<TFolder>(TFolder root, Func<TFolder, IEnumerable<TFolder>> subFolders,
            Func<TFolder, string> name, Func<TFolder, IEnumerable<object>> elements)
        {
            var folders = new Dictionary<object, string>();
            var pending = new Stack<KeyValuePair<TFolder, string>>();
            pending.Push(new KeyValuePair<TFolder, string>(root, string.Empty));
            while (pending.Count > 0)
            {
                KeyValuePair<TFolder, string> folder = pending.Pop();
                foreach (object element in elements(folder.Key))
                {
                    folders[element] = folder.Value;
                }
                foreach (TFolder subFolder in subFolders(folder.Key))
                {
                    string path = folder.Value.Length == 0 ? name(subFolder) : folder.Value + "/" + name(subFolder);
                    pending.Push(new KeyValuePair<TFolder, string>(subFolder, path));
                }
            }
            return folders;
        }

        // The same for a tree of the editor's folders, whose item is the element, or holds the elements
        // (a script and its header, a dialog's reference)
        private static Dictionary<object, string> FolderPaths<TItem, TFolder>(BaseFolderCollection<TItem, TFolder> root,
            Func<TItem, IEnumerable<object>> elements = null)
            where TItem : IToXml
            where TFolder : BaseFolderCollection<TItem, TFolder>
        {
            Func<TItem, IEnumerable<object>> elementsOf = elements ?? (item => new object[] { item });
            return FolderPaths((TFolder)root, folder => folder.SubFolders, folder => folder.Name, folder => folder.Items.SelectMany(elementsOf));
        }

        private static readonly Collection ViewFrames = new Collection
        {
            Name = "Frames",
            Items = loop => ((ViewLoop)loop).Frames,
            ID = (loop, frame) => ((ViewFrame)frame).ID,
            New = (game, loop, type) =>
            {
                var frame = new ViewFrame(((ViewLoop)loop).Frames.Count);
                frame.Image = NewFrameImage(game, (ViewLoop)loop, frame.ID);
                return frame;
            },
            Insert = (game, loop, frame, place) => InsertInList(((ViewLoop)loop).Frames, (ViewFrame)frame, place),
            Remove = (game, loop, frame, insertedAt) => RemoveFromList(((ViewLoop)loop).Frames, (ViewFrame)frame),
        };

        private static readonly Collection ViewLoops = new Collection
        {
            Name = "Loops",
            Items = view => ((View)view).Loops,
            ID = (view, loop) => ((ViewLoop)loop).ID,
            Children = new[] { ViewFrames },
            New = (game, view, type) => new ViewLoop(((View)view).Loops.Count),
            Insert = (game, view, loop, place) => InsertInList(((View)view).Loops, (ViewLoop)loop, place),
            Remove = (game, view, loop, insertedAt) => RemoveFromList(((View)view).Loops, (ViewLoop)loop),
        };

        // A GUI's controls: a new one at the end of the z-order; a delete brings it to the front first (GUI.DeleteControl),
        // so that the others' z-orders close the gap, and its undo puts it back at its own, those at and above it moving
        // up. A text window GUI's controls are its edges, which do not change
        private static readonly Collection GUIControls = new Collection
        {
            Name = "Controls",
            Items = gui => ((GUI)gui).Controls,
            ID = (gui, control) => ((GUIControl)control).ID,
            Key = control => ((GUIControl)control).ScriptName,
            Label = control => ((GUIControl)control).ScriptName,
            Types = NewControls.Select(c => c.Key).ToArray(),
            New = (game, holder, type) =>
            {
                var gui = (GUI)holder;
                if (!(gui is NormalGUI))
                {
                    throw new AGSEditorException(TEXT_WINDOW_CONTROLS);
                }
                GUIControl control = WithColorsOfTheGame<GUIControl>(game, NewControls.First(c => c.Key == type).Value(), GameColors.RemapColorProperties);
                control.ScriptName = ScriptNames.GetFirstAvailableScriptName(game, control.ControlType);
                control.ZOrder = gui.Controls.Count;
                control.Parent = gui;
                control.ID = gui.Controls.Count;
                return control;
            },
            Insert = (game, holder, item, place) =>
            {
                var gui = (GUI)holder;
                var control = (GUIControl)item;
                int zOrder = Math.Min(place.ZOrder ?? control.ZOrder, gui.Controls.Count);
                foreach (GUIControl other in gui.Controls.Where(other => other.ZOrder >= zOrder))
                {
                    other.ZOrder++;
                }
                ListPlace taken = InsertInList(gui.Controls, control, place);
                control.ZOrder = zOrder;
                control.Parent = gui;
                return new ListPlace(null, taken.Index, taken.ID, zOrder);
            },
            Remove = (game, holder, item, insertedAt) =>
            {
                var gui = (GUI)holder;
                var control = (GUIControl)item;
                if (!(gui is NormalGUI))
                {
                    throw new AGSEditorException(TEXT_WINDOW_CONTROLS);
                }
                int index = gui.Controls.IndexOf(control);
                int zOrder = control.ZOrder;
                int above = gui.Controls.Count(other => other.ID > control.ID);
                gui.DeleteControl(control);
                return new ListPlace(null, index, control.ID, zOrder, false, above);
            },
        };

        // A room's contents: elements by script name, else by ID (an ID is the element's place in its list). A new object
        // is named oObject from 0 within the room, and has the room's script module
        private static readonly Collection RoomObjects = new Collection
        {
            Name = "Objects",
            Items = room => ((Room)room).Objects,
            ID = (room, item) => ((RoomObject)item).ID,
            Key = item => ((RoomObject)item).ScriptName,
            Label = item => ((RoomObject)item).ScriptName,
            New = (game, holder, type) =>
            {
                var room = (Room)holder;
                if (room.Objects.Count >= Room.MAX_OBJECTS)
                {
                    throw new AGSEditorException("This room already has the maximum " + Room.MAX_OBJECTS + " objects.");
                }
                var obj = new RoomObject(room);
                obj.ID = room.Objects.Count;
                obj.ScriptName = ScriptNames.GetFirstAvailableScriptName(game, "oObject", 0, room);
#pragma warning disable 0612
                obj.Interactions.ScriptModule = room.Interactions.ScriptModule;
#pragma warning restore 0612
                return obj;
            },
            Insert = (game, room, obj, place) => InsertInList(((Room)room).Objects, (RoomObject)obj, place),
            Remove = (game, room, obj, insertedAt) => RemoveFromList(((Room)room).Objects, (RoomObject)obj),
            InsertRefusal = (game, room, obj, place) => ((Room)room).Objects.Count >= Room.MAX_OBJECTS ?
                "the room already has the maximum " + Room.MAX_OBJECTS + " objects" : null,
        };

        private static readonly Collection RoomHotspots = new Collection
        {
            Name = "Hotspots",
            Items = room => ((Room)room).Hotspots,
            ID = (room, item) => ((RoomHotspot)item).ID,
            Key = item => ((RoomHotspot)item).ScriptName,
            Label = item => ((RoomHotspot)item).ScriptName,
        };

        private static readonly Collection RoomRegions = new Collection
        {
            Name = "Regions",
            Items = room => ((Room)room).Regions,
            ID = (room, item) => ((RoomRegion)item).ID,
            Key = item => ((RoomRegion)item).ScriptName,
            Label = item => ((RoomRegion)item).ScriptName,
        };

        private static readonly Collection RoomWalkableAreas = new Collection
        {
            Name = "WalkableAreas",
            Items = room => ((Room)room).WalkableAreas,
            ID = (room, item) => ((RoomWalkableArea)item).ID,
            Key = item => ((RoomWalkableArea)item).ScriptName,
            Label = item => ((RoomWalkableArea)item).ScriptName,
        };

        private static readonly Collection RoomWalkBehinds = new Collection
        {
            Name = "WalkBehinds",
            Items = room => ((Room)room).WalkBehinds,
            ID = (room, item) => ((RoomWalkBehind)item).ID,
            Key = item => ((RoomWalkBehind)item).ScriptName,
            Label = item => ((RoomWalkBehind)item).ScriptName,
        };

        private static readonly Row[] Roots =
        {
            new Singleton { Name = "Settings", Get = game => game.Settings },
            new Singleton { Name = "DefaultSetup", Get = game => game.DefaultSetup },
            new Singleton { Name = "LipSync", Get = game => game.LipSync },
            new Collection
            {
                Name = "Characters",
                Items = game => ((Game)game).Characters,
                ID = (game, item) => ((Character)item).ID,
                Key = item => ((Character)item).ScriptName,
                Label = item => ((Character)item).ScriptName,
                Folders = game => FolderPaths(game.RootCharacterFolder),
                New = (game, holder, type) =>
                {
                    Character character = WithColorsOfTheGame(game, new Character(), GameColors.RemapColorProperties);
                    character.DisplayName = "New character";
                    character.StartingRoom = -1;
                    character.ID = game.RootCharacterFolder.GetAllItemsCount();
                    character.ScriptName = ScriptNames.GetFirstAvailableScriptName(game, "cChar");
                    return character;
                },
                FolderEnd = (game, folder, id) => FolderEnd<Character, CharacterFolder>(game.RootCharacterFolder, "Characters", folder, id),
                Insert = (game, holder, item, place) => InsertInFolders(game.RootCharacterFolder, (Character)item, place, true),
                Remove = (game, holder, item, insertedAt) => RemoveFromFolders(game.RootCharacterFolder, (Character)item, true),
                InsertRefusal = (game, holder, item, place) => FolderGone<Character, CharacterFolder>(game.RootCharacterFolder, place),
            },
            new Collection
            {
                Name = "InventoryItems",
                Items = game => ((Game)game).InventoryItems,
                ID = (game, item) => ((InventoryItem)item).ID,
                Key = item => ((InventoryItem)item).ScriptName,
                Label = item => ((InventoryItem)item).ScriptName,
                Folders = game => FolderPaths(game.RootInventoryItemFolder),
                New = (game, holder, type) =>
                {
                    var item = new InventoryItem();
                    item.ID = game.RootInventoryItemFolder.GetAllItemsCount();
                    item.ScriptName = ScriptNames.GetFirstAvailableScriptName(game, "iInvItem");
                    item.DisplayName = "New inventory item";
                    return item;
                },
                FolderEnd = (game, folder, id) => FolderEnd<InventoryItem, InventoryItemFolder>(game.RootInventoryItemFolder, "InventoryItems", folder, id),
                Insert = (game, holder, item, place) => InsertInFolders(game.RootInventoryItemFolder, (InventoryItem)item, place, true),
                Remove = (game, holder, item, insertedAt) => RemoveFromFolders(game.RootInventoryItemFolder, (InventoryItem)item, true),
                InsertRefusal = (game, holder, item, place) => FolderGone<InventoryItem, InventoryItemFolder>(game.RootInventoryItemFolder, place),
            },
            new Collection
            {
                Name = "GUIs",
                Items = game => ((Game)game).GUIs,
                ID = (game, item) => ((GUI)item).ID,
                Key = item => ((GUI)item).ScriptName,
                Label = item => ((GUI)item).ScriptName,
                Children = new[] { GUIControls },
                Folders = game => FolderPaths(game.RootGUIFolder),
                Types = new[] { typeof(NormalGUI).Name, typeof(TextWindowGUI).Name },
                New = (game, holder, type) =>
                {
                    System.Drawing.Size size = NormalGUI.DefaultSize(game.Settings.CustomResolution);
                    GUI gui = WithColorsOfTheGame<GUI>(game, type == typeof(NormalGUI).Name ? new NormalGUI(size.Width, size.Height) :
                        (GUI)new TextWindowGUI(), GameColors.RemapColorProperties);
                    gui.ID = game.RootGUIFolder.GetAllItemsCount();
                    gui.ScriptName = ScriptNames.GetFirstAvailableScriptName(game, "gGui");
                    return gui;
                },
                FolderEnd = (game, folder, id) => FolderEnd<GUI, GUIFolder>(game.RootGUIFolder, "GUIs", folder, id),
                Insert = (game, holder, item, place) => InsertGUI(game, (GUI)item, place),
                Remove = (game, holder, item, insertedAt) => RemoveGUI(game, (GUI)item),
                InsertRefusal = (game, holder, item, place) => FolderGone<GUI, GUIFolder>(game.RootGUIFolder, place),
            },
            new Collection
            {
                Name = "Views",
                Items = game => ((Game)game).ViewFlatList,
                ID = (game, item) => ((View)item).ID,
                Key = item => ((View)item).ScriptName,
                // The script declares a view's name in upper case
                ScriptName = item => ((View)item).ScriptName.ToUpperInvariant(),
                Label = item => ((View)item).ScriptName,
                Children = new[] { ViewLoops },
                Folders = game => FolderPaths(game.RootViewFolder),
                // A view keeps its ID: a new one takes the lowest that a deleted view left free, a deleted one leaves its
                // own free (Game.ViewDeleted), and the undo of a create leaves it as free as it was
                New = (game, holder, type) =>
                {
                    var view = new View();
                    view.ID = game.FindAvailableViewID();
                    view.ScriptName = "View" + view.ID;
                    return view;
                },
                FolderEnd = (game, folder, id) => FolderEnd<View, ViewFolder>(game.RootViewFolder, "Views", folder, id),
                Insert = (game, holder, item, place) =>
                {
                    bool free = game.IsViewIDFree(place.ID);
                    ListPlace taken = InsertInFolders(game.RootViewFolder, (View)item, place, false);
                    game.GetAndAllocateViewID(taken.ID);
                    return new ListPlace(taken.Folder, taken.Index, taken.ID, null, free, 0);
                },
                Remove = (game, holder, item, insertedAt) =>
                {
                    ListPlace had = RemoveFromFolders(game.RootViewFolder, (View)item, false);
                    bool free = insertedAt == null || insertedAt.IDFree;
                    if (free)
                    {
                        game.ViewDeleted(had.ID);
                    }
                    return new ListPlace(had.Folder, had.Index, had.ID, null, free, 0);
                },
                InsertRefusal = (game, holder, item, place) => FolderGone<View, ViewFolder>(game.RootViewFolder, place) ??
                    (game.FindViewByID(place.ID) != null ? "the view number " + place.ID + " was taken" : null),
            },
            new Collection
            {
                Name = "Dialogs",
                Items = game => ((Game)game).Dialogs,
                ID = (game, item) => ((Dialog)item).ID,
                Key = item => ((Dialog)item).ScriptName,
                Label = item => ((Dialog)item).ScriptName,
                Children = new[] { DialogOptions },
                Folders = game => FolderPaths(game.RootDialogFolder, reference => new object[] { reference.Dialog }),
                // As the editor's New dialog: the next ID, the first free dDialog<n>, the default script, which the next save
                // writes with the dialog's xml document
                New = (game, holder, type) =>
                {
                    var dialog = new Dialog();
                    dialog.ID = game.RootDialogFolder.GetAllItemsCount();
                    dialog.ScriptName = ScriptNames.GetFirstAvailableScriptName(game, "dDialog");
                    dialog.Script.Modified = true;
                    return dialog;
                },
                FolderEnd = (game, folder, id) => FolderEnd<DialogRef, DialogFolder>(game.RootDialogFolder, "Dialogs", folder, id),
                Insert = (game, holder, item, place) => InsertDialog(game, (Dialog)item, place),
                Remove = (game, holder, item, insertedAt) => RemoveDialog(game, (Dialog)item),
                InsertRefusal = (game, holder, item, place) => FolderGone<DialogRef, DialogFolder>(game.RootDialogFolder, place),
            },
            new Collection
            {
                Name = "Cursors",
                Items = game => ((Game)game).Cursors,
                ID = (game, item) => ((MouseCursor)item).ID,
                ScriptName = item => ((MouseCursor)item).ScriptID,
                Label = item => ((MouseCursor)item).Name,
                New = (game, holder, type) => AsNewCursor(game, new MouseCursor()),
                Insert = (game, holder, item, place) => InsertCursor(game, (MouseCursor)item, place),
                Remove = (game, holder, item, insertedAt) => RemoveCursor(game, (MouseCursor)item, insertedAt),
            },
            new Collection
            {
                Name = "Fonts",
                Items = game => ((Game)game).Fonts,
                ID = (game, item) => ((Font)item).ID,
                ScriptName = item => ((Font)item).ScriptID,
                Label = item => ((Font)item).Name,
            },
            new Collection
            {
                Name = "AudioClips",
                Items = game => ((Game)game).AudioClips,
                ID = (game, item) => ((AudioClip)item).ID,
                Key = item => ((AudioClip)item).ScriptName,
                Label = item => ((AudioClip)item).ScriptName,
                Folders = game => FolderPaths(game.RootAudioClipFolder),
                // A clip without a source (an import makes one with its source: ProjectAudio.NewClipsForFiles); a create in
                // a folder gives it the folder's defaults
                New = (game, holder, type) => new AudioClip(game.RootAudioClipFolder.GetAllItemsCount(),
                    ScriptNames.GetFirstAvailableScriptName(game, "aClip"), game.Settings.AudioIndexer + 1),
                InFolder = (item, folder) => ProjectAudio.TakeFolderDefaults((AudioClip)item, (AudioClipFolder)folder),
                FolderEnd = (game, folder, id) => FolderEnd<AudioClip, AudioClipFolder>(game.RootAudioClipFolder, "AudioClips", folder, id),
                Insert = (game, holder, item, place) => InsertAudioClip(game, (AudioClip)item, place),
                Remove = (game, holder, item, insertedAt) => RemoveAudioClip(game, (AudioClip)item, insertedAt),
                InsertRefusal = (game, holder, item, place) => FolderGone<AudioClip, AudioClipFolder>(game.RootAudioClipFolder, place),
            },
            new Collection
            {
                Name = "AudioClipTypes",
                Items = game => ((Game)game).AudioClipTypes,
                ID = (game, item) => ((AudioClipType)item).TypeID,
                ScriptName = item => ((AudioClipType)item).ScriptID,
                Label = item => ((AudioClipType)item).Name,
                New = (game, holder, type) => new AudioClipType(((Game)holder).AudioClipTypes.Count + 1, "New audio type", 0, 0, false,
                    CrossfadeSpeed.No),
                Insert = (game, holder, item, place) => InsertAudioType(game, (AudioClipType)item, place),
                Remove = (game, holder, item, insertedAt) => RemoveAudioType(game, (AudioClipType)item, insertedAt),
            },
            new Collection
            {
                Name = "Sprites",
                Items = game => ((Game)game).RootSpriteFolder.GetAllSpritesFromAllSubFolders(),
                ID = (game, item) => ((Sprite)item).Number,
                Key = item => ((Sprite)item).ScriptName,
                Label = item => ((Sprite)item).ScriptName,
                Folders = game => FolderPaths<ISpriteFolder>(game.RootSpriteFolder, folder => folder.SubFolders, folder => folder.Name,
                    folder => folder.Sprites),
            },
            new Collection
            {
                Name = "Palette",
                Items = game => ((Game)game).Palette,
                ID = (game, item) => ((PaletteEntry)item).Index,
            },
            new Collection
            {
                Name = "TextParser",
                Items = game => ((Game)game).TextParser.Words,
                ID = (game, item) => ((Game)game).TextParser.Words.IndexOf((TextParserWord)item),
                Label = item => ((TextParserWord)item).Word,
                // A new word is in the lowest free word group, of the normal type, with no text
                New = (game, holder, type) => new TextParserWord(game.TextParser.GetAvailableWordGroupID(), string.Empty, TextParserWordType.Normal),
                Insert = (game, holder, item, place) => InsertWord(game, (TextParserWord)item, place),
                Remove = (game, holder, item, insertedAt) => RemoveWord(game, (TextParserWord)item),
            },
            // The global variables in their order (an ID is a place in it), by name. A new one is as the editor's dialog
            // shows a new variable: the first free name of variable1, variable2..., of the first type, int
            new Collection
            {
                Name = "GlobalVariables",
                Items = game => ((Game)game).GlobalVariables.ToList(),
                ID = (game, item) => ((Game)game).GlobalVariables.IndexOf((GlobalVariable)item),
                Key = item => ((GlobalVariable)item).Name,
                KeyProperty = nameof(GlobalVariable.Name),
                Label = item => ((GlobalVariable)item).Name,
                New = (game, holder, type) => new GlobalVariable
                {
                    Name = ScriptNames.GetFirstAvailableScriptName(game, "variable"),
                    Type = GlobalVariableTypes.Names[0],
                },
                Insert = (game, holder, item, place) => InsertAtIndex(game.GlobalVariables.ToList(), (GlobalVariable)item, place,
                    game.GlobalVariables.Insert),
                Remove = (game, holder, item, insertedAt) => RemoveAtIndex(game.GlobalVariables.ToList(), (GlobalVariable)item,
                    game.GlobalVariables.Remove),
            },
            // The custom property schema's items in their order (an ID is a place in it), by name, which is compared without
            // case. A new one is as the editor's dialog shows a new item, a Boolean, with the first free name of Property1,
            // Property2... Its delete leaves the values that objects have of it, as the editor's schema dialog does (a save
            // drops those of characters and inventory items, and of a room that it writes: SyncWithSchema), so that its undo
            // finds them
            new Collection
            {
                Name = "PropertySchema",
                Items = game => ((Game)game).PropertySchema.PropertyDefinitions,
                ID = (game, item) => ((Game)game).PropertySchema.PropertyDefinitions.IndexOf((CustomPropertySchemaItem)item),
                Key = item => ((CustomPropertySchemaItem)item).Name,
                KeyComparison = StringComparison.OrdinalIgnoreCase,
                KeyProperty = nameof(CustomPropertySchemaItem.Name),
                Label = item => ((CustomPropertySchemaItem)item).Name,
                New = (game, holder, type) => new CustomPropertySchemaItem
                {
                    Name = FirstFreeSchemaName(game, "Property"),
                    Type = CustomPropertyType.Boolean,
                },
                Insert = (game, holder, item, place) => InsertAtIndex(game.PropertySchema.PropertyDefinitions, (CustomPropertySchemaItem)item,
                    place, game.PropertySchema.PropertyDefinitions.Insert),
                Remove = (game, holder, item, insertedAt) => RemoveAtIndex(game.PropertySchema.PropertyDefinitions,
                    (CustomPropertySchemaItem)item, i => game.PropertySchema.PropertyDefinitions.Remove(i)),
            },
            // The translations in their order (an ID is a place in it), by name, compared without case as their files'
            // names are. A new one as the editor's New translation, of the game's text language: the next save writes its
            // empty <name>.po unless one is there. A delete owes its .po removed; the compiled .tra stays
            new Collection
            {
                Name = "Translations",
                Items = game => ((Game)game).Translations,
                ID = (game, item) => ((Game)game).Translations.IndexOf((Translation)item),
                Key = item => ((Translation)item).Name,
                KeyComparison = StringComparison.OrdinalIgnoreCase,
                KeyProperty = nameof(Translation.Name),
                Label = item => ((Translation)item).Name,
                New = (game, holder, type) => new Translation(FirstFreeTranslationName(game), game.Settings.GameTextLanguage) { Modified = true },
                Insert = (game, holder, item, place) =>
                {
                    ListPlace taken = InsertAtIndex(game.Translations, (Translation)item, place, game.Translations.Insert);
                    ProjectFileChanges.Restore(game, ((Translation)item).FileName);
                    return taken;
                },
                Remove = (game, holder, item, insertedAt) =>
                {
                    ProjectFileChanges.Remove(game, ((Translation)item).FileName);
                    return RemoveAtIndex(game.Translations, (Translation)item, t => game.Translations.Remove(t));
                },
            },
            // The game's list of rooms (Game.agf), which reads no file; an element is the whole room, held in
            // memory (ProjectRooms.Open). A new room is blank and the first free number from 1 (RoomList); a delete takes
            // the held room with it and owes its files, and gives the characters that start in it no room
            new Collection
            {
                Name = "Rooms",
                Items = game => ((Game)game).Rooms,
                ID = (game, item) => ((IRoom)item).Number,
                Label = item => ((IRoom)item).Description,
                Children = new[] { RoomObjects, RoomHotspots, RoomRegions, RoomWalkableAreas, RoomWalkBehinds },
                Folders = game => FolderPaths(game.RootRoomFolder),
                Open = (game, item) => ProjectRooms.Open(game, ((IRoom)item).Number),
                Held = (game, item) =>
                {
                    Room held;
                    return game.HeldRooms.TryGetValue(((IRoom)item).Number, out held) ? held : null;
                },
                TypeName = item => typeof(Room).Name,
                New = (game, holder, type) => RoomList.NewRoom(game, RoomList.FirstFreeNumber(game)),
                FolderEnd = (game, folder, id) => FolderEnd<IRoom, UnloadedRoomFolder>(game.RootRoomFolder, "Rooms", folder, id),
                Insert = (game, holder, item, place) => RoomList.Insert(game, (Room)item, place),
                Remove = (game, holder, item, insertedAt) => RoomList.Remove(game, (Room)item),
                InsertRefusal = (game, holder, item, place) => FolderGone<IRoom, UnloadedRoomFolder>(game.RootRoomFolder, place) ??
                    (game.FindRoomByID(((IRoom)item).Number) != null ? "the room number " + ((IRoom)item).Number + " was taken" : null),
            },
            // The scripts and headers one by one, by their files' names
            new Collection
            {
                Name = "Scripts",
                Items = game => ((Game)game).RootScriptFolder.AllScriptsFlat,
                Key = item => ((Script)item).FileName,
                KeyComparison = StringComparison.OrdinalIgnoreCase,
                Label = item => ((Script)item).FileName,
                Folders = game => FolderPaths(game.RootScriptFolder, scripts => new object[] { scripts.Header, scripts.Script }),
            },
            // The script modules, each a header and a script, by their name without the extension, compared without case,
            // in their folders (Folders/ScriptModules). A new one as the editor's New script, at the top of its folder; the
            // global script is not deleted
            new Collection
            {
                Name = "ScriptModules",
                Items = game => ((Game)game).RootScriptFolder.AllItemsFlat,
                Key = item => ((ScriptAndHeader)item).Name,
                KeyComparison = StringComparison.OrdinalIgnoreCase,
                KeyProperty = nameof(ScriptAndHeader.Name),
                Label = item => ((ScriptAndHeader)item).Name,
                Folders = game => FolderPaths(game.RootScriptFolder),
                New = (game, holder, type) => NewScriptModule(game),
                FolderEnd = (game, folder, id) =>
                {
                    ListPlace end = FolderEnd<ScriptAndHeader, ScriptFolder>(game.RootScriptFolder, "ScriptModules", folder, id);
                    return new ListPlace(end.Folder, 0, id);
                },
                Insert = (game, holder, item, place) => InsertScriptModule(game, (ScriptAndHeader)item, place),
                Remove = (game, holder, item, insertedAt) => RemoveScriptModule(game, (ScriptAndHeader)item),
                InsertRefusal = (game, holder, item, place) => FolderGone<ScriptAndHeader, ScriptFolder>(game.RootScriptFolder, place),
            },
        };

        // Where a path ends: an object (Object), or a list (List, with the object that holds it); for an
        // element's custom properties, the element (Owner)
        private sealed class Location
        {
            public string Path = string.Empty;
            public object Object;
            public Row Row;
            public Collection List;
            public object Holder;
            public object Owner;
            // For a folder's path: the tree of the folder's list (Object is the folder; null for Folders alone)
            public IFolderTree Tree;
        }

        private static AGSEditorException NotFound(string where, string segment, string path)
        {
            return new AGSEditorException(where + " has no " + segment + " (path " + path + ").");
        }

        private static string Canonical(Collection list, object holder, object item)
        {
            string key = list.Key(item);
            if (!string.IsNullOrEmpty(key))
            {
                return key;
            }
            int? id = list.ID(holder, item);
            return id.HasValue ? id.Value.ToString(CultureInfo.InvariantCulture) : string.Empty;
        }

        private static object FindElement(Collection list, object holder, string segment)
        {
            List<object> items = list.Items(holder).ToList();
            object byKey = items.FirstOrDefault(item =>
            {
                string key = list.Key(item);
                return !string.IsNullOrEmpty(key) && string.Equals(key, segment, list.KeyComparison);
            });
            if (byKey != null)
            {
                return byKey;
            }
            // The name the scripts know it by, exactly, when one element only has it
            List<object> byScriptName = items.Where(item => list.ScriptName(item) == segment).Take(2).ToList();
            if (byScriptName.Count == 1)
            {
                return byScriptName[0];
            }
            int id;
            if (int.TryParse(segment, NumberStyles.None, CultureInfo.InvariantCulture, out id))
            {
                return items.FirstOrDefault(item => list.ID(holder, item) == id);
            }
            return null;
        }

        // Follows the path from the roots; the location's path is the canonical one
        private static Location Locate(Game game, string path)
        {
            string trimmed = (path ?? string.Empty).Trim('/');
            var location = new Location();
            if (trimmed.Length == 0)
            {
                return location;
            }

            string[] segments = trimmed.Split('/');
            if (segments[0] == FOLDERS)
            {
                return LocateFolder(game, segments, trimmed);
            }
            Row root = Roots.FirstOrDefault(r => r.Name == segments[0]);
            if (root == null)
            {
                throw NotFound("The project", segments[0], trimmed);
            }
            location.Path = root.Name;
            location.Row = root;
            if (root is Singleton)
            {
                location.Object = ((Singleton)root).Get(game);
                if (segments.Length > 1)
                {
                    throw NotFound(location.Path, segments[1], trimmed);
                }
                return location;
            }

            location.List = (Collection)root;
            location.Holder = game;
            for (int i = 1; i < segments.Length; ++i)
            {
                if (location.List != null)
                {
                    object element = FindElement(location.List, location.Holder, segments[i]);
                    if (element == null)
                    {
                        throw NotFound(location.Path, segments[i], trimmed);
                    }
                    location.Path += "/" + Canonical(location.List, location.Holder, element);
                    location.Row = location.List;
                    location.Object = location.List.Open(game, element);
                    location.List = null;
                }
                else
                {
                    Collection list = location.Row is Collection ? ((Collection)location.Row).Children.FirstOrDefault(c => c.Name == segments[i]) : null;
                    CustomProperties properties = location.Row is Collection && segments[i] == CustomPropertiesRow.Name ?
                        CustomPropertiesOf(location.Object) : null;
                    if (properties != null)
                    {
                        location.Path += "/" + CustomPropertiesRow.Name;
                        location.Row = CustomPropertiesRow;
                        location.Owner = location.Object;
                        location.Object = properties;
                        continue;
                    }
                    if (list == null)
                    {
                        throw NotFound(location.Path, segments[i], trimmed);
                    }
                    location.Path += "/" + list.Name;
                    location.Holder = location.Object;
                    location.Row = list;
                    location.List = list;
                    location.Object = null;
                }
            }
            return location;
        }

        // A folder's path: Folders, the list, the names of its folders from the root down (the first of a name)
        private static Location LocateFolder(Game game, string[] segments, string trimmed)
        {
            var location = new Location { Path = FOLDERS, Row = FoldersRow };
            if (segments.Length == 1)
            {
                return location;
            }
            location.Tree = FolderTrees.Of(segments[1]);
            if (location.Tree == null)
            {
                throw new AGSEditorException(FOLDERS + " has no " + segments[1] + " (path " + trimmed + "): the lists kept in folders are " +
                    string.Join(", ", FolderTrees.All.Select(t => t.List)) + ".");
            }
            location.Path += "/" + location.Tree.List;
            location.Object = location.Tree.Root(game);
            for (int i = 2; i < segments.Length; ++i)
            {
                object folder = location.Tree.SubFolders(location.Object).FirstOrDefault(f => ((IProjectFolder)f).Name == segments[i]);
                if (folder == null)
                {
                    throw NotFound(location.Path, segments[i], trimmed);
                }
                location.Path += "/" + segments[i];
                location.Object = folder;
            }
            return location;
        }

        /// <summary>
        /// The object of the path. Throws an AGSEditorException that names the segment that was not
        /// found, or when the path is a list or empty.
        /// </summary>
        public static object Resolve(Game game, string path)
        {
            Location location = Locate(game, path);
            if (location.Object == null)
            {
                throw new AGSEditorException(location.Row == null ?
                    "The empty path is the list of the roots, not an object." :
                    location.Path + " is a list, not an object; its elements are.");
            }
            return location.Object;
        }

        /// <summary>
        /// Whether the game still holds the object that the path named when it was resolved: the object is
        /// looked for by reference in the lists that the path goes through, whatever its names and IDs are now,
        /// so an element renamed or renumbered since is held and one deleted is not. No room's file is read: a
        /// room and its contents are held while the room is in memory.
        /// </summary>
        public static bool Holds(Game game, string path, object target)
        {
            string[] segments = (path ?? string.Empty).Trim('/').Split('/');
            if (segments[0] == FOLDERS)
            {
                // A folder of the list, whatever its name and its place in the tree are now
                IFolderTree tree = segments.Length > 1 ? FolderTrees.Of(segments[1]) : null;
                return tree != null && FolderTrees.FoldersWithPaths(tree, game).Any(f => ReferenceEquals(f.Key, target));
            }
            Row root = Roots.FirstOrDefault(r => r.Name == segments[0]);
            Singleton singleton = root as Singleton;
            if (singleton != null)
            {
                return ReferenceEquals(singleton.Get(game), target);
            }
            return root != null && HoldsBelow(game, (Collection)root, game, segments, 1, target);
        }

        // The segment at the index named an element of the list; the next one, a list of that element or its
        // custom properties
        private static bool HoldsBelow(Game game, Collection list, object holder, string[] segments, int index, object target)
        {
            if (index >= segments.Length)
            {
                return false;
            }
            bool last = index == segments.Length - 1;
            Collection child = last ? null : list.Children.FirstOrDefault(c => c.Name == segments[index + 1]);
            foreach (object element in list.Items(holder).Select(item => list.Held(game, item)).Where(element => element != null))
            {
                if (last ? ReferenceEquals(element, target) :
                    child != null ? HoldsBelow(game, child, element, segments, index + 2, target) :
                    ReferenceEquals(CustomPropertiesOf(element), target))
                {
                    return true;
                }
            }
            return false;
        }

        /// <summary>
        /// The canonical path of the object, which Resolve takes back to it, or null when no path leads to it.
        /// The object is looked for by reference, as Holds looks: no room's file is read, so a room and its
        /// contents have a path while the room is held in memory. An element's custom properties are the
        /// element's path with /Properties added.
        /// </summary>
        public static string PathOf(Game game, object target)
        {
            if (target == null)
            {
                return null;
            }
            foreach (Row root in Roots)
            {
                Singleton singleton = root as Singleton;
                if (singleton != null)
                {
                    if (ReferenceEquals(singleton.Get(game), target))
                    {
                        return root.Name;
                    }
                    continue;
                }
                string below = PathBelow(game, (Collection)root, game, target);
                if (below != null)
                {
                    return root.Name + "/" + below;
                }
            }
            return FolderPathOf(game, target);
        }

        // The path of a folder, or null: also for a folder that a sibling of its name before it hides
        private static string FolderPathOf(Game game, object target)
        {
            foreach (IFolderTree tree in FolderTrees.All.Where(t => t.IsFolder(target)))
            {
                foreach (KeyValuePair<object, string> folder in FolderTrees.FoldersWithPaths(tree, game).Where(f => ReferenceEquals(f.Key, target)))
                {
                    string path = FOLDERS + "/" + tree.List + (folder.Value.Length > 0 ? "/" + folder.Value : string.Empty);
                    return ReferenceEquals(Locate(game, path).Object, target) ? path : null;
                }
            }
            return null;
        }

        // The path of the target below the list, from the element that holds it; null when no element does. A path is
        // made on the way back from the target only: the elements passed by make no text
        private static string PathBelow(Game game, Collection list, object holder, object target)
        {
            bool properties = target is CustomProperties;
            foreach (object item in list.Items(holder))
            {
                object element = list.Held(game, item);
                if (element == null)
                {
                    continue;
                }
                if (ReferenceEquals(element, target))
                {
                    return Canonical(list, holder, item);
                }
                if (properties && ReferenceEquals(CustomPropertiesOf(element), target))
                {
                    return Canonical(list, holder, item) + "/" + CustomPropertiesRow.Name;
                }
                foreach (Collection child in list.Children)
                {
                    string below = PathBelow(game, child, element, target);
                    if (below != null)
                    {
                        return Canonical(list, holder, item) + "/" + child.Name + "/" + below;
                    }
                }
            }
            return null;
        }

        /// <summary>
        /// The object whose custom properties the path's object is (a path that ends in /Properties), or null
        /// for any other path. Throws as Resolve does.
        /// </summary>
        public static object PropertiesOwner(Game game, string path)
        {
            return Locate(game, path).Owner;
        }

        /// <summary>
        /// The children of the path, at most limit of them from offset: the roots for the empty path,
        /// the elements of a list (with their folders for a list kept in folders), the lists of an
        /// element and then its custom properties when it has them; an object without lists has none.
        /// Folders: the root folder of each list kept in folders; a folder: its subfolders (its elements
        /// are its list's, with their folders).
        /// </summary>
        public static EntityChildren Children(Game game, string path, int offset, int limit)
        {
            if (offset < 0)
            {
                throw new ArgumentOutOfRangeException("offset");
            }
            if (limit < 0)
            {
                throw new ArgumentOutOfRangeException("limit");
            }

            Location location = Locate(game, path);
            var all = new List<EntityEntry>();
            if (location.Row == null)
            {
                foreach (Row root in Roots)
                {
                    Singleton singleton = root as Singleton;
                    all.Add(new EntityEntry(root.Name, singleton != null ? singleton.Get(game).GetType().Name : COLLECTION_TYPE_NAME,
                        null, null, null));
                }
                all.Add(new EntityEntry(FOLDERS, COLLECTION_TYPE_NAME, null, null, null));
            }
            else if (location.Row == FoldersRow && location.Tree == null)
            {
                // The root folder of each list
                foreach (IFolderTree tree in FolderTrees.All)
                {
                    object root = tree.Root(game);
                    all.Add(new EntityEntry(FOLDERS + "/" + tree.List, root.GetType().Name, null, ((IProjectFolder)root).Name, null));
                }
            }
            else if (location.Row == FoldersRow)
            {
                // The subfolders, each in the folder whose path list gives (empty for the root)
                string below = location.Path.Substring((FOLDERS + "/" + location.Tree.List).Length).TrimStart('/');
                foreach (object folder in location.Tree.SubFolders(location.Object))
                {
                    string name = ((IProjectFolder)folder).Name;
                    all.Add(new EntityEntry(location.Path + "/" + name, folder.GetType().Name, null, name, below));
                }
            }
            else if (location.List != null)
            {
                Collection list = location.List;
                Dictionary<object, string> folders = list.Folders != null ? list.Folders(game) : null;
                // In ID order where the elements have IDs, whatever their folders (a stable sort)
                foreach (object item in list.Items(location.Holder).OrderBy(item => list.ID(location.Holder, item) ?? int.MaxValue))
                {
                    all.Add(EntryOf(list, location.Holder, location.Path, folders, item));
                }
            }
            else if (location.Row is Collection)
            {
                foreach (Collection list in ((Collection)location.Row).Children)
                {
                    all.Add(new EntityEntry(location.Path + "/" + list.Name, COLLECTION_TYPE_NAME, null, null, null));
                }
                if (CustomPropertiesOf(location.Object) != null)
                {
                    all.Add(new EntityEntry(location.Path + "/" + CustomPropertiesRow.Name, typeof(CustomProperties).Name, null, null, null));
                }
            }

            List<EntityEntry> entries = all.Skip(offset).Take(limit).ToList();
            return new EntityChildren(entries.AsReadOnly(), offset, all.Count);
        }

        // An element of the list at the list's path, with its folder where folders has it
        private static EntityEntry EntryOf(Collection list, object holder, string listPath, Dictionary<object, string> folders, object item)
        {
            string folder = null;
            if (folders != null)
            {
                folders.TryGetValue(item, out folder);
            }
            return new EntityEntry(listPath + "/" + Canonical(list, holder, item), list.TypeName(item), list.ID(holder, item), list.Label(item), folder);
        }

        // --- the lists that create and delete change ---

        // The lists of the row and of its children whose elements the rows change, as ChangeableLists names them
        private static IEnumerable<KeyValuePair<string, Collection>> ChangeableBelow(string prefix, Collection list)
        {
            string path = prefix + list.Name;
            IEnumerable<KeyValuePair<string, Collection>> own = list.New != null ?
                new[] { new KeyValuePair<string, Collection>(path, list) } : new KeyValuePair<string, Collection>[0];
            return own.Concat(list.Children.SelectMany(child => ChangeableBelow(path + "/*/", child)));
        }

        private static readonly KeyValuePair<string, Collection>[] Changeable =
            Roots.OfType<Collection>().SelectMany(root => ChangeableBelow(string.Empty, root)).ToArray();

        /// <summary>
        /// The lists whose elements New makes and Insert and Remove change, as patterns of their paths (an element of a
        /// list in between as *): Characters, GUIs/*/Controls, Rooms/*/Objects.
        /// </summary>
        public static IReadOnlyList<string> ChangeableLists
        {
            get { return Changeable.Select(c => c.Key).ToList().AsReadOnly(); }
        }

        private static AGSEditorException NotChangeable(string what)
        {
            return new AGSEditorException(what + ": create and delete take the elements of " + string.Join(", ", ChangeableLists) +
                " (* is an element of the list before it).");
        }

        // The list at the path, which the rows change
        private static Location LocateChangeable(Game game, string listPath)
        {
            Location location = Locate(game, listPath);
            if (location.List == null || location.List.New == null)
            {
                throw NotChangeable(location.List == null ? location.Path + " is not a list" : location.Path + " is a list that create does not take");
            }
            return location;
        }

        // The row of the list that the path names by the names of its lists (the segments of elements are not read)
        private static Collection ChangeableRow(string listPath)
        {
            string[] segments = listPath.Split('/');
            var pattern = string.Join("/", segments.Select((segment, i) => i % 2 == 1 ? "*" : segment));
            return Changeable.First(c => c.Key == pattern).Value;
        }

        /// <summary>
        /// The object that holds the list at the path (the game for a root list) and the list's canonical path, for a
        /// list that New, Insert and Remove change. Throws an AGSEditorException for a path that names nothing, or no
        /// such list (with ChangeableLists).
        /// </summary>
        public static object ChangeableList(Game game, string listPath, out string canonical)
        {
            Location location = LocateChangeable(game, listPath);
            canonical = location.Path;
            return location.Holder;
        }

        /// <summary>
        /// The element at the path, of a list that Remove changes, with its list's canonical path and the object that
        /// holds the list. Throws as ChangeableList does, and for a path that is no element.
        /// </summary>
        public static object ChangeableElement(Game game, string path, out string listPath, out object holder)
        {
            Location location = Locate(game, path);
            Collection list = location.Row as Collection;
            if (location.List != null || location.Object == null || list == null || list.Remove == null)
            {
                throw NotChangeable(location.Path.Length == 0 ? "The empty path is no element" : location.List != null ?
                    location.Path + " is a list, not an element" : location.Path + " is not an element of a list that delete takes");
            }
            listPath = location.Path.Substring(0, location.Path.LastIndexOf('/'));
            holder = location.Holder;
            return location.Object;
        }

        /// <summary>
        /// A new element of the list at the path, as the editor's New command makes it (its defaults, the next ID, the
        /// first free script name), which is not in the list yet: put it there with Insert. type is a type name as list
        /// gives it, for a list of several types (GUIs: NormalGUI, TextWindowGUI; a GUI's Controls: GUIButton, GUILabel,
        /// GUITextBox, GUIListBox, GUISlider, GUIInventory), null for the others. Throws an AGSEditorException for a type
        /// missing, unknown or not taken, and for a list that is full (a room's objects) or takes none (a text window
        /// GUI's controls, its edges).
        /// </summary>
        public static object New(Game game, string listPath, string type)
        {
            Location location = LocateChangeable(game, listPath);
            Collection list = location.List;
            if (list.Types == null && type != null)
            {
                throw new AGSEditorException(location.Path + " has elements of one type: leave the type out.");
            }
            if (list.Types != null && !list.Types.Contains(type))
            {
                throw new AGSEditorException((type == null ? location.Path + " needs a type" : "The type " + type + " is not one of " + location.Path) +
                    ": " + string.Join(", ", list.Types) + ".");
            }
            return list.New(game, location.Holder, type);
        }

        /// <summary>
        /// The place after the last element of the folder (for a list kept in folders: its path as list gives it, null
        /// or empty for the root) or of the list, with the element's ID, where Insert puts an element that New made.
        /// Throws an AGSEditorException for a folder that does not exist (with the folders there are) and for a folder
        /// given for a list without folders.
        /// </summary>
        public static ListPlace PlaceAtEnd(Game game, string listPath, object item, string folder)
        {
            Location location = LocateChangeable(game, listPath);
            Collection list = location.List;
            int id = list.ID(location.Holder, item) ?? 0;
            if (list.FolderEnd != null)
            {
                return list.FolderEnd(game, folder ?? string.Empty, id);
            }
            if (!string.IsNullOrEmpty(folder))
            {
                throw new AGSEditorException(location.Path + " is not kept in folders: leave the folder out.");
            }
            return new ListPlace(null, list.Items(location.Holder).Count(), id);
        }

        /// <summary>
        /// Puts the element into the list at the place: into its folder at its index, with its ID, the IDs at and above
        /// it moved up (a view keeps its ID, taken from the game's free IDs; a GUI's control also takes its z-order, the
        /// others' at and above it moved up). An index or ID past the list's end is its end. Returns the place it took,
        /// with whether the ID was free before. What refuses a put-back is InsertRefusal's, which this does not check.
        /// </summary>
        public static ListPlace Insert(Game game, string listPath, object item, ListPlace place)
        {
            Location location = LocateChangeable(game, listPath);
            return location.List.Insert(game, location.Holder, item, place);
        }

        /// <summary>
        /// Takes the element out of the list: the IDs above it move down (a view's ID is left free for a new view; a
        /// GUI's control is first brought to the front: GUI.DeleteControl). Returns the place it had, the count of the
        /// elements that got a new ID with it. insertedAt is the place that Insert returned when this takes that insert
        /// back (the undo of a create): a view's ID is then left as free as it was before; null for a delete. Throws an
        /// AGSEditorException, and changes nothing, for a refused delete (RemoveRefusal) and for the edges of a text
        /// window GUI.
        /// </summary>
        public static ListPlace Remove(Game game, string listPath, object item, ListPlace insertedAt = null)
        {
            Location location = LocateChangeable(game, listPath);
            return Remove(game, location.List, location.Holder, item, insertedAt);
        }

        private static ListPlace Remove(Game game, Collection list, object holder, object item, ListPlace insertedAt)
        {
            string refusal = RemoveRefusal(game, item, insertedAt);
            if (refusal != null)
            {
                throw new AGSEditorException(refusal);
            }
            return list.Remove(game, holder, item, insertedAt);
        }

        // Insert, Remove and InsertRefusal of the list that the path names by the names of its lists (its elements'
        // segments are not read), in the object that holds it: for a command, whose list's holder may have been renamed
        internal static ListPlace Insert(Game game, string listPath, object holder, object item, ListPlace place)
        {
            return ChangeableRow(listPath).Insert(game, holder, item, place);
        }

        internal static ListPlace Remove(Game game, string listPath, object holder, object item, ListPlace insertedAt)
        {
            return Remove(game, ChangeableRow(listPath), holder, item, insertedAt);
        }

        /// <summary>
        /// Why the element is not put back at the place (an undo of its delete, a redo of its create), or null: its script
        /// name is used by another (EditRules.CheckName), its folder is no longer in the project, a view's ID is taken, the
        /// list is full.
        /// </summary>
        internal static string InsertRefusal(Game game, string listPath, object holder, object item, ListPlace place)
        {
            Collection list = ChangeableRow(listPath);
            string name = list.Key(item);
            if (!string.IsNullOrEmpty(name) && EditRules.CheckName(game, item, list.KeyProperty, name) != null)
            {
                return (list.KeyProperty == "ScriptName" ? "the script name " : "the name ") + name + " was given to another item";
            }
            return list.InsertRefusal(game, holder, item, place);
        }

        /// <summary>
        /// Why the editor does not delete the element, or null: the game's player character; a view that a character or
        /// a cursor uses (ViewUsageReport); a built-in cursor; the only audio type, and one that audio clips have; the last
        /// word of a word group that the parser needs; a dialog's option but the last.
        /// </summary>
        public static string RemoveRefusal(Game game, object item)
        {
            return RemoveRefusal(game, item, null);
        }

        /// <summary>
        /// The same for the undo of the element's create (insertedAt, the place its insert took: see Remove), which takes
        /// back a cursor that the create made among the built-in ones, as the game had none of that number before.
        /// </summary>
        internal static string RemoveRefusal(Game game, object item, ListPlace insertedAt)
        {
            Character character = item as Character;
            if (character != null && character == game.PlayerCharacter)
            {
                return character.ScriptName + " is the player character, with whom the game starts: make another character the " +
                    "player first (Make this the player character, in a character's pane in the editor).";
            }
            View view = item as View;
            if (view != null)
            {
                return ViewUsageReport(game, view.ID);
            }
            MouseCursor cursor = item as MouseCursor;
            if (cursor != null && cursor.ID < BUILT_IN_CURSORS && insertedAt == null)
            {
                return "Cursor " + cursor.ID + " (" + cursor.Name + ") is one of the " + BUILT_IN_CURSORS + " built-in cursors (0 to " +
                    (BUILT_IN_CURSORS - 1) + "), which are the engine's cursor modes: it cannot be deleted. Change its properties " +
                    "instead, or delete a cursor of your own (" + BUILT_IN_CURSORS + " and up).";
            }
            AudioClipType audioType = item as AudioClipType;
            if (audioType != null && game.AudioClipTypes.Count <= 1)
            {
                return "The audio type " + audioType.Name + " is the game's only one, and a game needs one: make another audio type " +
                    "first.";
            }
            if (audioType != null)
            {
                int clips = game.RootAudioClipFolder.GetAllAudioClipsFromAllSubFolders().Count(clip => clip.Type == audioType.TypeID);
                return clips > 0 ? "The audio type " + audioType.Name + " is the type of " + clips + " audio clip" + (clips == 1 ? "" : "s") +
                    ": give " + (clips == 1 ? "it" : "them") + " another type first (an audio clip's Type)." : null;
            }
            TextParserWord word = item as TextParserWord;
            KeyValuePair<int, string> group = word != null ? SpecialWordGroups.FirstOrDefault(g => g.Key == word.WordGroup) :
                default(KeyValuePair<int, string>);
            if (group.Value != null && game.TextParser.CountWordsInWordGroup(word.WordGroup) <= 1)
            {
                return "The word \"" + word.Word + "\" is the last of the word group " + word.WordGroup + ", " + group.Value + ", which " +
                    "the text parser needs a word of: change its text instead, or add a synonym first.";
            }
            ScriptAndHeader module = item as ScriptAndHeader;
            if (module != null && string.Equals(module.Script.FileName, Script.GLOBAL_SCRIPT_FILE_NAME, StringComparison.OrdinalIgnoreCase))
            {
                return "The global script (" + Script.GLOBAL_SCRIPT_FILE_NAME + " and its header) is the game's own: it cannot be deleted. " +
                    "Delete a script module of your own.";
            }
            DialogOption option = item as DialogOption;
            Dialog dialog = option != null ? DialogOf(game, option) : null;
            if (dialog != null && dialog.Options.LastOrDefault() != option)
            {
                return "Option " + option.ID + " of " + dialog.ScriptName + " is not its last: only a dialog's last option is deleted, " +
                    "since the dialog's script names the options by their numbers (@1, @2...). Delete the last one, or change this " +
                    "one's text and Show instead.";
            }
            return null;
        }

        /// <summary>
        /// The uses of the view by the game's characters and cursors, as the editor shows them when it refuses to delete
        /// the view; null when there are none.
        /// </summary>
        public static string ViewUsageReport(Game game, int viewNumber)
        {
            StringBuilder usageReport = new StringBuilder(5000);

            foreach (Character character in game.RootCharacterFolder.AllItemsFlat)
            {
                string charText = "character " + character.ID + " (" + character.DisplayName + ")";

                if (character.BlinkingView == viewNumber)
                {
                    usageReport.AppendLine("Blinking view for " + charText);
                }
                if (character.NormalView == viewNumber)
                {
                    usageReport.AppendLine("Normal view for " + charText);
                }
                if (character.IdleView == viewNumber)
                {
                    usageReport.AppendLine("Idle view for " + charText);
                }
                if (character.ThinkingView == viewNumber)
                {
                    usageReport.AppendLine("Thinking view for " + charText);
                }
                if (character.SpeechView == viewNumber)
                {
                    usageReport.AppendLine("Speech view for " + charText);
                }
            }

            foreach (MouseCursor item in game.Cursors)
            {
                if (item.View == viewNumber)
                {
                    usageReport.AppendLine("Mouse cursor " + item.ID + " (" + item.Name + ")");
                }
            }

            if (usageReport.Length > 0)
            {
                string resultText = "View " + viewNumber + " is used in the following places. It may also be used in animations controlled by script commands; we cannot detect those uses automatically.";
                resultText += Environment.NewLine + Environment.NewLine + usageReport.ToString();
                return resultText;
            }
            return null;
        }

        /// <summary>
        /// The folder of the path (Folders/&lt;list&gt;/...), with its list's tree and its canonical path. Throws an
        /// AGSEditorException for a path that names nothing or no folder.
        /// </summary>
        internal static object FolderAt(Game game, string folderPath, out IFolderTree tree, out string canonical)
        {
            string trimmed = (folderPath ?? string.Empty).Trim('/');
            Location location = trimmed.Split('/')[0] == FOLDERS ? Locate(game, trimmed) : null;
            if (location == null || location.Tree == null)
            {
                throw new AGSEditorException((trimmed.Length == 0 ? "The empty path" : trimmed) + " is no folder: a folder's path is " + FOLDERS +
                    "/<list>, then the names of its folders (Folders/Characters/Town), for the lists " +
                    string.Join(", ", FolderTrees.All.Select(t => t.List)) + ".");
            }
            tree = location.Tree;
            canonical = location.Path;
            return location.Object;
        }

        /// <summary>
        /// What a move moves: the folder of a folder's path, or the folder's item of an element of a list kept in folders
        /// (the element itself, a dialog's reference, a script's pair of files, a room of the game's list, whose file is
        /// not read), with its list's tree and the canonical path. Throws an AGSEditorException for a path that names
        /// nothing, or neither.
        /// </summary>
        internal static object MovedAt(Game game, string path, out IFolderTree tree, out string canonical)
        {
            string[] segments = (path ?? string.Empty).Trim('/').Split('/');
            if (segments[0] == FOLDERS)
            {
                return FolderAt(game, path, out tree, out canonical);
            }
            tree = FolderTrees.Of(segments[0]);
            Collection list = tree != null ? (Collection)Roots.First(r => r.Name == segments[0]) : null;
            if (list == null || segments.Length != 2)
            {
                throw new AGSEditorException((path ?? string.Empty).Trim('/') + ": a move takes a folder (" + FOLDERS + "/<list>/...) or an " +
                    "element of a list kept in folders: " + string.Join(", ", FolderTrees.All.Select(t => t.List)) + ".");
            }
            object element = FindElement(list, game, segments[1]);
            if (element == null)
            {
                throw NotFound(list.Name, segments[1], string.Join("/", segments));
            }
            canonical = list.Name + "/" + Canonical(list, game, element);
            return tree.ItemOf(game, element);
        }

        /// <summary>
        /// The canonical path of an element of the root list, made without a walk of the list (a room's file is not
        /// read): the list's name and the element's key, or its ID.
        /// </summary>
        internal static string ElementPath(Game game, string listName, object item)
        {
            return listName + "/" + Canonical((Collection)Roots.First(r => r.Name == listName), game, item);
        }

        // What a new element of the list takes of the folder of the place (Collection.InFolder)
        internal static void TakeFolderDefaults(Game game, string listPath, object item, ListPlace place)
        {
            if (place.Folder != null)
            {
                ChangeableRow(listPath).InFolder(item, place.Folder);
            }
        }

        /// <summary>
        /// Whether the list has Remove (the editor's delete of its elements through the rows).
        /// </summary>
        internal static bool ListTakesDelete(string listName)
        {
            Collection list = Roots.OfType<Collection>().FirstOrDefault(r => r.Name == listName);
            return list != null && list.Remove != null;
        }

        /// <summary>
        /// The element of the list as Children gives it: its canonical path, type, ID, name and folder.
        /// </summary>
        public static EntityEntry Entry(Game game, string listPath, object item)
        {
            Location location = Locate(game, listPath);
            Collection list = location.List;
            if (list == null)
            {
                throw new AGSEditorException(location.Path + " is not a list.");
            }
            return EntryOf(list, location.Holder, location.Path, list.Folders != null ? list.Folders(game) : null, item);
        }

        /// <summary>
        /// The sprite of a new frame at the index of the loop, as the view editor gives it: the sprite after the previous
        /// frame's in that sprite's folder, 0 (none) for the first frame or where there is no such sprite.
        /// </summary>
        public static int NewFrameImage(Game game, ViewLoop loop, int index)
        {
            if (index <= 0 || index > loop.Frames.Count)
            {
                return 0;
            }
            int previous = loop.Frames[index - 1].Image;
            SpriteFolder parent = previous > 0 ? game.RootSpriteFolder.FindFolderThatContainsSprite(previous) : null;
            if (parent == null)
            {
                return 0;
            }
            for (int i = 0; i < parent.Sprites.Count - 1; i++)
            {
                if (parent.Sprites[i].Number == previous)
                {
                    return parent.Sprites[i + 1].Number;
                }
            }
            return 0;
        }

        /// <summary>
        /// The documents that a change of the properties of the object must name: a dialog's own files
        /// hold its properties, Game.agf its ID and script name too (DialogRef); a script is its file;
        /// a room's data.xml holds the room and its contents, Game.agf its description too and its Debug
        /// only alone (UnloadedRoom); a cursor's event, which the interaction schema makes, is written into
        /// Game.agf and the rooms' files (each room held in memory), and so is a cursor made or deleted (no
        /// property names), which may move the other cursors' events; a dialog's option is in its dialog's
        /// files; a custom property's name is in Game.agf and in the values of the rooms that have a data file
        /// or are held; every other object is in Game.agf.
        /// </summary>
        public static IReadOnlyList<ProjectDocument> DocumentsOf(Game game, object target, IEnumerable<string> propertyNames)
        {
            DialogOption option = target as DialogOption;
            Dialog owner = option != null ? DialogOf(game, option) : null;
            if (owner != null)
            {
                return new[] { ProjectDocument.Dialog(owner.ID) };
            }
            Dialog dialog = target as Dialog;
            if (dialog != null && !propertyNames.Any())
            {
                // Made or deleted: Game.agf, the dialog's files and those of the dialogs whose IDs moved with it
                return new[] { ProjectDocument.Game }.Concat(Enumerable.Range(dialog.ID, Math.Max(1, game.Dialogs.Count - dialog.ID))
                    .Select(ProjectDocument.Dialog)).ToList();
            }
            if (dialog != null)
            {
                bool inGameFile = propertyNames.Any(name => name == "ID" || name == "ScriptName");
                return inGameFile ?
                    new[] { ProjectDocument.Game, ProjectDocument.Dialog(dialog.ID) } :
                    new[] { ProjectDocument.Dialog(dialog.ID) };
            }
            Script script = target as Script;
            if (script != null)
            {
                return new[] { ProjectDocument.Script(script.FileName) };
            }
            Room room = ProjectRooms.RoomOf(target);
            if (room != null && target == room && !propertyNames.Any())
            {
                // Made or deleted: Game.agf lists it, and its files are made or removed
                return new[] { ProjectDocument.Game, ProjectDocument.Room(room.Number) };
            }
            if (room != null)
            {
                var documents = new List<ProjectDocument>();
                if (target == room && propertyNames.Any(name => name == UnloadedRoom.PROPERTY_NAME_DESCRIPTION || name == UnloadedRoom.PROPERTY_NAME_DEBUG_ONLY))
                {
                    documents.Add(ProjectDocument.Game);
                }
                if (target != room || propertyNames.Any(name => name != UnloadedRoom.PROPERTY_NAME_DEBUG_ONLY))
                {
                    documents.Add(ProjectDocument.Room(room.Number));
                }
                return documents;
            }
            if (target is CustomPropertySchemaItem && propertyNames.Contains(nameof(CustomPropertySchemaItem.Name)))
            {
                // A rename renames the values of the objects, in each room too (ProjectCustomProperties.RenameValues)
                return new[] { ProjectDocument.Game }.Concat(ProjectCustomProperties.RoomsWithValues(game).Select(ProjectDocument.Room)).ToList();
            }
            if (target is MouseCursor && (!propertyNames.Any() || propertyNames.Any(EditRules.IsInteractionSchemaProperty)))
            {
                // The cursors' events are written into the rooms' files too: each room held in memory
                return new[] { ProjectDocument.Game }.Concat(game.HeldRooms.Keys.OrderBy(n => n).Select(ProjectDocument.Room)).ToList();
            }
            return new[] { ProjectDocument.Game };
        }
    }
}
