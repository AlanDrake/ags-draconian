using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using AGS.Editor.ViewModels;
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
    /// The project tree's commands in the program, without a display (ProjectTreeCommands through MainWindowViewModel's
    /// tree methods and the tree view): New of each kind, Delete and Undo, a save and a load of what was made; the rename
    /// in place with F2, Enter and Escape, accepted and refused; folders made, renamed, deleted with their contents, moved
    /// up and down; drops before, into and after; a deleted script module's document closed and its text back after the
    /// undo; F2 and Del of the tree, not of a text box; the menus of a root, a folder, an element and a fixed node.
    /// </summary>
    public partial class ProjectViewsTests
    {
        private TreeMenuEntry MenuEntry(ProjectTreeNode node, string header)
        {
            return Model.TreeMenu(node, new[] { node }).Single(e => e.Header == header);
        }

        private IReadOnlyList<string> MenuHeaders(ProjectTreeNode node)
        {
            return Model.TreeMenu(node, new[] { node }).Select(e => e.Header ?? "-").ToList();
        }

        private List<ProjectTreeNode> SelectedNodes()
        {
            return _window.ProjectTree.Tree.SelectedItems.OfType<ProjectTreeNode>().ToList();
        }

        private ProjectTreeNode NodeOfItem(object item)
        {
            return All(Model.TreeRoots).FirstOrDefault(n => ReferenceEquals(n.Item, item) && n.Path != null);
        }

        private static IEnumerable<ProjectTreeNode> All(IEnumerable<ProjectTreeNode> nodes)
        {
            return nodes.SelectMany(n => new[] { n }.Concat(All(n.Children)));
        }

        // The node's menu entry run as a click on it does
        private void Run(ProjectTreeNode node, string header)
        {
            MenuEntry(node, header).Run();
            Settle();
        }

        private void PressKey(Key key)
        {
            _window.KeyPress(key, RawInputModifiers.None, key == Key.F2 ? PhysicalKey.F2 : key == Key.Delete ? PhysicalKey.Delete :
                key == Key.Enter ? PhysicalKey.Enter : PhysicalKey.Escape, null);
            Settle();
        }

        // Each kind that New makes: the node made and selected (in rename where it has one); Undo takes it away; Delete
        // takes it away and Undo brings it back; the project saved and loaded by the core holds what was made
        [AvaloniaTest]
        public void NewMakesEachKindAndDeleteAndUndoTakeItAwayAndBack()
        {
            Show();
            var kinds = new (string[] Node, string Entry, string List)[]
            {
                (new[] { "Characters" }, "New character", "Characters"),
                (new[] { "Inventory items" }, "New Inventory Item", "InventoryItems"),
                (new[] { "GUIs" }, "New GUI", "GUIs"),
                (new[] { "GUIs" }, "New Text Window GUI", "GUIs"),
                (new[] { "Views" }, "New View", "Views"),
                (new[] { "Dialogs" }, "New Dialog", "Dialogs"),
                (new[] { "Scripts" }, "New script", "ScriptModules"),
                (new[] { "Mouse cursors" }, "New Cursor", "Cursors"),
                (new[] { "Audio", "Types" }, "New audio type", "AudioClipTypes"),
                (new[] { "Translations" }, "New translation", "Translations"),
            };
            Game game = Model.Project.Game;
            foreach (var kind in kinds)
            {
                int count = EntityPaths.Children(game, kind.List, 0, int.MaxValue).Total;
                Run(Node(kind.Node), kind.Entry);
                Assert.That(EntityPaths.Children(game, kind.List, 0, int.MaxValue).Total, Is.EqualTo(count + 1), kind.Entry);
                ProjectTreeNode made = SelectedNodes().Single();
                object item = made.Item;
                Assert.That(made.Path, Does.StartWith(kind.List + "/"), kind.Entry);
                Assert.That(Model.RenamingNodeID, Is.EqualTo(made.ID), kind.Entry + ": in rename");
                Model.CancelRename();

                Model.Undo();
                Settle();
                Assert.That(NodeOfItem(item), Is.Null, kind.Entry + ": undone");
                Model.Redo();
                Settle();
                if (kind.List == "Cursors")
                {
                    // A cursor made among the built-in ones (the sample has three) is not deleted
                    Assert.That(Model.DeleteTreeNodes(new[] { NodeOfItem(item) }), Is.False);
                    Assert.That(_dialogs.Shown.Last(), Does.Contain("built-in"));
                    continue;
                }
                Assert.That(Model.DeleteTreeNodes(new[] { NodeOfItem(item) }), Is.True, kind.Entry);
                Assert.That(NodeOfItem(item), Is.Null, kind.Entry + ": deleted");
                Model.Undo();
                Settle();
                Assert.That(NodeOfItem(item), Is.Not.Null, kind.Entry + ": the undo of the delete");
            }

            Assert.That(Model.Save(), Is.True);
            _window.Close();
            _window = null;
            TestProject loaded = TestProject.LoadFolder(_projectDir);
            foreach (string list in kinds.Select(k => k.List).Distinct())
            {
                Assert.That(EntityPaths.Children(loaded.Game, list, 0, int.MaxValue).Entries.Select(e => e.Path),
                    Is.EqualTo(EntityPaths.Children(game, list, 0, int.MaxValue).Entries.Select(e => e.Path)), list);
            }
            Assert.That(File.Exists(Path.Combine(_projectDir, "NewScript.asc")) && File.Exists(Path.Combine(_projectDir, "New Translation.po")), Is.True);
        }

        // F2 on a node puts it into rename, Enter runs it (the label follows), a refusal is told and the box stays open with
        // the text typed, Escape leaves
        [AvaloniaTest]
        public void ARenameInPlaceIsAcceptedRefusedOrLeft()
        {
            Show();
            ClickNode(CharacterNode("cOne"));
            _window.ProjectTree.Tree.Focus();
            PressKey(Key.F2);
            Assert.That(Model.RenamingNodeID, Is.EqualTo(CharacterNode("cOne").ID));
            TextBox box = _window.ProjectTree.Tree.GetVisualDescendants().OfType<TextBox>().Single(b => b.Name == "RenameBox" && b.IsVisible);
            Assert.That(box.IsFocused, Is.True);
            Assert.That(box.Text, Is.EqualTo("cOne"));

            box.Text = "cZero";
            PressKey(Key.Enter);
            Assert.That(_dialogs.Shown.Last(), Does.Contain(EditRules.SCRIPT_NAME_USED));
            Assert.That(Model.RenamingNodeID, Is.Not.Null, "the box stays open");
            Assert.That(Model.RenameText, Is.EqualTo("cZero"));

            box.Text = "cHero";
            PressKey(Key.Enter);
            Assert.That(Model.RenamingNodeID, Is.Null);
            Assert.That(Node("Characters").Children.Any(n => n.Label.EndsWith(": cHero")), Is.True, "the label follows");

            ClickNode(CharacterNode("cHero"));
            _window.ProjectTree.Tree.Focus();
            PressKey(Key.F2);
            box = _window.ProjectTree.Tree.GetVisualDescendants().OfType<TextBox>().Single(b => b.Name == "RenameBox" && b.IsVisible);
            box.Text = "cOther";
            PressKey(Key.Escape);
            Assert.That(Model.RenamingNodeID, Is.Null);
            Assert.That(CharacterNode("cHero"), Is.Not.Null, "nothing changed");
            Assert.That(Model.BeginRename(CharacterNode("cHero")), Is.True);
            Assert.That(Model.CommitRename(), Is.True, "a text that changes nothing closes the box");
            Assert.That(Model.UndoText, Does.Contain("cHero"));
        }

        // A folder made, renamed, its contents deleted with it and back by the undo, moved up and down
        [AvaloniaTest]
        public void FoldersAreMadeRenamedDeletedAndMoved()
        {
            Show();
            Game game = Model.Project.Game;
            Run(Node("Characters"), MainWindowViewModel.NEW_FOLDER);
            Assert.That(SelectedNodes().Single().Label, Is.EqualTo("New folder"));
            Model.RenameText = "Town";
            Assert.That(Model.CommitRename(), Is.True);
            Run(Node("Characters"), MainWindowViewModel.NEW_FOLDER);
            Model.CancelRename();
            Assert.That(game.RootCharacterFolder.SubFolders.Select(f => f.Name), Is.EqualTo(new[] { "Town", "New folder" }));

            Run(Node("Characters", "New folder"), MainWindowViewModel.MOVE_UP);
            Assert.That(game.RootCharacterFolder.SubFolders.Select(f => f.Name), Is.EqualTo(new[] { "New folder", "Town" }));
            Run(Node("Characters", "New folder"), MainWindowViewModel.MOVE_DOWN);
            Assert.That(game.RootCharacterFolder.SubFolders.Select(f => f.Name), Is.EqualTo(new[] { "Town", "New folder" }));

            int count = game.Characters.Count;
            Assert.That(Model.DropTreeNodes(new[] { CharacterNode("cOne") }, Node("Characters", "Town"), TreeDropSide.Into), Is.True);
            Run(Node("Characters", "Town"), MainWindowViewModel.DELETE);
            Assert.That(game.Characters.Count, Is.EqualTo(count - 1));
            Assert.That(game.RootCharacterFolder.SubFolders.Select(f => f.Name), Is.EqualTo(new[] { "New folder" }));
            Model.Undo();
            Settle();
            Assert.That(game.Characters.Count, Is.EqualTo(count));
            Assert.That(Node("Characters", "Town").Children.Single().Label, Does.EndWith(": cOne"));
        }

        // Drops before, into and after, across folders and inside one; one onto another list is refused
        [AvaloniaTest]
        public void NodesAreDroppedBeforeIntoAndAfter()
        {
            Show();
            Game game = Model.Project.Game;
            Run(Node("Characters"), MainWindowViewModel.NEW_FOLDER);
            Model.CancelRename();
            ProjectTreeNode folder = Node("Characters", "New folder");
            Assert.That(Model.DropTreeNodes(new[] { CharacterNode("cOne"), CharacterNode("cZero") }, folder, TreeDropSide.Into), Is.True);
            Assert.That(game.RootCharacterFolder.SubFolders[0].Items.Select(c => c.ScriptName), Is.EqualTo(new[] { "cOne", "cZero" }));
            ProjectTreeNode zero = Node("Characters", "New folder").Children.Single(n => n.Label.EndsWith("cZero"));
            Assert.That(Model.DropTreeNodes(new[] { CharacterNode("cInteractive") }, zero, TreeDropSide.Before), Is.True);
            zero = Node("Characters", "New folder").Children.Single(n => n.Label.EndsWith("cZero"));
            ProjectTreeNode one = Node("Characters", "New folder").Children.Single(n => n.Label.EndsWith("cOne"));
            Assert.That(Model.DropTreeNodes(new[] { one }, zero, TreeDropSide.After), Is.True);
            Assert.That(game.RootCharacterFolder.SubFolders[0].Items.Select(c => c.ScriptName), Is.EqualTo(new[] { "cInteractive", "cZero", "cOne" }));

            Assert.That(Model.TreeDropRefusal(new[] { Node("GUIs").Children.First() }, Node("Characters"), TreeDropSide.Into), Does.Contain("GUIs only"));
            int shown = _dialogs.Shown.Count;
            Assert.That(Model.DropTreeNodes(new[] { Node("GUIs").Children.First() }, Node("Characters"), TreeDropSide.Into), Is.False);
            Assert.That(_dialogs.Shown.Count, Is.EqualTo(shown + 1));
        }

        // A deleted module's open script closes, its text in the script; the undo brings the module back with the text and
        // does not open the document again
        [AvaloniaTest]
        public void ADeletedModulesDocumentClosesAndItsTextIsBackAfterTheUndo()
        {
            Show();
            Run(Node("Scripts"), "New script");
            Model.CancelRename();
            ScriptAndHeader module = Model.Project.Game.RootScriptFolder.Items[0];
            ScriptDocumentViewModel document = Model.OpenScript(module.Script);
            document.ReplaceText("// typed in the pane");
            Settle();

            Assert.That(Model.DeleteTreeNodes(new[] { NodeOfItem(module) }), Is.True);
            Settle();
            Assert.That(Model.Documents, Does.Not.Contain(document));
            Model.Undo();
            Settle();
            Assert.That(NodeOfItem(module), Is.Not.Null);
            Assert.That(module.Script.Text, Is.EqualTo("// typed in the pane"));
            Assert.That(Model.Documents.OfType<ScriptDocumentViewModel>().Any(d => d.Script == module.Script), Is.False);
        }

        // A build after a module made and renamed, a character made and a module deleted: the save it runs writes the new
        // module under its name and the tools run without an error
        [AvaloniaTest]
        public void ABuildTakesWhatTheTreesCommandsMade()
        {
            WriteScripts();
            ShowWithTools(ToolsFolder(SuccessWithWarning));
            Run(Node("Scripts"), "New script");
            Model.RenameText = "Town";
            Assert.That(Model.CommitRename(), Is.True);
            Run(Node("Characters"), "New character");
            Model.CancelRename();
            ScriptAndHeader tap = Model.Project.Game.RootScriptFolder.AllItemsFlat.Single(m => m.Name == "tap");
            Assert.That(Model.DeleteTreeNodes(new[] { NodeOfItem(tap) }), Is.True);

            CompileMessages messages = Model.Build(false);
            Settle();

            Assert.That(messages.HasErrors, Is.False, string.Join(Environment.NewLine, messages.Select(m => m.AsString)));
            Assert.That(File.Exists(Path.Combine(_projectDir, "Town.asc")) && File.Exists(Path.Combine(_projectDir, "Town.ash")), Is.True);
            Assert.That(File.Exists(Path.Combine(_projectDir, "tap.asc")), Is.False);
            Assert.That(File.ReadAllText(_gameFile), Does.Contain("Town.asc").And.Not.Contain("tap.asc"));
        }

        // F2 and Del are the tree's while it has the focus, not while a text box (a grid's cell) has it
        [AvaloniaTest]
        public void F2AndDelAreTheTreesWhenItHasTheFocus()
        {
            Show();
            ClickNode(CharacterNode("cOne"));
            TextBox cell = CellOf(Grid.FindRow("AnimationDelay"));
            cell.Focus();
            Settle();
            PressKey(Key.Delete);
            PressKey(Key.F2);
            Assert.That(CharacterNode("cOne"), Is.Not.Null);
            Assert.That(Model.RenamingNodeID, Is.Null);

            ClickNode(CharacterNode("cOne"));
            _window.ProjectTree.Tree.Focus();
            PressKey(Key.Delete);
            Assert.That(Node("Characters").Children.Any(n => n.Label.EndsWith(": cOne")), Is.False, "deleted without a question");
            Assert.That(_dialogs.Shown, Is.Empty);
        }

        // A right click on a node, Shift+F10 and the menu key show its menu, of the model's entries; a click on an entry runs it
        [AvaloniaTest]
        public void ARightClickShiftF10AndTheMenuKeyShowTheNodesMenu()
        {
            Show();
            ProjectTreeNode one = CharacterNode("cOne");
            ClickNode(one);
            TextBlock label = _window.ProjectTree.Tree.GetVisualDescendants().OfType<TextBlock>()
                .Single(t => t.Name == "Label" && t.DataContext == one);
            Avalonia.Point center = label.TranslatePoint(new Avalonia.Point(label.Bounds.Width / 2, label.Bounds.Height / 2), _window).Value;
            _window.MouseDown(center, Avalonia.Input.MouseButton.Right);
            _window.MouseUp(center, Avalonia.Input.MouseButton.Right);
            Settle();
            ContextMenu menu = _window.ProjectTree.Menu;
            Assert.That(menu, Is.Not.Null, "a right click");
            Assert.That(menu.Items.OfType<MenuItem>().Select(i => (string)i.Header), Is.EqualTo(new[] { MainWindowViewModel.RENAME, MainWindowViewModel.DELETE }));
            menu.Close();
            Settle();

            ClickNode(Node("Characters"));
            _window.KeyPress(Key.F10, RawInputModifiers.Shift, PhysicalKey.F10, null);
            _window.KeyRelease(Key.F10, RawInputModifiers.Shift, PhysicalKey.F10, null);
            Settle();
            Assert.That(_window.ProjectTree.Menu, Is.Not.SameAs(menu), "Shift+F10");
            menu = _window.ProjectTree.Menu;
            Assert.That(menu.Items.OfType<MenuItem>().Select(i => (string)i.Header), Is.EqualTo(new[] { "New character", MainWindowViewModel.NEW_FOLDER }));
            menu.Close();
            Settle();
            _window.KeyPress(Key.Apps, RawInputModifiers.None, PhysicalKey.ContextMenu, null);
            _window.KeyRelease(Key.Apps, RawInputModifiers.None, PhysicalKey.ContextMenu, null);
            Settle();
            Assert.That(_window.ProjectTree.Menu, Is.Not.SameAs(menu), "the menu key");
            menu = _window.ProjectTree.Menu;
            int count = Model.Project.Game.Characters.Count;
            menu.Items.OfType<MenuItem>().First().RaiseEvent(new Avalonia.Interactivity.RoutedEventArgs(MenuItem.ClickEvent));
            Settle();
            Assert.That(Model.Project.Game.Characters.Count, Is.EqualTo(count + 1));
            Assert.That(Model.RenamingNodeID, Is.EqualTo(SelectedNodes().Single().ID));
            Model.CancelRename();
        }

        // The menus hold what the core gives: a root, a folder, an element, a fixed node, a node of none
        [AvaloniaTest]
        public void TheMenusHoldWhatTheCoreGives()
        {
            Show();
            Assert.That(MenuHeaders(Node("Characters")), Is.EqualTo(new[] { "New character", MainWindowViewModel.NEW_FOLDER }));
            Run(Node("Characters"), MainWindowViewModel.NEW_FOLDER);
            Model.CancelRename();
            Assert.That(MenuHeaders(Node("Characters", "New folder")), Is.EqualTo(new[]
            {
                "New character", MainWindowViewModel.NEW_FOLDER, "-", MainWindowViewModel.RENAME, MainWindowViewModel.DELETE,
            }));
            Assert.That(MenuHeaders(CharacterNode("cOne")), Is.EqualTo(new[] { MainWindowViewModel.RENAME, MainWindowViewModel.DELETE }));
            // a delete refused now is not offered; Del tells why
            ProjectTreeNode player = NodeOfItem(Model.Project.Game.PlayerCharacter);
            Assert.That(MenuHeaders(player), Is.EqualTo(new[] { MainWindowViewModel.RENAME }));
            Assert.That(Model.DeleteTreeNodes(new[] { player }), Is.False);
            Assert.That(_dialogs.Shown.Last(), Does.Contain("player character"));
            Assert.That(MenuHeaders(NodeOfItem(Model.Project.Game.RootScriptFolder.AllItemsFlat.Single(m => m.Name == "GlobalScript"))), Is.Empty);
            Assert.That(MenuHeaders(Node("Audio", "Types")), Is.EqualTo(new[] { "New audio type" }));
            Assert.That(MenuHeaders(Node("Audio")).Take(1), Is.EqualTo(new[] { MainWindowViewModel.NEW_FOLDER }), "then the audio's actions");
            Assert.That(MenuHeaders(Node("General Settings")), Is.Empty);
            Assert.That(MenuHeaders(Node("Rooms").Children.First(n => n.Item is IRoom)), Is.EqualTo(new[] { MainWindowViewModel.DELETE }), "a room");
            Assert.That(MenuEntry(CharacterNode("cOne"), MainWindowViewModel.RENAME).Gesture, Is.EqualTo("F2"));
            Assert.That(MenuEntry(CharacterNode("cOne"), MainWindowViewModel.DELETE).Gesture, Is.EqualTo("Delete"));
        }
    }
}
