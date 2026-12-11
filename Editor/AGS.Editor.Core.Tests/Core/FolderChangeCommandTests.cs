using AGS.Types;
using NUnit.Framework;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// FolderChangeCommand on the sample project loaded and saved once: a folder made, deleted and deleted with what it
    /// holds, each against the saved files (unsaved until a save, the files of the start after an undo, the same objects
    /// after a redo), the refusals, and a folder that the window deleted since (ObjectGoneException).
    /// </summary>
    [TestFixture]
    public class FolderChangeCommandTests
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
            _testDir = Path.Combine(Path.GetTempPath(), "ags-folders-test-" + Path.GetRandomFileName());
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

        // The project's files but the backup that each save makes of Game.agf
        private SortedDictionary<string, byte[]> SavedFiles()
        {
            SortedDictionary<string, byte[]> files = _project.Files();
            foreach (string backup in files.Keys.Where(f => f.EndsWith("." + ProjectFormat.BACKUP_EXTENSION)).ToList())
            {
                files.Remove(backup);
            }
            return files;
        }

        // The command is unsaved where it changed Game.agf; its undo gives the saved files back, its redo the change again
        private void AssertDoUndoRedo(IProjectCommand command)
        {
            Assert.That(_project.Save(_stack), Is.True);
            SortedDictionary<string, byte[]> saved = SavedFiles();
            _stack.Execute(command);
            Assert.That(_project.ChangedDocuments(), Is.EqualTo(new[] { ProjectDocument.Game.ToString() }));
            Assert.That(_project.UnsavedButNotSaid(_stack), Is.Empty);
            _stack.Undo();
            Assert.That(_stack.UnsavedDocuments, Is.Empty);
            Assert.That(_project.Save(_stack), Is.True);
            Assert.That(TestProject.DifferentFiles(saved, SavedFiles()), Is.Empty, "after the undo");
            _stack.Redo();
            Assert.That(_project.UnsavedButNotSaid(_stack), Is.Empty);
        }

        [Test]
        public void AFolderIsMadeAtTheEndAndItsUndoTakesItOut()
        {
            FolderChangeCommand create = FolderChangeCommand.Create(_game, "Folders/AudioClips/SoundsTypeFree", "Loops");
            AssertDoUndoRedo(create);

            var folder = (AudioClipFolder)create.Folder;
            AudioClipFolder parent = _game.RootAudioClipFolder.SubFolders[0];
            Assert.That(parent.SubFolders.Last(), Is.SameAs(folder));
            Assert.That(folder.DefaultType, Is.EqualTo(parent.DefaultType), "an audio folder takes its parent's defaults");
            Assert.That(EntityPaths.Resolve(_game, "Folders/AudioClips/SoundsTypeFree/Loops"), Is.SameAs(folder));
            Assert.That(create.Description, Is.EqualTo("Create the folder Loops in Folders/AudioClips/SoundsTypeFree"));

            Assert.That(Assert.Throws<AGSEditorException>(() => FolderChangeCommand.Create(_game, "Folders/AudioClips", "")).Message,
                Does.Contain("needs a name"));
            Assert.That(Assert.Throws<AGSEditorException>(() => FolderChangeCommand.Create(_game, "Folders/AudioClips", "a/b")).Message,
                Does.Contain("/"));
            Assert.That(Assert.Throws<AGSEditorException>(() => FolderChangeCommand.Create(_game, "Characters", "Town")).Message,
                Does.Contain("is no folder"));
        }

        // An empty folder is deleted, and its undo puts the same object back at its index; a folder that holds something,
        // and the root, are refused
        [Test]
        public void AnEmptyFolderIsDeletedAndPutBackAtItsIndex()
        {
            ScriptFolder second = _game.RootScriptFolder.SubFolders[1];
            Assert.That(second.Items, Is.Empty);
            AssertDoUndoRedo(FolderChangeCommand.Delete(_game, "Folders/ScriptModules/" + second.Name));
            Assert.That(_game.RootScriptFolder.SubFolders, Does.Not.Contain(second));
            _stack.Undo();
            Assert.That(_game.RootScriptFolder.SubFolders[1], Is.SameAs(second));

            AGSEditorException holds = Assert.Throws<AGSEditorException>(() => _stack.Execute(FolderChangeCommand.Delete(_game, "Folders/ScriptModules/modules")));
            Assert.That(holds.Message, Does.Contain("holds 1 elements").And.Contain("with its contents"));
            Assert.That(Assert.Throws<AGSEditorException>(() => FolderChangeCommand.Delete(_game, "Folders/ScriptModules")).Message,
                Does.Contain("root folder"));
        }

        // A folder with characters in it and in a folder below it: the characters are deleted the last first (the IDs of
        // those above them move down), then the folders; the undo gives every saved file back
        [Test]
        public void AFolderIsDeletedWithItsContentsAndItsUndoGivesTheFilesBack()
        {
            _stack.Execute(FolderChangeCommand.Create(_game, "Folders/Characters", "Town"));
            _stack.Execute(FolderChangeCommand.Create(_game, "Folders/Characters/Town", "Shops"));
            _stack.Execute(MoveCommand.Create(_game, "Characters/cOne", "Folders/Characters/Town", 0));
            _stack.Execute(MoveCommand.Create(_game, "Characters/cInteractive", "Folders/Characters/Town/Shops", 0));
            Character interactive = _game.Characters.Single(c => c.ScriptName == "cInteractive");
            int interactiveID = interactive.ID;
            string[] others = _game.Characters.Select(c => c.ScriptName).Where(n => n != "cOne" && n != "cInteractive").ToArray();

            IProjectCommand delete = FolderChangeCommand.DeleteWithContents(_game, "Folders/Characters/Town");
            Assert.That(delete.Description, Is.EqualTo("Delete the folder Folders/Characters/Town and its 2 elements"));
            AssertDoUndoRedo(delete);
            Assert.That(_game.Characters.OrderBy(c => c.ID).Select(c => c.ScriptName), Is.EqualTo(others));
            Assert.That(_game.Characters.Select(c => c.ID).OrderBy(id => id), Is.EqualTo(Enumerable.Range(0, others.Length)));
            Assert.That(_game.RootCharacterFolder.SubFolders, Is.Empty);
            _stack.Undo();
            Assert.That(interactive.ID, Is.EqualTo(interactiveID));
            Assert.That(_game.RootCharacterFolder.SubFolders.Single().SubFolders.Single().Items.Single(), Is.SameAs(interactive));
        }

        // Every element's refusal is asked before anything is deleted: the player character; a folder of a list whose
        // elements delete does not take yet is refused with what it holds
        [Test]
        public void ADeleteWithContentsIsRefusedBeforeAnythingIsDeleted()
        {
            _stack.Execute(FolderChangeCommand.Create(_game, "Folders/Characters", "Town"));
            _stack.Execute(MoveCommand.Create(_game, "Characters/cOne", "Folders/Characters/Town", 0));
            _stack.Execute(MoveCommand.Create(_game, "Characters/cZero", "Folders/Characters/Town", 1));
            int count = _game.Characters.Count;
            Assert.That(Assert.Throws<AGSEditorException>(() => FolderChangeCommand.DeleteWithContents(_game, "Folders/Characters/Town")).Message,
                Does.Contain("player character"));
            Assert.That(_game.Characters.Count, Is.EqualTo(count));

            _stack.Execute(FolderChangeCommand.Create(_game, "Folders/Rooms", "Town"));
            _stack.Execute(MoveCommand.Create(_game, "Rooms/1", "Folders/Rooms/Town", 0));
            Assert.That(Assert.Throws<AGSEditorException>(() => FolderChangeCommand.DeleteWithContents(_game, "Folders/Rooms/Town")).Message,
                Does.Contain("1 of the Rooms, which delete does not take"));
        }

        // Two folders of one parent never get one name: a new folder, a rename, the undo of a delete of a folder whose
        // name another folder took since
        [Test]
        public void AFolderOfASiblingsNameIsRefused()
        {
            _stack.Execute(FolderChangeCommand.Create(_game, "Folders/AudioClips", "Loops"));
            Assert.That(Assert.Throws<AGSEditorException>(() => FolderChangeCommand.Create(_game, "Folders/AudioClips", "Loops")).Message,
                Does.Contain("has a folder named Loops already"));
            Assert.That(FolderChangeCommand.Create(_game, "Folders/AudioClips", "loops"), Is.Not.Null, "compared as paths are, with case");
            Assert.That(FolderChangeCommand.Create(_game, "Folders/AudioClips/SoundsTypeFree", "Loops"), Is.Not.Null, "another parent");

            Assert.That(Assert.Throws<AGSEditorException>(() => SetPropertiesCommand.Create(_game, "Folders/AudioClips/SoundsType1Chan",
                new[] { new KeyValuePair<string, object>("Name", "SoundsTypeFree") })).Message, Does.Contain("named SoundsTypeFree"));

            // Deleted, then a folder of its name made in the window
            _stack.Execute(FolderChangeCommand.Delete(_game, "Folders/AudioClips/Loops"));
            _game.RootAudioClipFolder.SubFolders.Add(_game.RootAudioClipFolder.CreateChildFolder("Loops"));
            AGSEditorException refused = Assert.Throws<AGSEditorException>(() => _stack.Undo());
            Assert.That(refused.Message, Does.Contain("is refused").And.Contain("named Loops"));
        }

        // A folder that the window deleted since: the undo of its create cuts the history
        [Test]
        public void AFolderDeletedInTheWindowIsAnObjectGone()
        {
            FolderChangeCommand create = FolderChangeCommand.Create(_game, "Folders/Views", "Walks");
            _stack.Execute(create);
            _game.RootViewFolder.SubFolders.Remove((ViewFolder)create.Folder);

            AGSEditorException gone = Assert.Throws<AGSEditorException>(() => _stack.Undo());
            Assert.That(gone.InnerException, Is.InstanceOf<ObjectGoneException>());
            Assert.That(_stack.CanUndo, Is.False);
        }

        // A folder taken out and put back still tells its list of what comes into it (the flat list, Game.Characters)
        [Test]
        public void AFolderPutBackTellsItsListOfANewElement()
        {
            FolderChangeCommand create = FolderChangeCommand.Create(_game, "Folders/Characters", "Town");
            _stack.Execute(create);
            _stack.Undo();
            _stack.Redo();
            var created = ListChangeCommand.Create(_game, "Characters", null, "Town",
                new List<IList<KeyValuePair<string, object>>> { new List<KeyValuePair<string, object>>() });
            _stack.Execute(created);
            Assert.That(_game.Characters, Does.Contain(created.Items.Single()));
            Assert.That(((CharacterFolder)create.Folder).Items.Single(), Is.SameAs(created.Items.Single()));
        }
    }
}
