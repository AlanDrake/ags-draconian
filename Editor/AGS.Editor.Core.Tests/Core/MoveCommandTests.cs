using AGS.Types;
using NUnit.Framework;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// MoveCommand on the sample project loaded and saved once: an element or a folder moved across folders and inside
    /// one, no ID and no order of the lists changed, the undo that puts it back where it was against the saved files, the
    /// refusals, and an element that the window deleted since (ObjectGoneException).
    /// </summary>
    [TestFixture]
    public class MoveCommandTests
    {
        private string _oldDirectory;
        private string _testDir;
        private TestProject _project;
        private Game _game;
        private CommandStack _stack;

        [SetUp]
        public void SetUp()
        {
            _oldDirectory = Directory.GetCurrentDirectory();
            _testDir = Path.Combine(Path.GetTempPath(), "ags-moves-test-" + Path.GetRandomFileName());
            _project = TestProject.Load(Path.Combine(_testDir, "Project"));
            _game = _project.Game;
            _stack = new CommandStack();
        }

        [TearDown]
        public void TearDown()
        {
            Directory.SetCurrentDirectory(_oldDirectory);
            Directory.Delete(_testDir, true);
            ProjectSamples.ResetSharedState();
        }

        private SortedDictionary<string, byte[]> SavedFiles()
        {
            SortedDictionary<string, byte[]> files = _project.Files();
            foreach (string backup in files.Keys.Where(f => f.EndsWith("." + ProjectFormat.BACKUP_EXTENSION)).ToList())
            {
                files.Remove(backup);
            }
            return files;
        }

        // Saved, moved (Game.agf unsaved), undone (the saved files), redone
        private void AssertMoveUndoRedo(MoveCommand move)
        {
            Assert.That(_project.Save(_stack), Is.True);
            SortedDictionary<string, byte[]> saved = SavedFiles();
            _stack.Execute(move);
            Assert.That(_project.ChangedDocuments(), Is.EqualTo(new[] { ProjectDocument.Game.ToString() }));
            Assert.That(_stack.UnsavedDocuments, Is.EqualTo(new[] { ProjectDocument.Game }));
            _stack.Undo();
            Assert.That(_stack.UnsavedDocuments, Is.Empty);
            Assert.That(_project.ChangedDocuments(), Is.Empty);
            Assert.That(_project.Save(_stack), Is.True);
            Assert.That(TestProject.DifferentFiles(saved, SavedFiles()), Is.Empty);
            _stack.Redo();
        }

        // Across folders: the character's ID and the characters' order stay; inside one folder: a new place among the others
        [Test]
        public void AnElementMovesAcrossFoldersAndInsideOneWithItsID()
        {
            _stack.Execute(FolderChangeCommand.Create(_game, "Folders/Characters", "Town"));
            Character one = _game.Characters.Single(c => c.ScriptName == "cOne");
            string[] order = _game.Characters.Select(c => c.ScriptName).ToArray();
            int[] ids = _game.Characters.Select(c => c.ID).ToArray();

            AssertMoveUndoRedo(MoveCommand.Create(_game, "Characters/cOne", "Folders/Characters/Town", 0));
            Assert.That(_game.RootCharacterFolder.SubFolders[0].Items.Single(), Is.SameAs(one));
            Assert.That(_game.Characters.Select(c => c.ID), Is.EqualTo(ids), "no ID changes");
            Assert.That(_game.Characters.Select(c => c.ScriptName), Is.EqualTo(order), "the flat list keeps its order");
            Assert.That(EntityPaths.Entry(_game, "Characters", one).Folder, Is.EqualTo("Town"));

            _stack.Undo();
            List<string> inRoot = _game.RootCharacterFolder.Items.Select(c => c.ScriptName).Where(n => n != "cInteractive").ToList();
            AssertMoveUndoRedo(MoveCommand.Create(_game, "Characters/cInteractive", "Folders/Characters", 0));
            Assert.That(_game.RootCharacterFolder.Items.Select(c => c.ScriptName), Is.EqualTo(new[] { "cInteractive" }.Concat(inRoot)));
            Assert.That(_game.Characters.Select(c => c.ID), Is.EqualTo(ids));

            Assert.Throws<NothingChangedException>(() => _stack.Execute(MoveCommand.Create(_game, "Characters/cInteractive", "Folders/Characters", 0)));
        }

        // A script's pair of files and a room move by their folder's item; the room's file is not read
        [Test]
        public void AScriptAndARoomMoveByTheirFoldersItem()
        {
            ScriptAndHeader tap = _game.RootScriptFolder.SubFolders.Single(f => f.Name == "modules").Items.Single();
            AssertMoveUndoRedo(MoveCommand.Create(_game, "ScriptModules/" + tap.Name, "Folders/ScriptModules/tests-stage2", 0));
            Assert.That(_game.RootScriptFolder.SubFolders.Single(f => f.Name == "tests-stage2").Items.Single(), Is.SameAs(tap));

            _stack.Execute(FolderChangeCommand.Create(_game, "Folders/Rooms", "Town"));
            AssertMoveUndoRedo(MoveCommand.Create(_game, "Rooms/1", "Folders/Rooms/Town", 0));
            Assert.That(_game.RootRoomFolder.SubFolders[0].Items.Single().Number, Is.EqualTo(1));
            Assert.That(_game.HeldRooms.ContainsKey(1), Is.False, "the room's file was not read");
        }

        // A folder moves with what it holds, to the index among the target's folders; up and down are moves beside it
        [Test]
        public void AFolderMovesWithItsContents()
        {
            List<ScriptFolder> folders = _game.RootScriptFolder.SubFolders.ToList();
            AssertMoveUndoRedo(MoveCommand.Create(_game, "Folders/ScriptModules/modules", "Folders/ScriptModules/tests-stage3", 0));
            Assert.That(folders.Last().SubFolders.Single(), Is.SameAs(folders[0]));
            Assert.That(EntityPaths.PathOf(_game, folders[0]), Is.EqualTo("Folders/ScriptModules/tests-stage3/modules"));
            Assert.That(EntityPaths.Entry(_game, "Scripts", folders[0].Items[0].Script).Folder, Is.EqualTo("tests-stage3/modules"));
            _stack.Undo();

            // Move down: the index after its sibling
            AssertMoveUndoRedo(MoveCommand.Create(_game, "Folders/ScriptModules/modules", "Folders/ScriptModules", 1));
            Assert.That(_game.RootScriptFolder.SubFolders.Take(2), Is.EqualTo(new[] { folders[1], folders[0] }));
        }

        [Test]
        public void TheMovesThatATreeRefusesAreRefused()
        {
            _stack.Execute(FolderChangeCommand.Create(_game, "Folders/ScriptModules/modules", "inner"));
            Assert.That(Assert.Throws<AGSEditorException>(() => MoveCommand.Create(_game, "Folders/ScriptModules/modules", "Folders/ScriptModules/modules", 0)).Message,
                Does.Contain("into itself"));
            Assert.That(Assert.Throws<AGSEditorException>(() => MoveCommand.Create(_game, "Folders/ScriptModules/modules", "Folders/ScriptModules/modules/inner", 0)).Message,
                Does.Contain("one of its folders"));
            Assert.That(Assert.Throws<AGSEditorException>(() => MoveCommand.Create(_game, "Folders/ScriptModules", "Folders/ScriptModules/modules", 0)).Message,
                Does.Contain("root folder"));
            _stack.Execute(FolderChangeCommand.Create(_game, "Folders/ScriptModules/tests-stage3", "modules"));
            Assert.That(Assert.Throws<AGSEditorException>(() => MoveCommand.Create(_game, "Folders/ScriptModules/modules", "Folders/ScriptModules/tests-stage3", 0)).Message,
                Does.Contain("has a folder named modules already"));
            Assert.That(Assert.Throws<AGSEditorException>(() => MoveCommand.Create(_game, "Characters/cOne", "Folders/ScriptModules", 0)).Message,
                Does.Contain("Characters only"));
            Assert.That(Assert.Throws<AGSEditorException>(() => MoveCommand.Create(_game, "Cursors/1", "Folders/ScriptModules", 0)).Message,
                Does.Contain("kept in folders"));
        }

        // The character moved was deleted in the window since: the undo cuts the history
        [Test]
        public void AnElementDeletedInTheWindowIsAnObjectGone()
        {
            _stack.Execute(FolderChangeCommand.Create(_game, "Folders/Characters", "Town"));
            _stack.Execute(MoveCommand.Create(_game, "Characters/cOne", "Folders/Characters/Town", 0));
            EntityPaths.Remove(_game, "Characters", _game.Characters.Single(c => c.ScriptName == "cOne"));

            AGSEditorException gone = Assert.Throws<AGSEditorException>(() => _stack.Undo());
            Assert.That(gone.InnerException, Is.InstanceOf<ObjectGoneException>());
            Assert.That(_stack.CanUndo, Is.False);
        }
    }
}
