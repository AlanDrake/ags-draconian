using AGS.Types;
using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// The paths of the game's objects: a root, which is an object (Settings) or a list (Characters),
    /// then an element of a list by its script name or by its ID, then a list of that element and so on
    /// (GUIs/gMain/Controls/btnOk, Views/VWALK/Loops/0/Frames/2). The roots and lists are a table of the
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

        // A list: its elements, read from the object that holds it (the game for a root), an element's
        // ID, its key (a script name or a file name; an element without one is named by its ID), the name
        // the scripts know it by where that differs from its key (ScriptName), its name for a list, and
        // the lists of an element
        private sealed class Collection : Row
        {
            public Func<object, IEnumerable<object>> Items;
            public Func<object, object, int?> ID = (holder, item) => null;
            public Func<object, string> Key = item => null;
            public Func<object, string> ScriptName = item => null;
            public StringComparison KeyComparison = StringComparison.Ordinal;
            public Func<object, string> Label = item => null;
            public Collection[] Children = new Collection[0];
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
            },
            new Collection
            {
                Name = "InventoryItems",
                Items = game => ((Game)game).InventoryItems,
                ID = (game, item) => ((InventoryItem)item).ID,
                Key = item => ((InventoryItem)item).ScriptName,
                Label = item => ((InventoryItem)item).ScriptName,
            },
            new Collection
            {
                Name = "GUIs",
                Items = game => ((Game)game).GUIs,
                ID = (game, item) => ((GUI)item).ID,
                Key = item => ((GUI)item).ScriptName,
                Label = item => ((GUI)item).ScriptName,
                Children = new[] { GUIControls },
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
            },
            new Collection
            {
                Name = "Dialogs",
                Items = game => ((Game)game).Dialogs,
                ID = (game, item) => ((Dialog)item).ID,
                Key = item => ((Dialog)item).ScriptName,
                Label = item => ((Dialog)item).ScriptName,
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
            new Collection
            {
                Name = "Rooms",
                Items = game => ((Game)game).Rooms,
                ID = (game, item) => ((IRoom)item).Number,
                Label = item => ((IRoom)item).Description,
            },
            new Collection
            {
                Name = "Scripts",
                Items = game => ((Game)game).RootScriptFolder.AllScriptsFlat,
                Key = item => ((Script)item).FileName,
                KeyComparison = StringComparison.OrdinalIgnoreCase,
                Label = item => ((Script)item).FileName,
            },
        };

        // Where a path ends: an object (Object), or a list (List, with the object that holds it)
        private sealed class Location
        {
            public string Path = string.Empty;
            public object Object;
            public Row Row;
            public Collection List;
            public object Holder;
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
                    location.Object = element;
                    location.List = null;
                }
                else
                {
                    Collection list = ((Collection)location.Row).Children.FirstOrDefault(c => c.Name == segments[i]);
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
        /// The children of the path, at most limit of them from offset: the roots for the empty path,
        /// the elements of a list, the lists of an element; an object without lists has none.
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
                        null, null));
                }
            }
            else if (location.List != null)
            {
                Collection list = location.List;
                // In ID order where the elements have IDs, whatever their folders (a stable sort)
                foreach (object item in list.Items(location.Holder).OrderBy(item => list.ID(location.Holder, item) ?? int.MaxValue))
                {
                    all.Add(new EntityEntry(location.Path + "/" + Canonical(list, location.Holder, item), item.GetType().Name,
                        list.ID(location.Holder, item), list.Label(item)));
                }
            }
            else if (location.Row is Collection)
            {
                foreach (Collection list in ((Collection)location.Row).Children)
                {
                    all.Add(new EntityEntry(location.Path + "/" + list.Name, COLLECTION_TYPE_NAME, null, null));
                }
            }

            List<EntityEntry> entries = all.Skip(offset).Take(limit).ToList();
            return new EntityChildren(entries.AsReadOnly(), offset, all.Count);
        }

        /// <summary>
        /// The documents that a change of the properties of the object must name: a dialog's own files
        /// hold its properties, Game.agf its ID and script name too (DialogRef); a script is its file;
        /// a room has its files and its number and description in Game.agf; every other object is in
        /// Game.agf.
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
            IRoom room = target as IRoom;
            if (room != null)
            {
                return new[] { ProjectDocument.Game, ProjectDocument.Room(room.Number) };
            }
            return new[] { ProjectDocument.Game };
        }
    }
}
