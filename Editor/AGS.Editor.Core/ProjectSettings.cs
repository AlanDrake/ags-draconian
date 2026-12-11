using AGS.Types;
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Text;

namespace AGS.Editor
{
    /// <summary>
    /// The follow-ups of the game's general settings that the user decides on (the editors ask before they run them):
    /// the GUIs resized to a new resolution; the scripts converted to a new text format.
    /// </summary>
    public static class ProjectSettings
    {
        /// <summary>
        /// The error of ConvertTextEncoding when the project's save after the conversion failed.
        /// </summary>
        public const string NOT_SAVED = "The scripts were converted to the new text format, but the project could not be saved: save it again.";

        /// <summary>
        /// The game's scripts converted from the old text format to the game's (game.TextEncoding, already set): each
        /// module's header and script and each room's script read in the old format and written in the new one (the
        /// WinForms editor's handlers of its scripts and rooms, for GameTextEncodingChanged). A script read again from
        /// its file loses what memory held of it: the editor saves first. A room's script that was not loaded is let go
        /// again. Then the project saved (saveProject; none for the upgrade, whose load saves after); no command: the
        /// caller forgets the history. Script.TextEncoding is the game's after it. Returns the messages: NOT_SAVED when the
        /// save failed.
        /// </summary>
        public static CompileMessages ConvertTextEncoding(Game game, Encoding oldEncoding, IWorkProgress progress, Func<bool> saveProject)
        {
            var messages = new CompileMessages();

            // Convert all scripts
            int total = game.ScriptsAndHeaders.Count;
            int current = 0;
            foreach (var script in game.ScriptsAndHeaders)
            {
                // TODO: this is ugly, make TextEncoding non-static per script property?
                // or pass into Load/Save method (but some more changes are necessary)
                Script.TextEncoding = oldEncoding;
                script.Header.LoadFromDisk();
                script.Script.LoadFromDisk();
                Script.TextEncoding = game.TextEncoding;
                script.Header.Modified = true;
                script.Header.SaveToDisk();
                script.Script.Modified = true;
                script.Script.SaveToDisk();

                if (progress != null)
                    progress.SetProgress(total, current, $"Game scripts: {current} / {total}", false);
                current++;
            }

            // Load and re-save (using new encoding) every room room script
            // NOTE: there's no need to resave room documents as we always have them saved with UTF-8
            total = game.Rooms.Count;
            current = 0;
            foreach (var room in game.Rooms)
            {
                bool loaded = room.Script != null;
                Script.TextEncoding = oldEncoding;
                room.LoadScript();
                Script.TextEncoding = game.TextEncoding;
                room.Script.Modified = true;
                room.Script.SaveToDisk();
                if (!loaded)
                {
                    room.UnloadScript();
                }

                if (progress != null)
                    progress.SetProgress(total, current, $"Room scripts: {current} / {total}", false);
                current++;
            }

            if (saveProject != null)
            {
                if (progress != null)
                    progress.SetProgress(0, 0, "Saving game files...", false);
                if (!saveProject())
                {
                    messages.Add(new CompileError(NOT_SAVED));
                }
            }
            return messages;
        }

        /// <summary>
        /// The GUIs resized from one resolution to the other, as the editor's question after a new resolution offers it:
        /// each normal GUI's and each of its controls' size and place scaled by the new width and height over the old (a
        /// size at least 1). One command (a CommandGroup of SetPropertiesCommand, one an object that changes), which the
        /// editor runs with the resolution's set; null when no GUI changes.
        /// </summary>
        public static IProjectCommand ResizeAllGUIs(Game game, Size oldResolution, Size newResolution)
        {
            int oldWidth = oldResolution.Width;
            int oldHeight = oldResolution.Height;
            int newWidth = newResolution.Width;
            int newHeight = newResolution.Height;

            var sets = new List<IProjectCommand>();
            foreach (GUI gui in game.RootGUIFolder.AllItemsFlat)
            {
                NormalGUI theGui = gui as NormalGUI;
                if (theGui != null)
                {
                    AddSet(game, sets, theGui, theGui.Width, theGui.Height, theGui.Left, theGui.Top,
                        Math.Max((theGui.Width * newWidth) / oldWidth, 1),
                        Math.Max((theGui.Height * newHeight) / oldHeight, 1),
                        (theGui.Left * newWidth) / oldWidth,
                        (theGui.Top * newHeight) / oldHeight);

                    foreach (GUIControl control in theGui.Controls)
                    {
                        AddSet(game, sets, control, control.Width, control.Height, control.Left, control.Top,
                            Math.Max((control.Width * newWidth) / oldWidth, 1),
                            Math.Max((control.Height * newHeight) / oldHeight, 1),
                            (control.Left * newWidth) / oldWidth,
                            (control.Top * newHeight) / oldHeight);
                    }
                }
            }
            if (sets.Count == 0)
            {
                return null;
            }
            return new CommandGroup("Resize the GUIs from " + Types.Utilities.ResolutionToUserString(oldResolution) + " to " +
                Types.Utilities.ResolutionToUserString(newResolution), sets);
        }

        // The set of the values of Width, Height, Left and Top that change, in that order (the editor's)
        private static void AddSet(Game game, List<IProjectCommand> sets, object target, int width, int height, int left, int top,
            int newWidth, int newHeight, int newLeft, int newTop)
        {
            var values = new List<KeyValuePair<string, object>>();
            if (newWidth != width)
                values.Add(new KeyValuePair<string, object>("Width", newWidth));
            if (newHeight != height)
                values.Add(new KeyValuePair<string, object>("Height", newHeight));
            if (newLeft != left)
                values.Add(new KeyValuePair<string, object>("Left", newLeft));
            if (newTop != top)
                values.Add(new KeyValuePair<string, object>("Top", newTop));
            if (values.Count > 0)
            {
                sets.Add(SetPropertiesCommand.Create(game, EntityPaths.PathOf(game, target), values));
            }
        }
    }
}
