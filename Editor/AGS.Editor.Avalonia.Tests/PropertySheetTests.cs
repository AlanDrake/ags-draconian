using System.Linq;
using AGS.Editor.ViewModels;
using AGS.Editor.Views;
using AGS.Types;
using Avalonia.Controls;
using Avalonia.Headless;
using Avalonia.Headless.NUnit;
using Avalonia.Input;
using NUnit.Framework;

namespace AGS.Editor
{
    /// <summary>
    /// General Settings and Default Setup open as documents with a grid of their own, as the WinForms editor's
    /// BigPropertySheet panes: Enter on the node opens the sheet, a second open brings the same document, an edit there
    /// is one command and its undo shows in the sheet, the side grid shows nothing for them, the game's name in the sheet
    /// is the window's title.
    /// </summary>
    public partial class ProjectViewsTests
    {
        // Enter on the node, as the user opens it
        private PropertySheetDocumentViewModel OpenWithEnter(ProjectTreeNode node)
        {
            ClickNode(node);
            _window.KeyPress(Key.Enter, RawInputModifiers.None, PhysicalKey.Enter, null);
            _window.KeyRelease(Key.Enter, RawInputModifiers.None, PhysicalKey.Enter, null);
            Settle();
            return (PropertySheetDocumentViewModel)Model.ActiveDocument;
        }

        [AvaloniaTest]
        public void GeneralSettingsAndDefaultSetupOpenAsSheets()
        {
            Show();
            Game game = Model.Project.Game;

            PropertySheetDocumentViewModel settings = OpenWithEnter(Node("General Settings"));
            PropertySheetDocumentViewModel setup = (PropertySheetDocumentViewModel)Model.OpenNode(Node("Default Setup"));

            Assert.That(settings.Grid.Targets, Is.EqualTo(new object[] { game.Settings }));
            Assert.That(setup.Grid.Targets, Is.EqualTo(new object[] { game.DefaultSetup }));
            Assert.That(settings.Grid.FindRow("GameName").Value, Is.EqualTo(game.Settings.GameName));
            Assert.That(setup.Grid.FindRow("GraphicsDriver"), Is.Not.Null);
            Settle();
            Assert.That(_window.Docking.TabTitles, Is.EqualTo(new[] { "General Settings", "Default Setup" }));
            Assert.That(GridView(setup.Grid).ObjectList.IsVisible, Is.False, "no list of objects above a sheet (the active one)");
            Assert.That(GridView(Grid).ObjectList.IsVisible, Is.True);

            Assert.That(Model.OpenNode(Node("General Settings")), Is.SameAs(settings), "a second open");
            Assert.That(Model.Documents.Count, Is.EqualTo(2));
            Assert.That(Model.ActiveDocument, Is.SameAs(settings));
        }

        [AvaloniaTest]
        public void AnEditInASheetIsOneCommandThatUndoPutsBack()
        {
            Show();
            PropertySheetDocumentViewModel settings = (PropertySheetDocumentViewModel)Model.OpenNode(Node("General Settings"));
            Settings game = Model.Project.Game.Settings;
            string old = game.Description;
            PropertyRowViewModel row = settings.Grid.FindRow("Description");

            TypeInto(row, "A sheet's edit");

            Assert.That(game.Description, Is.EqualTo("A sheet's edit"));
            Assert.That(Model.Project.Changes.Done.Count, Is.EqualTo(1));
            Model.Undo();
            Settle();
            Assert.That(game.Description, Is.EqualTo(old));
            Assert.That(settings.Grid.FindRow("Description").Value, Is.EqualTo(old ?? string.Empty));
            Assert.That(CellOf(settings.Grid.FindRow("Description")).Text, Is.EqualTo(old ?? string.Empty));
        }

        // The sheets show their objects: the side grid shows nothing for their nodes, and nothing while a sheet is active
        [AvaloniaTest]
        public void TheSideGridIsEmptyForASheet()
        {
            Show();
            ClickNode(CharacterNode("cOne"));
            Assert.That(Grid.IsEmpty, Is.False);

            ClickNode(Node("General Settings"));
            Assert.That(Grid.EmptyText, Is.EqualTo(PropertyGridViewModel.NOTHING_SELECTED));

            ClickNode(CharacterNode("cOne"));
            Model.OpenNode(Node("Default Setup"));
            Assert.That(Grid.EmptyText, Is.EqualTo(PropertyGridViewModel.NOTHING_SELECTED), "while the sheet is active");
        }

        [AvaloniaTest]
        public void TheGamesNameInTheSheetIsTheWindowsTitle()
        {
            Show();
            PropertySheetDocumentViewModel settings = (PropertySheetDocumentViewModel)Model.OpenNode(Node("General Settings"));

            TypeInto(settings.Grid.FindRow("GameName"), "Renamed game");

            Assert.That(_window.Title, Is.EqualTo("Renamed game - " + AGS.Types.Version.AGS_EDITOR_TITLE));
        }
    }
}
