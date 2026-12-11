using System.Linq;
using AGS.Editor.ViewModels;
using AGS.Types;
using Avalonia.Headless.NUnit;
using NUnit.Framework;

namespace AGS.Editor
{
    /// <summary>
    /// The general settings that ask before they change, in the program's sheet, without a display: No writes nothing,
    /// Yes runs the set with its follow-up, one undo step.
    /// </summary>
    public partial class ProjectViewsTests
    {
        private PropertySheetDocumentViewModel OpenGeneralSettings()
        {
            var sheet = (PropertySheetDocumentViewModel)Model.OpenNode(Node("General Settings"));
            Settle();
            return sheet;
        }

        [AvaloniaTest]
        public void TheColorDepthAsksFirst()
        {
            Show();
            Settings settings = Model.Project.Game.Settings;
            GameColorDepth depth = settings.ColorDepth;
            PropertySheetDocumentViewModel sheet = OpenGeneralSettings();
            string shown = sheet.Grid.FindRow("ColorDepth").Value;

            _dialogs.Answer = MainWindowViewModel.NO;
            sheet.Grid.FindRow("ColorDepth").Commit(GameColorDepth.Palette.ToString());
            Settle();
            Assert.That(_dialogs.Shown.Last(), Is.EqualTo(MainWindowViewModel.COLOR_DEPTH_QUESTION));
            Assert.That(settings.ColorDepth, Is.EqualTo(depth), "No writes nothing");
            Assert.That(Model.CanUndo, Is.False);
            Assert.That(sheet.Grid.FindRow("ColorDepth").Value, Is.EqualTo(shown));

            _dialogs.Answer = null;
            sheet.Grid.FindRow("ColorDepth").Commit(GameColorDepth.Palette.ToString());
            Settle();
            Assert.That(settings.ColorDepth, Is.EqualTo(GameColorDepth.Palette));
            Model.Undo();
            Assert.That(settings.ColorDepth, Is.EqualTo(depth));
        }
    }
}
