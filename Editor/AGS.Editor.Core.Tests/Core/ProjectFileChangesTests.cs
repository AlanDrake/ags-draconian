using AGS.Types;
using NUnit.Framework;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Security.Cryptography;

namespace AGS.Editor
{
    /// <summary>
    /// The changes of files that a save owes (ProjectFileChanges, a step of ProjectFile.Save) on the sample project loaded
    /// and saved once: owing changes no file; a save makes them in their order; a removed file is kept aside and put back
    /// with its bytes by the save after a restore; a change and its take-back before the save cancel out; a change that
    /// cannot be made fails the save and stays owed with those after it; the holding folder is let go of.
    /// </summary>
    [TestFixture]
    public class ProjectFileChangesTests
    {
        private string _oldDirectory;
        private string _testDir;
        private TestProject _project;
        private Game _game;

        [SetUp]
        public void SetUp()
        {
            _oldDirectory = Directory.GetCurrentDirectory();
            _testDir = Path.Combine(Path.GetTempPath(), "ags-owed-test-" + Path.GetRandomFileName());
            _project = TestProject.Load(Path.Combine(_testDir, "Project"));
            _game = _project.Game;
            File.WriteAllText(Path.Combine(_project.Directory, "first.txt"), "the first file");
            File.WriteAllText(Path.Combine(_project.Directory, "second.txt"), "the second file");
        }

        [TearDown]
        public void TearDown()
        {
            ProjectFileChanges.ReleaseHeld(null);
            Directory.SetCurrentDirectory(_oldDirectory);
            Directory.Delete(_testDir, true);
            ProjectSamples.ResetSharedState();
        }

        // The project's files with a hash of each, but the backup of Game.agf, which each save makes
        private SortedDictionary<string, string> Listing()
        {
            var listing = new SortedDictionary<string, string>();
            using (SHA256 sha = SHA256.Create())
            {
                foreach (KeyValuePair<string, byte[]> file in _project.Files().Where(f => !f.Key.EndsWith("." + ProjectFormat.BACKUP_EXTENSION)))
                {
                    listing[file.Key.Replace('\\', '/')] = System.Convert.ToBase64String(sha.ComputeHash(file.Value));
                }
            }
            return listing;
        }

        [Test]
        public void OwingChangesNoFileAndASaveMakesTheChangesInTheirOrder()
        {
            SortedDictionary<string, string> before = Listing();
            ProjectFileChanges.Move(_game, "first.txt", "renamed.txt");
            ProjectFileChanges.Move(_game, "renamed.txt", "Sub/again.txt");
            ProjectFileChanges.Remove(_game, "second.txt");
            Assert.That(Listing(), Is.EqualTo(before), "owed, not made");

            Assert.That(_project.Save(null), Is.True);
            Assert.That(File.ReadAllText(Path.Combine(_project.Directory, "Sub", "again.txt")), Is.EqualTo("the first file"));
            Assert.That(File.Exists(Path.Combine(_project.Directory, "first.txt")) || File.Exists(Path.Combine(_project.Directory, "second.txt")), Is.False);
            Assert.That(_game.OwedFileChanges.Pending, Is.Empty);
            OwedFileChange removed = _game.OwedFileChanges.Done.Single();
            Assert.That(Path.GetDirectoryName(removed.Kept), Is.EqualTo(ProjectFileChanges.HoldingFolder));
            Assert.That(ProjectFileChanges.HoldingFolder, Does.StartWith(Path.GetTempPath()), "outside the project");
        }

        // Remove, save, restore, save: the file is back with its bytes; a restore before the save cancels the remove
        [Test]
        public void ARemovedFileIsKeptAsideAndPutBackWithItsBytes()
        {
            SortedDictionary<string, string> before = Listing();
            ProjectFileChanges.Remove(_game, "second.txt");
            Assert.That(_project.Save(null), Is.True);
            Assert.That(Listing().ContainsKey("second.txt"), Is.False);

            ProjectFileChanges.Restore(_game, "second.txt");
            Assert.That(_project.Save(null), Is.True);
            Assert.That(Listing(), Is.EqualTo(before));
            Assert.That(_game.OwedFileChanges.Done, Is.Empty, "the kept file went back");

            ProjectFileChanges.Remove(_game, "second.txt");
            ProjectFileChanges.Restore(_game, "second.txt");
            Assert.That(_game.OwedFileChanges.Pending, Is.Empty, "a remove and its restore before the save cancel out");
            ProjectFileChanges.Restore(_game, "first.txt");
            Assert.That(_game.OwedFileChanges.Pending, Is.Empty, "nothing to restore that no save removed");
        }

