using AGS.Types;
using System;
using System.Collections.Generic;
using System.ComponentModel;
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
            new RefusedProperty { Type = typeof(Settings), Name = nameof(Settings.ColorDepth),
                Reason = "the game's color depth: set does not change it yet; it is changed in the editor's general settings, which ask " +
                    "whether to go on and remap the game's colors" },
            new RefusedProperty { Type = typeof(Settings), Name = nameof(Settings.CustomResolution),
                Reason = "the game's resolution: set does not change it yet; it is changed in the editor's general settings, which ask " +
                    "whether to resize the GUIs" },
            new RefusedProperty { Type = typeof(Settings), Name = nameof(Settings.GameTextEncoding),
                Reason = "the game's text format: set does not change it yet; it is changed in the editor's general settings, which ask " +
                    "whether to go on and convert the game's files" },
            new RefusedProperty { Type = typeof(Settings), Name = nameof(Settings.BuildTargets),
                Reason = "the platforms the game is built for: set does not change them yet; they are chosen in the editor's general " +
                    "settings, which offer only the platforms this editor can build" },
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

        /// <summary>
        /// The message that refuses the value that the property holds, or null when it is taken: both
        /// CheckHeld and CheckName. The grid's side (GridEdits) checks the value after the grid wrote it.
        /// </summary>
        public static string Check(Game game, object target, string propertyName, object value)
        {
            return CheckHeld(game, target, propertyName, value) ?? CheckName(game, target, propertyName, value);
        }

        /// <summary>
        /// The message that refuses a script name that another object uses, or null: with the cases of the
        /// types that the script also knows by another name (a character cEgo declares EGO, a GUI gMain
        /// declares MAIN; a view's and a sprite's names are declared in upper case). A dialog's name, which
        /// names its files, is also refused when the move of its files would fail (ProjectDialogs.RenameRefusal:
        /// a file in their place, a .bkp left over). A set checks it on the value asked for, before anything is
        /// written; the grid's side after the grid wrote it, before the follow-up moves a file.
        /// </summary>
        public static string CheckName(Game game, object target, string propertyName, object value)
        {
            string name = value as string ?? string.Empty;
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
            else
            {
                return null;
            }
            return used ? SCRIPT_NAME_USED : null;
        }

        /// <summary>
        /// The message that refuses the number of a view or a sprite that the game does not have, for a
        /// property that the grid edits with the view or sprite selector (PropertyAccess.KindOf), or null;
        /// 0 is none for each of them. Judged on the value the property holds after the write, as the grid
        /// can judge only that: a setter may make the value asked for another one (a character's view
        /// setter makes -1 0).
        /// </summary>
        public static string CheckHeld(Game game, object target, string propertyName, object value)
        {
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
        /// title, a room's description and Debug only in the game's room. Returns what takes the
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

            Settings settings = target as Settings;
            if (settings != null && propertyName == "GameName")
            {
                string folder = settings.SaveGameFolderName;
                settings.SaveGameFolderName = settings.GameName;
                return () => settings.SaveGameFolderName = folder;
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
