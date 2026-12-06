using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Linq;
using System.Reflection;

namespace AGS.Types
{
    public class GameObjectEvent
    {
        public string _name;
        public string _suffix;

        public GameObjectEvent(string name, string suffix)
        {
            _name = name;
            _suffix = suffix;
        }

        public string Name { get { return _name; } }
        public string Suffix { get { return _suffix; } }
    }

    /// <summary>
    /// GameObjectEvents gathers the events of an object: the rows of the Events tab of its property grid
    /// (EventsTabProperties), which the tab (PropertyTabEvents), the build's links and scan and the MCP
    /// server's property access all read; the default name of an event's handler and its script file;
    /// one event's function by the event's name.
    /// </summary>
    public static class GameObjectEvents
    {
        /// <summary>
        /// The rows of the Events tab of the object's property grid, in the tab's order: the object's
        /// properties marked AGSEventsTabProperty (its fixed events, and the ScriptModule row of a
        /// character, an inventory item or a GUI), then one InteractionEventPropertyDescriptor for each
        /// cursor event of the interaction schema when the object has Interactions that are not obsolete.
        /// Empty for an object without events.
        /// </summary>
        public static PropertyDescriptorCollection EventsTabProperties(object obj)
        {
            var rows = new List<PropertyDescriptor>();
            // A type's own GetProperties may give its properties whatever the filter (CustomProperties)
            foreach (PropertyDescriptor p in TypeDescriptor.GetProperties(obj, new Attribute[] { new AGSEventsTabPropertyAttribute() }))
            {
                if (p.Attributes.OfType<AGSEventsTabPropertyAttribute>().Any())
                    rows.Add(p);
            }

            // "Interactions" must not have the Obsolete attribute, which disables the cursor events
            PropertyInfo interactionsProperty = obj.GetType().GetProperty("Interactions");
            if (interactionsProperty != null && interactionsProperty.GetCustomAttribute(typeof(ObsoleteAttribute)) == null)
            {
                Interactions interactions = (Interactions)interactionsProperty.GetValue(obj, null);
                var categoryAttr = (CategoryAttribute)interactionsProperty.GetCustomAttribute(typeof(CategoryAttribute));
                var scriptFunctionAttr = (ScriptFunctionAttribute)interactionsProperty.GetCustomAttribute(typeof(ScriptFunctionAttribute));
                string category = categoryAttr != null ? categoryAttr.Category : string.Empty;
                string functionParameters = scriptFunctionAttr != null ? scriptFunctionAttr.Parameters : string.Empty;
                foreach (InteractionEvent evt in interactions.Schema.Events)
                {
                    rows.Add(new InteractionEventPropertyDescriptor(obj, evt.UID,
                        evt.EventName, evt.DisplayName, category, evt.FunctionSuffix, functionParameters));
                }
            }
            return new PropertyDescriptorCollection(rows.ToArray());
        }

        /// <summary>
        /// A row of the Events tab (EventsTabProperties) that is an event: a fixed event (AGSEventProperty)
        /// or a cursor event; the ScriptModule row is not.
        /// </summary>
        public static bool IsEvent(PropertyDescriptor row)
        {
            return row is InteractionEventPropertyDescriptor || row.Attributes.OfType<AGSEventPropertyAttribute>().Any();
        }

        /// <summary>
        /// A property that the Events tab shows (EventsTabProperties): a fixed or cursor event, or the
        /// ScriptModule row; the main tab of the grid does not show it.
        /// </summary>
        public static bool IsEventsTabRow(PropertyDescriptor property)
        {
            return property is InteractionEventPropertyDescriptor || property.Attributes.OfType<AGSEventsTabPropertyAttribute>().Any();
        }

        /// <summary>
        /// The object's events (the events of EventsTabProperties) by name, in the tab's order, with the
        /// suffix of each event's handler names (ScriptFunctionAttribute).
        /// </summary>
        public static Dictionary<string, GameObjectEvent> GetEvents(object obj)
        {
            Dictionary<string, GameObjectEvent> events = new Dictionary<string, GameObjectEvent>();
            foreach (PropertyDescriptor p in EventsTabProperties(obj).Cast<PropertyDescriptor>().Where(IsEvent))
            {
                var scriptFunctionAttrib = p.Attributes.OfType<ScriptFunctionAttribute>().FirstOrDefault();
                events.Add(p.Name, new GameObjectEvent(p.Name, scriptFunctionAttrib != null ? scriptFunctionAttrib.Suffix : string.Empty));
            }
            return events;
        }

        /// <summary>
        /// The functions of the object's events by the events' names: every fixed event's property, null
        /// too, and each cursor event that has an entry in Interactions.
        /// </summary>
        public static Dictionary<string, string> GetScriptFunctions(object obj)
        {
            Dictionary<string, string> scriptFunctions = new Dictionary<string, string>();
            foreach (PropertyDescriptor p in EventsTabProperties(obj).Cast<PropertyDescriptor>().Where(IsEvent))
            {
                string function = (string)p.GetValue(obj);
                if (function != null || !(p is InteractionEventPropertyDescriptor))
                    scriptFunctions.Add(p.Name, function);
            }
            return scriptFunctions;
        }

