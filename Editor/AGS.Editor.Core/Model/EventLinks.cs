using AGS.Types;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// The links that a build makes: an event of an object that is empty gets the function of its default
    /// name (GameObjectEvents.DefaultHandlerName) when the object's script has that function. A name set
    /// by hand stays, and so does an empty event whose default name is already the handler of another
    /// event of the same object (one function for several events is the user's decision).
    /// </summary>
    public static class EventLinks
    {
        /// <summary>
        /// The game's objects that have events: the characters, the inventory items, the normal GUIs and
        /// their buttons, list boxes, sliders and text boxes.
        /// </summary>
        public static IEnumerable<object> GameObjects(Game game)
        {
            foreach (Character character in game.Characters)
            {
                yield return character;
            }
            foreach (InventoryItem item in game.InventoryItems)
            {
                yield return item;
            }
            foreach (NormalGUI gui in game.GUIs.OfType<NormalGUI>())
            {
                yield return gui;
                foreach (GUIControl control in gui.Controls)
                {
                    if (control is GUIButton || control is GUIListBox || control is GUISlider || control is GUITextBox)
                    {
                        yield return control;
                    }
                }
            }
        }

        /// <summary>
        /// The room and its objects, hotspots and regions.
        /// </summary>
        public static IEnumerable<object> RoomObjects(Room room)
        {
            yield return room;
            foreach (RoomObject obj in room.Objects)
            {
                yield return obj;
            }
            foreach (RoomHotspot hotspot in room.Hotspots)
            {
                yield return hotspot;
            }
            foreach (RoomRegion region in room.Regions)
            {
                yield return region;
            }
        }

        /// <summary>
        /// The autocomplete data of a script file (GameObjectEvents.HandlerScriptFile): the room's script
        /// when the room is given, else a module script of the game when the game is given; null for
        /// another file.
        /// </summary>
        public static Func<string, ScriptAutoCompleteData> ScriptData(Game game, Room room)
        {
            return fileName =>
            {
                if (room != null && room.Script != null && fileName == room.ScriptFileName)
                {
                    return room.Script.AutoCompleteData;
                }
                Script script = game != null && fileName.EndsWith(".asc") ? game.ScriptsAndHeaders.GetScriptByFilename(fileName) : null;
                return script != null ? script.AutoCompleteData : null;
            };
        }

        /// <summary>
        /// The script that holds the object's event handlers (GameObjectEvents.HandlerScriptFile): a module's
        /// script of the game; for a room and its contents the room's script as the editor holds it (the
        /// room's, or the game's room's once its script was loaded), else the file read for this question
        /// alone, which nothing keeps. Null when there is no such script or file.
        /// </summary>
        public static Script HandlerScript(Game game, object target)
        {
            string fileName = GameObjectEvents.HandlerScriptFile(target);
            Room room = ProjectRooms.RoomOf(target);
            if (room == null)
            {
                return game.ScriptsAndHeaders.GetScriptByFilename(fileName);
            }
            UnloadedRoom listed = game.FindRoomByID(room.Number);
            Script held = room.Script ?? (listed != null ? listed.Script : null);
            if (held != null)
            {
                return held;
            }
            var read = new Script(fileName, string.Empty, false);
            return File.Exists(fileName) && read.TryLoadFromDisk() ? read : null;
        }

        /// <summary>
        /// The links to make for the objects, in their order and their events' order. A script whose data
        /// is not made (ScriptAutoCompleteData.Populated) has no functions. Writes nothing.
        /// </summary>
        public static List<EventLink> Find(IEnumerable<object> objects, Func<string, ScriptAutoCompleteData> scriptData)
        {
            var links = new List<EventLink>();
            foreach (object obj in objects)
            {
                string prefix = GameObjectEvents.HandlerPrefix(obj);
                if (prefix == null)
                {
                    continue;
                }
                ScriptAutoCompleteData script = scriptData(GameObjectEvents.HandlerScriptFile(obj));
                if (script == null || !script.Populated)
                {
                    continue;
                }

                Dictionary<string, GameObjectEvent> events = GameObjectEvents.GetEvents(obj);
                Dictionary<string, string> functions = events.Keys.ToDictionary(name => name, name => GameObjectEvents.GetFunction(obj, name));
                // The handlers of the object's events, those linked here included
                var handlers = new HashSet<string>(functions.Values.Where(f => !string.IsNullOrEmpty(f)));
                foreach (GameObjectEvent evt in events.Values)
                {
                    string function = GameObjectEvents.DefaultHandlerName(prefix, evt.Suffix);
                    if (!string.IsNullOrEmpty(functions[evt.Name]) || function == null || handlers.Contains(function) ||
                        script.FindFunction(function) == null)
                    {
                        continue;
                    }
                    links.Add(new EventLink(obj, GameObjectEvents.EventRow(obj, evt.Name), function, functions[evt.Name]));
                    handlers.Add(function);
                }
            }
            return links;
        }

        /// <summary>
        /// The object as the build's event handler messages name it: "Character (3) cEgo",
        /// "GUI (2) gMenu: Button (0) btnOk", "Room 5", "Room 5: Hotspot (1) hDoor".
        /// </summary>
        public static string Label(object target)
        {
            if (target is Character)
            {
                return Named("Character", ((Character)target).ID, ((Character)target).ScriptName);
            }
            if (target is InventoryItem)
            {
                return Named("Inventory item", ((InventoryItem)target).ID, ((InventoryItem)target).ScriptName);
            }
            if (target is GUI)
            {
                return Named("GUI", ((GUI)target).ID, ((GUI)target).Name);
            }
            if (target is GUIControl)
            {
                GUIControl control = (GUIControl)target;
                string label = Named(control.ControlType, control.ID, control.ScriptName);
                return control.Parent != null ? Label(control.Parent) + ": " + label : label;
            }
            Room room = ProjectRooms.RoomOf(target);
            if (target is Room)
            {
                return "Room " + room.Number;
            }
            if (target is RoomObject)
            {
                return "Room " + room.Number + ": " + Named("Object", ((RoomObject)target).ID, ((RoomObject)target).ScriptName);
            }
            if (target is RoomHotspot)
            {
                return "Room " + room.Number + ": " + Named("Hotspot", ((RoomHotspot)target).ID, ((RoomHotspot)target).ScriptName);
            }
            if (target is RoomRegion)
            {
                return "Room " + room.Number + ": " + Named("Region", ((RoomRegion)target).ID, ((RoomRegion)target).ScriptName);
            }
            return target.GetType().Name;
        }

        private static string Named(string kind, int id, string name)
        {
            return string.IsNullOrEmpty(name) ? $"{kind} ({id})" : $"{kind} ({id}) {name}";
        }
    }
}
