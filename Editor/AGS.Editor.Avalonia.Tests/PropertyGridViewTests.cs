using System.Collections.Generic;
using System.Linq;
using System.Threading.Tasks;
using AGS.Editor.Panes.Room;
using AGS.Editor.ViewModels;
using AGS.Editor.Views;
using AGS.Types;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Headless;
using Avalonia.Headless.NUnit;
using Avalonia.Input;
using Avalonia.VisualTree;
using NUnit.Framework;

namespace AGS.Editor
{
    /// <summary>
    /// The property grid in the main window, without a display, on the same copy of the sample as the views' other
    /// tests: what the tree's selection shows, a cell's edit and its undo from the menu, a refused value and a refused
    /// property, the Events tab, the custom properties' rows, two objects at once, a room's item, the list of rooms.
    /// </summary>
    public partial class ProjectViewsTests
    {
        // The program's messages and questions, recorded; a question is answered at once (a completed task) with Answer,
        // else with its first choice
        private sealed class RecordingDialogs : IUserDialogs
        {
            public readonly List<string> Shown = new List<string>();
            public string Answer;

            public Task ShowMessage(string text)
            {
                Shown.Add(text);
                return Task.CompletedTask;
            }

            public Task<string> Ask(string text, IReadOnlyList<string> choices)
            {
                Shown.Add(text);
                return Task.FromResult(Answer ?? choices.FirstOrDefault());
            }

            // What a prompt is answered with: the next of PromptAnswers, else PromptAnswer
            public string PromptAnswer;
            public readonly Queue<string> PromptAnswers = new Queue<string>();

            public Task<string> Prompt(string text, string value)
            {
                Shown.Add(text);
                return Task.FromResult(PromptAnswers.Count > 0 ? PromptAnswers.Dequeue() : PromptAnswer);
            }

            // The files a file dialog is answered with
            public IReadOnlyList<string> FilesAnswer = new string[0];

            public Task<IReadOnlyList<string>> OpenFiles(string title, string filterName, IReadOnlyList<string> patterns)
            {
                Shown.Add(title);
                FilePatterns = patterns;
                return Task.FromResult(FilesAnswer);
            }

            // The patterns the last file dialog was given
            public IReadOnlyList<string> FilePatterns;

            // The file a save dialog is answered with
            public string SaveAnswer;

            public Task<string> SaveFile(string title, string filterName, IReadOnlyList<string> patterns, string suggestedName)
            {
                Shown.Add(title);
                FilePatterns = patterns;
                return Task.FromResult(SaveAnswer);
            }

            // What was put on the clipboard, the last last
            public readonly List<string> Clipboard = new List<string>();

            public Task SetClipboardText(string text)
            {
                Clipboard.Add(text);
                return Task.CompletedTask;
            }
        }

        private RecordingDialogs _dialogs;

        private PropertyGridViewModel Grid
        {
            get { return Model.Properties; }
        }

        private ProjectTreeNode Node(params string[] labels)
        {
            IReadOnlyList<ProjectTreeNode> level = Model.TreeRoots;
            ProjectTreeNode node = null;
            foreach (string label in labels)
            {
                node = level.First(n => n.Label == label);
                level = node.Children;
            }
            return node;
        }

        private ProjectTreeNode CharacterNode(string scriptName)
        {
            return Node("Characters").Children.First(n => n.Item is Character c && c.ScriptName == scriptName);
        }

        // Clicks the node's label in the tree, with Ctrl when adding it to the selection, its parents expanded first
        private void ClickNode(ProjectTreeNode node, bool control = false)
        {
            TreeView tree = _window.ProjectTree.Tree;
            var path = new List<ProjectTreeNode>();
            if (!FindPath(Model.TreeRoots, node, path))
            {
                Assert.Fail("not in the tree: " + node.Label);
            }
            ItemsControl parent = tree;
            TreeViewItem item = null;
            foreach (ProjectTreeNode step in path)
            {
                Settle();
                item = (TreeViewItem)parent.ContainerFromItem(step);
                if (step != node)
                {
                    item.IsExpanded = true;
                }
                parent = item;
            }
            item.BringIntoView();
            Settle();
            TextBlock label = item.GetVisualDescendants().OfType<TextBlock>().First(text => text.Name == "Label");
            Point center = label.TranslatePoint(new Point(label.Bounds.Width / 2, label.Bounds.Height / 2), _window).Value;
            RawInputModifiers modifiers = control ? RawInputModifiers.Control : RawInputModifiers.None;
            _window.MouseDown(center, MouseButton.Left, modifiers);
            _window.MouseUp(center, MouseButton.Left, modifiers);
            Settle();
        }