        /// <summary>
        /// The prefix of the default names of the object's event handlers ("cEgo" in "cEgo_Look"): the
        /// script name of a character, inventory item, GUI, control, room object or hotspot, "room" for a
        /// room, and for a region its script name or else "region" and its number. Null when the object
        /// has no name: it has no default names. Throws an AGSEditorException for an object without events.
        /// </summary>
        public static string HandlerPrefix(object obj)
        {
            string name;
            if (obj is GUI)
                name = ((GUI)obj).Name;
            else if (obj is GUIControl)
                name = ((GUIControl)obj).ScriptName;
            else if (obj is InventoryItem)
                name = ((InventoryItem)obj).ScriptName;
            else if (obj is Character)
                name = ((Character)obj).ScriptName;
            else if (obj is Room)
                name = "room";
            else if (obj is RoomHotspot)
                name = ((RoomHotspot)obj).ScriptName;
            else if (obj is RoomObject)
                name = ((RoomObject)obj).ScriptName;
            else if (obj is RoomRegion)
                name = string.IsNullOrEmpty(((RoomRegion)obj).ScriptName) ? "region" + ((RoomRegion)obj).ID : ((RoomRegion)obj).ScriptName;
            else
                throw NoEvents(obj);
            return string.IsNullOrEmpty(name) ? null : name;
        }

        /// <summary>
        /// The script file of the object's event handlers, with ".asc" appended when its module is named
        /// without it: the module of a character, inventory item or GUI, a control's GUI's (the global
        /// script for a control on no GUI), the room's script for a room and its objects, hotspots and
        /// regions. Throws an AGSEditorException for an object without events.
        /// </summary>
        public static string HandlerScriptFile(object obj)
        {
            string module;
            if (obj is GUI)
                module = ((GUI)obj).ScriptModule;
            else if (obj is GUIControl)
                module = ((GUIControl)obj).Parent != null ? ((GUIControl)obj).Parent.ScriptModule : Script.GLOBAL_SCRIPT_FILE_NAME;
            else if (obj is InventoryItem)
                module = ((InventoryItem)obj).ScriptModule;
            else if (obj is Character)
                module = ((Character)obj).ScriptModule;
            else if (obj is Room)
                module = ((Room)obj).ScriptFileName;
            else if (obj is RoomHotspot)
                module = ((RoomHotspot)obj).Room.ScriptFileName;
            else if (obj is RoomObject)
                module = ((RoomObject)obj).Room.ScriptFileName;
            else if (obj is RoomRegion)
                module = ((RoomRegion)obj).Room.ScriptFileName;
            else
                throw NoEvents(obj);
            module = module ?? string.Empty;
            return module.EndsWith(".asc") ? module : module + ".asc";
        }

        /// <summary>
        /// The default name of an event handler: the prefix (HandlerPrefix) and the event's suffix; null
        /// when either is missing.
        /// </summary>
        public static string DefaultHandlerName(string prefix, string suffix)
        {
            if (string.IsNullOrEmpty(prefix) || string.IsNullOrEmpty(suffix))
                return null;
            return prefix + "_" + suffix;
        }

        /// <summary>
        /// The function of the object's event (a name of GetEvents) through its row of the Events tab: a
        /// fixed event's property, which may be null or empty, or a cursor event's entry in Interactions,
        /// null when there is none. Throws an ArgumentException for an event the object does not have.
        /// </summary>
        public static string GetFunction(object obj, string eventName)
        {
            return (string)EventRow(obj, eventName).GetValue(obj);
        }

        /// <summary>
        /// Writes the function of the object's event through its row of the Events tab, as the grid does:
        /// a fixed event's property as given, null too; a cursor event's entry in Interactions, which null
        /// or the empty text removes (InteractionEventPropertyDescriptor.SetValue). Throws an
        /// ArgumentException for an event the object does not have.
        /// </summary>
        public static void SetFunction(object obj, string eventName, string function)
        {
            EventRow(obj, eventName).SetValue(obj, function);
        }

        private static AGSEditorException NoEvents(object obj)
        {
            return new AGSEditorException($"An object of the type {obj.GetType().Name} has no event handlers.");
        }

        /// <summary>
        /// The row of the Events tab (EventsTabProperties) of the object's event by the event's name (a name of
        /// GetEvents), the first of that name. Throws an ArgumentException for an event the object does not have.
        /// </summary>
        public static PropertyDescriptor EventRow(object obj, string eventName)
        {
            PropertyDescriptor row = EventsTabProperties(obj).Cast<PropertyDescriptor>().FirstOrDefault(p => IsEvent(p) && p.Name == eventName);
            if (row == null)
                throw new ArgumentException($"An object of the type {obj.GetType().Name} has no event {eventName}.", nameof(eventName));
            return row;
        }
    }
}
