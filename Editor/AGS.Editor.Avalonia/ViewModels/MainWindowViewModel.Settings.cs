using System;
using System.Collections.Generic;
using System.Threading.Tasks;
using AGS.Types;

namespace AGS.Editor.ViewModels
{
    /// <summary>
    /// The settings whose change the user decides on before it runs (PropertyGridViewModel.CommitOverride of the grids
    /// that show the game's Settings): the color depth asks first, and No writes nothing.
    /// </summary>
    public sealed partial class MainWindowViewModel
    {
        // The WinForms editor's questions (GeneralSettingsPane)
        public const string COLOR_DEPTH_QUESTION = "Changing the game color depth can invalidate your existing sprites and room backgrounds. Are you sure you want to continue?";

        // A commit of a row of the game's Settings that asks first: true when it took the commit
        private bool SettingsCommit(PropertyRowViewModel row, object value)
        {
            if (Project == null || row.Target != Project.Game.Settings)
            {
                return false;
            }
            switch (row.Name)
            {
                case nameof(Settings.ColorDepth):
                    _ = AskThenCommit(row, value, COLOR_DEPTH_QUESTION);
                    return true;
                default:
                    return false;
            }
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