        private static bool FindPath(IEnumerable<ProjectTreeNode> nodes, ProjectTreeNode wanted, List<ProjectTreeNode> path)
        {
            foreach (ProjectTreeNode node in nodes)
            {
                path.Add(node);
                if (node == wanted || FindPath(node.Children, wanted, path))
                {
                    return true;
                }
                path.RemoveAt(path.Count - 1);
            }
            return false;
        }

        // The view of the row's grid: the side grid, or a sheet document's
        private PropertyGridView GridView(PropertyGridViewModel grid)
        {
            Settle();
            return _window.GetVisualDescendants().OfType<PropertyGridView>().First(view => view.DataContext == grid);
        }

        // The control that shows the row in its grid's view, scrolled into view
        private Control RowView(PropertyRowViewModel row)
        {
            PropertyGridView view = GridView(row.Grid);
            ListBox list = row.InEventsTab ? view.EventList : view.PropertyList;
            if (row.InEventsTab)
            {
                view.Tabs.SelectedIndex = 1;
                Settle();
            }
            list.ScrollIntoView(row);
            Settle();
            return (Control)list.ContainerFromItem(row);
        }

        private TextBox CellOf(PropertyRowViewModel row)
        {
            return RowView(row).GetVisualDescendants().OfType<TextBox>().First(box => box.Classes.Contains("cell"));
        }

        // Types the text into the row's cell, as the user does: the cell focused, its text replaced, Enter
        private void TypeInto(PropertyRowViewModel row, string text)
        {
            TextBox cell = CellOf(row);
            cell.Focus();
            cell.SelectAll();
            _window.KeyTextInput(text);
            _window.KeyPress(Key.Enter, RawInputModifiers.None, PhysicalKey.Enter, null);
            _window.KeyRelease(Key.Enter, RawInputModifiers.None, PhysicalKey.Enter, null);
            Settle();
        }

        private void ClickMenu(MenuItem item)
        {
            Assert.That(item.Command.CanExecute(item.CommandParameter), Is.True, item.Header?.ToString());
            item.Command.Execute(item.CommandParameter);
            Settle();
        }

        [AvaloniaTest]
        public void ACharacterSelectedInTheTreeShowsItsRowsByCategory()
        {
            Show();
            Assert.That(Grid.EmptyText, Is.EqualTo(PropertyGridViewModel.NOTHING_SELECTED));

            ClickNode(CharacterNode("cOne"));

            Character one = Model.Project.Game.Characters.Single(c => c.ScriptName == "cOne");
            Assert.That(Grid.Targets, Is.EqualTo(new object[] { one }));
            Assert.That(Grid.Objects.Select(o => o.Name), Is.EqualTo(new[] { one.PropertyGridTitle }));
            Assert.That(Grid.IsEmpty, Is.False);
            List<string> categories = Grid.PropertyCategories.Select(c => c.Name).ToList();
            Assert.That(categories, Is.Ordered.Using((IComparer<string>)System.StringComparer.InvariantCulture));
            Assert.That(categories, Does.Contain("Appearance").And.Contain("Movement"));
            Assert.That(Grid.FindRow("AnimationDelay").Value, Is.EqualTo(one.AnimationDelay.ToString()));
            Assert.That(Grid.FindRow("MovementSpeedX"), Is.Null, "hidden while the movement speed is uniform");
            Assert.That(Grid.HasEvents, Is.True);
            // the view lists the categories and the rows
            Settle();
            Assert.That(_window.Properties.PropertyList.ItemCount, Is.EqualTo(Grid.PropertyItems.Count));
            Assert.That(RowView(Grid.FindRow("AnimationDelay")), Is.Not.Null);

            // a collapsed category lists no row, and stays collapsed for the next object
            PropertyCategoryViewModel movement = Grid.PropertyCategories.Single(c => c.Name == "Movement");
            movement.IsExpanded = false;
            Assert.That(Grid.PropertyItems.Contains(Grid.FindRow("MovementSpeed")), Is.False);
            ClickNode(CharacterNode("cZero"));
            Assert.That(Grid.PropertyCategories.Single(c => c.Name == "Movement").IsExpanded, Is.False);
        }

