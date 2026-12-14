using System;
using System.Collections.Generic;
using System.Drawing;
using System.Linq;
using System.Threading.Tasks;
using AGS.Types;

namespace AGS.Editor.ViewModels
{
    /// <summary>
    /// The settings whose change the user decides on before it runs (PropertyGridViewModel.CommitOverride of the grids
    /// that show the game's Settings): the color depth asks first, and No writes nothing; a new resolution asks whether to
    /// resize the GUIs too (ProjectSettings.ResizeAllGUIs), Yes sets both in one undo step, No sets the resolution alone.
    /// </summary>
    public sealed partial class MainWindowViewModel
    {
        // The WinForms editor's questions (GeneralSettingsPane)
        public const string COLOR_DEPTH_QUESTION = "Changing the game color depth can invalidate your existing sprites and room backgrounds. Are you sure you want to continue?";

        // A commit of a row of the game's Settings that asks first, or of a room's mask resolution: true when it took the
        // commit
        private bool SettingsCommit(PropertyRowViewModel row, object value)
        {
            if (Project != null && row.Target is Room room && row.Name == nameof(Room.MaskResolution))
            {
                _ = MaskResolutionCommit(row, room, value);
                return true;
            }
            if (Project == null || row.Target != Project.Game.Settings)
            {
                return false;
            }
            switch (row.Name)
            {
                case nameof(Settings.ColorDepth):
                    _ = AskThenCommit(row, value, COLOR_DEPTH_QUESTION);
                    return true;
                case nameof(Settings.CustomResolution):
                    return ResolutionCommit(row, value);
                default:
                    return false;
            }
        }

        /// <summary>
        /// The WinForms editor's question after a new resolution (GeneralSettingsPane.HandleGameResolutionChange).
        /// </summary>
        public static string ResizeGUIsQuestion(Size oldResolution, Size newResolution)
        {
            return string.Format("You've changed your game resolution from '{0}' to '{1}'.{2}You will need to import a new background of the correct size for all your rooms.{2}{2}Would you like AGS to automatically resize all your GUIs to the new resolution?",
                Types.Utilities.ResolutionToUserString(oldResolution), Types.Utilities.ResolutionToUserString(newResolution), Environment.NewLine);
        }

        // A new resolution that the set takes: the question, then the set alone or with the GUIs' resize as one command;
        // a value that the set refuses, or the one there is, goes the row's own way
        private bool ResolutionCommit(PropertyRowViewModel row, object value)
        {
            Game game = Project.Game;
            Size oldResolution = game.Settings.CustomResolution;
            Size newResolution;
            try
            {
                newResolution = (Size)PropertyAccess.Convert(game.Settings, PropertyAccess.Find(game.Settings, row.Name), value);
            }
            catch (Exception)
            {
                return false;
            }
            if (newResolution == oldResolution || EditRules.Check(game, game.Settings, row.Name, newResolution) != null)
            {
                return false;
            }
            _ = AskResizeThenCommit(row, value, oldResolution, newResolution);
            return true;
        }

        private async Task AskResizeThenCommit(PropertyRowViewModel row, object value, Size oldResolution, Size newResolution)
        {
            if (!await Agreed(ResizeGUIsQuestion(oldResolution, newResolution)))
            {
                row.CommitNow(value);
                return;
            }
            RunTreeCommand(() =>
            {
                var commands = new List<IProjectCommand>
                {
                    SetPropertiesCommand.Create(Project.Game, "Settings", new[] { new KeyValuePair<string, object>(row.Name, Types.Utilities.ResolutionToUserString(newResolution)) }),
                    ProjectSettings.ResizeAllGUIs(Project.Game, oldResolution, newResolution),
                };
                return new CommandGroup("Set the resolution and resize the GUIs", commands.Where(command => command != null).ToList());
            });
        }

        // The question first: Yes runs the row's set (with its follow-up), No writes nothing and the cell shows the value
        private async Task AskThenCommit(PropertyRowViewModel row, object value, string question)
        {
            if (await Agreed(question))
            {
                row.CommitNow(value);
            }
            else
            {
                row.Grid.Reload();
            }
        }
    }
}
