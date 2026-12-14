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
    /// A result is its JSON as text content and as structured content (picture's: a text, an image and a
    /// text, without structured content); a refusal is a result with isError and the reason as its text.
    /// The descriptions and Instructions are read by a model.
    /// </summary>
    public static class ProjectTools
    {
        /// <summary>
        /// What the server's initialize answers as its instructions.
        /// </summary>
        public const string Instructions =
            "This server works on the Adventure Game Studio (AGS) project open in the AGS Editor, in its memory. list " +
            "gives the paths of the project's objects, describe an object's properties, get reads values and set changes " +
            "them; create and delete make and delete the elements of the lists that create's path names. A description is long: describe a type of object once, then get and set named " +
            "properties; get without properties gives every name with its value, the events too. Rooms (Rooms/<N>, with " +
            "their objects, hotspots, regions, walkable areas and walk-behinds) are in reach, open in the room editor or " +
            "not. An object's events are among its properties (kind event): describe gives the signature of the handler " +
            "and its script file, set links a function by name and writes no script; write the function with your file " +
            "tools. The next compile or build links, in the whole project, every empty event whose script has a function " +
            "of the event's default name. An object's custom properties are its child object at its path with /Properties " +
            "added; the custom property schema is the list PropertySchema. picture shows sprites, by number, script name or folder; import_sprites and replace_sprites change " +
            "them from picture files (one step for undo; save_all writes acsprset.spr). Changed in the editor, not through " +
            "this server: a room's number, mask resolution, backgrounds and masks; fonts and folders made or " +
            "deleted. An element's files change at save_all. A change stays in the editor's " +
            "memory until save_all (compile and build save first); undo and redo take it back and make it again, as Undo " +
            "and Redo in the editor's File menu do. Scripts are files (.asc and .ash, the dialogs' .dasc in the Dialogs " +
            "folder, room<N>.asc in Rooms/<N>): edit them with your own file tools; the editor reads a changed script " +
            "again before each call. Game.agf, the dialogs' .xml files and the rooms' data.xml are not edited as files " +
            "while the project is open: change what they hold with the tools. Once one has changed on disk, save_all and " +
            "build refuse; to clear a file you changed, put its old bytes back before any undo (the refusal gives the " +
            "steps). A room held without changes whose data.xml changed is read again instead, which forgets the undo " +
            "history when it holds a change of that room. Results name what a call found changed on disk " +
            "(scriptsReadAgain, roomsReadAgain, historyCut, conflicts); get_state tells the unsaved documents, the last " +
            "changes and whether a save can run. While the editor is busy (a dialog open, a build) a call is refused with " +
            "the reason; call again later.";

        private const string NOT_OPEN = "No project is open in the editor.";
        private const string BUSY = "The editor is busy: ";
        // The answer of a tool that reads or changes the sprites' pixels in a program without a sprite store
        private const string NO_SPRITE_STORE = "This editor cannot read or change sprites yet.";
        private const int DEFAULT_LIMIT = 100;
        private const int MAX_LIMIT = 1000;
        // The allowed values that describe gives of a property when it describes all of them
        private const int ALLOWED_VALUES_LIMIT = 40;
        // The largest scale that picture takes, and the folders that its refusal of a folder lists
        private const int SPRITE_SCALE_MAX = 8;
        private const int FOLDERS_LISTED = 30;

        private sealed class Tool
        {
            public string Name;
            public string Title;
            public string Description;
            public JObject Properties = new JObject();
            public string[] Required = new string[0];
            public bool ReadOnly;
            public bool Idempotent;
            // Reads or changes the sprites' pixels (IProjectFrontEnd.Sprites)
            public bool NeedsSprites;
            public Func<IProjectFrontEnd, JObject, ScriptRefresh, JObject> Run;
        }

        private static JObject StringArgument(string description)
        {
            return new JObject { ["type"] = "string", ["description"] = description };
        }

        // The import dialog's sheet (SpriteSheet), for the sprite tools
        private static JObject CellsArgument(string description)
        {
            return new JObject
            {
                ["type"] = "object",
                ["properties"] = new JObject
                {
                    ["x"] = new JObject { ["type"] = "integer", ["minimum"] = 0 },
                    ["y"] = new JObject { ["type"] = "integer", ["minimum"] = 0 },
                    ["width"] = new JObject { ["type"] = "integer", ["minimum"] = 1 },
                    ["height"] = new JObject { ["type"] = "integer", ["minimum"] = 1 },
                    ["count"] = new JObject { ["type"] = "integer", ["minimum"] = 1 },
                    ["marginX"] = new JObject { ["type"] = "integer", ["minimum"] = 0 },
                    ["marginY"] = new JObject { ["type"] = "integer", ["minimum"] = 0 },
                    ["direction"] = new JObject { ["type"] = "string", ["enum"] = new JArray("Right", "Down") },
                },
                ["required"] = new JArray("x", "y", "width", "height", "count"),
                ["description"] = description,
            };
        }

        // A list of rectangles of a picture, for the sprite tools
        private static JObject RectanglesArgument(string description)
        {
            return new JObject
            {
                ["type"] = "array",
                ["items"] = new JObject
                {
                    ["type"] = "object",
                    ["properties"] = new JObject
                    {
                        ["x"] = new JObject { ["type"] = "integer", ["minimum"] = 0 },
                        ["y"] = new JObject { ["type"] = "integer", ["minimum"] = 0 },
                        ["width"] = new JObject { ["type"] = "integer", ["minimum"] = 1 },
                        ["height"] = new JObject { ["type"] = "integer", ["minimum"] = 1 },
                    },
                    ["required"] = new JArray("x", "y", "width", "height"),
                },
                ["description"] = description,
            };
        }

        private static JObject TransparencyArgument(string absent)
        {
            return new JObject
            {
                ["type"] = "string",
                ["enum"] = new JArray(Enum.GetNames(typeof(SpriteImportTransparency)).Cast<object>().ToArray()),
                ["description"] = "Which color is transparent, as in the import dialog: a corner (TopLeft, BottomLeft, TopRight, " +
                    "BottomRight) makes the color of that corner's pixel transparent; LeaveAsIs keeps the pixels as they are (the " +
                    "color 255, 0, 255 is AGS's transparent color); " +
                    "NoTransparency makes every pixel opaque; the palette choices are for 8-bit sprites. " + absent,
            };
        }

        private static readonly string PathDescription =
            "The path of an object, as list gives it: Settings, Characters/cEgo, GUIs/gMain/Controls/btnOk, " +
            "Rooms/1/Hotspots/hDoor, and an object's custom properties Characters/cEgo/Properties. An element is named by its " +
            "script name or by its ID.";

        private static readonly Tool[] Tools =
        {
            new Tool
            {
                Name = "get_state",
                Title = "Project state",
                Description = "Returns the state of the project open in the editor: its folder, game file name and title, " +
                    "whether the game runs, the documents with unsaved changes (unsaved; a room as room <N>, also one " +
                    "changed in the room editor; acsprset.spr when sprites changed), the last ten changes, whether undo and redo " +
                    "can run and the change that redo would make again (nextRedo), the files changed on disk since the editor " +
                    "read or wrote them (changedOnDisk: Game.agf and the dialogs' .xml files), the scripts and rooms changed in " +
                    "the editor and on disk (conflicts; a room by its data.xml), the scripts that could not be read again, and " +
                    "what was read again before this call (scriptsReadAgain, roomsReadAgain; historyCut with historyCutNote when " +
                    "that cut the undo history). unsaved follows the changes since the last save, not a comparison with the " +
                    "files: after an undo past a save a document is listed though it may equal its file. save_all can " +
                    "save when changedOnDisk and conflicts are empty.",
                ReadOnly = true,
                Run = GetState,
            },
            new Tool
            {
                Name = "list",
                Title = "List objects",
                Description = "Lists the children of a path as a table: columns names the columns, and each row of rows is one " +
                    "child. With no path: the roots, which are objects (Settings, DefaultSetup, LipSync) or lists (Characters, " +
                    "InventoryItems, GUIs, Views, Dialogs, Cursors, Fonts, AudioClips, AudioClipTypes, Sprites, Palette, " +
                    "TextParser, GlobalVariables, PropertySchema, Translations, Rooms, Scripts, ScriptModules, Folders: the " +
                    "folders of the lists kept in " +
                    "folders, Folders/Characters/Town). For a list: its elements; for a folder: its folders. For an element: its own lists (a GUI's Controls, a " +
                    "view's Loops, a loop's Frames, a dialog's Options, a room's Objects, Hotspots, Regions, WalkableAreas and WalkBehinds) and, " +
                    "where it has custom properties, its child object Properties. The columns are path; type when the children " +
                    "differ in type (otherwise the result gives it once, as entryType; Collection is a list); id, name and " +
                    "folder where a child has one (folder: the names of the element's folders from the top down, joined with " +
                    "/); then the names given in properties, with each child's values of those properties as get gives them, " +
                    "so that one call reads a list (list Rooms/13/Objects with [\"DisplayName\",\"StartX\",\"StartY\"]; list Sprites " +
                    "with [\"Width\",\"Height\"]). A cell is null where the child has no such value. A name that a child does not " +
                    "have, an event (get gives events) and a property that cannot be read are named once in notes, not an " +
                    "error. A path uses an element's script name, or its ID when it has none; a path with IDs is taken too " +
                    "(Characters/0, GUIs/2/Controls/1), and so is the name a script uses where it differs from the script name " +
                    "(Views/VWALK, Fonts/eFontNormal, Cursors/eModeWalkto, AudioClipTypes/eAudioTypeMusic). A room is named by " +
                    "its number; the list of Rooms reads no room's file, and a path into a room reads its data.xml at its " +
                    "first use. A long list comes in parts: offset and limit choose the part, total counts all the children, " +
                    "and cut says that more follow.",
                ReadOnly = true,
                Properties = new JObject
                {
                    ["path"] = StringArgument("The path to list; left out or empty for the roots."),
                    ["offset"] = new JObject { ["type"] = "integer", ["minimum"] = 0, ["description"] = "The first entry to give, from 0." },
                    ["limit"] = new JObject { ["type"] = "integer", ["minimum"] = 1, ["maximum"] = MAX_LIMIT,
                        ["description"] = "The most entries to give, " + DEFAULT_LIMIT + " when left out." },
                    ["properties"] = new JObject
                    {
                        ["type"] = "array",
                        ["items"] = new JObject { ["type"] = "string" },
                        ["description"] = "The names of properties, as describe gives them, whose values become columns; left " +
                            "out for none.",
                    },
                },
                Run = List,
            },
            new Tool
            {
                Name = "describe",
                Title = "Describe an object's properties",
                Description = "Describes the properties of the object at a path as the editor's property grid shows them: for " +
                    "each its name (for get and set), display name, category, description and type, whether it is read-only, " +
                    "its allowed values where it has a list, and whether set takes it (settable; refusal says why not). With " +
                    "properties, an array of names, only those are described; a single name gives its whole list of allowed " +
                    "values, where otherwise a list of more than " + ALLOWED_VALUES_LIMIT +
                    " is cut to its first " + ALLOWED_VALUES_LIMIT +
                    " (allowedValuesCount, allowedValuesCut). kind says what a number or a text is (color, sprite, view, list, " +
                    "function, text, file, fontsize, resolution, buildtargets, date, child or event), and kindNotes says, once a " +
                    "kind in the result, what set takes for it; a property with a note of its own has kindNote. hiddenNow " +
                    "marks a property that the grid " +
                    "does not show for the object's present state (MovementSpeedX while UniformMovementSpeed is true); get and " +
                    "set take it as any other. The rows of the grid's Events tab follow, marked tab Events: ScriptModule (the " +
                    "script of the handlers of a character, an inventory item or a GUI) and each event, with the kind event: " +
                    "the signature of its handler (function cEgo_Look(Character *theCharacter, CursorMode mode)), its " +
                    "parameters, its defaultName (null for an object without a script name), its scriptFile, whether that " +
                    "script has a function of the default name (scriptHasDefaultHandler) and whether it has the function the " +
                    "event runs (scriptHasFunction, null when it runs none); a function is found by its name, the parameters " +
                    "are not compared. An event named like a property of the object is named event:<name>. An object's custom " +
                    "properties are described at its path with /Properties added (the owner's property Properties, kind child, " +
                    "names that path): each with its type, description and default from the game's custom property schema, " +
                    "the list PropertySchema (or the editor's Custom Properties, Edit Schema...); when the schema applies none, " +
                    "the list is empty and note says so.",
                ReadOnly = true,
                Properties = new JObject
                {
                    ["path"] = StringArgument(PathDescription),
                    ["properties"] = new JObject
                    {
                        ["type"] = "array",
                        ["items"] = new JObject { ["type"] = "string" },
                        ["description"] = "The names of the properties and events to describe, as describe gives them; left " +
                            "out for all. A single name gives its whole list of allowed values.",
                    },
                },
                Required = new[] { "path" },
                Run = Describe,
            },
            new Tool
            {
                Name = "get",
                Title = "Get property values",
                Description = "Returns the values of the properties of the object at a path: all of them (those hidden now and " +
                    "the events too), or those named in properties. A value is what the editor's property grid shows and set " +
                    "takes back: a number, a boolean or a text as it is, another type as its text (a color as \"R; G; B\", or a " +
                    "palette index in a game of 256 colors; a size; an entry of a list; a date in ISO 8601). A text never set " +
                    "is null, which is not the empty text. An event's value is the name of the function it runs, null when it " +
                    "runs none. The property Properties is the path of the object's custom properties; get of that path gives " +
                    "each one's value (the schema's default when none is stored; a stored value that does not read as its type " +
                    "is given as stored, with a note in notes). When the schema applies none to the object, values is empty " +
                    "and note says so.",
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
                Name = "picture",
                Title = "Picture of sprites",
                Description = "Shows sprites as an image: a PNG of a sheet, each sprite with its number above it, over a gray " +
                    "checker where it is transparent, enlarged by a whole scale. Give sprites (numbers or script names) or " +
                    "folder (a folder as list Sprites gives it, \"\" for the root; its own sprites, by number), not both. A page " +
                    "holds at most 200 sprites; page gives the next ones. Left out, scale enlarges small sprites where they fit. " +
                    "The result is a text that says what the image holds (page, pages, scale, columns), the image, and a legend: " +
                    "the numbers row by row, a script name beside its number, and the sprites drawn smaller to fit their cell. " +
                    "Read only: it changes no file and no undo history.",
                ReadOnly = true,
                NeedsSprites = true,
                Properties = new JObject
                {
                    ["sprites"] = new JObject
                    {
                        ["type"] = "array",
                        ["items"] = new JObject { ["type"] = new JArray("integer", "string") },
                        ["description"] = "The sprites to draw, in this order: numbers or script names, as in [12, \"GFX_BTN_A\"].",
                    },
                    ["folder"] = StringArgument("A sprite folder as list Sprites gives it in its folder column (Characters/Ego), " +
                        "\"\" for the root: its own sprites, not its subfolders'."),
                    ["scale"] = new JObject { ["type"] = "integer", ["minimum"] = 1, ["maximum"] = SPRITE_SCALE_MAX,
                        ["description"] = "The sprites' pixels drawn this many times larger, lowered where a cell would not fit; " +
                            "chosen when left out." },
                    ["page"] = new JObject { ["type"] = "integer", ["minimum"] = 1, ["description"] = "The page, from 1; 1 when left out." },
                },
                Run = Picture,
            },
            new Tool
            {
                Name = "set",
                Title = "Set property values",
                Description = "Sets properties of the object at a path: values maps property names, as describe gives them, to " +
                    "new values. A value is a string, a number, a boolean or null: a property with a list takes one of its " +
                    "allowed values, a property of another type its text as get gives it, a text property (type String) a JSON " +
                    "string only (\"5\", not 5), and null puts a text back to never set where describe marks it nullable; " +
                    "describe's kindNotes say what each kind takes. A color takes \"R; G; B\" or \"R; G; B; A\", \"#RRGGBB\", " +
                    "\"0xAARRGGBB\" or \"0\" for transparent; digits alone are hexadecimal RRGGBB. " +
                    "The values are written in the call's order, as if typed into the grid, those of the properties hidden " +
                    "when the call starts (hiddenNow) written after the others, so that a switch and the value it shows go in " +
                    "one call (UniformMovementSpeed false with MovementSpeedX 4). They change together, as one step that undo " +
                    "takes back, or none changes: a refused value (a script name already used, a text that is no color, a " +
                    "property that set does not take, a view or sprite number that the game does not have) changes nothing, " +
                    "and the result says why. Some properties do more: a button's image gives the button the sprite's size; a " +
                    "dialog's ScriptName moves its two files (Dialogs/<name>.xml and .dasc) at once, as the property grid " +
                    "does, undo moves them back, and a name whose files would land on a file already on disk is refused; a script " +
                    "module's or a translation's Name and an audio clip's SourceFileName move or copy files at save_all. An " +
                    "event takes a function's name, also one that the script lacks. Custom properties are set at the object's " +
                    "path with /Properties added: a Boolean takes true or false, a Number a whole number, a Text any text; a " +
                    "value equal to the schema's default is not stored. Returns each changed property with its old value and " +
                    "the value it has now, which a setter may have kept in its range (an opacity of 300 is 255); hiddenNow " +
                    "marks one that the object's state hides after the call (stored, without effect until the switch changes); " +
                    "an event linked to a function has its scriptFile and scriptHasFunction (by name: the parameters are not " +
                    "compared). When nothing changed, the result says so (unchanged) and gives what the properties hold " +
                    "(values). alsoChanged lists the other properties of the same object that the change moved (a button's " +
                    "Width and Height after a new image); other objects that a change moves (the z-order of a GUI's other " +
                    "controls) are not listed. Also returns the documents with unsaved changes: the change stays in the " +
                    "editor's memory until save_all.",
                Properties = new JObject
                {
                    ["path"] = StringArgument(PathDescription),
                    ["values"] = new JObject
                    {
                        ["type"] = "object",
                        ["additionalProperties"] = new JObject { ["type"] = new JArray("string", "number", "boolean", "null") },
                        ["description"] = "The new values by property name, for example {\"AnimationDelay\": 5, \"DisplayName\": " +
                            "\"Roger\"}.",
                    },
                },
                Required = new[] { "path", "values" },
                Idempotent = true,
                Run = Set,
            },
            new Tool
            {
                Name = "import_sprites",
                Title = "Import sprites",
                Description = "Imports sprites from a picture file (its first frame), as the sprite manager's import does, into a " +
                    "sprite folder; folders of the path that are missing are made. The whole picture makes one sprite; cells " +
                    "(the import dialog's sheet: cells from x, y, to the right and wrapping, or down) or rects make one sprite " +
                    "each, in order, with the lowest free numbers. names gives each new sprite a script name, which the scripts " +
                    "can use for its number. All or nothing: a file that is no picture, a rectangle outside it, a name in use " +
                    "or too many sprites changes nothing. Returns the sprites made (number, name, size), the folder and whether " +
                    "it was made; picture shows them. The sprites stay in the editor's memory until save_all writes them " +
                    "(acsprset.spr and Game.agf); one undo takes the whole call back.",
                Properties = new JObject
                {
                    ["file"] = StringArgument("The picture file, absolute or relative to the project's folder."),
                    ["folder"] = StringArgument("The sprite folder as list Sprites names it (Characters/Ego), \"\" for the root."),
                    ["cells"] = CellsArgument("count cells of width by height from x, y, marginX and marginY apart; direction " +
                        "Right (the default) or Down."),
                    ["rects"] = RectanglesArgument("The rectangles of the picture, one sprite each."),
                    ["names"] = new JObject
                    {
                        ["type"] = "array",
                        ["items"] = new JObject { ["type"] = new JArray("string", "null") },
                        ["description"] = "A script name for each sprite made, in order; null or \"\" for none. Stored in upper case.",
                    },
                    ["transparency"] = TransparencyArgument("Left out: LeaveAsIs."),
                },
                Required = new[] { "file", "folder" },
                NeedsSprites = true,
                Run = ImportSprites,
            },
            new Tool
            {
                Name = "replace_sprites",
                Title = "Replace sprites",
                Description = "Replaces the pixels of sprites with a picture file (its first frame), as the sprite manager's " +
                    "replace does. One sprite and neither cells nor rects: the whole picture; otherwise each sprite, in order, " +
                    "takes one rectangle of cells or rects (as import_sprites takes them). A sprite keeps its number, name and " +
                    "folder; its size follows the picture. What uses the sprite keeps its own size: a button with that image " +
                    "keeps its width and height, a view's largest frame follows. All or nothing: checked before anything " +
                    "changes. Returns each sprite's new and old size. The pixels stay in the editor's memory until save_all " +
                    "writes them (acsprset.spr and Game.agf); one undo takes the whole call back.",
                Properties = new JObject
                {
                    ["sprites"] = new JObject
                    {
                        ["type"] = "array",
                        ["items"] = new JObject { ["type"] = new JArray("integer", "string") },
                        ["description"] = "The sprites to replace, in order: numbers or script names, each once.",
                    },
                    ["file"] = StringArgument("The picture file, absolute or relative to the project's folder."),
                    ["cells"] = CellsArgument("A sheet's cells, as import_sprites takes them: one for each sprite."),
                    ["rects"] = RectanglesArgument("The rectangles of the picture, one for each sprite."),
                    ["transparency"] = TransparencyArgument("Left out: each sprite's own choice, which the result gives."),
                },
                Required = new[] { "sprites", "file" },
                NeedsSprites = true,
                Run = ReplaceSprites,
            },
            new Tool
            {
                Name = "create",
                Title = "Create elements",
                Description = "Makes elements as the editor's New does (its defaults, the next ID, the first free script name), at " +
                    "the end of the list or folder, then sets their values as set does. All or nothing, one step that undo takes " +
                    "back; unsaved until save_all, which writes the files of a new dialog, script module, translation or room. Returns " +
                    "each one's path, id, name, type and set's changes.",
                Properties = new JObject
                {
                    ["path"] = StringArgument("The list, as list gives it: Characters, InventoryItems, GUIs, a GUI's Controls " +
                        "(GUIs/gMain/Controls), Views, a view's Loops (Views/VWALK/Loops), a loop's Frames (Views/VWALK/Loops/0/Frames), " +
                        "a room's Objects (Rooms/3/Objects), Cursors, AudioClipTypes, TextParser (a word in a new word group), a " +
                        "dialog's Options (Dialogs/dMerchant/Options; the dialog's script, a file, gets no @N entry point), " +
                        "GlobalVariables, PropertySchema (the custom properties), Dialogs, ScriptModules (a header and a " +
                        "script, at the top of the folder), Translations, AudioClips (without a source; set SourceFileName), Rooms (a " +
                        "blank room of the game's size, its number the first free one from 1, its background black and its masks " +
                        "empty)."),
                    ["type"] = StringArgument("For GUIs: NormalGUI or TextWindowGUI. For a GUI's Controls: GUIButton, GUILabel, " +
                        "GUITextBox, GUIListBox, GUISlider or GUIInventory, made at 0, 0, 40 by 20. Left out for the other lists."),
                    ["folder"] = StringArgument("For Characters, InventoryItems, GUIs, Views and Rooms: a folder as list gives it; left out " +
                        "or \"\" for the root."),
                    ["values"] = new JObject
                    {
                        ["type"] = new JArray("object", "array"),
                        ["items"] = new JObject { ["type"] = "object" },
                        ["description"] = "The element's values as set takes them; an array of them makes one element each. Left " +
                            "out: one element with its defaults.",
                    },
                },
                Required = new[] { "path" },
                Run = Create,
            },
            new Tool
            {
                Name = "delete",
                Title = "Delete an element",
                Description = "Deletes an element of a list that create takes: those above it get the next lower ID (not views). " +
                    "Refused where the editor refuses: the player, a view in use, a built-in cursor, an audio type in use, the " +
                    "global script. One undo step puts it back; save_all removes its files, kept for an undo. Returns " +
                    "renumbered: how many got a new ID.",
                Properties = new JObject
                {
                    ["path"] = StringArgument("The element: Characters/cGuard, Views/VGUARD/Loops/0/Frames/2, Rooms/5 (the characters " +
                        "that start in a room deleted start in none; charactersWithoutRoom names them)."),
                },
                Required = new[] { "path" },
                Run = Delete,
            },
            new Tool
            {
                Name = "undo",
                Title = "Undo the last change",
                Description = "Takes back the last change (made with set or by a build, or made again with redo) and returns its " +
                    "description and the documents with unsaved changes; the editor's File menu has the same Undo and Redo, on " +
                    "the same changes. An undo after save_all leaves the document unsaved again. It is refused, as an error that " +
                    "names the property and writes nothing, when a property of that change was changed since (in the editor's " +
                    "windows, or by a later change that was not undone): undo would write over that edit.",
                Run = Undo,
            },
            new Tool
            {
                Name = "redo",
                Title = "Redo the change undone",
                Description = "Makes again the last change that undo took back and returns its description and the documents " +
                    "with unsaved changes. A set after an undo drops the changes that could be made again. It is refused as " +
                    "undo is, when a property of that change was changed since the undo.",
                Run = Redo,
            },
            new Tool
            {
                Name = "save_all",
                Title = "Save the project",
                Description = "Saves the project as the editor's Save command does: Game.agf, the dialogs' files, the data.xml " +
                    "of each room the editor holds with changes (open in its room editor or not), the scripts changed in the " +
                    "editor and the rest of what the editor holds. It first reads again the scripts and the unchanged rooms " +
                    "that changed on disk. It refuses, with an error that names the file and says how to clear it, when " +
                    "Game.agf, a dialog's .xml file, or a script or a room's data.xml that also changed in the editor, has " +
                    "changed on disk since the editor read or wrote it: the save would write over that change (a file that " +
                    "holds exactly what the save would write has not changed). A room with a script name that the room or the " +
                    "game uses already is not saved. Returns whether the project was saved, the editor's messages and the " +
                    "documents with unsaved changes; a refusal, and a save that did not happen, is an error result (isError).",
                Idempotent = true,
                Run = SaveAll,
            },
            new Tool
            {
                Name = "build",
                Title = "Build the game",
                Description = "Saves the project, then builds the game as the editor's Build EXE command does (compile is " +
                    "the quick check, without the build targets); rebuild true builds everything again. Returns whether the " +
                    "build succeeded and its messages, each with its kind (error, warning, information or message), its " +
                    "text, and the file and line where it has them. A build that ran and " +
                    "found errors is a result with succeeded false; isError is for a build that could not run. Before the " +
                    "build tool runs, the build deletes the built game of each selected platform (the game's .ags data file, " +
                    "with the Windows .exe and the Linux start script): after a build that fails, the last built game is gone " +
                    "until a build succeeds. Refused while the game runs from the editor, and where save_all refuses, since it " +
                    "saves first. A build links event handlers in the whole project, not only those of what you changed: every " +
                    "empty event whose script has a function of the event's default name gets that function. The links of the " +
                    "game's objects and of the room open in the room editor are one change that undo takes back (\"Link N event " +
                    "handlers\"); the links in the other rooms are written into those rooms' data.xml at once, and undo does " +
                    "not take them back. Each link is an information message of the result; a project built for the first time " +
                    "by this editor may get many, in rooms you did not touch.",
                Properties = new JObject
                {
                    ["rebuild"] = new JObject { ["type"] = "boolean", ["description"] = "Build everything again; false when left out." },
                },
                Run = (frontEnd, arguments, refresh) => Build(frontEnd, "a build", "Not built",
                    () => frontEnd.Build(arguments["rebuild"] != null && (bool)arguments["rebuild"])),
            },
            new Tool
            {
                Name = "compile",
                Title = "Compile the game",
                Description = "Saves the project, then compiles the game as the editor does before it runs it (Run, F5), " +
                    "without running it: the scripts and the rooms that changed since the last build are compiled again, and " +
                    "the game data and the rooms go into the project's _Debug folder. The sprites, audio and speech are not " +
                    "packed and no build target is touched: the built game in Compiled stays as it is. Use it to see whether " +
                    "the game compiles, and build for the game to give out. It returns what build returns, refuses what build " +
                    "refuses, and links event handlers as build does.",
                Run = (frontEnd, arguments, refresh) => Build(frontEnd, "a compile", "Not compiled", frontEnd.BuildForRun),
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
            if (tool.NeedsSprites && frontEnd.Sprites == null)
            {
                return ErrorResult(NO_SPRITE_STORE);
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
            if (refresh != null)
            {
                WithRefresh(result, refresh, frontEnd.Game);
            }
            return result;
        }

        // What a result says of the history cut by a room read again
        private const string HISTORY_CUT =
            "The undo history was cut: a room read again from its data.xml had a change in it (one already undone, that redo could " +
            "make again, counts too). The changes made so far stay; they can no longer be undone or redone.";

        // The result with the scripts and the rooms that the call's refresh read again, the cut of the history with its
        // sentence, and the documents in conflict: members of the structured result, which a client may show alone
        // (get_state has the lists always), or texts after an error's own (no conflicts there)
        private static void WithRefresh(JObject result, ScriptRefresh refresh, Game game)
        {
            JObject structured = result["structuredContent"] as JObject;
            JArray content = (JArray)result["content"];
            if (structured == null)
            {
                if (refresh.ReadAgain.Count > 0)
                {
                    content.Add(Text("Scripts read again before the call: " + string.Join(", ", ScriptsReadAgain(refresh)) + "."));
                }
                if (refresh.RoomsReadAgain.Count > 0)
                {
                    content.Add(Text("Rooms read again before the call: " + string.Join(", ", RoomsReadAgain(refresh, game)) + "."));
                }
                if (refresh.HistoryCut)
                {
                    content.Add(Text(HISTORY_CUT));
                }
                return;
            }
            if (refresh.ReadAgain.Count > 0 && structured["scriptsReadAgain"] == null)
            {
                structured["scriptsReadAgain"] = ScriptsReadAgain(refresh);
            }
            if (refresh.RoomsReadAgain.Count > 0 && structured["roomsReadAgain"] == null)
            {
                structured["roomsReadAgain"] = RoomsReadAgain(refresh, game);
            }
            if (refresh.HistoryCut)
            {
                structured["historyCut"] = true;
                structured["historyCutNote"] = HISTORY_CUT;
            }
            if (structured["conflicts"] == null)
            {
                List<string> conflicts = Conflicts(refresh, game);
                if (conflicts.Count > 0)
                {
                    structured["conflicts"] = Strings(conflicts);
                }
            }
            content[0]["text"] = structured.ToString(Formatting.None);
        }

        // The scripts and the rooms (by their data.xml) changed both in the editor and on disk: the scripts as the call's
        // refresh found them, the rooms that the editor holds with changes compared with their files (the refresh compares
        // only those without changes)
        private static List<string> Conflicts(ScriptRefresh refresh, Game game)
        {
            return refresh.Conflicts.Select(s => s.FileName).Concat(ProjectRooms.Conflicts(game)).ToList();
        }

        private static JObject Text(string text)
        {
            return new JObject { ["type"] = "text", ["text"] = text };
        }

        private static JArray ScriptsReadAgain(ScriptRefresh refresh)
        {
            return Strings(refresh.ReadAgain.Select(s => s.FileName));
        }

        // The data.xml of each room read again, as the conflicts name a room
        private static JArray RoomsReadAgain(ScriptRefresh refresh, Game game)
        {
            return Strings(refresh.RoomsReadAgain.Select(number => game.FindRoomByID(number).DataFileName));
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
            string what = "The argument " + name + " of " + toolName;
            // Of one of several types (create's values: an object or an array of them), as the schema of that type
            JArray types = schema["type"] as JArray;
            if (types != null)
            {
                string kind = value.Type.ToString().ToLowerInvariant();
                if (!types.Any(t => (string)t == kind))
                {
                    return what + " is " + string.Join(" or ", types.Select(t => ("aeiou".IndexOf(((string)t)[0]) >= 0 ? "an " : "a ") + t)) + ".";
                }
                var one = (JObject)schema.DeepClone();
                one["type"] = kind;
                return CheckValue(toolName, name, value, one);
            }
            string type = (string)schema["type"];
            switch (type)
            {
                case "string":
                    return value.Type == JTokenType.String ? null : what + " is a string.";
                case "boolean":
                    return value.Type == JTokenType.Boolean ? null : what + " is true or false.";
                case "object":
                    return value.Type == JTokenType.Object ? null : what + " is an object.";
                case "array":
                    // Of the types that the items' schema names: strings, numbers and strings (picture's sprites), strings
                    // and nulls (import_sprites' names), objects (its rects, whose members the tool reads)
                    JToken itemType = schema["items"]?["type"];
                    string[] itemTypes = itemType == null ? new[] { "string" } :
                        itemType.Type == JTokenType.Array ? itemType.Select(t => (string)t).ToArray() : new[] { (string)itemType };
                    if (value.Type != JTokenType.Array || value.Any(item => !itemTypes.Contains(item.Type.ToString().ToLowerInvariant())))
                    {
                        return what + " is an array of " + string.Join(" and ", itemTypes.Select(t => t == "integer" ? "numbers" : t + "s")) + ".";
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

        // The documents that the stack calls unsaved, the held rooms that are modified, also when no command
        // changed them (the room pane), and the sprite file while the sprites are modified (the window's imports too;
        // never in a program without a sprite store)
        private static JArray Unsaved(IProjectFrontEnd frontEnd)
        {
            var documents = new HashSet<ProjectDocument>(frontEnd.Changes.UnsavedDocuments);
            documents.UnionWith(frontEnd.Game.HeldRooms.Values.Where(r => r.Modified).Select(r => ProjectDocument.Room(r.Number)));
            IEnumerable<string> names = documents.Select(d => d.ToString());
            if (frontEnd.Sprites != null && frontEnd.Sprites.Modified)
            {
                names = names.Concat(new[] { ProjectFormat.SPRITE_FILE_NAME });
            }
            return new JArray(names.OrderBy(d => d, StringComparer.Ordinal).Cast<object>().ToArray());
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
            List<string> conflicts = Conflicts(refresh, game);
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
                ["changedOnDisk"] = Strings(ProjectFile.ChangedOnDisk(game, frontEnd.GameFileSections).Where(f => !conflicts.Contains(f))),
                ["conflicts"] = Strings(conflicts),
                ["unreadableScripts"] = Strings(refresh.Unreadable.Select(s => s.FileName)),
                ["scriptsReadAgain"] = ScriptsReadAgain(refresh),
                ["roomsReadAgain"] = RoomsReadAgain(refresh, game),
            });
        }

        private static JObject List(IProjectFrontEnd frontEnd, JObject arguments, ScriptRefresh refresh)
        {
            string path = (string)arguments["path"] ?? string.Empty;
            int offset = arguments["offset"] != null ? (int)arguments["offset"] : 0;
            int limit = arguments["limit"] != null ? (int)arguments["limit"] : DEFAULT_LIMIT;
            string[] names = arguments["properties"] != null ? arguments["properties"].Select(p => (string)p).ToArray() : null;
            EntityChildren children = EntityPaths.Children(frontEnd.Game, path, offset, limit);
            // What was left out of the values, or given as stored, by property name (an element that cannot be
            // opened by its path): the first reason, and the count of the entries
            var notes = new Dictionary<string, KeyValuePair<string, int>>();
            Action<string, string> note = (key, reason) =>
            {
                KeyValuePair<string, int> noted;
                notes[key] = notes.TryGetValue(key, out noted) ? new KeyValuePair<string, int>(noted.Key, noted.Value + 1) :
                    new KeyValuePair<string, int>(reason, 1);
            };
            // The values of each child that is an object and can be opened, else null
            var values = new List<JObject>();
            foreach (EntityEntry entry in children.Entries)
            {
                JObject read = null;
                if (names != null && entry.TypeName != EntityPaths.COLLECTION_TYPE_NAME)
                {
                    object target = null;
                    try
                    {
                        target = EntityPaths.Resolve(frontEnd.Game, entry.Path);
                    }
                    catch (AGSEditorException ex)
                    {
                        // A room whose data.xml is missing
                        note(entry.Path, "No values: " + ex.Message);
                    }
                    if (target != null)
                    {
                        read = ValuesForList(target, entry.Path, names, note);
                    }
                }
                values.Add(read);
            }
            // The type of every child, given once, when they have one; else a column
            string entryType = children.Entries.Select(e => e.TypeName).Distinct().Count() == 1 ? children.Entries.First().TypeName : null;
            // The columns, each with its cell of a child (null for none): those that a child has a value for
            var columns = new List<KeyValuePair<string, Func<EntityEntry, JObject, JToken>>>();
            Action<string, bool, Func<EntityEntry, JObject, JToken>> column = (name, some, cell) =>
            {
                if (some)
                {
                    columns.Add(new KeyValuePair<string, Func<EntityEntry, JObject, JToken>>(name, cell));
                }
            };
            column("path", true, (e, v) => e.Path);
            column("type", entryType == null && children.Entries.Count > 0, (e, v) => e.TypeName);
            column("id", children.Entries.Any(e => e.ID.HasValue), (e, v) => e.ID.HasValue ? (JToken)e.ID.Value : null);
            column("name", children.Entries.Any(e => !string.IsNullOrEmpty(e.Name)), (e, v) => string.IsNullOrEmpty(e.Name) ? null : (JToken)e.Name);
            column("folder", children.Entries.Any(e => !string.IsNullOrEmpty(e.Folder)), (e, v) => string.IsNullOrEmpty(e.Folder) ? null : (JToken)e.Folder);
            foreach (string name in (names ?? new string[0]).Distinct())
            {
                column(name, values.Any(v => v != null && v[name] != null), (e, v) => v != null ? v[name] : null);
            }
            var rows = new JArray();
            for (int i = 0; i < children.Entries.Count; i++)
            {
                rows.Add(new JArray(columns.Select(c => c.Value(children.Entries[i], values[i]) ?? JValue.CreateNull()).ToArray()));
            }
            var result = new JObject
            {
                ["path"] = path,
                ["offset"] = children.Offset,
                ["total"] = children.Total,
                ["cut"] = children.Cut,
            };
            if (entryType != null)
            {
                result["entryType"] = entryType;
            }
            result["columns"] = Strings(columns.Select(c => c.Key));
            result["rows"] = rows;
            if (notes.Count > 0)
            {
                var noted = new JObject();
                foreach (KeyValuePair<string, KeyValuePair<string, int>> each in notes)
                {
                    noted[each.Key] = each.Value.Key + (each.Value.Value > 1 ? " (" + each.Value.Value + " entries)" : string.Empty);
                }
                result["notes"] = noted;
            }
            return Result(result);
        }

        // The values that list gives of an element: the named properties as get gives them, but a name the element does
        // not have, an event and a property that cannot be read, which are noted
        private static JObject ValuesForList(object target, string path, IEnumerable<string> names, Action<string, string> note)
        {
            var values = new JObject();
            foreach (string name in names)
            {
                PropertyDescriptor descriptor;
                try
                {
                    descriptor = PropertyAccess.Find(target, name);
                }
                catch (AGSEditorException ex)
                {
                    note(name, "Left out where an element does not have it: " + ex.Message);
                    continue;
                }
                if (GameObjectEvents.IsEvent(descriptor))
                {
                    note(name, "Left out: an event, which list does not give; get gives an object's events.");
                    continue;
                }
                try
                {
                    string unreadable;
                    values[name] = ValueAsGetGivesIt(target, path, descriptor, name, out unreadable);
                    if (unreadable != null)
                    {
                        note(name, "Given as stored where it does not read under its type: " + path + ": " + unreadable);
                    }
                }
                catch (Exception ex)
                {
                    note(name, "Left out where it cannot be read: " + path + ": " + ex.Message);
                }
            }
            return values;
        }

        private static JObject Describe(IProjectFrontEnd frontEnd, JObject arguments, ScriptRefresh refresh)
        {
            string path = (string)arguments["path"];
            string[] names = arguments["properties"] != null ? arguments["properties"].Select(p => (string)p).ToArray() : null;
            object target = EntityPaths.Resolve(frontEnd.Game, path);
            IReadOnlyList<PropertyDescription> described = PropertyAccess.Describe(target);
            foreach (string name in (names ?? new string[0]).Where(n => !described.Any(p => p.Name == n)))
            {
                // Throws for a property the grid never shows; another name of one it shows (event:OnAnyClick) is refused too
                PropertyAccess.Find(target, name);
                throw new AGSEditorException(name + " is not a name that describe gives to a property or an event of this " +
                    target.GetType().Name + "; describe without properties gives every name.");
            }
            // A single name gives its whole list of allowed values
            bool wholeLists = names != null && names.Length == 1;
            var properties = new JArray();
            // The note of each kind, once
            var kindNotes = new JObject();
            // The script of the events' handlers, its functions made current once, at the first event
            var handlerScript = new Lazy<Script>(() => HandlerScriptMadeCurrent(frontEnd, target));
            foreach (PropertyDescription property in described.Where(p => names == null || names.Contains(p.Name)))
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
                    string kindNote = PropertyAccess.KindNote(property.Kind);
                    if (kindNote != null)
                    {
                        kindNotes[property.Kind] = kindNote;
                    }
                    if (property.KindNote != kindNote)
                    {
                        // A property that says more than its kind
                        item["kindNote"] = property.KindNote;
                    }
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
                    item["signature"] = ToJson(property.Event.Signature);
                    item["parameters"] = property.Event.Parameters;
                    item["defaultName"] = ToJson(property.Event.DefaultName);
                    item["scriptHasDefaultHandler"] = property.Event.DefaultName != null && HasFunction(handlerScript.Value, property.Event.DefaultName);
                    WithHandlerScript(item, property.Event.ScriptFile, handlerScript.Value, PropertyAccess.Get(target, property.Name) as string);
                }
                if (property.StandardValues != null && (wholeLists || property.StandardValues.Count <= ALLOWED_VALUES_LIMIT))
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
            var result = new JObject { ["path"] = path, ["type"] = target.GetType().Name, ["kindNotes"] = kindNotes, ["properties"] = properties };
            if (properties.Count == 0)
            {
                WithNoCustomPropertiesNote(result, frontEnd.Game, path, target);
            }
            return Result(result);
        }

        // An object's custom properties to which the schema applies none: the result says so (note), rather than give an
        // empty list without a word
        private static void WithNoCustomPropertiesNote(JObject result, Game game, string path, object target)
        {
            if (target is CustomProperties)
            {
                result["note"] = "The game's custom property schema applies no property to a " + EntityPaths.PropertiesOwner(game, path).GetType().Name +
                    ": it has none, or none that applies to this kind of object. " + PropertyAccess.SCHEMA_SENTENCE;
            }
        }

        // The script has the function, as its autocomplete data knows it
        private static bool HasFunction(Script script, string function)
        {
            return script != null && script.AutoCompleteData.Populated && script.AutoCompleteData.FindFunction(function) != null;
        }

        // The script of the object's event handlers (EventLinks.HandlerScript) with its functions made current, or null
        private static Script HandlerScriptMadeCurrent(IProjectFrontEnd frontEnd, object target)
        {
            Script script = EventLinks.HandlerScript(frontEnd.Game, target);
            if (script != null)
            {
                frontEnd.MakeScriptDataCurrent(script);
            }
            return script;
        }

        // What describe gives of each event and set of each event it links: the script file of the handlers, and whether that
        // script has the function the event runs (null when it runs none)
        private static void WithHandlerScript(JObject item, string scriptFile, Script handlerScript, string function)
        {
            item["scriptFile"] = scriptFile;
            item["scriptHasFunction"] = string.IsNullOrEmpty(function) ? JValue.CreateNull() : (JToken)HasFunction(handlerScript, function);
        }

        private static JObject Get(IProjectFrontEnd frontEnd, JObject arguments, ScriptRefresh refresh)
        {
            string path = (string)arguments["path"];
            object target = EntityPaths.Resolve(frontEnd.Game, path);
            PropertyAccess.CheckEventNames(target);
            IEnumerable<string> names = arguments["properties"] != null ?
                arguments["properties"].Select(p => (string)p) :
                PropertyAccess.Describe(target).Select(p => p.Name);
            var result = new JObject { ["path"] = path };
            WithValues(result, target, path, names);
            if (!result["values"].HasValues && arguments["properties"] == null)
            {
                WithNoCustomPropertiesNote(result, frontEnd.Game, path, target);
            }
            return Result(result);
        }

        // The result with the values of the named properties as get gives them (values), and why a custom property's value is
        // given as stored (notes), when one is: get's, and what an unchanged set gives
        private static void WithValues(JObject result, object target, string path, IEnumerable<string> names)
        {
            var values = new JObject();
            var notes = new JObject();
            foreach (string name in names)
            {
                string unreadable;
                values[name] = ValueAsGetGivesIt(target, path, PropertyAccess.Find(target, name), name, out unreadable);
                if (unreadable != null)
                {
                    notes[name] = unreadable;
                }
            }
            result["values"] = values;
            if (notes.Count > 0)
            {
                result["notes"] = notes;
            }
        }

        // A property's value as get gives it: for the owner's Properties the path of its custom properties, else the
        // grid's value; unreadable is why a custom property's value is its stored text (PropertyAccess.Unreadable), or null
        private static JToken ValueAsGetGivesIt(object target, string path, PropertyDescriptor descriptor, string name, out string unreadable)
        {
            unreadable = PropertyAccess.Unreadable(target, descriptor);
            return PropertyAccess.KindOf(descriptor) == PropertyAccess.KIND_CHILD ? ChildPath(path) : ToJson(PropertyAccess.Get(target, name));
        }

        // The path of the custom properties of the object at the path
        private static string ChildPath(string path)
        {
            return (path ?? string.Empty).Trim('/') + "/" + PropertyAccess.CUSTOM_PROPERTIES;
        }

        // The sprites of the numbers or script names, or of a folder as list Sprites names it, as a picture of the store:
        // a text that says what it holds, the image, the legend; no structured content, which would hide the texts
        private static JObject Picture(IProjectFrontEnd frontEnd, JObject arguments, ScriptRefresh refresh)
        {
            Game game = frontEnd.Game;
            JToken sprites = arguments["sprites"];
            JToken folder = arguments["folder"];
            if ((sprites == null) == (folder == null))
            {
                return ErrorResult("picture takes either sprites or folder, " + (sprites == null ? "and neither was given." : "not both."));
            }
            var numbers = new List<int>();
            string what;
            if (sprites != null)
            {
                var listed = new HashSet<int>();
                foreach (JToken item in sprites)
                {
                    // As the path Sprites/<item> finds it, which names what it does not find
                    Sprite sprite = EntityPaths.Resolve(game, "Sprites/" + (string)item) as Sprite;
                    if (sprite == null)
                    {
                        return ErrorResult("The project has no sprite " + (string)item + ".");
                    }
                    if (listed.Add(sprite.Number))
                    {
                        numbers.Add(sprite.Number);
                    }
                }
                if (numbers.Count == 0)
                {
                    return ErrorResult("sprites is empty: give the numbers or script names of the sprites to draw.");
                }
                if (numbers.Count == 1)
                {
                    what = "Sprite " + numbers[0];
                }
                else if (numbers.Count <= 3)
                {
                    what = "Sprites " + string.Join(", ", numbers.Take(numbers.Count - 1)) + " and " + numbers.Last();
                }
                else
                {
                    what = "Sprites " + numbers[0] + ", " + numbers[1] + " and " + (numbers.Count - 2) + " more";
                }
            }
            else
            {
                string name = (string)folder;
                string named = name.Length == 0 ? "\"\" (the root)" : name;
                List<EntityEntry> all = EntityPaths.Children(game, "Sprites", 0, int.MaxValue).Entries.ToList();
                numbers = all.Where(e => e.Folder == name).Select(e => e.ID.Value).ToList();
                if (numbers.Count == 0)
                {
                    List<string> folders = all.Select(e => e.Folder.Length == 0 ? "\"\" (the root)" : e.Folder).Distinct()
                        .OrderBy(f => f, StringComparer.Ordinal).ToList();
                    return ErrorResult("The sprite folder " + named + " has no sprites of its own, or there is no such folder. The " +
                        "folders with sprites (" + folders.Count + "): " + string.Join(", ", folders.Take(FOLDERS_LISTED)) +
                        (folders.Count > FOLDERS_LISTED ? " and " + (folders.Count - FOLDERS_LISTED) + " more (list Sprites gives them all)." : "."));
                }
                what = "Folder " + named + ", " + numbers.Count + (numbers.Count == 1 ? " sprite" : " sprites");
            }

            SpritePicture picture = frontEnd.Sprites.Picture(numbers, arguments["scale"] != null ? (int)arguments["scale"] : 0,
                arguments["page"] != null ? (int)arguments["page"] : 1);

            string label = what + ": page " + picture.Page + " of " + picture.Pages + ", " +
                (picture.Count == 1 ? "scale " + picture.Scale + "x, " + picture.Width + " x " + picture.Height + " pixels, no number drawn; " :
                    picture.Numbers.Count + " of " + picture.Count + " on this page, scale " + picture.Scale + "x, " + picture.Columns +
                    (picture.Columns == 1 ? " column, " : " columns, ") + picture.Width + " x " + picture.Height + " pixels; each " +
                    "sprite's number is above it and ") +
                "a gray checker shows where a sprite is transparent." +
                (picture.Page < picture.Pages ? " Call again with page " + (picture.Page + 1) + " for the next sprites." : string.Empty);
            var names = new Dictionary<int, string>();
            foreach (Sprite sprite in game.RootSpriteFolder.GetAllSpritesFromAllSubFolders())
            {
                names[sprite.Number] = sprite.ScriptName;
            }
            var legend = new System.Text.StringBuilder("The numbers row by row:\n");
            for (int i = 0; i < picture.Numbers.Count; i += picture.Columns)
            {
                legend.Append(string.Join(", ", picture.Numbers.Skip(i).Take(picture.Columns).Select(n =>
                {
                    string scriptName;
                    return names.TryGetValue(n, out scriptName) && !string.IsNullOrEmpty(scriptName) ? n + " " + scriptName : n.ToString();
                })));
                legend.Append('\n');
            }
            if (picture.Shrunk.Count > 0)
            {
                legend.Append("Drawn smaller than the scale to fit the cell: " +
                    string.Join(", ", picture.Shrunk.OrderBy(s => s.Key).Select(s => s.Key + " at 1/" + s.Value)) + ".");
            }
            return new JObject
            {
                ["content"] = new JArray(
                    Text(label),
                    new JObject { ["type"] = "image", ["data"] = Convert.ToBase64String(picture.Png), ["mimeType"] = "image/png" },
                    Text(legend.ToString().TrimEnd('\n'))),
            };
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
                return Unchanged(frontEnd, path, values.Select(v => v.Key));
            }
            // The object's other properties, read before and after, for what a setter or a follow-up changed
            Dictionary<string, JToken> before = PropertyValues(command.Target, PropertyAccess.Describe(command.Target));
            try
            {
                frontEnd.Changes.Execute(command);
            }
            catch (NothingChangedException)
            {
                // A setter kept every old value: no step, as for values equal to the old ones
                return Unchanged(frontEnd, path, values.Select(v => v.Key));
            }
            IReadOnlyList<PropertyDescription> described = PropertyAccess.Describe(command.Target);
            JArray changes = ChangesOf(frontEnd, command, described);
            var alsoChanged = new JArray();
            foreach (KeyValuePair<string, JToken> after in PropertyValues(command.Target, described))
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

        // The changes of a set done, as set gives them: each property with its old value and the value it has now, marked
        // hiddenNow where the object's state hides it (described: the object's description after the set), an event
        // linked to a function with its script
        private static JArray ChangesOf(IProjectFrontEnd frontEnd, SetPropertiesCommand command, IReadOnlyList<PropertyDescription> described)
        {
            // The script of the events' handlers, read at the first event linked to a function
            var handlerScript = new Lazy<Script>(() => HandlerScriptMadeCurrent(frontEnd, command.Target));
            var changes = new JArray();
            foreach (PropertyChange change in command.Changes)
            {
                PropertyDescriptor descriptor = PropertyAccess.Find(command.Target, change.Name);
                var item = new JObject
                {
                    ["property"] = change.Name,
                    ["old"] = ToJson(PropertyAccess.Plain(command.Target, descriptor, change.OldValue)),
                    ["new"] = ToJson(PropertyAccess.Plain(command.Target, descriptor, change.NewValue)),
                };
                // As describe marks it: the value is stored, and has no effect until the switch that hides it changes
                if (described.Any(p => p.Name == change.Name && p.HiddenNow))
                {
                    item["hiddenNow"] = true;
                }
                string function = change.NewValue as string;
                if (GameObjectEvents.IsEvent(descriptor) && !string.IsNullOrEmpty(function))
                {
                    WithHandlerScript(item, GameObjectEvents.HandlerScriptFile(command.Target), handlerScript.Value, function);
                }
                changes.Add(item);
            }
            return changes;
        }

        // The values of the object's properties (its description) as get gives them, those that the state hides
        // included; not its events, which no setter or follow-up writes
        private static Dictionary<string, JToken> PropertyValues(object target, IEnumerable<PropertyDescription> described)
        {
            return described.Where(p => p.Kind != PropertyAccess.KIND_EVENT)
                .ToDictionary(p => p.Name, p => ToJson(PropertyAccess.Get(target, p.Name)));
        }

        // A set that changed nothing, with what the properties asked for hold now, as get gives them (the path and the
        // names resolved when the command was made)
        private static JObject Unchanged(IProjectFrontEnd frontEnd, string path, IEnumerable<string> names)
        {
            var result = new JObject
            {
                ["path"] = path,
                ["unchanged"] = true,
                ["message"] = "Every property kept its value: nothing was changed.",
            };
            WithValues(result, EntityPaths.Resolve(frontEnd.Game, path), path, names);
            result["changes"] = new JArray();
            result["alsoChanged"] = new JArray();
            result["unsaved"] = Unsaved(frontEnd);
            return Result(result);
        }

        // --- import_sprites, replace_sprites: the arguments checked before anything changes ---

        // The picture file as a full path, relative to the project's folder where the call gives it relative: the
        // editor's import stores a file inside the project's folder relative to it
        private static string PictureFile(Game game, JObject arguments)
        {
            return System.IO.Path.GetFullPath(System.IO.Path.Combine(game.DirectoryPath, (string)arguments["file"]));
        }

        private static string RectangleText(System.Drawing.Rectangle rect)
        {
            return "{x " + rect.X + ", y " + rect.Y + ", width " + rect.Width + ", height " + rect.Height + "}";
        }

        // A whole number of an object of the arguments (cells, an item of rects), at least the minimum; absent when
        // missing, or refused when absent is null
        private static int Integer(JObject item, string name, string what, int minimum, int? absent = null)
        {
            JToken value = item[name];
            if (value == null && absent.HasValue)
            {
                return absent.Value;
            }
            if (value == null || value.Type != JTokenType.Integer || (long)value < minimum || (long)value > int.MaxValue)
            {
                throw new AGSEditorException(what + " needs " + name + " as a whole number of at least " + minimum + ".");
            }
            return (int)value;
        }

        // The rectangles of the picture that cells, rects or neither give, each inside the picture: the file's picture is
        // read for its size (the store refuses a file that is no picture)
        private static List<System.Drawing.Rectangle> PictureRectangles(IProjectFrontEnd frontEnd, string toolName, JObject arguments, string file)
        {
            JObject cells = arguments["cells"] as JObject;
            JArray rects = arguments["rects"] as JArray;
            if (cells != null && rects != null)
            {
                throw new AGSEditorException(toolName + " takes cells or rects, not both.");
            }
            System.Drawing.Size size = frontEnd.Sprites.ImageSize(file);
            string picture = System.IO.Path.GetFileName(file) + " (" + size.Width + " x " + size.Height + ")";
            if (cells != null)
            {
                string direction = (string)cells["direction"] ?? "Right";
                if (direction != "Right" && direction != "Down")
                {
                    throw new AGSEditorException("cells takes the direction Right or Down, not " + direction + ".");
                }
                int count = Integer(cells, "count", "cells", 1);
                var sheet = new Utils.SpriteSheet(new System.Drawing.Point(Integer(cells, "x", "cells", 0), Integer(cells, "y", "cells", 0)),
                    new System.Drawing.Size(Integer(cells, "width", "cells", 1), Integer(cells, "height", "cells", 1)),
                    new System.Drawing.Size(Integer(cells, "marginX", "cells", 0, 0), Integer(cells, "marginY", "cells", 0, 0)),
                    direction == "Down" ? SpriteImportTilingDirection.Down : SpriteImportTilingDirection.Right, count);
                List<System.Drawing.Rectangle> grid = sheet.GetSpriteSelections(size).ToList();
                if (grid.Count < count)
                {
                    throw new AGSEditorException("Only " + grid.Count + " of the " + count + " cells fit in " + picture + ".");
                }
                return grid;
            }
            if (rects == null)
            {
                return new List<System.Drawing.Rectangle> { new System.Drawing.Rectangle(System.Drawing.Point.Empty, size) };
            }
            if (rects.Count == 0)
            {
                throw new AGSEditorException("rects is empty: give at least one rectangle, or leave rects out for the whole picture.");
            }
            var list = new List<System.Drawing.Rectangle>();
            foreach (JObject item in rects)
            {
                var rect = new System.Drawing.Rectangle(Integer(item, "x", "An item of rects", int.MinValue), Integer(item, "y", "An item of rects", int.MinValue),
                    Integer(item, "width", "An item of rects", int.MinValue), Integer(item, "height", "An item of rects", int.MinValue));
                if (rect.Width < 1 || rect.Height < 1)
                {
                    throw new AGSEditorException("The rectangle " + RectangleText(rect) + " is empty.");
                }
                if (!Utils.SpriteSheet.SelectionFitsWithinBounds(rect, size))
                {
                    throw new AGSEditorException("The rectangle " + RectangleText(rect) + " is not inside " + picture + ".");
                }
                list.Add(rect);
            }
            return list;
        }

        private static SpriteImportTransparency Transparency(JToken token, SpriteImportTransparency absent)
        {
            SpriteImportTransparency transparency;
            if (token == null)
            {
                return absent;
            }
            if (!Enum.TryParse((string)token, false, out transparency) || !Enum.IsDefined(typeof(SpriteImportTransparency), (string)token))
            {
                throw new AGSEditorException("transparency takes one of " + string.Join(", ", Enum.GetNames(typeof(SpriteImportTransparency))) +
                    ", not " + (string)token + ".");
            }
            return transparency;
        }

        private static JObject ImportSprites(IProjectFrontEnd frontEnd, JObject arguments, ScriptRefresh refresh)
        {
            Game game = frontEnd.Game;
            string folder = (string)arguments["folder"];
            if (folder.Length > 0 && folder.Split('/').Any(name => name.Length == 0))
            {
                return ErrorResult("The sprite folder " + folder + " has an empty name in its path: name it as list Sprites does, the " +
                    "folders' names joined with / (\"\" for the root).");
            }
            string file = PictureFile(game, arguments);
            List<System.Drawing.Rectangle> rects = PictureRectangles(frontEnd, "import_sprites", arguments, file);

            List<string> names = null;
            if (arguments["names"] != null)
            {
                names = arguments["names"].Select(n => (string)n).ToList();
                if (names.Count != rects.Count)
                {
                    return ErrorResult("names has " + names.Count + " names for " + rects.Count + " sprites: give one for each sprite, " +
                        "null or \"\" for none.");
                }
                var given = new HashSet<string>();
                foreach (string name in names.Where(n => !string.IsNullOrEmpty(n)))
                {
                    // By the rule of the sprite's ScriptName, as set takes it: the setter's check, then the names in use
                    var probe = new Sprite(-1, 0, 0);
                    try
                    {
                        probe.ScriptName = name;
                    }
                    catch (AGS.Types.InvalidDataException ex)
                    {
                        return ErrorResult("names: " + ex.Message);
                    }
                    string used = EditRules.CheckName(game, probe, "ScriptName", probe.ScriptName);
                    if (used != null)
                    {
                        return ErrorResult("names: " + probe.ScriptName + ": " + used);
                    }
                    if (!given.Add(probe.ScriptName))
                    {
                        return ErrorResult("names: " + probe.ScriptName + " is given twice.");
                    }
                }
            }
            SpriteImportTransparency transparency = Transparency(arguments["transparency"], SpriteImportTransparency.LeaveAsIs);
            // Sprite 0 is the default sprite: the others' numbers go from 1 to MaxSprites - 1
            int have = game.RootSpriteFolder.GetAllSpritesFromAllSubFolders().Count(s => s.Number > 0);
            int room = frontEnd.Sprites.MaxSprites - 1;
            if (have + rects.Count > room)
            {
                return ErrorResult("The sprite numbers go from 1 to " + room + " (below " + frontEnd.Sprites.MaxSprites + "): the project has " +
                    have + " sprites, and " + rects.Count + " more do not fit.");
            }

            var command = new ImportSpritesCommand(game, frontEnd.Sprites, folder, file, rects, names, transparency);
            frontEnd.Changes.Execute(command);
            return Result(new JObject
            {
                ["sprites"] = new JArray(command.Sprites.Select(s => new JObject
                {
                    ["number"] = s.Number,
                    ["name"] = s.ScriptName.Length > 0 ? (JToken)s.ScriptName : JValue.CreateNull(),
                    ["width"] = s.Width,
                    ["height"] = s.Height,
                }).Cast<object>().ToArray()),
                ["folder"] = folder,
                ["folderCreated"] = command.FolderCreated,
                ["unsaved"] = Unsaved(frontEnd),
            });
        }

        private static JObject ReplaceSprites(IProjectFrontEnd frontEnd, JObject arguments, ScriptRefresh refresh)
        {
            Game game = frontEnd.Game;
            var sprites = new List<Sprite>();
            foreach (JToken item in arguments["sprites"])
            {
                // As the path Sprites/<item> finds it, as picture does
                Sprite sprite = EntityPaths.Resolve(game, "Sprites/" + (string)item) as Sprite;
                if (sprite == null)
                {
                    return ErrorResult("The project has no sprite " + (string)item + ".");
                }
                if (sprites.Any(s => ReferenceEquals(s, sprite)))
                {
                    return ErrorResult("Sprite " + sprite.Number + " is named twice in sprites: give each sprite once.");
                }
                sprites.Add(sprite);
            }
            if (sprites.Count == 0)
            {
                return ErrorResult("sprites is empty: give the numbers or script names of the sprites to replace.");
            }
            string file = PictureFile(game, arguments);
            List<System.Drawing.Rectangle> rects = PictureRectangles(frontEnd, "replace_sprites", arguments, file);
            if (rects.Count != sprites.Count)
            {
                return ErrorResult("Each sprite takes one rectangle of the picture, in order: " + sprites.Count +
                    (sprites.Count == 1 ? " sprite and " : " sprites and ") + rects.Count + (rects.Count == 1 ? " rectangle" : " rectangles") +
                    (arguments["cells"] == null && arguments["rects"] == null ? " (the whole picture, without cells or rects)." : "."));
            }
            SpriteImportTransparency? transparency = arguments["transparency"] == null ? (SpriteImportTransparency?)null :
                Transparency(arguments["transparency"], SpriteImportTransparency.LeaveAsIs);

            var command = new ReplaceSpritesCommand(game, frontEnd.Sprites, sprites, file, rects, transparency);
            frontEnd.Changes.Execute(command);
            return Result(new JObject
            {
                ["sprites"] = new JArray(command.Sprites.Select((s, i) => new JObject
                {
                    ["number"] = s.Number,
                    ["width"] = s.Width,
                    ["height"] = s.Height,
                    ["oldWidth"] = command.OldSizes[i].Width,
                    ["oldHeight"] = command.OldSizes[i].Height,
                    ["transparency"] = command.Transparencies[i].ToString(),
                }).Cast<object>().ToArray()),
                ["unsaved"] = Unsaved(frontEnd),
            });
        }

        private static JObject Create(IProjectFrontEnd frontEnd, JObject arguments, ScriptRefresh refresh)
        {
            // One element for each object of values: none given is one element with its defaults
            JToken given = arguments["values"];
            IEnumerable<JObject> objects = given == null ? new[] { new JObject() } :
                given.Type == JTokenType.Array ? given.Children<JObject>().ToArray() : new[] { (JObject)given };
            var values = new List<IList<KeyValuePair<string, object>>>();
            foreach (JObject item in objects)
            {
                values.Add(item.Properties().Select(p => new KeyValuePair<string, object>(p.Name, ValueOf(p.Name, p.Value))).ToList());
            }
            if (values.Count == 0)
            {
                return ErrorResult("values is empty: give an object of values for each element to make, {} for one with its defaults.");
            }
            ListChangeCommand command = ListChangeCommand.Create(frontEnd.Game, (string)arguments["path"], (string)arguments["type"],
                (string)arguments["folder"], values);
            frontEnd.Changes.Execute(command);
            var created = new JArray();
            for (int i = 0; i < command.Items.Count; ++i)
            {
                EntityEntry entry = EntityPaths.Entry(frontEnd.Game, command.ListPath, command.Items[i]);
                var item = new JObject
                {
                    ["path"] = entry.Path,
                    ["id"] = entry.ID.HasValue ? (JToken)entry.ID.Value : JValue.CreateNull(),
                    ["name"] = string.IsNullOrEmpty(entry.Name) ? JValue.CreateNull() : (JToken)entry.Name,
                    ["type"] = entry.TypeName,
                };
                SetPropertiesCommand set = command.Values[i];
                if (set != null)
                {
                    item["changes"] = ChangesOf(frontEnd, set, PropertyAccess.Describe(set.Target));
                }
                created.Add(item);
            }
            return Result(new JObject { ["created"] = created, ["unsaved"] = Unsaved(frontEnd) });
        }

        private static JObject Delete(IProjectFrontEnd frontEnd, JObject arguments, ScriptRefresh refresh)
        {
            ListChangeCommand command = ListChangeCommand.Delete(frontEnd.Game, (string)arguments["path"]);
            string deleted = EntityPaths.Entry(frontEnd.Game, command.ListPath, command.Items[0]).Path;
            // The settings, read before and after, for those that name a GUI by its ID (a GUI's delete moves them)
            Settings settings = frontEnd.Game.Settings;
            IReadOnlyList<PropertyDescription> described = PropertyAccess.Describe(settings);
            Dictionary<string, JToken> before = PropertyValues(settings, described);
            frontEnd.Changes.Execute(command);
            var result = new JObject { ["deleted"] = deleted, ["renumbered"] = command.Renumbered };
            if (command.CharactersWithoutRoom.Count > 0)
            {
                result["charactersWithoutRoom"] = new JArray(command.CharactersWithoutRoom.Select(c => EntityPaths.PathOf(frontEnd.Game, c)));
            }
            var alsoChanged = new JArray();
            foreach (KeyValuePair<string, JToken> after in PropertyValues(settings, described))
            {
                if (!JToken.DeepEquals(before[after.Key], after.Value))
                {
                    alsoChanged.Add(new JObject { ["path"] = "Settings", ["property"] = after.Key, ["old"] = before[after.Key], ["new"] = after.Value });
                }
            }
            if (alsoChanged.Count > 0)
            {
                result["alsoChanged"] = alsoChanged;
            }
            result["unsaved"] = Unsaved(frontEnd);
            return Result(result);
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
            IReadOnlyList<string> changedOnDisk = ProjectFile.ChangedOnDisk(frontEnd.Game, frontEnd.GameFileSections);
            if (changedOnDisk.Count == 0)
            {
                return null;
            }
            return string.Join(", ", changedOnDisk) + " changed on disk since the editor read or wrote " +
                (changedOnDisk.Count == 1 ? "it" : "them") + ", and a save would write over that change. The project has to be " +
                "reloaded in the editor to take the change, or saved from the editor's window to keep what the editor holds. " +
                "If the change on disk was yours and you want it gone, in this order: first put the file's old " +
                "bytes back; then call get_state: when it still lists the file (the editor holds unsaved changes " +
                "of that document, and the file's time is new), undo those changes and redo them, which clears it; " +
                "never undo while the file still differs: a room without changes whose file differs is read again " +
                "from the file, and the undo history is cut.";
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

        // build and compile: the front end's build (the Build EXE, or the build of Run), named in the refusals by what ("a
        // build") and by notDone ("Not built") for the start of a refusal of the save
        private static JObject Build(IProjectFrontEnd frontEnd, string what, string notDone, Func<CompileMessages> build)
        {
            if (frontEnd.GameIsRunning)
            {
                return ErrorResult("The game runs from the editor: " + what + " can start when it has ended.");
            }
            // Either build saves the project first: what save_all refuses, it refuses
            string refusal = ChangedOnDiskRefusal(frontEnd);
            if (refusal != null)
            {
                return ErrorResult(notDone + ", since " + what + " saves the project first: " + refusal);
            }
            CompileMessages results = build();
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