        [AvaloniaTest]
        public void ATypedValueIsACommandThatTheMenuUndoes()
        {
            Show();
            ClickNode(CharacterNode("cOne"));
            Character one = Model.Project.Game.Characters.Single(c => c.ScriptName == "cOne");
            int old = one.AnimationDelay;
            Assert.That(_window.UndoItem.Command.CanExecute(null), Is.False);
            PropertyRowViewModel row = Grid.FindRow("AnimationDelay");

            TypeInto(row, "17");

            Assert.That(one.AnimationDelay, Is.EqualTo(17));
            Assert.That(Model.UndoText, Is.EqualTo("Undo: Set Characters/cOne AnimationDelay to 17"));
            Assert.That(_window.UndoItem.Header, Is.EqualTo(Model.UndoText));
            Assert.That(Grid.FindRow("AnimationDelay").Value, Is.EqualTo("17"), "the grid reloaded");
            Assert.That(Grid.SelectedRow.Name, Is.EqualTo("AnimationDelay"), "the selected row stays");
            Assert.That(Grid.FindRow("AnimationDelay"), Is.SameAs(row), "the reload keeps the row");

            ClickMenu(_window.UndoItem);

            Assert.That(one.AnimationDelay, Is.EqualTo(old));
            Assert.That(Grid.FindRow("AnimationDelay"), Is.SameAs(row));
            Assert.That(row.Value, Is.EqualTo(old.ToString()));
            Assert.That(CellOf(Grid.FindRow("AnimationDelay")).Text, Is.EqualTo(old.ToString()));
            Assert.That(Model.RedoText, Is.EqualTo("Redo: Set Characters/cOne AnimationDelay to 17"));
            ClickMenu(_window.RedoItem);
            Assert.That(one.AnimationDelay, Is.EqualTo(17));
        }

        [AvaloniaTest]
        public void ARefusedValueShowsItsErrorInTheRowAndChangesNothing()
        {
            Show();
            ClickNode(CharacterNode("cOne"));
            Character one = Model.Project.Game.Characters.Single(c => c.ScriptName == "cOne");
            int old = one.AnimationDelay;

            TypeInto(Grid.FindRow("AnimationDelay"), "many");

            PropertyRowViewModel row = Grid.FindRow("AnimationDelay");
            Assert.That(row.Error, Is.Not.Null.And.Contains("AnimationDelay"));
            Assert.That(one.AnimationDelay, Is.EqualTo(old));
            Assert.That(Model.CanUndo, Is.False);
            Assert.That(CellOf(row).Text, Is.EqualTo("many"), "the cell keeps what was typed");
            TextBlock error = RowView(row).GetVisualDescendants().OfType<TextBlock>().First(text => text.Classes.Contains("error"));
            Assert.That(error.IsVisible, Is.True);
            Assert.That(error.Text, Is.EqualTo(row.Error));

            // Escape puts the value back
            CellOf(row).Focus();
            _window.KeyPress(Key.Escape, RawInputModifiers.None, PhysicalKey.Escape, null);
            Settle();
            Assert.That(row.Error, Is.Null);
            Assert.That(CellOf(row).Text, Is.EqualTo(old.ToString()));
        }

        [AvaloniaTest]
        public void ARefusedPropertysRowIsReadOnlyWithItsReason()
        {
            Show();
            var sheet = (PropertySheetDocumentViewModel)Model.OpenNode(Node("General Settings"));

            PropertyRowViewModel targets = sheet.Grid.FindRow("GameTextEncoding");
            Assert.That(targets.Kind, Is.EqualTo(CellKind.ReadOnly));
            Assert.That(targets.Refusal, Does.Contain("text format"));
            Assert.That(targets.Tip, Is.EqualTo(targets.Refusal));
            Assert.That(RowView(targets).GetVisualDescendants().OfType<TextBox>(), Is.Empty, "no cell to type into");
            sheet.Grid.SelectedRow = targets;
            Assert.That(sheet.Grid.DescriptionText, Does.Contain(targets.Refusal));
        }

