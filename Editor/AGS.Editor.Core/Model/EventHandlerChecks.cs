using AGS.Types;
using AGS.Types.AutoComplete;
using System.Collections.Generic;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// The reports of a build, and of a room's save, on the event handlers: a function linked to an event that the
    /// script lacks, and a function of an event's default name that no event runs (GameObjectEvents). The script's
    /// functions are those its autocomplete data knows (made current by the caller).
    /// </summary>
    public static class EventHandlerChecks
    {
        /// <summary>
        /// The game's objects with events, in the order the WinForms editor's components reported them: the GUIs with
        /// their controls, the inventory items, the characters.
        /// </summary>
        public static void ForGame(Game game, CompileMessages errors)
        {
            foreach (GUI gui in game.GUIs)
            {
                NormalGUI ngui = gui as NormalGUI;
                if (ngui == null)
                    continue;

                // TODO: the following code would be simpler if there was an indexed Events table in each GUI and control class;
                // see also: how Interactions class is done for Characters etc.
                ScanAndReportMissingEventHandlers(game, ngui, "GUI", "GUI", ngui.Name, ngui.ID, -1, null, null, errors);

                var buttons = ngui.Controls.Where(c => c is GUIButton).Select(c => c as GUIButton);
                var listboxes = ngui.Controls.Where(c => c is GUIListBox).Select(c => c as GUIListBox);
                var sliders = ngui.Controls.Where(c => c is GUISlider).Select(c => c as GUISlider);
                var textboxes = ngui.Controls.Where(c => c is GUITextBox).Select(c => c as GUITextBox);
                string objectContext = $"GUI ({ngui.ID}) {ngui.Name}";

                foreach (var button in buttons)
                {
                    ScanAndReportMissingEventHandlers(game, button, button.ControlType, button.ControlType, button.ScriptName, button.ID, -1, objectContext, null, errors);
                }

                foreach (var listbox in listboxes)
                {
                    ScanAndReportMissingEventHandlers(game, listbox, listbox.ControlType, listbox.ControlType, listbox.ScriptName, listbox.ID, -1, objectContext, null, errors);
                }

                foreach (var slider in sliders)
                {
                    ScanAndReportMissingEventHandlers(game, slider, slider.ControlType, slider.ControlType, slider.ScriptName, slider.ID, -1, objectContext, null, errors);
                }

                foreach (var textbox in textboxes)
                {
                    ScanAndReportMissingEventHandlers(game, textbox, textbox.ControlType, textbox.ControlType, textbox.ScriptName, textbox.ID, -1, objectContext, null, errors);
                }
            }

            foreach (InventoryItem inv in game.InventoryItems)
            {
                ScanAndReportMissingEventHandlers(game, inv, "Inventory", "InventoryItem",
                    inv.ScriptName, inv.ID, -1, null, null, errors);
            }

            foreach (Character c in game.Characters)
            {
                ScanAndReportMissingEventHandlers(game, c, "Character", "Character", c.ScriptName, c.ID, -1, null, null, errors);
            }
        }

        /// <summary>
        /// The room, its objects, hotspots and regions, over the room's script (Room.Script). Object&lt;ID&gt;,
        /// Hotspot&lt;ID&gt; and Region&lt;ID&gt; name an object in the messages only: the default names of the
        /// handlers are GameObjectEvents'.
        /// </summary>
        public static void ForRoom(Room room, CompileMessages errors)
        {
            ScanAndReportMissingEventHandlers(null, room, "Room", "Room", null, -1, room.Number, null,
                room.Script.AutoCompleteData, errors);

            foreach (var obj in room.Objects)
            {
                ScanAndReportMissingEventHandlers(null, obj, "Object", "Object",
                    string.IsNullOrEmpty(obj.ScriptName) ? $"Object{obj.ID}" : obj.ScriptName, obj.ID, room.Number, null, room.Script.AutoCompleteData, errors);
            }

            foreach (var hot in room.Hotspots)
            {
                ScanAndReportMissingEventHandlers(null, hot, "Hotspot", "Hotspot",
                    string.IsNullOrEmpty(hot.ScriptName) ? $"Hotspot{hot.ID}" : hot.ScriptName, hot.ID, room.Number, null, room.Script.AutoCompleteData, errors);

            }

            foreach (var reg in room.Regions)
            {
                ScanAndReportMissingEventHandlers(null, reg, "Region", "Region",
                    $"Region{reg.ID}", reg.ID, room.Number, null, room.Script.AutoCompleteData, errors);
            }
        }

        /// <summary>
        /// FunctionLocation tells the location of a script function in script.
        /// </summary>
        private struct FunctionLocation
        {
            public string Name;
            public string ScriptName;
            public int LineNumber;
            private static FunctionLocation _empty = new FunctionLocation();

            public static FunctionLocation Empty { get { return _empty; } }

            public FunctionLocation(string name, string scriptName, int lineNumber)
            {
                Name = name;
                ScriptName = scriptName;
                LineNumber = lineNumber;
            }
        }

        /// <summary>
        /// Scans corresponding script module looking for the event functions.
        /// Creates a dictionary of FunctionLocations with event names as keys: the function linked to
        /// an event, or the default name of an empty one (GameObjectEvents.DefaultHandlerName) when
        /// functionPrefix is not null.
        /// Returns null on any error.
        /// </summary>
        private static Dictionary<string, FunctionLocation> FindEventHandlersForObject(Game game, string functionPrefix,
            Dictionary<string, GameObjectEvent> events, Dictionary<string, string> eventHandlers,
            string scriptModule, ScriptAutoCompleteData autoCompleteData = null)
        {
            if (string.IsNullOrEmpty(scriptModule))
                return null;

            // We generate default function names for those interactions that *DO NOT* have a function linked.
            var lookupFunctionNames = eventHandlers.ToDictionary(f => f.Key,
                // Get or generate expected function name
                f => !string.IsNullOrEmpty(f.Value) ? f.Value :
                    (events.ContainsKey(f.Key) ? GameObjectEvents.DefaultHandlerName(functionPrefix, events[f.Key].Suffix) : null) ?? string.Empty);
            if (autoCompleteData != null)
                return FindEventHandlers(scriptModule, autoCompleteData, lookupFunctionNames);
            else
                return FindEventHandlers(game, scriptModule, lookupFunctionNames);
        }

        /// <summary>
        /// Scans the script module looking for the list of functions.
        /// Creates a dictionary of FunctionLocations with event names as keys.
        /// Returns null on any error.
        /// <returns></returns>
        private static Dictionary<string, FunctionLocation> FindEventHandlers(Game game, string scriptName, Dictionary<string, string> functionNames)
        {
            Script script = game.ScriptsAndHeaders.GetScriptByFilename(scriptName);
            if (script == null || script.AutoCompleteData == null || !script.AutoCompleteData.Populated)
                return null;

            return FindEventHandlers(scriptName, script.AutoCompleteData, functionNames);
        }

        private static Dictionary<string, FunctionLocation> FindEventHandlers(string scriptName, ScriptAutoCompleteData scriptData, Dictionary<string, string> functionNames)
        {
            // FIXME: cannot get function line from ScriptToken.StartsAtCharacterIndex here
            // need to either add this to autocomplete, or rescan the file... which is going to be a lot of extra work
            var foundLoc = new Dictionary<string, FunctionLocation>();
            foreach (var fn in functionNames)
            {
                var func = scriptData.FindFunction(fn.Value);
                if (func != null)
                {
                    foundLoc.Add(fn.Key, new FunctionLocation(fn.Value, scriptName, 0));
                }
            }
            return foundLoc;
        }

        /// <summary>
        /// Scans the script of the object's event handlers (GameObjectEvents.HandlerScriptFile) for the
        /// functions of its events. Reports if a linked function is missing, or if a present function
        /// looks like a event handler, but is not linked to any interaction event. The names are for the
        /// messages: objScriptName may be a stand-in for an object without a name; roomNumber is -1 for
        /// an object of the game; objectContext, the GUI of a control, or null. scriptData: the room's
        /// script for an object of a room, null for one of the game, whose script is found by its name.
        /// </summary>
        private static void ScanAndReportMissingEventHandlers(Game game, object obj,
            string objectFriendlyName, string objectTypeName, string objScriptName, int objid, int roomNumber, string objectContext,
            ScriptAutoCompleteData scriptData, CompileMessages errors)
        {
            bool isRoom = obj is Room;
            string scriptModule = GameObjectEvents.HandlerScriptFile(obj);
            var events = GameObjectEvents.GetEvents(obj);
            var eventHandlers = GameObjectEvents.GetScriptFunctions(obj);
            var funcs = FindEventHandlersForObject(game, GameObjectEvents.HandlerPrefix(obj), events, eventHandlers, scriptModule, scriptData);
            if (funcs == null || funcs.Count == 0)
                return;

            TestAndReportMissingEventHandlers(objectFriendlyName, objectTypeName, isRoom ? null : objScriptName, objid, roomNumber,
                objectContext, eventHandlers, scriptModule, funcs, errors);
        }

        /// <summary>
        /// Tests a found list of functions matching given events list.
        /// Reports if a linked function is missing, or if a present function looks like
        /// a event handler, but is not linked to any interaction event.
        /// </summary>
        private static void TestAndReportMissingEventHandlers(string objectFriendlyName,
            string objTypeName, string objScriptName, int objid, int roomNumber, string objectContext,
            Dictionary<string, string> eventHandlers, string scriptModule,
            Dictionary<string, FunctionLocation> funcs, CompileMessages errors)
        {
            foreach (var evt in eventHandlers)
            {
                bool has_interaction = !string.IsNullOrEmpty(evt.Value);
                bool has_function = funcs.ContainsKey(evt.Key);
                string eventName = evt.Key; // event's name
                string linkedFunctionName = evt.Value; // which function name is linked to this event
                var func = has_function ? funcs[evt.Key] : FunctionLocation.Empty; // which function is actually found in script

                // If we have an assigned interaction function, but the function is not found - report a missing warning
                if (has_interaction && !has_function)
                {
                    if (roomNumber >= 0)
                    {
                        if (objScriptName == null)
                            errors.Add(new CompileWarningWithGameObject($"Room {roomNumber}'s event {eventName} function \"{linkedFunctionName}\" not found in script {scriptModule}.",
                                roomNumber, objTypeName, objScriptName, true));
                        else
                            errors.Add(new CompileWarningWithGameObject($"Room {roomNumber}: {objectFriendlyName} ({objid}) {objScriptName}'s event {eventName} function \"{linkedFunctionName}\" not found in script {scriptModule}.",
                                roomNumber, objTypeName, objScriptName, true));
                    }
                    else
                    {
                        if (string.IsNullOrEmpty(objectContext))
                            errors.Add(new CompileWarningWithGameObject($"{objectFriendlyName} ({objid}) {objScriptName}'s event {eventName} function \"{linkedFunctionName}\" not found in script {scriptModule}.",
                                objTypeName, objScriptName, true));
                        else
                            errors.Add(new CompileWarningWithGameObject($"{objectContext}: {objectFriendlyName} ({objid}) {objScriptName}'s event {eventName} function \"{linkedFunctionName}\" not found in script {scriptModule}.",
                                objTypeName, objScriptName, true));
                    }
                }
                // If we don't have an assignment, but has a similar function - report a possible unlinked function.
                // A build links such a function first (EventLinks); this is reached by the scan of a room's save
                // outside a build, and at a build by a room whose data.xml could not be written.
                else if (!has_interaction && has_function)
                {
                    // ...but first test if this function may accidentally be linked to another event by user's decision
                    var allLinkedFunctions = eventHandlers.Select(e => e.Value);
                    if (!allLinkedFunctions.Contains(func.Name))
                    {
                        if (roomNumber >= 0 && objScriptName == null)
                            errors.Add(new CompileWarningWithGameObject($"Function \"{func.Name}\" looks like an event handler, but is not linked on Room {roomNumber}'s Event pane",
                                objTypeName, objScriptName, func.ScriptName, func.Name, func.LineNumber));
                        else
                            errors.Add(new CompileWarningWithGameObject($"Function \"{func.Name}\" looks like an event handler, but is not linked on {objectFriendlyName} ({objid}) {objScriptName}'s Event pane",
                                objTypeName, objScriptName, func.ScriptName, func.Name, func.LineNumber));
                    }
                }
            }
        }
    }
}