        // A move and the move back before the save cancel out; after the save the move back is owed
        [Test]
        public void AMoveAndTheMoveBackCancelOutBeforeTheSave()
        {
            SortedDictionary<string, string> before = Listing();
            ProjectFileChanges.Move(_game, "first.txt", "renamed.txt");
            ProjectFileChanges.Move(_game, "renamed.txt", "first.txt");
            Assert.That(_game.OwedFileChanges.Pending, Is.Empty);

            ProjectFileChanges.Move(_game, "first.txt", "renamed.txt");
            Assert.That(_project.Save(null), Is.True);
            ProjectFileChanges.Move(_game, "renamed.txt", "first.txt");
            Assert.That(_project.Save(null), Is.True);
            Assert.That(Listing(), Is.EqualTo(before));
        }

        // A change that cannot be made (a file at the target of a move) is reported, the save returns false and writes
        // nothing more, and the change and those after it stay owed; what it made stays made
        [Test]
        public void AChangeThatCannotBeMadeFailsTheSaveAndStaysOwed()
        {
            ProjectFileChanges.Remove(_game, "first.txt");
            ProjectFileChanges.Move(_game, "second.txt", "taken.txt");
            ProjectFileChanges.Remove(_game, "Game.agf.user");
            File.WriteAllText(Path.Combine(_project.Directory, "taken.txt"), "another program's");
            _game.Settings.GameName = "Not written";

            _project.Enter();
            var host = new TestProject.SaveHost();
            Assert.That(ProjectFile.Save(_game, host, null), Is.False);

            Assert.That(host.Messages.Single(), Does.Contain("move second.txt to taken.txt").And.Contain("move that file away")
                .And.Contain("next save"));
            Assert.That(File.Exists(Path.Combine(_project.Directory, "first.txt")), Is.False, "made before the failure");
            Assert.That(_game.OwedFileChanges.Pending.Select(c => c.File), Is.EqualTo(new[] { "second.txt", "Game.agf.user" }));
            Assert.That(_project.GameFileIsCurrent(), Is.False, "nothing more written");

            File.Delete(Path.Combine(_project.Directory, "taken.txt"));
            Assert.That(_project.Save(null), Is.True);
            Assert.That(File.ReadAllText(Path.Combine(_project.Directory, "taken.txt")), Is.EqualTo("the second file"));
        }

        // A copy whose source is gone says the way out
        [Test]
        public void ACopyWhoseSourceIsGoneSaysTheWayOut()
        {
            ProjectFileChanges.Copy(_game, "gone.ogg", Path.Combine(ProjectFormat.AUDIO_CACHE_DIRECTORY, "au000001.ogg"));
            _project.Enter();
            var host = new TestProject.SaveHost();
            Assert.That(ProjectFile.Save(_game, host, null), Is.False);
            Assert.That(host.Messages.Single(), Does.Contain("gone.ogg is not on disk").And.Contain("delete the clip").And.Contain("undo"));
            _game.OwedFileChanges.Pending.Clear();
        }

        // A save of a project that owes nothing writes what it wrote before: the files are those of the first save
        [Test]
        public void ASaveThatOwesNothingWritesTheSameFiles()
        {
            SortedDictionary<string, string> before = Listing();
            Assert.That(_project.Save(null), Is.True);
            Assert.That(Listing(), Is.EqualTo(before));
        }

        // The kept files are let go of when no undo reaches them, but one that a pending restore puts back
        [Test]
        public void TheHeldFilesAreLetGoOfButThoseAPendingRestoreNeeds()
        {
            ProjectFileChanges.Remove(_game, "first.txt");
            ProjectFileChanges.Remove(_game, "second.txt");
            Assert.That(_project.Save(null), Is.True);
            string[] kept = _game.OwedFileChanges.Done.Select(c => c.Kept).ToArray();
            ProjectFileChanges.Restore(_game, "second.txt");

            var stack = new CommandStack();
            stack.HistoryForgotten += (sender, e) => ProjectFileChanges.ReleaseHeld(_game);
            stack.Clear();
            Assert.That(File.Exists(kept[0]), Is.False);
            Assert.That(File.Exists(kept[1]), Is.True, "a pending restore puts it back");
            Assert.That(_project.Save(null), Is.True);
            Assert.That(File.ReadAllText(Path.Combine(_project.Directory, "second.txt")), Is.EqualTo("the second file"));
        }
    }
}