        [AvaloniaTest]
        public void TheEventsTabListsTheEventsAndATypedNameLinksOne()
        {
            Show();
            ClickNode(CharacterNode("cOne"));
            Character one = Model.Project.Game.Characters.Single(c => c.ScriptName == "cOne");
            List<PropertyRowViewModel> events = Grid.EventCategories.SelectMany(c => c.Rows).ToList();
            Assert.That(events.Select(row => row.Name), Does.Contain("OnAnyClick").And.Contain("ScriptModule"));
            PropertyRowViewModel anyClick = events.Single(row => row.Name == "OnAnyClick");
            Assert.That(anyClick.Tip, Does.Contain("cOne_AnyClick"), "the default name");

            TypeInto(anyClick, "cOne_Clicked");

            Assert.That(PropertyAccess.Get(one, "OnAnyClick"), Is.EqualTo("cOne_Clicked"));
            Assert.That(Model.UndoText, Does.Contain("OnAnyClick"));
            Model.Undo();
            Assert.That(PropertyAccess.Get(one, "OnAnyClick"), Is.Null);
        }

        [AvaloniaTest]
        public void TheCustomPropertiesExpandInPlaceAndAnEditIsOneStep()
        {
            Show();
            ClickNode(CharacterNode("cOne"));
            Character one = Model.Project.Game.Characters.Single(c => c.ScriptName == "cOne");
            PropertyRowViewModel properties = Grid.FindRow(PropertyAccess.CUSTOM_PROPERTIES);
            Assert.That(properties.Kind, Is.EqualTo(CellKind.Child));
            Assert.That(Grid.PropertyItems.Contains(properties.Children[0]), Is.False, "collapsed at first");

            properties.IsExpanded = true;

            PropertyRowViewModel weight = Grid.FindRow("Weight", true);
            Assert.That(Grid.PropertyItems.Contains(weight), Is.True);
            Assert.That(weight.Value, Is.EqualTo("70"));
            TypeInto(weight, "71");
            Assert.That(one.Properties["Weight"].Value, Is.EqualTo("71"));
            Assert.That(Grid.FindRow(PropertyAccess.CUSTOM_PROPERTIES).IsExpanded, Is.True, "stays expanded over the reload");

            ClickMenu(_window.UndoItem);

            Assert.That(one.Properties["Weight"].Value, Is.EqualTo("70"));
            Assert.That(Model.CanUndo, Is.False);
        }

        [AvaloniaTest]
        public void TwoCharactersSelectedWithCtrlAreEditedAndUndoneTogether()
        {
            Show();
            Character zero = Model.Project.Game.Characters.Single(c => c.ScriptName == "cZero");
            Character one = Model.Project.Game.Characters.Single(c => c.ScriptName == "cOne");
            int zeroOld = zero.AnimationDelay, oneOld = one.AnimationDelay;

            ClickNode(CharacterNode("cZero"));
            ClickNode(CharacterNode("cOne"), true);

            Assert.That(Grid.Targets, Is.EquivalentTo(new object[] { zero, one }));
            Assert.That(Grid.Objects.Count, Is.EqualTo(2));
            Assert.That(Grid.FindRow(PropertyAccess.CUSTOM_PROPERTIES).Kind, Is.Not.EqualTo(CellKind.Child), "no child rows for two");
            Assert.That(Grid.FindRow("ScriptName").Value, Is.Empty, "the names differ");

            TypeInto(Grid.FindRow("AnimationDelay"), "23");

            Assert.That(zero.AnimationDelay, Is.EqualTo(23));
            Assert.That(one.AnimationDelay, Is.EqualTo(23));
            Assert.That(Model.UndoText, Is.EqualTo("Undo: Set AnimationDelay of 2 objects"));
            Assert.That(Grid.FindRow("AnimationDelay").Value, Is.EqualTo("23"), "the same in both");
            Assert.That(Grid.Targets.Count, Is.EqualTo(2), "the tree's selection stays over the tree made again");
            Assert.That(_window.ProjectTree.Tree.SelectedItems.Cast<ProjectTreeNode>().Select(n => n.Item), Is.EquivalentTo(new object[] { zero, one }),
                "the tree shows the same selection, of its new nodes");

            ClickMenu(_window.UndoItem);

            Assert.That(zero.AnimationDelay, Is.EqualTo(zeroOld));
            Assert.That(one.AnimationDelay, Is.EqualTo(oneOld));
            Assert.That(Model.CanUndo, Is.False);
        }

