using System;
using System.Linq;
using AGS.Editor.ViewModels;
using AGS.Types;
using Avalonia.Controls;
using Avalonia.Headless.NUnit;
using Avalonia.VisualTree;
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

        // A new resolution: the question whether to resize the GUIs; No sets the resolution alone, Yes both in one undo
        // step; a resolution without a width is refused at the cell
        [AvaloniaTest]
        public void ANewResolutionAsksWhetherToResizeTheGUIs()
        {
            Show();
            Game game = Model.Project.Game;
            System.Drawing.Size old = game.Settings.CustomResolution;
            NormalGUI gui = game.RootGUIFolder.AllItemsFlat.OfType<NormalGUI>().First();
            int width = gui.Width;
            PropertySheetDocumentViewModel sheet = OpenGeneralSettings();
            string doubled = (old.Width * 2) + " x " + (old.Height * 2);

            _dialogs.Answer = MainWindowViewModel.NO;
            sheet.Grid.FindRow("CustomResolution").Commit(doubled);
            Settle();
            Assert.That(_dialogs.Shown.Last(), Is.EqualTo(MainWindowViewModel.ResizeGUIsQuestion(old, new System.Drawing.Size(old.Width * 2, old.Height * 2))));
            Assert.That(game.Settings.CustomResolution.Width, Is.EqualTo(old.Width * 2));
            Assert.That(gui.Width, Is.EqualTo(width), "the GUIs as they were");
            Model.Undo();
            Assert.That(game.Settings.CustomResolution, Is.EqualTo(old));

            _dialogs.Answer = null;
            sheet.Grid.FindRow("CustomResolution").Commit(doubled);
            Settle();
            Assert.That(game.Settings.CustomResolution.Width, Is.EqualTo(old.Width * 2));
            Assert.That(gui.Width, Is.EqualTo(width * 2));
            Model.Undo();
            Assert.That(game.Settings.CustomResolution, Is.EqualTo(old), "one undo step");
            Assert.That(gui.Width, Is.EqualTo(width));

            PropertyRowViewModel row = sheet.Grid.FindRow("CustomResolution");
            row.Commit("0 x 200");
            Assert.That(row.Error, Does.Contain("at least 1"));
            row.Commit("wide");
            Assert.That(row.HasError, Is.True);
            Assert.That(game.Settings.CustomResolution, Is.EqualTo(old));
        }

        // The release date's date cell: a day chosen is a command, which Undo takes back; the time stays
        [AvaloniaTest]
        public void TheReleaseDateIsADateCell()
        {
            Show();
            Settings settings = Model.Project.Game.Settings;
            DateTime old = settings.ReleaseDate;
            PropertySheetDocumentViewModel sheet = OpenGeneralSettings();
            PropertyRowViewModel row = sheet.Grid.FindRow("ReleaseDate");
            Assert.That(row.Kind, Is.EqualTo(CellKind.Date));
            Assert.That(RowView(row).GetVisualDescendants().OfType<CalendarDatePicker>().Single().SelectedDate.Value.Date, Is.EqualTo(old.Date));

            row.DateValue = new DateTime(2030, 5, 6);
            Settle();
            Assert.That(settings.ReleaseDate.Date, Is.EqualTo(new DateTime(2030, 5, 6)));
            Assert.That(settings.ReleaseDate.TimeOfDay, Is.EqualTo(old.TimeOfDay));
            Model.Undo();
            Assert.That(settings.ReleaseDate, Is.EqualTo(old));
        }

        // The build targets' checklist: the data file checked and fixed, the program's targets, a target the project names
        // that the program cannot build marked so; a check is a command, which Undo takes back
        [AvaloniaTest]
        public void TheBuildTargetsAreAChecklist()
        {
            Show();
            Settings settings = Model.Project.Game.Settings;
            settings.BuildTargets = "Windows";
            PropertySheetDocumentViewModel sheet = OpenGeneralSettings();
            PropertyRowViewModel row = sheet.Grid.FindRow("BuildTargets");
            Assert.That(row.Kind, Is.EqualTo(CellKind.BuildTargets));
            BuildTargetChoice data = row.ShownTargets.First();
            Assert.That((data.Name, data.IsChecked, data.CanChange), Is.EqualTo(("DataFile", true, false)));
            BuildTargetChoice windows = row.ShownTargets.Single(c => c.Name == "Windows");
            Assert.That((windows.IsChecked, windows.IsAvailable, windows.Label), Is.EqualTo((true, false, "Windows (cannot be built here)")));
            Assert.That(row.ShownTargets.Select(c => c.Name), Has.Member("Linux").And.Member("Web"));
            Assert.That(RowView(row).GetVisualDescendants().OfType<CheckBox>().Count(), Is.EqualTo(row.ShownTargets.Count));

            row.ShownTargets.Single(c => c.Name == "Linux").IsChecked = true;
            Settle();
            Assert.That(settings.BuildTargets, Is.EqualTo("Linux, Windows"));
            Assert.That(sheet.Grid.FindRow("BuildTargets").ShownTargets.Single(c => c.Name == "Linux").IsChecked, Is.True);
            Model.Undo();
            Assert.That(settings.BuildTargets, Is.EqualTo("Windows"));
            data.IsChecked = false;
            Assert.That(settings.BuildTargets, Is.EqualTo("Windows"), "the data file is not unchecked");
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
