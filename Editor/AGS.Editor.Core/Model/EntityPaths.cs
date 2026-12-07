using AGS.Types;
using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Globalization;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// The paths of the game's objects: a root, which is an object (Settings) or a list (Characters),
    /// then an element of a list by its script name or by its ID, then a list of that element and so on
    /// (GUIs/gMain/Controls/btnOk, Views/VWALK/Loops/0/Frames/2); an element's custom properties are its
    /// child object Properties (Characters/cEgo/Properties). The roots and lists are a table of the
    /// game's collections, not a reflection over Game: what has no row is not reachable. A list's
    /// elements come in the order of their IDs, across folders.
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
        // where it is in memory already, null where it is not (no room's file is read for it)
        private sealed class Collection : Row
        {
            public Func<Game, object, object> Held = (game, item) => item;
            public Func<object, IEnumerable<object>> Items;
            public Func<object, object, int?> ID = (holder, item) => null;
            public Func<object, string> Key = item => null;
            public Func<object, string> ScriptName = item => null;
            public StringComparison KeyComparison = StringComparison.Ordinal;
            public Func<object, string> Label = item => null;
            public Collection[] Children = new Collection[0];
            public Func<Game, Dictionary<object, string>> Folders;
            public Func<Game, object, object> Open = (game, item) => item;
            public Func<object, string> TypeName = item => item.GetType().Name;
        }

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
        };

        private static readonly Collection ViewLoops = new Collection
        {
            Name = "Loops",
            Items = view => ((View)view).Loops,
            ID = (view, loop) => ((ViewLoop)loop).ID,
            Children = new[] { ViewFrames },
        };

        private static readonly Collection GUIControls = new Collection
        {
            Name = "Controls",
            Items = gui => ((GUI)gui).Controls,
            ID = (gui, control) => ((GUIControl)control).ID,
            Key = control => ((GUIControl)control).ScriptName,
            Label = control => ((GUIControl)control).ScriptName,
        };

        // A room's contents: elements by script name, else by ID (an ID is the element's place in its list)
        private static readonly Collection RoomObjects = new Collection
        {
            Name = "Objects",
            Items = room => ((Room)room).Objects,
            ID = (room, item) => ((RoomObject)item).ID,
            Key = item => ((RoomObject)item).ScriptName,
            Label = item => ((RoomObject)item).ScriptName,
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
            },
            new Collection
            {
                Name = "InventoryItems",
                Items = game => ((Game)game).InventoryItems,
                ID = (game, item) => ((InventoryItem)item).ID,
                Key = item => ((InventoryItem)item).ScriptName,
                Label = item => ((InventoryItem)item).ScriptName,
                Folders = game => FolderPaths(game.RootInventoryItemFolder),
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
            },
            new Collection
            {
                Name = "Dialogs",
                Items = game => ((Game)game).Dialogs,
                ID = (game, item) => ((Dialog)item).ID,
                Key = item => ((Dialog)item).ScriptName,
                Label = item => ((Dialog)item).ScriptName,
                Folders = game => FolderPaths(game.RootDialogFolder, reference => new object[] { reference.Dialog }),
            },
            new Collection
            {
                Name = "Cursors",
                Items = game => ((Game)game).Cursors,
                ID = (game, item) => ((MouseCursor)item).ID,
                ScriptName = item => ((MouseCursor)item).ScriptID,
                Label = item => ((MouseCursor)item).Name,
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
            },
            new Collection
            {
                Name = "AudioClipTypes",
                Items = game => ((Game)game).AudioClipTypes,
                ID = (game, item) => ((AudioClipType)item).TypeID,
                ScriptName = item => ((AudioClipType)item).ScriptID,
                Label = item => ((AudioClipType)item).Name,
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
            },
            // The game's list of rooms (Game.agf), which reads no file; an element is the whole room, held in
            // memory (ProjectRooms.Open)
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
            },
            new Collection
            {
                Name = "Scripts",
                Items = game => ((Game)game).RootScriptFolder.AllScriptsFlat,
                Key = item => ((Script)item).FileName,
                KeyComparison = StringComparison.OrdinalIgnoreCase,
                Label = item => ((Script)item).FileName,
                Folders = game => FolderPaths(game.RootScriptFolder, scripts => new object[] { scripts.Header, scripts.Script }),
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
            }
            else if (location.List != null)
            {
                Collection list = location.List;
                Dictionary<object, string> folders = list.Folders != null ? list.Folders(game) : null;
                // In ID order where the elements have IDs, whatever their folders (a stable sort)
                foreach (object item in list.Items(location.Holder).OrderBy(item => list.ID(location.Holder, item) ?? int.MaxValue))
                {
                    string folder = null;
                    if (folders != null)
                    {
                        folders.TryGetValue(item, out folder);
                    }
                    all.Add(new EntityEntry(location.Path + "/" + Canonical(list, location.Holder, item), list.TypeName(item),
                        list.ID(location.Holder, item), list.Label(item), folder));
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

        /// <summary>
        /// The documents that a change of the properties of the object must name: a dialog's own files
        /// hold its properties, Game.agf its ID and script name too (DialogRef); a script is its file;
        /// a room's data.xml holds the room and its contents, Game.agf its description too and its Debug
        /// only alone (UnloadedRoom); a cursor's event, which the interaction schema makes, is written into
        /// Game.agf and the rooms' files (each room held in memory); every other object is in Game.agf.
        /// </summary>
        public static IReadOnlyList<ProjectDocument> DocumentsOf(Game game, object target, IEnumerable<string> propertyNames)
        {
            Dialog dialog = target as Dialog;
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
            if (target is MouseCursor && propertyNames.Any(EditRules.IsInteractionSchemaProperty))
            {
                // The cursors' events are written into the rooms' files too: each room held in memory
                return new[] { ProjectDocument.Game }.Concat(game.HeldRooms.Keys.OrderBy(n => n).Select(ProjectDocument.Room)).ToList();
            }
            return new[] { ProjectDocument.Game };
        }
    }
}