        [AvaloniaTest]
        public void ARoomsSelectedHotspotIsShownAndARenameShowsInTheTrees()
        {
            Show();
            RoomDocumentViewModel document = Model.OpenRoom(1);
            Settle();
            Assert.That(Grid.Targets, Is.EqualTo(new object[] { document.Room }), "the active room");
            Assert.That(Grid.Objects.Select(o => o.Target), Does.Contain(document.Room).And.Contain(document.Room.Hotspots[1])
                .And.Contain(document.Room.Objects[0]));

            document.SelectedNode = document.LayerTree.Find("Hotspots/0001");

            RoomHotspot hotspot = document.Room.Hotspots[1];
            Assert.That(Grid.Targets, Is.EqualTo(new object[] { hotspot }));
            Assert.That(Grid.SelectedObject.Name, Is.EqualTo(hotspot.PropertyGridTitle));

            TypeInto(Grid.FindRow("ScriptName"), "hRenamed");

            Assert.That(hotspot.ScriptName, Is.EqualTo("hRenamed"));
            Assert.That(document.LayerTree.Find("Hotspots/0001").Text, Does.StartWith("hRenamed"));
            Assert.That(document.SelectedLayerNode.Text, Does.StartWith("hRenamed"));
            Assert.That(Grid.Targets, Is.EqualTo(new object[] { hotspot }), "the hotspot stays selected");

            // the room itself, chosen in the list above the grid: its description is the project tree's label
            Grid.SelectedObject = Grid.Objects.Single(o => o.Target == document.Room);
            TypeInto(Grid.FindRow("Description"), "The renamed room");
            Assert.That(Node("Rooms").Children.Select(n => n.Label), Has.Some.Contains("The renamed room"));
            Assert.That(document.Room.Modified, Is.True);
        }

        [AvaloniaTest]
        public void AStartingRoomsListHasTheGamesRooms()
        {
            Show();
            ClickNode(CharacterNode("cOne"));

            PropertyRowViewModel startingRoom = Grid.FindRow("StartingRoom");

            Assert.That(startingRoom.Kind, Is.EqualTo(CellKind.Choice));
            Assert.That(startingRoom.Choices, Is.EqualTo(new[] { "(None)" }.Concat(Model.Project.Game.Rooms.Select(r => r.Number + ": " + r.Description))));
            ComboBox list = RowView(startingRoom).GetVisualDescendants().OfType<ComboBox>().Single();
            Assert.That(list.ItemCount, Is.EqualTo(3));
            list.SelectedItem = startingRoom.Choices[1];
            Assert.That(list.DataContext, Is.SameAs(startingRoom), "the list's row");
            Assert.That(startingRoom.Error, Is.Null);
            Assert.That(list.SelectedItem, Is.EqualTo(startingRoom.Choices[1]), "selected");
            Assert.That(Model.Project.Game.Characters.Single(c => c.ScriptName == "cOne").StartingRoom, Is.EqualTo(1));
        }

        // A room's node selects the room held in memory; one that is not held is not read for it. A list's node is its root
        // folder, shown where it has a property to set (the audio's defaults)
        [AvaloniaTest]
        public void ARoomNotInMemoryIsNotOpenedForTheGrid()
        {
            Show();
            ClickNode(Node("Rooms").Children[1]);

            Assert.That(Grid.EmptyText, Is.EqualTo(MainWindowViewModel.RoomNotOpenLine(2)));
            Assert.That(Model.Project.Game.HeldRooms, Is.Empty);

            ClickNode(Node("Characters"));
            Assert.That(Grid.EmptyText, Is.EqualTo("Characters has no properties here"));
            ClickNode(Node("Audio"));
            Assert.That(Grid.Targets, Is.EqualTo(new object[] { Model.Project.Game.RootAudioClipFolder }));

            Model.OpenRoom(2);
            ClickNode(Node("Rooms").Children[1].Children[0]);
            Assert.That(Grid.Targets, Is.EqualTo(new object[] { Model.Project.Game.HeldRooms[2] }));
        }

