using AGS.Types;
using System;
using System.Collections.Generic;
using System.Drawing;

namespace AGS.Editor
{
    /// <summary>
    /// The follow-ups of the game's general settings that the user decides on (the editors ask before they run them):
    /// the GUIs resized to a new resolution.
    /// </summary>
    public static class ProjectSettings
    {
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
