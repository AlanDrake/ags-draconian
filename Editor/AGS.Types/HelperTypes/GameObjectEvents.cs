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
    /// GameObjectEvents gathers a map of events from the game class,
    /// using reflection for event properties and accessing Interactions
    /// instance if an object type provides one.
    ///
    /// TODO: consider gather PropertyDescriptorCollection here as well,
    /// then this class may have all the event-gathering code and used
    /// in PropertyTabEvents too.
    ///
    /// TODO: consider redesigning this into a non-static class that
    /// parses and records properties of a Type, and then can read
    /// script function values from an Object of that Type. This may
    /// make things more optimal and faster.
    /// </summary>
    public static class GameObjectEvents
    {
        public static Dictionary<string, GameObjectEvent> GetEvents(object obj)
        {
            return GetEvents(obj.GetType());
        }

        public static Dictionary<string, GameObjectEvent> GetEvents(Type objType)
        {
            Dictionary<string, GameObjectEvent> events = new Dictionary<string, GameObjectEvent>();
            PropertyDescriptorCollection eventProps =
                TypeDescriptor.GetProperties(objType, new Attribute[] { new AGSEventPropertyAttribute() });
            ScriptFunctionAttribute scriptFunctionAttr = new ScriptFunctionAttribute();
            foreach (PropertyDescriptor p in eventProps)
            {
                string suffix = string.Empty;
                var scriptFunctionAttrib = p.Attributes[typeof(ScriptFunctionAttribute)];
                if (scriptFunctionAttrib != null)
                {
                    suffix = (scriptFunctionAttrib as ScriptFunctionAttribute).Suffix;
                }
                events.Add(p.Name, new GameObjectEvent(p.Name, suffix));
            }
            GetInteractionProperties(objType, events);
            return events;
        }

        public static Dictionary<string, string> GetScriptFunctions(object obj)
        {
            Dictionary<string, string> scriptFunctions = new Dictionary<string, string>();
            PropertyDescriptorCollection eventProps =
                TypeDescriptor.GetProperties(obj.GetType(), new Attribute[] { new AGSEventPropertyAttribute() });
            foreach (PropertyDescriptor p in eventProps)
            {
                scriptFunctions.Add(p.Name, (string)p.GetValue(obj));
            }
            GetInteractionFunctions(obj, scriptFunctions);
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
        /// The function of the object's event (a name of GetEvents): a fixed event's property, which may be
        /// null or empty, or a cursor event's entry in Interactions, null when there is none. Throws an
        /// ArgumentException for an event the object does not have.
        /// </summary>
        public static string GetFunction(object obj, string eventName)
        {
            PropertyDescriptor property = FindEventProperty(obj, eventName);
            if (property != null)
                return (string)property.GetValue(obj);
            Interactions interactions;
            InteractionEvent evt = FindCursorEvent(obj, eventName, out interactions);
            string function;
            return interactions.ScriptFunctionNames.TryGetValue(evt.UID, out function) ? function : null;
        }

        /// <summary>
        /// Writes the function of the object's event: a fixed event's property as given, null too; a cursor
        /// event's entry in Interactions, which null or the empty text removes, as a project that is
        /// loaded has no empty entry. Throws an ArgumentException for an event the object does not have.
        /// </summary>
        public static void SetFunction(object obj, string eventName, string function)
        {
            PropertyDescriptor property = FindEventProperty(obj, eventName);
            if (property != null)
            {
                property.SetValue(obj, function);
                return;
            }
            Interactions interactions;
            InteractionEvent evt = FindCursorEvent(obj, eventName, out interactions);
            if (string.IsNullOrEmpty(function))
                interactions.ScriptFunctionNames.Remove(evt.UID);
            else
                interactions.ScriptFunctionNames[evt.UID] = function;
        }

        private static AGSEditorException NoEvents(object obj)
        {
            return new AGSEditorException($"An object of the type {obj.GetType().Name} has no event handlers.");
        }

        private static PropertyDescriptor FindEventProperty(object obj, string eventName)
        {
            PropertyDescriptorCollection eventProps =
                TypeDescriptor.GetProperties(obj.GetType(), new Attribute[] { new AGSEventPropertyAttribute() });
            return eventProps.Find(eventName, false);
        }

        private static InteractionEvent FindCursorEvent(object obj, string eventName, out Interactions interactions)
        {
            interactions = GetInteractions(obj);
            InteractionEvent evt = interactions == null ? null :
                interactions.Schema.Events.FirstOrDefault(e => e.EventName == eventName);
            if (evt == null)
                throw new ArgumentException($"An object of the type {obj.GetType().Name} has no event {eventName}.", nameof(eventName));
            return evt;
        }

        // The object's Interactions; null when it has none, or an obsolete one, which is not shown
        private static Interactions GetInteractions(object obj)
        {
            PropertyInfo interactionsProperty = obj.GetType().GetProperty("Interactions");
            if (interactionsProperty == null || interactionsProperty.GetCustomAttribute(typeof(ObsoleteAttribute)) != null)
                return null;
            return (Interactions)interactionsProperty.GetValue(obj, null);
        }

        private static void GetInteractionProperties(Type objType, Dictionary<string, GameObjectEvent> events)
        {
            PropertyInfo interactionsProperty = objType.GetProperty("Interactions");
            if (interactionsProperty != null)
            {
                // "Interactions" property must NOT have a Obsolete attribute,
                // otherwise it's considered to be disabled.
                if (interactionsProperty.GetCustomAttribute(typeof(ObsoleteAttribute)) != null)
                    return;

                var schema = InteractionSchema.Instance;
                var interEvents = schema.Events;
                foreach (var evt in interEvents)
                {
                    events.Add(evt.EventName, new GameObjectEvent(evt.EventName, evt.FunctionSuffix));
                }
            }
        }

        private static void GetInteractionFunctions(object obj, Dictionary<string, string> scriptFunctions)
        {
            Interactions interactions = GetInteractions(obj);
            if (interactions != null)
            {
                foreach (var fn in interactions.ScriptFunctionNames)
                {
                    var evt = interactions.Schema.FindByUID(fn.Key);
                    if (evt != null)
                        scriptFunctions.Add(evt.EventName, fn.Value);
                }
            }
        }
    }
}