        // Ctrl+Z in a text box is the box's own undo; elsewhere it is the menu's
        [AvaloniaTest]
        public void CtrlZInATextBoxIsNotTheMenus()
        {
            Show();
            ClickNode(CharacterNode("cOne"));
            TypeInto(Grid.FindRow("AnimationDelay"), "17");
            Assert.That(Model.CanUndo, Is.True);

            TextBox cell = CellOf(Grid.FindRow("AnimationDelay"));
            cell.Focus();
            _window.KeyTextInput("9");
            Settle();
            Assert.That(cell.IsFocused, Is.True, "focused");
            Assert.That(cell.Text, Does.Contain("9"), "typed");
            _window.KeyPress(Key.Z, RawInputModifiers.Control, PhysicalKey.Z, "z");
            _window.KeyRelease(Key.Z, RawInputModifiers.Control, PhysicalKey.Z, "z");
            Settle();
            Assert.That(Model.CanUndo, Is.True, "the box took Ctrl+Z");

            // the box's text put back first: leaving it commits what it holds
            _window.KeyPress(Key.Escape, RawInputModifiers.None, PhysicalKey.Escape, null);
            var treeItem = (TreeViewItem)_window.ProjectTree.Tree.ContainerFromIndex(0);
            treeItem.Focus();
            Settle();
            Assert.That(_window.FocusManager.GetFocusedElement(), Is.SameAs(treeItem));
            Assert.That(Model.Project.Changes.Done.Count, Is.EqualTo(1));
            _window.KeyPress(Key.Z, RawInputModifiers.Control, PhysicalKey.Z, "z");
            _window.KeyRelease(Key.Z, RawInputModifiers.Control, PhysicalKey.Z, "z");
            Settle();
            Assert.That(Model.CanUndo, Is.False, "the menu's undo");
        }

        // A reload of the same rows keeps the list and the cell: the list does not move, the focus stays
        [AvaloniaTest]
        public void ACommitNearTheEndOfTheListKeepsItsScrollAndFocus()
        {
            Show();
            ClickNode(CharacterNode("cOne"));
            PropertyRowViewModel last = Grid.PropertyItems.OfType<PropertyRowViewModel>().Last(row => row.Kind == CellKind.Number);
            string newValue = (int.Parse(last.Value) + 1).ToString();
            TextBox cell = CellOf(last);
            ScrollViewer scroller = _window.Properties.PropertyList.GetVisualDescendants().OfType<ScrollViewer>().First();
            Assert.That(scroller.Offset.Y, Is.GreaterThan(0), "scrolled down to the row");
            Vector offset = scroller.Offset;

            cell.Focus();
            cell.SelectAll();
            _window.KeyTextInput(newValue);
            _window.KeyPress(Key.Enter, RawInputModifiers.None, PhysicalKey.Enter, null);
            _window.KeyRelease(Key.Enter, RawInputModifiers.None, PhysicalKey.Enter, null);
            Settle();

            Assert.That(Model.CanUndo, Is.True, last.Name);
            Assert.That(last.Value, Is.EqualTo(newValue));
            Assert.That(scroller.Offset, Is.EqualTo(offset));
            Assert.That(_window.FocusManager.GetFocusedElement(), Is.SameAs(cell));
        }

        // A switch that shows a row the state hid lists it: the rows are made again
        [AvaloniaTest]
        public void ACommitThatShowsAHiddenRowListsIt()
        {
            Show();
            ClickNode(CharacterNode("cOne"));
            Assert.That(Grid.FindRow("MovementSpeedX"), Is.Null);
            PropertyRowViewModel uniform = Grid.FindRow("UniformMovementSpeed");

            uniform.CheckValue = !uniform.CheckValue;

            PropertyRowViewModel speedX = Grid.FindRow("MovementSpeedX");
            Assert.That(speedX, Is.Not.Null);
            Assert.That(Grid.PropertyItems, Does.Contain(speedX));
            Assert.That(RowView(speedX), Is.Not.Null);
        }

        // A room document's tab has the room's title, also after a command changed its description
        [AvaloniaTest]
        public void ARoomsTabFollowsItsDescription()
        {
            Show();
            RoomDocumentViewModel document = Model.OpenRoom(1);
            Settle();
            Grid.Select(new object[] { document.Room });

            TypeInto(Grid.FindRow("Description"), "Another description");

            Assert.That(document.Title, Is.EqualTo("Room 1: Another description"));
            Assert.That(_window.Docking.TabTitles, Is.EqualTo(new[] { document.Title }));
        }

        // An undo whose object the game no longer holds cuts the history and says so in a message
        [AvaloniaTest]
        public void AnUndoThatCannotRunIsShownAsAMessage()
        {
            Show();
            ClickNode(CharacterNode("cOne"));
            TypeInto(Grid.FindRow("AnimationDelay"), "17");
            Character one = Model.Project.Game.Characters.Single(c => c.ScriptName == "cOne");
            Model.Project.Game.RootCharacterFolder.Items.Remove(one);

            Model.Undo();

            Assert.That(_dialogs.Shown.Single(), Does.EndWith(CommandStack.HISTORY_CUT));
            Assert.That(Model.CanUndo, Is.False);
        }
    }
}
