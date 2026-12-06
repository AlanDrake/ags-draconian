using AGS.Types;
using Newtonsoft.Json;
using Newtonsoft.Json.Linq;
using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// The MCP server's tools: a table of their names, descriptions, input schemas and handlers over an
    /// IProjectFrontEnd. A call checks its arguments against the tool's schema, then runs in the front
    /// end (refused while it is busy), with a game, after the scripts and the unmodified rooms changed on
    /// disk were read again.
    /// A result is its JSON as text content and as structured content; a refusal is a result with
    /// isError and the reason as its text. The descriptions and Instructions are read by a model.
    /// </summary>
    public static class ProjectTools
    {
        /// <summary>
        /// What the server's initialize answers as its instructions.
        /// </summary>
        public const string Instructions =
            "This server works on the Adventure Game Studio (AGS) project that is open in the AGS Editor, " +
            "on the project as the editor holds it in memory. list gives the paths of the project's objects, " +
            "describe gives an object's property names, types and allowed values and says which ones set takes, " +
            "get reads property values and set changes them. " +
            "A room (Rooms/<N>) is in reach with its properties and its objects, hotspots, regions, walkable areas and walk-behinds " +
            "(Rooms/<N>/Objects/oDoor), whether or not it is open in the editor's room editor: the editor holds a room in memory from " +
            "its first use, and a save writes it into its data.xml. " +
            "An object's events (a character's Look at, a button's OnClick, a room's OnLoad) are among its properties, as the editor's " +
            "Events tab shows them: describe gives each with the kind event, the signature of its handler and the script file the " +
            "handler goes in, get gives the name of the function it runs and set links a function by its name. set writes no script: " +
            "to add a handler, write the function with the signature that describe gives into that script file with your own file " +
            "tools; the next build links an empty event to the function of its default name. " +
            "An object's custom properties are its child object at its path with /Properties added (Characters/cEgo/Properties), " +
            "which list shows and describe, get and set take. " +
            "Changed in the editor, not through this server: a room's number and mask resolution, its backgrounds and masks, " +
            "the creation and deletion of rooms and of other objects, and the custom property schema (which custom properties " +
            "there are, their types and defaults). " +
            "A change made with set stays in the editor's memory, " +
            "where undo and redo take it back and make it again (so do Undo and Redo in the editor's File menu; an undo is refused " +
            "when the property was changed since in the editor), until save_all writes the project's files; " +
            "build saves the project first and then builds the game. " +
            "Scripts are files: edit the scripts (.asc and .ash), the dialogs' scripts (.dasc in the Dialogs folder) " +
            "and the room scripts (room<N>.asc in each room's folder, Rooms/<N>) with your own file tools; the editor reads a " +
            "changed script again before each call of these tools, before a save and before a build, and the call's result names " +
            "it (scriptsReadAgain). The script of a room that is not open in the editor is not held by the editor and not named " +
            "there (describe reads its file to tell whether it has an event's handler): a build compiles that file itself. " +
            "Game.agf, the dialogs' .xml files and the rooms' data.xml files are not edited as files while the project is open in " +
            "the editor: a save writes them from the editor's memory, so an edit of them on disk would be lost, and save_all " +
            "refuses to save once one of them has changed on disk. Change what they hold with set. A room that the editor holds " +
            "without changes and whose data.xml changed on disk is read again before the next call, as a script is (the changes " +
            "that undo could take back are then forgotten when one of them was in that room); a room held with changes is then in " +
            "conflict. " +
            "get_state tells which documents have unsaved changes, the last changes, the files changed on disk, and " +
            "the scripts and rooms in conflict (changed both in the editor and on disk). " +
            "While the editor is busy (a dialog is open in it, a build runs) a call is refused with the reason; " +
            "it can be made again later.";

        private const string NOT_OPEN = "No project is open in the editor.";
        private const string BUSY = "The editor is busy: ";
        private const int DEFAULT_LIMIT = 100;
        private const int MAX_LIMIT = 1000;
        // The allowed values that describe gives of a property when it describes all of them
        private const int ALLOWED_VALUES_LIMIT = 40;

        // A text never set, in get's and set's descriptions
        private const string NULL_SENTENCE =
            "A text never set is null: get gives null, set takes null to put a text back to never set (where the property's " +
            "setter takes it, which describe marks as nullable while the text is not set), and the empty text is another value.";

        // A color's text in get's and set's descriptions
        private const string COLOR_SENTENCE =
            "A color is the text the grid shows, \"R; G; B\" in a game of more than 256 colors (a palette index in a game of 256): " +
            "digits alone for a color are read as the grid reads them typed, as a hexadecimal RGB, not as an AGS color number.";

        private sealed class Tool
        {
            public string Name;
            public string Title;
            public string Description;
            public JObject Properties = new JObject();
            public string[] Required = new string[0];
            public bool ReadOnly;
            public bool Idempotent;
            public Func<IProjectFrontEnd, JObject, ScriptRefresh, JObject> Run;
        }

        private static JObject StringArgument(string description)
        {
            return new JObject { ["type"] = "string", ["description"] = description };
        }

        private static readonly string PathDescription =
            "The path of an object, as list gives it: Settings, Characters/cEgo, GUIs/gMain/Controls/btnOk, Views/VWALK/Loops/0/Frames/2, " +
            "Rooms/1, Rooms/1/Hotspots/hDoor, and an object's custom properties Characters/cEgo/Properties. " +
            "An element is named by its script name or by its ID.";

        private static readonly Tool[] Tools =
        {
            new Tool
            {
                Name = "get_state",
                Title = "Project state",
                Description = "Returns the state of the project open in the editor: its folder, its game file name and title, whether the game is " +
                    "running, the documents with unsaved changes, the last ten changes, whether undo and redo are possible and the change " +
                    "that redo would make again (nextRedo), the files changed on disk since the editor read or wrote them (Game.agf, the " +
                    "dialogs' .xml files), the scripts and rooms in conflict (changed in the editor and on disk; a room by its data.xml), the " +
                    "scripts that could not be read again, and the scripts read again before this call (scriptsReadAgain; any tool's result " +
                    "names them when there are some). The unsaved documents include the rooms the editor holds with changes, also those " +
                    "made in its room editor (room <N>); a room that undo or redo brings back to what its data.xml holds is unsaved no " +
                    "more, but the room open in the room editor, whose own edits are not changes that undo knows. " +
                    "Use it to see what a save would write and whether save_all can save.",
                ReadOnly = true,
                Run = GetState,
            },
            new Tool
            {
                Name = "list",
                Title = "List objects",
                Description = "Lists the children of a path. With no path: the roots, which are objects (Settings, DefaultSetup, LipSync) or " +
                    "lists (Characters, InventoryItems, GUIs, Views, Dialogs, Cursors, Fonts, AudioClips, AudioClipTypes, Sprites, Palette, " +
                    "TextParser, Rooms, Scripts). For a list: its elements. For an element: its own lists (a GUI's Controls, a view's Loops, " +
                    "a loop's Frames, a room's Objects, Hotspots, Regions, WalkableAreas and WalkBehinds: Rooms/1/Objects), then, for an " +
                    "element that has custom properties, its child object Properties of the type CustomProperties " +
                    "(Characters/cEgo/Properties), which describe, get and set take. Each entry has " +
                    "its path, its type (Collection for a list), and its ID and name where it has them; " +
                    "an element of a list kept in folders (Characters, InventoryItems, GUIs, Views, Dialogs, AudioClips, Sprites, Rooms, " +
                    "Scripts) also has its folder: the names of its folders from the top down, joined with /, empty for an element at the " +
                    "top. " +
                    "An element's path uses its script name, or its ID when it has none; a path with IDs is taken too (Characters/0, " +
                    "GUIs/2/Controls/1), and so is the name a script uses where it differs from the script name, exactly: a view's name in " +
                    "upper case (Views/VWALK), a font's, a cursor's and an audio type's script ID (Fonts/eFontNormal, Cursors/eModeWalkto, " +
                    "AudioClipTypes/eAudioTypeMusic). A room's element is named by its number, and the list of Rooms reads no room's file; " +
                    "a path into a room reads the room's data.xml at its first use (a room whose file is missing is an error). Scripts are " +
                    "files to edit with your own tools. " +
                    "A long list is given in parts: offset and limit choose the part, total counts all the entries, and cut says that more follow.",
                ReadOnly = true,
                Properties = new JObject
                {
                    ["path"] = StringArgument("The path to list; left out or empty for the roots."),
                    ["offset"] = new JObject { ["type"] = "integer", ["minimum"] = 0, ["description"] = "The first entry to give, from 0." },
                    ["limit"] = new JObject { ["type"] = "integer", ["minimum"] = 1, ["maximum"] = MAX_LIMIT,
                        ["description"] = "The most entries to give, " + DEFAULT_LIMIT + " when left out." },
                },
                Run = List,
            },
            new Tool
            {
                Name = "describe",
                Title = "Describe an object's properties",
                Description = "Describes the properties of the object at a path as the editor's property grid shows them: for each, the name " +
                    "to use with get and set, the display name, the category, the description, the type, whether it is read-only, the allowed " +
                    "values where the property has a list of them, and whether set takes it, with the reason (refusal) when it does not. " +
                    "Where the editor says what a number or a text is, kind names it (color, sprite, view, list, function, text, file, " +
                    "child or event) and " +
                    "kindNote says what set takes for it. A list of more than " + ALLOWED_VALUES_LIMIT + " allowed values is cut to its first " +
                    ALLOWED_VALUES_LIMIT + ", with allowedValuesCount and allowedValuesCut; describe with property gives that one property " +
                    "with its whole list. A property that the grid does not show for the object's present state (a character's " +
                    "MovementSpeedX while UniformMovementSpeed is true) is among them, marked hiddenNow; get and set take it as any other. " +
                    "After the properties come the rows of the grid's Events tab, marked with tab Events: the module of the event " +
                    "handlers of a character, an inventory item or a GUI (ScriptModule, a list), and each event of the object with the " +
                    "kind event, whose value is the name of the function it runs: its signature (the first line of the function the " +
                    "editor would create for it: function cEgo_Look(Character *theCharacter, CursorMode mode)), its parameters, its " +
                    "defaultName (null for an object without a script name, which has no default names and no signature), its " +
                    "scriptFile, and whether that script has a function of the default name (scriptHasDefaultHandler) and the " +
                    "function the event runs (scriptHasFunction, null when it runs none), as the editor knows the script's functions " +
                    "now. An event named like a property of the object (a cursor's name is free) is named event:<name>, the plain name " +
                    "being the property. An object's custom properties are its child object at its path with /Properties added: the " +
                    "owner's property Properties has the kind child and names that path (child); describe of that path gives each " +
                    "custom property with its type, the description and the default of the game's custom property schema (default).",
                ReadOnly = true,
                Properties = new JObject
                {
                    ["path"] = StringArgument(PathDescription),
                    ["property"] = StringArgument("The name of one property to describe, with all its allowed values; left out for all the properties."),
                },
                Required = new[] { "path" },
                Run = Describe,
            },
            new Tool
            {
                Name = "get",
                Title = "Get property values",
                Description = "Returns the values of the properties of the object at a path: all of them (those that describe marks " +
                    "hiddenNow too, and the events), or those named in properties. " +
                    "Each value is the text the editor's property grid shows (a color, a size, an entry of a list), which set takes back; a " +
                    "plain number, boolean or text is given as it is, and a date in ISO 8601. " + COLOR_SENTENCE + " " + NULL_SENTENCE + " " +
                    "An event's value is the name of the function it runs, null when it runs none. The owner's property Properties is " +
                    "given as the path of its custom properties (Characters/cEgo/Properties), whose get gives each custom property's " +
                    "value (the schema's default when none is stored); a stored value that does not read as the property's type (a " +
                    "text under a Number, after a change of the schema) is given as it is stored, with a note in notes, and set can " +
                    "replace it.",
                ReadOnly = true,
                Properties = new JObject
                {
                    ["path"] = StringArgument(PathDescription),
                    ["properties"] = new JObject
                    {
                        ["type"] = "array",
                        ["items"] = new JObject { ["type"] = "string" },
                        ["description"] = "The names of the properties to give, as describe gives them; left out for all.",
                    },
                },
                Required = new[] { "path" },
                Run = Get,
            },
            new Tool
            {
                Name = "set",
                Title = "Set property values",
                Description = "Sets properties of the object at a path: values maps property names, as describe gives them, to new values. " +
                    "A value is a string, a number, a boolean or null; a property of another type takes its text, as get gives it, and a property " +
                    "with a list takes one of the allowed values that describe gives. A number for a property that get gives as text is read " +
                    "as its digits typed into the property grid would be. " + COLOR_SENTENCE + " " + NULL_SENTENCE + " A property that " +
                    "describe marks hiddenNow is taken too. The values are written one after the other, as if typed into the grid, the " +
                    "values of the properties hidden when the call starts written after the others (the grid shows them only after the " +
                    "switch), each group keeping the order of the call; so a setter that also writes another property sees the values written before " +
                    "it (UniformMovementSpeed false starts MovementSpeedX and MovementSpeedY from MovementSpeed when MovementSpeedX is 0, " +
                    "and then a MovementSpeedX given in the same call is written). A button's image also gives the " +
                    "button the sprite's size, as the GUI editor does. A dialog's ScriptName also names its two files (Dialogs/<name>.xml " +
                    "and .dasc): set moves them to the new name at once, as the editor's property grid does, and undo moves them back; " +
                    "Game.agf, which names the dialog, stays unsaved until save_all writes it. A dialog's name whose files would land on " +
                    "a file already on disk, or whose move would meet a .bkp file left over, is refused with that file's name. " +
                    "The values change together, as one step " +
                    "that undo takes back, or none changes: a refused value (a script name already used, a color text that is none of a " +
                    "color's forms, a property that set does not take, or a view or sprite number that the game does not have, judged on " +
                    "what the property holds after its setter, which makes a character's view of -1 into 0, none) changes nothing, and the " +
                    "result says why. " +
                    "An event (kind event in describe) takes the name of a function, or null or the empty text to take the link away; " +
                    "set does not write the function into a script and does not check that it exists (a build warns of a function " +
                    "that is not found): for a handler of the event's default name, write the function into the script and let the " +
                    "next build link it; use set for a function of another name or one function for several events. " +
                    "An object's custom properties are set at their own path, the object's path with /Properties added: a Boolean takes " +
                    "true or false, a Number a whole number, a Text any text; a value equal to the schema's default is not stored, and " +
                    "undo puts back what was stored, as it was stored. " +
                    "The change stays in the editor's memory " +
                    "until save_all. Returns each property with its old value and the value it has now, which a setter may have kept in " +
                    "its range (an opacity of 300 is 255); when every property kept its value, nothing changed and the result says so. " +
                    "alsoChanged lists, with their old and new values, the other properties of the same object that the change moved " +
                    "(a button's Width and Height after a new image, MovementSpeedY after UniformMovementSpeed); other objects that a " +
                    "change moves (the z-order of a GUI's other controls) are not listed. " +
                    "Also returns the documents with unsaved changes.",
                Properties = new JObject
                {
                    ["path"] = StringArgument(PathDescription),
                    ["values"] = new JObject
                    {
                        ["type"] = "object",
                        ["additionalProperties"] = new JObject { ["type"] = new JArray("string", "number", "boolean", "null") },
                        ["description"] = "The new values by property name, for example {\"AnimationDelay\": 5, \"DisplayName\": \"Roger\"}; " +
                            "null for a text never set.",
                    },
                },
                Required = new[] { "path", "values" },
                Idempotent = true,
                Run = Set,
            },
            new Tool
            {
                Name = "undo",
                Title = "Undo the last change",
                Description = "Takes back the last change made with set (or made again with redo), and returns its description and the " +
                    "documents left with unsaved changes. The changes stay after a save, so an undo after save_all leaves the document " +
                    "unsaved again. The editor's File menu has the same Undo and Redo, on the same changes. An undo is refused, as an " +
                    "error that names the property and writes nothing, when a property that the change set was changed since (in the " +
                    "editor's windows, or by a later change that was not undone): undo would write over that edit.",
                Run = Undo,
            },
            new Tool
            {
                Name = "redo",
                Title = "Redo the change undone",
                Description = "Makes again the last change that undo took back, and returns its description and the documents left with " +
                    "unsaved changes. A set after an undo drops the changes that could be made again. A redo is refused, as an error " +
                    "that names the property and writes nothing, when a property that the change sets was changed since the undo (in " +
                    "the editor's windows).",
                Run = Redo,
            },
            new Tool
            {
                Name = "save_all",
                Title = "Save the project",
                Description = "Saves the project as the editor's Save command does: Game.agf, the dialogs' files, the data.xml of each room " +
                    "the editor holds with changes (open in its room editor or not), the scripts changed in the editor and the rest of what " +
                    "the editor holds. It first reads again the scripts and the unchanged rooms changed on disk; it refuses to save when " +
                    "Game.agf, a dialog's .xml file, or a script or a room's data.xml also changed in the editor, has changed on disk since " +
                    "the editor read or wrote it, since the save would write over that change: the project must then be reloaded in the " +
                    "editor, or saved from the editor's window. A room with a script name that the room or the game uses already is not " +
                    "saved. Returns whether the project was saved, the editor's messages and the documents with unsaved changes. " +
                    "A refusal, and a save that did not happen, is an error result (isError).",
                Idempotent = true,
                Run = SaveAll,
            },
            new Tool
            {
                Name = "build",
                Title = "Build the game",
                Description = "Saves the project, then builds the game as the editor's Build command does; rebuild true builds everything " +
                    "again. Returns whether the build succeeded and its messages, each with its kind (error, warning, information or message), " +
                    "its text, and the file and line where it has them. A build that ran and found errors is a result with succeeded false, " +
                    "not an error result; isError is for a build that could not run. Once the editor's own checks have passed, and before " +
                    "the build tool runs, the build deletes the built game from each selected platform (the game's .ags data file, with the " +
                    "Windows .exe and the Linux start script), so after a build that then fails the last working game is gone until a build " +
                    "succeeds. Refused while the game is running from the editor. Since it saves first, it refuses what save_all refuses: " +
                    "a build does not start while Game.agf, a dialog's .xml file, or a script or a room's data.xml also changed in the " +
                    "editor, has changed on disk since the editor read or wrote it.",
                Properties = new JObject
                {
                    ["rebuild"] = new JObject { ["type"] = "boolean", ["description"] = "Build everything again; false when left out." },
                },
                Run = Build,
            },
        };

        /// <summary>
        /// The tools as tools/list gives them.
        /// </summary>
        public static JArray ListTools()
        {
            var tools = new JArray();
            foreach (Tool tool in Tools)
            {
                var schema = new JObject { ["type"] = "object", ["properties"] = tool.Properties.DeepClone() };
                if (tool.Required.Length > 0)
                {
                    schema["required"] = new JArray(tool.Required.Cast<object>().ToArray());
                }
                schema["additionalProperties"] = false;
                var annotations = new JObject { ["title"] = tool.Title, ["readOnlyHint"] = tool.ReadOnly, ["openWorldHint"] = false };
                if (!tool.ReadOnly)
                {
                    annotations["idempotentHint"] = tool.Idempotent;
                }
                tools.Add(new JObject
                {
                    ["name"] = tool.Name,
                    ["title"] = tool.Title,
                    ["description"] = tool.Description,
                    ["inputSchema"] = schema,
                    ["annotations"] = annotations,
                });
            }
            return tools;
        }

        public static bool Exists(string name)
        {
            return Tools.Any(t => t.Name == name);
        }

        /// <summary>
        /// Runs the tool with the arguments over the front end and gives its result (CallToolResult).
        /// </summary>
        public static JObject Call(IProjectFrontEnd frontEnd, string name, JObject arguments)
        {
            Tool tool = Tools.FirstOrDefault(t => t.Name == name);
            if (tool == null)
            {
                throw new ArgumentException("No tool " + name, nameof(name));
            }
            string invalid = CheckArguments(tool, arguments);
            if (invalid != null)
            {
                return ErrorResult(invalid);
            }

            JObject result = null;
            var messages = new List<string>();
            string busyReason;
            if (!frontEnd.TryRun(() => result = Run(frontEnd, tool, arguments), messages, out busyReason))
            {
                return ErrorResult(BUSY + busyReason);
            }
            return messages.Count > 0 ? WithMessages(result, messages) : result;
        }

        // The result with what the editor would have shown during the call: in the structured result's
        // messages (build's as entries of the kind message), or for an error without one as text content
        // after the error's own
        private static JObject WithMessages(JObject result, IList<string> messages)
        {
            JObject structured = result["structuredContent"] as JObject;
            if (structured == null)
            {
                JArray content = (JArray)result["content"];
                foreach (string message in messages)
                {
                    content.Add(new JObject { ["type"] = "text", ["text"] = message });
                }
                return result;
            }
            JArray items = structured["messages"] as JArray;
            if (items == null)
            {
                items = new JArray();
                structured["messages"] = items;
            }
            bool asEntries = items.Any(item => item.Type == JTokenType.Object) || structured["succeeded"] != null;
            foreach (string message in messages)
            {
                items.Add(asEntries ? (JToken)new JObject { ["kind"] = "message", ["text"] = message } : message);
            }
            result["content"][0]["text"] = structured.ToString(Formatting.None);
            return result;
        }

        private static JObject Run(IProjectFrontEnd frontEnd, Tool tool, JObject arguments)
        {
            if (frontEnd.Game == null)
            {
                return ErrorResult(NOT_OPEN);
            }
            ScriptRefresh refresh = null;
            JObject result;
            try
            {
                refresh = frontEnd.RefreshScriptsFromDisk();
                result = tool.Run(frontEnd, arguments, refresh);
            }
            catch (AGSEditorException ex)
            {
                result = ErrorResult(ex.Message);
            }
            catch (Exception ex)
            {
                // Anything else a tool runs into is the call's result too, which the model can read
                result = ErrorResult(tool.Name + " failed: " + ex.GetType().Name + ": " + ex.Message);
            }
            if (refresh != null && refresh.ReadAgain.Count > 0)
            {
                WithScriptsReadAgain(result, refresh);
            }
            return result;
        }

        // The result with the scripts that the call's refresh read again: a member of the structured
        // result (get_state has it always), or a text after an error's own
        private static void WithScriptsReadAgain(JObject result, ScriptRefresh refresh)
        {
            JObject structured = result["structuredContent"] as JObject;
            if (structured == null)
            {
                ((JArray)result["content"]).Add(new JObject
                {
                    ["type"] = "text",
                    ["text"] = "Scripts read again before the call: " + string.Join(", ", refresh.ReadAgain.Select(s => s.FileName)) + ".",
                });
                return;
            }
            if (structured["scriptsReadAgain"] == null)
            {
                structured["scriptsReadAgain"] = ScriptsReadAgain(refresh);
                result["content"][0]["text"] = structured.ToString(Formatting.None);
            }
        }

        private static JArray ScriptsReadAgain(ScriptRefresh refresh)
        {
            return Strings(refresh.ReadAgain.Select(s => s.FileName));
        }

        // --- results ---

        internal static JObject ErrorResult(string text)
        {
            return new JObject
            {
                ["content"] = new JArray(new JObject { ["type"] = "text", ["text"] = text }),
                ["isError"] = true,
            };
        }

        private static JObject Result(JObject structured, bool isError = false)
        {
            var result = new JObject
            {
                ["content"] = new JArray(new JObject { ["type"] = "text", ["text"] = structured.ToString(Formatting.None) }),
                ["structuredContent"] = structured,
            };
            if (isError)
            {
                result["isError"] = true;
            }
            return result;
        }

        // --- the arguments ---

        // The reason the arguments do not fit the tool's schema, or null
        private static string CheckArguments(Tool tool, JObject arguments)
        {
            foreach (JProperty argument in arguments.Properties())
            {
                JObject schema = tool.Properties[argument.Name] as JObject;
                if (schema == null)
                {
                    string takes = tool.Properties.Count == 0 ? "it takes none" : "it takes " + string.Join(", ", tool.Properties.Properties().Select(p => p.Name));
                    return "The tool " + tool.Name + " has no argument " + argument.Name + "; " + takes + ".";
                }
                string invalid = CheckValue(tool.Name, argument.Name, argument.Value, schema);
                if (invalid != null)
                {
                    return invalid;
                }
            }
            foreach (string required in tool.Required)
            {
                if (arguments[required] == null)
                {
                    return "The tool " + tool.Name + " needs the argument " + required + ".";
                }
            }
            return null;
        }

        private static string CheckValue(string toolName, string name, JToken value, JObject schema)
        {
            string type = (string)schema["type"];
            string what = "The argument " + name + " of " + toolName;
            switch (type)
            {
                case "string":
                    return value.Type == JTokenType.String ? null : what + " is a string.";
                case "boolean":
                    return value.Type == JTokenType.Boolean ? null : what + " is true or false.";
                case "object":
                    return value.Type == JTokenType.Object ? null : what + " is an object.";
                case "array":
                    if (value.Type != JTokenType.Array || value.Any(item => item.Type != JTokenType.String))
                    {
                        return what + " is an array of strings.";
                    }
                    return null;
                case "integer":
                    if (value.Type != JTokenType.Integer)
                    {
                        return what + " is an integer.";
                    }
                    long number = (long)value;
                    if (schema["minimum"] != null && number < (long)schema["minimum"])
                    {
                        return what + " is at least " + schema["minimum"] + ".";
                    }
                    if (schema["maximum"] != null && number > (long)schema["maximum"])
                    {
                        return what + " is at most " + schema["maximum"] + ".";
                    }
                    return null;
                default:
                    return null;
            }
        }

        // A value of a request as the .NET value that PropertyAccess.Convert takes
        private static object ValueOf(string property, JToken value)
        {
            switch (value.Type)
            {
                case JTokenType.String:
                    return (string)value;
                case JTokenType.Boolean:
                    return (bool)value;
                case JTokenType.Integer:
                    long number = (long)value;
                    return number >= int.MinValue && number <= int.MaxValue ? (object)(int)number : number;
                case JTokenType.Float:
                    return (double)value;
                case JTokenType.Null:
                    return null;
                default:
                    throw new AGSEditorException("The value of " + property + " is a string, a number, a boolean or null, not " +
                        value.Type.ToString().ToLowerInvariant() + ".");
            }
        }

        private static JToken ToJson(object value)
        {
            return value == null ? JValue.CreateNull() : JToken.FromObject(value);
        }

        // The documents that the stack calls unsaved, and the held rooms that are modified, also when no command
        // changed them (the room pane)
        private static JArray Unsaved(IProjectFrontEnd frontEnd)
        {
            var documents = new HashSet<ProjectDocument>(frontEnd.Changes.UnsavedDocuments);
            documents.UnionWith(frontEnd.Game.HeldRooms.Values.Where(r => r.Modified).Select(r => ProjectDocument.Room(r.Number)));
            return new JArray(documents.Select(d => d.ToString()).OrderBy(d => d, StringComparer.Ordinal).Cast<object>().ToArray());
        }

        private static JArray Strings(IEnumerable<string> strings)
        {
            return new JArray(strings.Cast<object>().ToArray());
        }

        // --- the tools ---

        private static JObject GetState(IProjectFrontEnd frontEnd, JObject arguments, ScriptRefresh refresh)
        {
            Game game = frontEnd.Game;
            CommandStack changes = frontEnd.Changes;
            List<string> conflicts = ProjectScripts.Conflicts(game).Select(s => s.FileName).Concat(ProjectRooms.Conflicts(game)).ToList();
            return Result(new JObject
            {
                ["projectFolder"] = game.DirectoryPath,
                ["gameFileName"] = game.Settings.GameFileName,
                ["title"] = game.Settings.GameName,
                ["gameRunning"] = frontEnd.GameIsRunning,
                ["unsaved"] = Unsaved(frontEnd),
                ["lastChanges"] = Strings(changes.Done.Skip(Math.Max(0, changes.Done.Count - 10)).Select(c => c.Description)),
                ["canUndo"] = changes.CanUndo,
                ["canRedo"] = changes.CanRedo,
                ["nextRedo"] = changes.NextRedo != null ? (JToken)changes.NextRedo.Description : JValue.CreateNull(),
                ["changedOnDisk"] = Strings(ProjectFile.ChangedOnDisk(game).Where(f => !conflicts.Contains(f))),
                ["conflicts"] = Strings(conflicts),
                ["unreadableScripts"] = Strings(refresh.Unreadable.Select(s => s.FileName)),
                ["scriptsReadAgain"] = ScriptsReadAgain(refresh),
            });
        }

        private static JObject List(IProjectFrontEnd frontEnd, JObject arguments, ScriptRefresh refresh)
        {
            string path = (string)arguments["path"] ?? string.Empty;
            int offset = arguments["offset"] != null ? (int)arguments["offset"] : 0;
            int limit = arguments["limit"] != null ? (int)arguments["limit"] : DEFAULT_LIMIT;
            EntityChildren children = EntityPaths.Children(frontEnd.Game, path, offset, limit);
            var entries = new JArray();
            foreach (EntityEntry entry in children.Entries)
            {
                var item = new JObject { ["path"] = entry.Path, ["type"] = entry.TypeName };
                if (entry.ID.HasValue)
                {
                    item["id"] = entry.ID.Value;
                }
                if (entry.Name != null)
                {
                    item["name"] = entry.Name;
                }
                if (entry.Folder != null)
                {
                    item["folder"] = entry.Folder;
                }
                entries.Add(item);
            }
            return Result(new JObject
            {
                ["path"] = path,
                ["offset"] = children.Offset,
                ["total"] = children.Total,
                ["cut"] = children.Cut,
                ["entries"] = entries,
            });
        }

        private static JObject Describe(IProjectFrontEnd frontEnd, JObject arguments, ScriptRefresh refresh)
        {
            string path = (string)arguments["path"];
            string only = (string)arguments["property"];
            object target = EntityPaths.Resolve(frontEnd.Game, path);
            if (only != null)
            {
                // Throws for a property the grid never shows
                PropertyAccess.Find(target, only);
            }
            var properties = new JArray();
            // The script of the events' handlers, its functions made current once, at the first event
            Script handlerScript = null;
            bool handlerScriptRead = false;
            foreach (PropertyDescription property in PropertyAccess.Describe(target).Where(p => only == null || p.Name == only))
            {
                var item = new JObject
                {
                    ["name"] = property.Name,
                    ["displayName"] = property.DisplayName,
                    ["category"] = property.Category,
                    ["description"] = property.Description,
                    ["type"] = property.TypeName,
                    ["readOnly"] = property.ReadOnly,
                    ["settable"] = property.Settable,
                };
                if (property.Refusal != null)
                {
                    item["refusal"] = property.Refusal;
                }
                if (property.Kind != null)
                {
                    item["kind"] = property.Kind;
                    item["kindNote"] = property.KindNote;
                }
                if (property.Nullable)
                {
                    item["nullable"] = true;
                }
                if (property.HiddenNow)
                {
                    item["hiddenNow"] = true;
                }
                if (property.Kind == PropertyAccess.KIND_CHILD)
                {
                    item["child"] = ChildPath(path);
                }
                if (property.DefaultValue != null)
                {
                    item["default"] = ToJson(property.DefaultValue);
                }
                if (property.InEventsTab)
                {
                    item["tab"] = "Events";
                }
                if (property.Event != null)
                {
                    if (!handlerScriptRead)
                    {
                        handlerScript = EventLinks.HandlerScript(frontEnd.Game, target);
                        if (handlerScript != null)
                        {
                            frontEnd.MakeScriptDataCurrent(handlerScript);
                        }
                        handlerScriptRead = true;
                    }
                    string function = PropertyAccess.Get(target, property.Name) as string;
                    item["signature"] = ToJson(property.Event.Signature);
                    item["parameters"] = property.Event.Parameters;
                    item["defaultName"] = ToJson(property.Event.DefaultName);
                    item["scriptFile"] = property.Event.ScriptFile;
                    item["scriptHasDefaultHandler"] = property.Event.DefaultName != null && HasFunction(handlerScript, property.Event.DefaultName);
                    item["scriptHasFunction"] = string.IsNullOrEmpty(function) ? JValue.CreateNull() : (JToken)HasFunction(handlerScript, function);
                }
                if (property.StandardValues != null && (only != null || property.StandardValues.Count <= ALLOWED_VALUES_LIMIT))
                {
                    item["allowedValues"] = Strings(property.StandardValues);
                }
                else if (property.StandardValues != null)
                {
                    item["allowedValues"] = Strings(property.StandardValues.Take(ALLOWED_VALUES_LIMIT));
                    item["allowedValuesCount"] = property.StandardValues.Count;
                    item["allowedValuesCut"] = true;
                }
                properties.Add(item);
            }
            return Result(new JObject { ["path"] = path, ["type"] = target.GetType().Name, ["properties"] = properties });
        }

        // The script has the function, as its autocomplete data knows it
        private static bool HasFunction(Script script, string function)
        {
            return script != null && script.AutoCompleteData.Populated && script.AutoCompleteData.FindFunction(function) != null;
        }

        private static JObject Get(IProjectFrontEnd frontEnd, JObject arguments, ScriptRefresh refresh)
        {
            string path = (string)arguments["path"];
            object target = EntityPaths.Resolve(frontEnd.Game, path);
            PropertyAccess.CheckEventNames(target);
            IEnumerable<string> names = arguments["properties"] != null ?
                arguments["properties"].Select(p => (string)p) :
                PropertyAccess.Describe(target).Select(p => p.Name);
            var values = new JObject();
            var notes = new JObject();
            foreach (string name in names)
            {
                PropertyDescriptor descriptor = PropertyAccess.Find(target, name);
                values[name] = PropertyAccess.KindOf(descriptor) == PropertyAccess.KIND_CHILD ? ChildPath(path) : ToJson(PropertyAccess.Get(target, name));
                string unreadable = PropertyAccess.Unreadable(target, descriptor);
                if (unreadable != null)
                {
                    notes[name] = unreadable;
                }
            }
            var result = new JObject { ["path"] = path, ["values"] = values };
            if (notes.Count > 0)
            {
                result["notes"] = notes;
            }
            return Result(result);
        }

        // The path of the custom properties of the object at the path
        private static string ChildPath(string path)
        {
            return (path ?? string.Empty).Trim('/') + "/" + PropertyAccess.CUSTOM_PROPERTIES;
        }

        private static JObject Set(IProjectFrontEnd frontEnd, JObject arguments, ScriptRefresh refresh)
        {
            string path = (string)arguments["path"];
            var values = new List<KeyValuePair<string, object>>();
            foreach (JProperty value in ((JObject)arguments["values"]).Properties())
            {
                values.Add(new KeyValuePair<string, object>(value.Name, ValueOf(value.Name, value.Value)));
            }
            SetPropertiesCommand command = SetPropertiesCommand.Create(frontEnd.Game, path, values);
            if (command == null)
            {
                return Unchanged(frontEnd, path);
            }
            // The object's other properties, read before and after, for what a setter or a follow-up changed
            Dictionary<string, JToken> before = PropertyValues(command.Target);
            try
            {
                frontEnd.Changes.Execute(command);
            }
            catch (NothingChangedException)
            {
                // A setter kept every old value: no step, as for values equal to the old ones
                return Unchanged(frontEnd, path);
            }
            var changes = new JArray();
            foreach (PropertyChange change in command.Changes)
            {
                PropertyDescriptor descriptor = PropertyAccess.Find(command.Target, change.Name);
                changes.Add(new JObject
                {
                    ["property"] = change.Name,
                    ["old"] = ToJson(PropertyAccess.Plain(command.Target, descriptor, change.OldValue)),
                    ["new"] = ToJson(PropertyAccess.Plain(command.Target, descriptor, change.NewValue)),
                });
            }
            var alsoChanged = new JArray();
            foreach (KeyValuePair<string, JToken> after in PropertyValues(command.Target))
            {
                JToken old;
                if (!command.Changes.Any(c => c.Name == after.Key) && before.TryGetValue(after.Key, out old) && !JToken.DeepEquals(old, after.Value))
                {
                    alsoChanged.Add(new JObject { ["property"] = after.Key, ["old"] = old, ["new"] = after.Value });
                }
            }
            return Result(new JObject
            {
                ["path"] = command.Path,
                ["description"] = command.Description,
                ["changes"] = changes,
                ["alsoChanged"] = alsoChanged,
                ["unsaved"] = Unsaved(frontEnd),
            });
        }

        // The values of the object's properties as get gives them, those that the state hides included; not
        // its events, which no setter or follow-up writes
        private static Dictionary<string, JToken> PropertyValues(object target)
        {
            return PropertyAccess.Describe(target).Where(p => p.Kind != PropertyAccess.KIND_EVENT)
                .ToDictionary(p => p.Name, p => ToJson(PropertyAccess.Get(target, p.Name)));
        }

        private static JObject Unchanged(IProjectFrontEnd frontEnd, string path)
        {
            return Result(new JObject
            {
                ["path"] = path,
                ["unchanged"] = true,
                ["message"] = "Every property kept its value: nothing was changed.",
                ["changes"] = new JArray(),
                ["alsoChanged"] = new JArray(),
                ["unsaved"] = Unsaved(frontEnd),
            });
        }

        private static JObject Undo(IProjectFrontEnd frontEnd, JObject arguments, ScriptRefresh refresh)
        {
            CommandStack changes = frontEnd.Changes;
            if (!changes.CanUndo)
            {
                return ErrorResult("There is no change to undo.");
            }
            IProjectCommand command = changes.Done[changes.Done.Count - 1];
            changes.Undo();
            return Result(new JObject { ["undone"] = command.Description, ["unsaved"] = Unsaved(frontEnd) });
        }

        private static JObject Redo(IProjectFrontEnd frontEnd, JObject arguments, ScriptRefresh refresh)
        {
            CommandStack changes = frontEnd.Changes;
            if (!changes.CanRedo)
            {
                return ErrorResult("There is no change to redo.");
            }
            changes.Redo();
            IProjectCommand command = changes.Done[changes.Done.Count - 1];
            return Result(new JObject { ["redone"] = command.Description, ["unsaved"] = Unsaved(frontEnd) });
        }

        // Why a save may not write the project now: the files changed on disk that it would write over
        // (ProjectFile.ChangedOnDisk), or null
        private static string ChangedOnDiskRefusal(IProjectFrontEnd frontEnd)
        {
            IReadOnlyList<string> changedOnDisk = ProjectFile.ChangedOnDisk(frontEnd.Game);
            if (changedOnDisk.Count == 0)
            {
                return null;
            }
            return string.Join(", ", changedOnDisk) + " changed on disk since the editor read or wrote " +
                (changedOnDisk.Count == 1 ? "it" : "them") + ", and a save would write over that change. The project has to be " +
                "reloaded in the editor to take the change, or saved from the editor's window to keep what the editor holds.";
        }

        private static JObject SaveAll(IProjectFrontEnd frontEnd, JObject arguments, ScriptRefresh refresh)
        {
            string refusal = ChangedOnDiskRefusal(frontEnd);
            if (refusal != null)
            {
                return ErrorResult("Not saved: " + refusal);
            }
            // The save's messages are the call's (ProjectTools.Call)
            bool saved = frontEnd.SaveAll();
            return Result(new JObject
            {
                ["saved"] = saved,
                ["messages"] = new JArray(),
                ["unsaved"] = Unsaved(frontEnd),
            }, !saved);
        }

        private static JObject Build(IProjectFrontEnd frontEnd, JObject arguments, ScriptRefresh refresh)
        {
            if (frontEnd.GameIsRunning)
            {
                return ErrorResult("The game runs from the editor: a build can start when it has ended.");
            }
            // A build saves the project first: what save_all refuses, a build refuses
            string refusal = ChangedOnDiskRefusal(frontEnd);
            if (refusal != null)
            {
                return ErrorResult("Not built, since a build saves the project first: " + refusal);
            }
            bool rebuild = arguments["rebuild"] != null && (bool)arguments["rebuild"];
            CompileMessages results = frontEnd.Build(rebuild);
            var items = new JArray();
            foreach (CompileMessage message in results)
            {
                var item = new JObject
                {
                    ["kind"] = message is CompileError ? "error" : message is CompileWarning ? "warning" : "information",
                    ["text"] = message.Message,
                };
                if (!string.IsNullOrEmpty(message.ScriptName))
                {
                    item["file"] = message.ScriptName;
                }
                if (message.LineNumber > 0)
                {
                    item["line"] = message.LineNumber;
                }
                items.Add(item);
            }
            // A build that ran is the tool's result, its errors among the messages
            return Result(new JObject { ["succeeded"] = !results.HasErrors, ["messages"] = items });
        }
    }
}
