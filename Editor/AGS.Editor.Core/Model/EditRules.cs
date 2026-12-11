using AGS.Types;
using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.IO;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// The model part of what the editor's property handlers do when a property of the grid changes,
    /// keyed by the property's name (PropertyDescriptor.Name, not the display name the handlers are
    /// given): the check that may refuse a value, and the follow-up that changes the model after the
    /// write. The handlers and the MCP server's set call the same functions: a handler checks after the
    /// grid wrote the value and writes the old value back with the message, a set checks before it
    /// writes anything. Refusal says what a set does not take (because the editor's handler asks a
    /// question, renames files or reads files through native code), in words for the one who calls set:
    /// what the property is and where in the editor it is changed.
    /// </summary>
    public static class EditRules
    {
        public const string SCRIPT_NAME_USED = "This script name is already used by another item.";

        private sealed class RefusedProperty
        {
            public Type Type;
            public string Name;
            public string Reason;
        }

        // What the property is, that set does not change it, and where in the editor it is changed
        private static readonly RefusedProperty[] RefusedProperties =
        {
            new RefusedProperty { Type = typeof(Settings), Name = nameof(Settings.GameTextEncoding),
                Reason = "the game's text format: set does not change it, as no command does: a change converts every script's file " +
                    "and saves the project, which cannot be undone; a game of this editor is " +
                    "UTF-8, the one format it offers, and the upgrade of an older project converts it" },
            new RefusedProperty { Type = typeof(Font), Name = nameof(Font.FontFileName),
                Reason = "the file a font is made from: set does not change it yet; it is changed in the editor's font pane, which " +
                    "reads the file" },
            new RefusedProperty { Type = typeof(Room), Name = nameof(Room.Number),
                Reason = "a room's number, which also names its files: set does not change it yet; it is changed in the editor, in the " +
                    "room's properties or with Change room's number in the project tree, which renames the files" },
            new RefusedProperty { Type = typeof(Room), Name = nameof(Room.MaskResolution),
                Reason = "the resolution of a room's masks: set does not change it yet; it is changed in the editor's properties of the " +
                    "room, which asks whether to go on and rescales the masks" },
        };

        private sealed class SetterSideEffect
        {
            public Type Type;
            public string Name;
            public string[] AlsoWritten;
        }

        private static readonly SetterSideEffect[] SetterSideEffects =
        {
            // Movement on the axes apart starts from the uniform speed when the X speed is 0
            new SetterSideEffect { Type = typeof(Character), Name = nameof(Character.UniformMovementSpeed), AlsoWritten = new[] { "MovementSpeedX", "MovementSpeedY" } },
            // The switch of an object's own baseline is the baseline: 1 when it is turned on, 0 when off
            new SetterSideEffect { Type = typeof(RoomObject), Name = nameof(RoomObject.BaselineOverridden), AlsoWritten = new[] { "Baseline" } },
            // A graphics driver keeps the filter where it has it, else gives its default one
            new SetterSideEffect { Type = typeof(RuntimeSetup), Name = nameof(RuntimeSetup.GraphicsDriver), AlsoWritten = new[] { nameof(RuntimeSetup.GraphicsFilter) } },
        };

        /// <summary>
        /// The other properties of the object that the property's setter may write; an undo writes their
        /// values back after the property's.
        /// </summary>
        public static IReadOnlyList<string> AlsoWrittenBySetter(object target, string propertyName)
        {
            SetterSideEffect effect = SetterSideEffects.FirstOrDefault(e => e.Type.IsInstanceOfType(target) && e.Name == propertyName);
            return effect != null ? effect.AlsoWritten : new string[0];
        }

        /// <summary>
        /// Why a set does not take the property, or null when it does.
        /// </summary>
        public static string Refusal(object target, PropertyDescriptor descriptor)
        {
            if (descriptor.PropertyType == typeof(CustomProperties))
            {
                return "the object's custom properties: set does not change them here; they are the child object at the object's path " +
                    "with /" + PropertyAccess.CUSTOM_PROPERTIES + " added, which describe, get and set take";
            }
            if (descriptor.IsReadOnly)
            {
                return "the property is read-only in the editor's property grid: set does not change it";
            }
            if (target is Script)
            {
                return "a script's module information: set does not change it yet; it is changed in the editor's properties of the " +
                    "script, and the script's text is a file to edit";
            }
            string byState = RefusalByState(target, descriptor.Name);
            if (byState != null)
            {
                return byState;
            }
            RefusedProperty refused = RefusedProperties.FirstOrDefault(r => r.Type.IsInstanceOfType(target) && r.Name == descriptor.Name);
            if (refused != null)
            {
                return refused.Reason;
            }
            if (!descriptor.Converter.CanConvertFrom(PropertyAccess.ContextOf(target, descriptor), typeof(string)))
            {
                return "a value made of parts or edited in a dialog: set does not change it yet; it is changed in the editor's " +
                    "property grid";
            }
            return null;
        }

        // What the object's other properties make of the property now, as the editor's dialogs disable a box: a global
        // variable's default value (an array's, a managed type's) and size (but a fixed array's), a schema item's
        // Translated (but a Text property's); the name of a list's root folder, which the project tree never edits
        private static string RefusalByState(object target, string propertyName)
        {
            GlobalVariable variable = target as GlobalVariable;
            if (variable != null && propertyName == nameof(GlobalVariable.DefaultValue) && variable.ArrayType != GlobalVariableArrayType.None)
            {
                return "an array has no default value: set does not change it while ArrayType is Array or DynamicArray; set ArrayType " +
                    "to None first";
            }
            if (variable != null && propertyName == nameof(GlobalVariable.DefaultValue) && !GlobalVariableTypes.HasDefaultValue(variable.Type))
            {
                return "a variable of a managed type has no default value: set does not change it while the Type is " + variable.Type +
                    "; set Type to int, String, float or bool first";
            }
            if (variable != null && propertyName == nameof(GlobalVariable.ArraySize) && variable.ArrayType != GlobalVariableArrayType.Array)
            {
                return "only an array of a fixed size has a size: set does not change it while ArrayType is not Array; set ArrayType " +
                    "to Array first";
            }
            CustomPropertySchemaItem item = target as CustomPropertySchemaItem;
            if (item != null && propertyName == nameof(CustomPropertySchemaItem.Translated) && item.Type != CustomPropertyType.Text)
            {
                return "only a Text property is translated: set does not change it while the Type is not Text; set Type to Text first";
            }
            ScriptAndHeader module = target as ScriptAndHeader;
            if (module != null && propertyName == nameof(ScriptAndHeader.Name) && IsGlobalScript(module))
            {
                return "the global script, which every game has: set does not change its name; rename a script module of your own";
            }
            IProjectFolder folder = target as IProjectFolder;
            if (folder != null && folder.IsRoot && propertyName == nameof(IProjectFolder.Name))
            {
                return "the root folder of a list, which the project tree shows as the list: set does not change its name; name the " +
                    "folders below it";
            }
            return null;
        }

        /// <summary>
        /// The message that refuses the name for the global variable, or null: as the editor's dialog checks it, the name
        /// not empty, of letters, digits and the underscore and not beginning with a digit, and not used by another
        /// variable or object of the game (Game.IsScriptNameAlreadyUsed).
        /// </summary>
        public static string GlobalVariableNameRefusal(Game game, GlobalVariable variable, string name)
        {
            if (string.IsNullOrEmpty(name))
            {
                return "A variable needs a name.";
            }
            if (!System.Text.RegularExpressions.Regex.IsMatch(name, "^[a-zA-Z_][a-zA-Z0-9_]*$"))
            {
                return "The variable name '" + name + "' is not a valid variable name. It can contain only letters, numbers and the " +
                    "underscore character; and cannot begin with a number.";
            }
            return game.IsScriptNameAlreadyUsed(name, variable) ? "The variable name '" + name + "' is already being used by something " +
                "else in the game. Please choose another name." : null;
        }

        /// <summary>
        /// The message that refuses the name for the item of the custom property schema, or null: not empty, and no other
        /// item of the schema has it, compared without case.
        /// </summary>
        public static string SchemaItemNameRefusal(CustomPropertySchema schema, CustomPropertySchemaItem item, string name)
        {
            if (string.IsNullOrEmpty(name))
            {
                return "A custom property needs a name.";
            }
            return schema.PropertyDefinitions.Any(other => other != item && string.Equals(other.Name, name, StringComparison.OrdinalIgnoreCase)) ?
                "The schema has a property named " + name + " already (names are compared without case)." : null;
        }

        private static bool IsGlobalScript(ScriptAndHeader module)
        {
            return string.Equals(module.Script.FileName, Script.GLOBAL_SCRIPT_FILE_NAME, StringComparison.OrdinalIgnoreCase);
        }

        // A name that names a file: not empty, without the characters no file name has on any system
        private static string FileNameRefusal(string what, string name)
        {
            if (string.IsNullOrEmpty(name))
            {
                return what + " needs a name.";
            }
            return name.IndexOfAny(Types.Utilities.InvalidFileNameChars) >= 0 ? "The name " + name + " cannot name a file: it has one of " +
                "the characters a file's name has not (" + new string(Types.Utilities.InvalidFileNameChars.Where(c => !char.IsControl(c)).ToArray()) +
                ")." : null;
        }

        /// <summary>
        /// The message that refuses the name for the script module, or null: the global script keeps its name; the name
        /// names files; no other module has it (without case); no file of the name (.asc, .ash) is on disk that no module
        /// owns (the files of the module move there at the next save).
        /// </summary>
        public static string ScriptModuleNameRefusal(Game game, ScriptAndHeader module, string name)
        {
            if (IsGlobalScript(module))
            {
                return "The global script keeps its name.";
            }
            string refusal = FileNameRefusal("A script module", name);
            if (refusal != null)
            {
                return refusal;
            }
            List<ScriptAndHeader> modules = game.RootScriptFolder.AllItemsFlat.ToList();
            if (modules.Any(m => m != module && string.Equals(m.Name, name, StringComparison.OrdinalIgnoreCase)))
            {
                return "A script module named " + name + " is in the game already.";
            }
            foreach (string file in new[] { name + Script.HEADER_EXTENSION, name + Script.SCRIPT_EXTENSION })
            {
                if (System.IO.File.Exists(file) && !modules.Any(m => string.Equals(m.Header.FileName, file, StringComparison.OrdinalIgnoreCase) ||
                    string.Equals(m.Script.FileName, file, StringComparison.OrdinalIgnoreCase)) && !ProjectFileChanges.Owes(game, file))
                {
                    return file + " is on disk, and no script module of the game has it: the module's files would be moved onto it. " +
                        "Choose another name, or move that file away.";
                }
            }
            return null;
        }

        /// <summary>
        /// The message that refuses the name for the translation, or null: the name names a file; no other translation
        /// has it (without case); no file of the name (.po) is on disk that no translation owns.
        /// </summary>
        public static string TranslationNameRefusal(Game game, Translation translation, string name)
        {
            string refusal = FileNameRefusal("A translation", name);
            if (refusal != null)
            {
                return refusal;
            }
            if (game.Translations.Any(t => t != translation && string.Equals(t.Name, name, StringComparison.OrdinalIgnoreCase)))
            {
                return "A translation named " + name + " is in the game already.";
            }
            string file = name + Translation.TRANSLATION_SOURCE_FILE_EXTENSION;
            if (System.IO.File.Exists(file) && !game.Translations.Any(t => string.Equals(t.FileName, file, StringComparison.OrdinalIgnoreCase)) &&
                !ProjectFileChanges.Owes(game, file))
            {
                return file + " is on disk, and no translation of the game has it: the translation's file would be moved onto it. " +
                    "Choose another name, or move that file away.";
            }
            return null;
        }

        /// <summary>
        /// The message that refuses the name for a folder of a list, or null: not empty, and no /, which separates the
        /// folders of a path (Folders/Characters/Town). A rename (CheckName) and a new folder (FolderChangeCommand) also
        /// refuse the name of another folder of the same parent.
        /// </summary>
        public static string FolderNameRefusal(string name)
        {
            if (string.IsNullOrEmpty(name))
            {
                return "A folder needs a name.";
            }
            return name.Contains("/") ? "A folder's name has no /, which separates the folders of a path." : null;
        }

        /// <summary>
        /// The message that refuses the default value for an item of the custom property schema of the type, or null: a
        /// Boolean's is empty, 0 or 1, a Number's a whole number, a Text's anything.
        /// </summary>
        public static string SchemaDefaultValueRefusal(CustomPropertyType type, string value)
        {
            int number;
            if (type == CustomPropertyType.Boolean && !string.IsNullOrEmpty(value) && value != "0" && value != "1")
            {
                return "The default value for a Boolean item must be 0 or 1.";
            }
            if (type == CustomPropertyType.Number && !int.TryParse(value, out number))
            {
                return "The default value for a Number item must be a valid integer.";
            }
            return null;
        }

        /// <summary>
        /// The message that refuses the value that the property holds, or null when it is taken: both
        /// CheckHeld and CheckName. The grid's side (GridEdits) checks the value after the grid wrote it.
        /// </summary>
        public static string Check(Game game, object target, string propertyName, object value)
        {
            return CheckHeld(game, target, propertyName, value) ?? CheckName(game, target, propertyName, value);
        }

        /// <summary>
        /// Why the value of the game's build targets is refused, or null: a name that is neither a target that this editor
        /// knows (BuildTargetsInfo's registered targets, the data file among them) nor one that the project names now (a
        /// load keeps a target that the editor cannot build). The data file is always built: the setter keeps it out of a
        /// list of other targets and makes an empty list the data file alone.
        /// </summary>
        public static string BuildTargetsRefusal(Settings settings, string value)
        {
            var known = new SortedSet<string>(BuildTargetsInfo.GetRegisteredBuildTargetNames(true), StringComparer.Ordinal);
            known.Add(BuildTargetsInfo.DATAFILE_TARGET_NAME);
            known.UnionWith(TargetNames(settings.BuildTargets));
            string unknown = TargetNames(value).FirstOrDefault(name => !known.Contains(name));
            return unknown == null ? null : "There is no build target \"" + unknown + "\": the targets are " + string.Join(", ", known) + ".";
        }

        /// <summary>
        /// The names of a value of the build targets, as the setter splits it.
        /// </summary>
        public static IReadOnlyList<string> TargetNames(string value)
        {
            return (value ?? string.Empty).Split(Types.Utilities.StringListSeparators, StringSplitOptions.RemoveEmptyEntries)
                .Select(name => name.Trim()).Where(name => name.Length > 0).ToList();
        }

        /// <summary>
        /// The message that refuses a script name that another object uses, or null: with the cases of the
        /// types that the script also knows by another name (a character cEgo declares EGO, a GUI gMain
        /// declares MAIN; a view's and a sprite's names are declared in upper case); a global variable's name
        /// (GlobalVariableNameRefusal), a custom property's (SchemaItemNameRefusal) and a folder's (FolderNameRefusal)
        /// too, and the names of the game's build targets (BuildTargetsRefusal). A dialog's name, which
        /// names its files, is also refused when the move of its files would fail (ProjectDialogs.RenameRefusal:
        /// a file in their place, a .bkp left over). A set checks it on the value asked for, before anything is
        /// written; the grid's side after the grid wrote it, before the follow-up moves a file.
        /// </summary>
        public static string CheckName(Game game, object target, string propertyName, object value)
        {
            string name = value as string ?? string.Empty;
            if (target is Settings && propertyName == nameof(Settings.BuildTargets))
            {
                return BuildTargetsRefusal((Settings)target, name);
            }
            bool used;
            if (target is Character && propertyName == "ScriptName")
            {
                used = IsUsedWithPrefix(game, target, name, "c");
            }
            else if (target is GUI && (propertyName == "ScriptName" || propertyName == "Name"))
            {
                // GUI.Name is ScriptName under another name, and the grid shows both
                used = IsUsedWithPrefix(game, target, name, "g");
            }
            else if ((target is View || target is Sprite) && propertyName == "ScriptName")
            {
                // The sprite's setter makes the name upper case
                used = game.IsScriptNameAlreadyUsed(name.ToUpperInvariant(), target);
            }
            else if ((target is GUIControl || target is InventoryItem || target is Dialog || target is AudioClip) &&
                propertyName == "ScriptName")
            {
                used = game.IsScriptNameAlreadyUsed(name, target);
                if (!used && target is Dialog)
                {
                    return ProjectDialogs.RenameRefusal((Dialog)target, name);
                }
            }
            else if ((target is RoomObject || target is RoomHotspot) && propertyName == "ScriptName")
            {
                // What the save of a room checks (ProjectRooms.CheckScriptNames): the game's names and the room's
                used = game.IsScriptNameAlreadyUsed(name, target) || ProjectRooms.RoomOf(target).IsScriptNameAlreadyUsed(name, target);
            }
            else if (target is GlobalVariable && propertyName == nameof(GlobalVariable.Name))
            {
                return GlobalVariableNameRefusal(game, (GlobalVariable)target, name);
            }
            else if (target is CustomPropertySchemaItem && propertyName == nameof(CustomPropertySchemaItem.Name))
            {
                return SchemaItemNameRefusal(game.PropertySchema, (CustomPropertySchemaItem)target, name);
            }
            else if (target is ScriptAndHeader && propertyName == nameof(ScriptAndHeader.Name))
            {
                return ScriptModuleNameRefusal(game, (ScriptAndHeader)target, name);
            }
            else if (target is Translation && propertyName == nameof(Translation.Name))
            {
                return TranslationNameRefusal(game, (Translation)target, name);
            }
            else if (target is AudioClip && propertyName == nameof(AudioClip.SourceFileName))
            {
                return ProjectAudio.SourceRefusal(name);
            }
            else if (target is IProjectFolder && propertyName == nameof(IProjectFolder.Name))
            {
                // Not empty, no /, no sibling's name
                IFolderTree tree = FolderTrees.OfFolder(game, target);
                int index;
                object parent = tree != null ? tree.ParentOf(game, target, out index) : null;
                return FolderNameRefusal(name) ?? (parent != null ? FolderTrees.SiblingNameRefusal(tree, parent, target, name) : null);
            }
            else
            {
                return null;
            }
            return used ? SCRIPT_NAME_USED : null;
        }

        /// <summary>
        /// The message that refuses a default value that does not go with the type (a global variable's,
        /// a custom property's), a game's resolution without a width or a height, and the number of a view or a sprite that the game does not have, for a
        /// property that the grid edits with the view or sprite selector (PropertyAccess.KindOf), or null;
        /// 0 is none for each of them. Judged on the value the property holds after the write, as the grid
        /// can judge only that: a setter may make the value asked for another one (a character's view
        /// setter makes -1 0).
        /// </summary>
        public static string CheckHeld(Game game, object target, string propertyName, object value)
        {
            // A default value against the type, whichever of the two changed
            GlobalVariable variable = target as GlobalVariable;
            if (variable != null && (propertyName == nameof(GlobalVariable.DefaultValue) || propertyName == nameof(GlobalVariable.Type)))
            {
                return GlobalVariableTypes.DefaultValueRefusal(variable.Type, variable.DefaultValue);
            }
            CustomPropertySchemaItem item = target as CustomPropertySchemaItem;
            if (item != null && (propertyName == nameof(CustomPropertySchemaItem.DefaultValue) || propertyName == nameof(CustomPropertySchemaItem.Type)))
            {
                return SchemaDefaultValueRefusal(item.Type, item.DefaultValue);
            }
            if (target is Settings && propertyName == nameof(Settings.CustomResolution) && value is System.Drawing.Size &&
                (((System.Drawing.Size)value).Width < 1 || ((System.Drawing.Size)value).Height < 1))
            {
                return "A resolution's width and height are at least 1 pixel: \"640 x 480\".";
            }
            PropertyDescriptor descriptor = PropertyAccess.Named(target, propertyName);
            if (descriptor == null || !(value is int) || (int)value == 0)
            {
                return null;
            }
            int number = (int)value;
            string kind = PropertyAccess.KindOf(descriptor);
            if (kind == PropertyAccess.KIND_VIEW && game.FindViewByID(number) == null)
            {
                return "There is no view " + number + ".";
            }
            if (kind == PropertyAccess.KIND_SPRITE && game.RootSpriteFolder.FindSpriteByID(number, true) == null)
            {
                return "There is no sprite " + number + ".";
            }
            return null;
        }

        private static bool IsUsedWithPrefix(Game game, object target, string name, string prefix)
        {
            bool used = game.IsScriptNameAlreadyUsed(name, target);
            if (name.StartsWith(prefix) && name.Length > 1)
            {
                used |= game.IsScriptNameAlreadyUsed(name.Substring(1).ToUpperInvariant(), target);
            }
            return used;
        }

        /// <summary>
        /// The model's follow-up after the property was written (oldValue is its value before): a
        /// cursor's event in the interaction schema, a dialog's reference in Game.agf and its files moved to
        /// the new name (an AGSEditorException when the move fails: nothing moved), the z-order of a
        /// GUI's other controls, a button's size after its new image, the save folder after the game's
        /// title, the game's colors after its color depth (GameColors.RemapColorProperties), a room's description and Debug only in the game's room, a global variable's name in the
        /// game's variables and its default value and size after its type, a custom property's name in the
        /// objects' values (ProjectCustomProperties.RenameValues) and its Translated after its type. Returns what takes the
        /// follow-up back, to be run before the old value is written back (an undo), or null when there
        /// was no follow-up.
        /// </summary>
        public static Action Applied(Game game, object target, string propertyName, object oldValue)
        {
            MouseCursor cursor = target as MouseCursor;
            if (cursor != null && IsInteractionSchemaProperty(propertyName))
            {
                InteractionSchema schema = InteractionSchema.Instance;
                InteractionEvent[] events = schema.Events;
                SyncCursorsWithInteractionSchema(game.Cursors, schema);
                // The schema names the cursor events that a room's objects and hotspots write into its data.xml:
                // each room held in memory differs from its file, after the change and after its take-back
                MarkHeldRoomsModified(game);
                return () =>
                {
                    schema.Events = events;
                    MarkHeldRoomsModified(game);
                };
            }

            // The dialog's reference in Game.agf, then its files moved to the new name at once
            // (ProjectDialogs.MoveFilesToCurrentNames, which puts every file back when it fails: the reference is
            // put back too). The take-back writes the old name first, then moves the files back
            Dialog dialog = target as Dialog;
            if (dialog != null && propertyName == "ScriptName")
            {
                DialogRef reference = game.DialogFlatList.FirstOrDefault(r => r.Dialog == dialog);
                string referenceName = reference != null ? reference.ScriptName : null;
                Action putReferenceBack = () =>
                {
                    if (reference != null)
                    {
                        reference.ScriptName = referenceName;
                    }
                };
                if (reference != null)
                {
                    reference.ScriptName = dialog.ScriptName;
                }
                try
                {
                    ProjectDialogs.MoveFilesToCurrentNames(game);
                }
                catch (AGSEditorException)
                {
                    putReferenceBack();
                    throw;
                }
                string newName = dialog.ScriptName;
                string oldName = oldValue as string;
                return () =>
                {
                    if (oldName != null)
                    {
                        dialog.ScriptName = oldName;
                    }
                    try
                    {
                        ProjectDialogs.MoveFilesToCurrentNames(game);
                    }
                    catch (AGSEditorException)
                    {
                        // The files stay under the new name, and so does the dialog
                        dialog.ScriptName = newName;
                        throw;
                    }
                    putReferenceBack();
                };
            }

            GUIControl control = target as GUIControl;
            if (control != null && control.Parent != null && propertyName == "ZOrder")
            {
                List<GUIControl> controls = control.Parent.Controls.ToList();
                int[] zOrders = controls.Select(c => c.ZOrder).ToArray();
                UpdateControlsZOrder(control.Parent, control, (int)oldValue, control.ZOrder);
                return () =>
                {
                    for (int i = 0; i < controls.Count; ++i)
                    {
                        controls[i].ZOrder = zOrders[i];
                    }
                };
            }

            // The button takes the size of its new image, which the model's sprite holds as the sprite
            // file does. An old value that is not known (the grid gives none for several buttons whose
            // images differed) leaves the size
            GUIButton button = target as GUIButton;
            if (button != null && propertyName == nameof(GUIButton.Image))
            {
                Sprite sprite = button.Image > 0 && oldValue is int && (int)oldValue != button.Image ?
                    game.RootSpriteFolder.FindSpriteByID(button.Image, true) : null;
                if (sprite == null || sprite.Width <= 0 || sprite.Height <= 0)
                {
                    return null;
                }
                int width = button.Width;
                int height = button.Height;
                button.Width = sprite.Width;
                button.Height = sprite.Height;
                return () =>
                {
                    button.Width = width;
                    button.Height = height;
                };
            }

            Action globalVariable = GlobalVariableApplied(game, target as GlobalVariable, propertyName, oldValue);
            if (globalVariable != null)
            {
                return globalVariable;
            }

            // A script module's or a translation's new name: the next save moves its files (ProjectFileChanges), and the
            // take-back owes them moved back (or cancels the moves still owed)
            ScriptAndHeader module = target as ScriptAndHeader;
            if (module != null && propertyName == nameof(ScriptAndHeader.Name) && oldValue is string)
            {
                string[] extensions = { Script.HEADER_EXTENSION, Script.SCRIPT_EXTENSION };
                return OweMoves(game, extensions.Select(e => (string)oldValue + e).ToArray(), extensions.Select(e => module.Name + e).ToArray());
            }
            Translation translation = target as Translation;
            if (translation != null && propertyName == nameof(Translation.Name) && oldValue is string)
            {
                return OweMoves(game, new[] { (string)oldValue + Translation.TRANSLATION_SOURCE_FILE_EXTENSION }, new[] { translation.FileName });
            }
            AudioClip clip = target as AudioClip;
            if (clip != null && propertyName == nameof(AudioClip.SourceFileName))
            {
                return AudioSourceApplied(game, clip, oldValue as string);
            }

            CustomPropertySchemaItem item = target as CustomPropertySchemaItem;
            // A rename gives the objects' values the new name, the rooms' too (each opened and held, marked modified); a
            // name that differs only in case is the schema's at the next read or save of a value (SyncWithSchema)
            if (item != null && propertyName == nameof(CustomPropertySchemaItem.Name) && oldValue is string &&
                !string.Equals((string)oldValue, item.Name, StringComparison.OrdinalIgnoreCase))
            {
                return ProjectCustomProperties.RenameValues(game, item, (string)oldValue);
            }
            // Only a Text property is translated
            if (item != null && propertyName == nameof(CustomPropertySchemaItem.Type) && item.Type != CustomPropertyType.Text && item.Translated)
            {
                item.Translated = false;
                return () => item.Translated = true;
            }

            Settings settings = target as Settings;
            // A new color depth remaps the game's color properties (GameColors.RemapColorProperties); the remap loses bits,
            // so the take-back writes back the values each had, in the order the remap went through them
            if (settings != null && propertyName == nameof(Settings.ColorDepth) && oldValue is GameColorDepth &&
                (GameColorDepth)oldValue != settings.ColorDepth)
            {
                var before = new List<int>();
                GameColors.RemapColorProperties(game, (color, isBackgroundColor) =>
                {
                    before.Add(color);
                    return color;
                });
                GameColors.RemapColorProperties(game, GameColors.ToGameDepth(game, (GameColorDepth)oldValue));
                return () =>
                {
                    int next = 0;
                    GameColors.RemapColorProperties(game, (color, isBackgroundColor) => before[next++]);
                };
            }
            // A new title: the save folder follows it, and the next save removes the compiled translations, whose files hold
            // the old title (the WinForms pane removes them at once)
            if (settings != null && propertyName == "GameName")
            {
                string folder = settings.SaveGameFolderName;
                settings.SaveGameFolderName = settings.GameName;
                List<string> compiled = game.Translations.Select(t => Path.Combine(ProjectFormat.OUTPUT_DIRECTORY,
                    ProjectFormat.DATA_OUTPUT_DIRECTORY, t.CompiledFileName)).ToList();
                foreach (string file in compiled)
                {
                    ProjectFileChanges.Remove(game, file);
                }
                return () =>
                {
                    for (int i = compiled.Count - 1; i >= 0; --i)
                    {
                        ProjectFileChanges.Restore(game, compiled[i]);
                    }
                    settings.SaveGameFolderName = folder;
                };
            }

            // A room's description and Debug only are also the game's room's (Game.agf), which the game's list
            // of rooms shows and a build reads
            Room room = target as Room;
            UnloadedRoom listed = room != null ? game.FindRoomByID(room.Number) : null;
            if (listed != null && listed != room && propertyName == UnloadedRoom.PROPERTY_NAME_DESCRIPTION)
            {
                string description = listed.Description;
                listed.Description = room.Description;
                return () => listed.Description = description;
            }
            if (listed != null && listed != room && propertyName == UnloadedRoom.PROPERTY_NAME_DEBUG_ONLY)
            {
                bool debugOnly = listed.DebugOnly;
                listed.DebugOnly = room.DebugOnly;
                return () => listed.DebugOnly = debugOnly;
            }
            return null;
        }

        // Owes each file moved to its new name, and gives what owes them moved back
        private static Action OweMoves(Game game, string[] from, string[] to)
        {
            for (int i = 0; i < from.Length; ++i)
            {
                ProjectFileChanges.Move(game, from[i], to[i]);
            }
            return () =>
            {
                for (int i = from.Length - 1; i >= 0; --i)
                {
                    ProjectFileChanges.Move(game, to[i], from[i]);
                }
            };
        }

        // An audio clip's new source, as the editor's Replace Source File does it to the model (ProjectAudio.SetSource:
        // the file type, the file's date, the cache file's name); the next save copies the source into the cache and
        // removes the cache file whose name the clip left. The take-back gives the clip its old values, cancels the copy
        // still owed or owes the old source copied back, and gets the old cache file back
        private static Action AudioSourceApplied(Game game, AudioClip clip, string oldSource)
        {
            AudioClipFileType fileType = clip.FileType;
            DateTime date = clip.FileLastModifiedDate;
            string oldCache = clip.CacheFileName;
            TimeSpan length = clip.Length;
            ProjectAudio.SetSource(clip, clip.SourceFileName);
            string newSource = clip.SourceFileName;
            string newCache = clip.CacheFileName;
            ProjectFileChanges.Copy(game, newSource, newCache);
            OwedFileChange copy = game.OwedFileChanges.Pending.Last();
            bool cacheRenamed = !string.IsNullOrEmpty(oldCache) && !string.Equals(oldCache, newCache, StringComparison.OrdinalIgnoreCase);
            if (cacheRenamed)
            {
                ProjectFileChanges.Remove(game, oldCache);
            }
            return () =>
            {
                clip.FileType = fileType;
                clip.FileLastModifiedDate = date;
                clip.SourceFileName = oldSource;
                clip.CacheFileName = oldCache;
                clip.Length = length;
                if (game.OwedFileChanges.Pending.Contains(copy))
                {
                    ProjectFileChanges.Cancel(game, copy);
                }
                else if (cacheRenamed)
                {
                    ProjectFileChanges.Remove(game, newCache);
                }
                else if (System.IO.File.Exists(oldSource ?? string.Empty))
                {
                    ProjectFileChanges.Copy(game, oldSource, oldCache);
                }
                if (cacheRenamed)
                {
                    ProjectFileChanges.Restore(game, oldCache);
                }
            };
        }

        // A global variable's follow-ups, as the editor's dialog does them: a rename gives the game's variables the new
        // name (GlobalVariables.VariableRenamed); a managed type has no default value; an array has none either, and a
        // size only when it is of a fixed size (from 1)
        private static Action GlobalVariableApplied(Game game, GlobalVariable variable, string propertyName, object oldValue)
        {
            if (variable == null)
            {
                return null;
            }
            if (propertyName == nameof(GlobalVariable.Name) && oldValue is string)
            {
                string oldName = (string)oldValue;
                string newName = variable.Name;
                game.GlobalVariables.VariableRenamed(variable, oldName);
                return () =>
                {
                    variable.Name = oldName;
                    game.GlobalVariables.VariableRenamed(variable, newName);
                };
            }
            if (propertyName != nameof(GlobalVariable.Type) && propertyName != nameof(GlobalVariable.ArrayType))
            {
                return null;
            }
            string defaultValue = variable.DefaultValue;
            int size = variable.ArraySize;
            if (!GlobalVariableTypes.HasDefaultValue(variable.Type) || variable.ArrayType != GlobalVariableArrayType.None)
            {
                variable.DefaultValue = string.Empty;
            }
            if (propertyName == nameof(GlobalVariable.ArrayType))
            {
                variable.ArraySize = variable.ArrayType == GlobalVariableArrayType.Array ? Math.Max(1, variable.ArraySize) : 0;
            }
            if (variable.DefaultValue == defaultValue && variable.ArraySize == size)
            {
                return null;
            }
            return () =>
            {
                variable.DefaultValue = defaultValue;
                variable.ArraySize = size;
            };
        }

        /// <summary>
        /// A cursor's property that its event in the interaction schema is made from (SyncCursorsWithInteractionSchema),
        /// which the game file and the rooms' files write with the events of characters, inventory items, room
        /// objects and hotspots.
        /// </summary>
        public static bool IsInteractionSchemaProperty(string propertyName)
        {
            return propertyName == "Name" || propertyName == "CreateEvent" || propertyName == "EventLabel" || propertyName == "EventFunctionName";
        }

        /// <summary>
        /// Gives the schema the events of the game's cursors (SyncCursorsWithInteractionSchema) after a cursor was made or
        /// deleted; when the events that a room's data.xml writes changed (index, name, UID), each room held in memory is
        /// marked modified, as after a change of a cursor's event.
        /// </summary>
        internal static void SyncCursorEvents(Game game)
        {
            InteractionSchema schema = InteractionSchema.Instance;
            Func<InteractionEvent[], string> written = events => string.Join("|", events.Select(e => e.Index + " " + e.EventName + " " + e.UID));
            string before = written(schema.Events);
            SyncCursorsWithInteractionSchema(game.Cursors, schema);
            if (written(schema.Events) != before)
            {
                MarkHeldRoomsModified(game);
            }
        }

        private static void MarkHeldRoomsModified(Game game)
        {
            foreach (Room room in game.HeldRooms.Values)
            {
                room.Modified = true;
            }
        }

        /// <summary>
        /// Gives the schema an interaction event for each cursor that creates one, in place of the events
        /// it had.
        /// </summary>
        public static void SyncCursorsWithInteractionSchema(IList<MouseCursor> cursors, InteractionSchema schema)
        {
            // TODO: maybe don't reset everything every time, but only do necessary change to the list?
            List<InteractionEvent> events = new List<InteractionEvent>();
            foreach (var cursor in cursors)
            {
                if (cursor.CreateEvent)
                {
                    string eventName = Utilities.RemoveInvalidCharactersFromScriptName(cursor.Name);
                    string displayName = string.IsNullOrWhiteSpace(cursor.EventLabel) ? cursor.Name : cursor.EventLabel;
                    string functionSuffix = string.IsNullOrWhiteSpace(cursor.EventFunctionName) ? eventName : cursor.EventFunctionName;
                    events.Add(new InteractionEvent(cursor.ID, cursor.EventUID, eventName, displayName, functionSuffix));
                }
            }
            schema.Events = events.ToArray();
        }

        /// <summary>
        /// Moves the control from its old z-order to the new one, clamped to the GUI's controls; the
        /// controls between the two shift by one towards the free place.
        /// </summary>
        public static void UpdateControlsZOrder(GUI gui, GUIControl thisControl, int oldZorder, int newZorder)
        {
            newZorder = Math.Max(0, Math.Min(newZorder, gui.Controls.Count - 1));
            if (oldZorder == newZorder)
                return; // no change

            bool move_back = newZorder < oldZorder; // back is at zero index
            int left = move_back ? newZorder : oldZorder;
            int right = move_back ? oldZorder : newZorder;
            foreach (GUIControl control in gui.Controls)
            {
                int i_zorder = control.ZOrder;
                if (control == thisControl)
                {
                    control.ZOrder = newZorder; // the control we are moving
                }
                else if (i_zorder >= left && i_zorder <= right)
                {
                    // controls in between old and new positions shift towards free place
                    if (move_back)
                        control.ZOrder = (i_zorder + 1); // move to front
                    else
                        control.ZOrder = (i_zorder - 1); // move to back
                }
            }
        }
    }
}
