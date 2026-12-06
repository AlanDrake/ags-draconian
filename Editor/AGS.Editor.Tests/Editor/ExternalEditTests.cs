using AGS.Types;
using AGS.Types.Interfaces;
using NUnit.Framework;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Xml;

namespace AGS.Editor
{
    /// <summary>
    /// A project file changed on disk by another program after ProjectFile.Load, without an editor: the
    /// scripts that ProjectScripts.RefreshFromDisk reads again or reports (module scripts and headers,
    /// dialog scripts, loaded room scripts), what ProjectFile.ChangedOnDisk lists (the game file, the
    /// dialogs' xml documents, the scripts in conflict), and what a save does with each (ProjectFile.Save,
    /// which refuses nothing yet).
    ///
    /// Each test works in a project folder of its own in the temporary directory, which is the current
    /// directory as in the editor. An external edit gives the file another length, or a write time that
    /// the test sets.
    /// </summary>
    [TestFixture]
    public class ExternalEditTests
    {
        private string _oldDirectory;
        private string _oldTemp;
        private string _projectDir;

        [SetUp]
        public void SetUp()
        {
            _oldDirectory = Directory.GetCurrentDirectory();
            _projectDir = Path.Combine(Path.GetTempPath(), "ags-external-test-" + Path.GetRandomFileName());
            Directory.CreateDirectory(_projectDir);
            Directory.SetCurrentDirectory(_projectDir);
            _oldTemp = Environment.GetEnvironmentVariable("TMP");
            string temp = Path.Combine(_projectDir, "Temp");
            Directory.CreateDirectory(temp);
            Environment.SetEnvironmentVariable("TMP", temp);
        }

        [TearDown]
        public void TearDown()
        {
            Environment.SetEnvironmentVariable("TMP", _oldTemp);
            Directory.SetCurrentDirectory(_oldDirectory);
            foreach (string file in Directory.GetFiles(_projectDir, "*", SearchOption.AllDirectories))
            {
                File.SetAttributes(file, FileAttributes.Normal);
            }
            Directory.Delete(_projectDir, true);
            ProjectSamples.ResetSharedState();
        }

        private class Host : IProjectLoadHost, IProjectSaveHost
        {
            public readonly List<string> Calls = new List<string>();
            public void ShowMessage(string message, MessageBoxIconType icon) { Calls.Add("ShowMessage " + message); }
            public bool Confirm(string message, MessageBoxIconType icon) { Calls.Add("Confirm " + message); return true; }
            public void UserDataLoaded(XmlNode rootNode) { }
            public void GameFileLoaded(XmlNode rootNode) { }
            public bool UpgradeGame(Game game, CompileMessages errors, out bool forceSave) { forceSave = false; return true; }
            public void LoadSpriteFile(Game game, CompileMessages errors) { }
            public void GameLoaded(Game game) { }
            public bool BeforeSave(Game game) { return true; }
            public bool SavesRoom(Room room) { return false; }
            public IEnumerable<ProjectFileSection> UserDataSections { get { return new ProjectFileSection[0]; } }
            public IEnumerable<ProjectFileSection> GameFileSections { get { return new ProjectFileSection[0]; } }
            public bool SpriteFileModified { get { return false; } }
            public void SaveSpriteFile(Game game) { }
            public bool WriteFiles(Func<bool> write) { return write(); }
        }

        private static Game Load(string gameFile)
        {
            var game = new Game();
            bool needToSave;
            Assert.That(ProjectFile.Load(gameFile, game, new Host(), new CompileMessages(), out needToSave), Is.True);
            return game;
        }

        private static bool Save(Game game)
        {
            var host = new Host();
            bool saved = ProjectFile.Save(game, host);
            Assert.That(host.Calls, Is.Empty, "nothing is said");
            return saved;
        }

        private static string Original(string file)
        {
            return "// original " + file.Replace('\\', '/') + "\n";
        }

        private static string External(string file)
        {
            return "// edited outside the editor " + file.Replace('\\', '/') + "\n";
        }

        private static string DialogScript(string name)
        {
            return "// " + name + "\n@S\nego: Hello.\nreturn\n@1\nreturn\n";
        }

        // An edit by another program: another length (the texts differ in length) and another time
        private static void EditOutside(string file, string text)
        {
            File.WriteAllText(file, text);
            File.SetLastWriteTimeUtc(file, new DateTime(2021, 6, 7, 8, 9, 10, DateTimeKind.Utc));
        }

        // The sample Game.agf with every file written: the module scripts and headers, the room scripts, the
        // dialogs' .dasc and .xml; loaded again by ProjectFile.Load, then saved once, so that the game file is
        // this editor's
        private Game LoadAndSaveProject()
        {
            string dir = Path.Combine(_projectDir, "Project");
            Directory.CreateDirectory(dir);
            string gameFile = Path.Combine(dir, ProjectFormat.GAME_FILE_NAME);
            File.Copy(ProjectSamples.FindFile(ProjectSamples.GameFile), gameFile);
            Game first = Load(gameFile);
            foreach (Script script in first.RootScriptFolder.AllScriptsFlat)
            {
                File.WriteAllText(script.FileName, Original(script.FileName));
            }
            foreach (UnloadedRoom room in first.RootRoomFolder.AllItemsFlat)
            {
                Directory.CreateDirectory(room.Directory);
                File.WriteAllText(room.ScriptFileName, Original(room.ScriptFileName));
            }
            Directory.CreateDirectory(Dialog.DIALOG_FILES_DIRECTORY);
            foreach (Dialog dialog in first.Dialogs)
            {
                var option = new DialogOption();
                option.ID = 1;
                option.Text = "Option of " + dialog.ScriptName;
                option.Say = true;
                option.Show = true;
                dialog.Options.Add(option);
                ProjectDialogs.SaveDialogToXml(dialog);
                File.WriteAllText(dialog.ScriptFileName, DialogScript(dialog.ScriptName));
            }
            Game game = Load(gameFile);
            Assert.That(Save(game), Is.True);
            Assert.That(ProjectFile.GameFileIsCurrent(game, new ProjectFileSection[0]), Is.True, "precondition");
            Assert.That(ProjectDialogs.FindUnsavedChange(game), Is.Null, "precondition");
            return game;
        }

        private static Script ScriptByFile(Game game, string fileName)
        {
            return game.RootScriptFolder.AllScriptsFlat.Single(s => s.FileName == fileName);
        }

        private static void AssertNothing(ScriptRefresh refresh)
        {
            Assert.That(refresh.ReadAgain, Is.Empty);
            Assert.That(refresh.Conflicts, Is.Empty);
            Assert.That(refresh.Unreadable, Is.Empty);
        }

        // --- module scripts and headers (Game.RootScriptFolder): read by the load, again by a refresh ---

        [TestCase("tap.asc")]
        [TestCase("tap.ash")]
        [TestCase("GlobalScript.asc")]
        [TestCase("GlobalScript.ash")]
        public void AnUnmodifiedScriptEditedOutsideIsReadAgain(string fileName)
        {
            Game game = LoadAndSaveProject();
            Script script = ScriptByFile(game, fileName);
            Assert.That(script.Text, Is.EqualTo(Original(fileName)), "the load read the file");
            EditOutside(fileName, External(fileName));
            Assert.That(script.Text, Is.EqualTo(Original(fileName)), "nothing reads it by itself");

            ScriptRefresh refresh = ProjectScripts.RefreshFromDisk(game);

            Assert.That(refresh.ReadAgain, Is.EqualTo(new IScript[] { script }));
            Assert.That(refresh.Conflicts, Is.Empty);
            Assert.That(script.Text, Is.EqualTo(External(fileName)));
            Assert.That(script.Modified, Is.False);
            Assert.That(Save(game), Is.True);
            Assert.That(File.ReadAllText(fileName), Is.EqualTo(External(fileName)), "the save keeps the external text");
            AssertNothing(ProjectScripts.RefreshFromDisk(game));
        }

        [Test]
        public void ASecondRefreshDoesNothing()
        {
            Game game = LoadAndSaveProject();
            AssertNothing(ProjectScripts.RefreshFromDisk(game));
            EditOutside("tap.asc", External("tap.asc"));

            Assert.That(ProjectScripts.RefreshFromDisk(game).ReadAgain.Count, Is.EqualTo(1));
            AssertNothing(ProjectScripts.RefreshFromDisk(game));
        }

        [Test]
        public void TheEditorsOwnSaveIsNotAnExternalEdit()
        {
            Game game = LoadAndSaveProject();
            Script script = ScriptByFile(game, "tap.asc");
            script.Text = "// memory, saved by the editor\n";

            Assert.That(Save(game), Is.True);

            AssertNothing(ProjectScripts.RefreshFromDisk(game));
            Assert.That(ProjectFile.ChangedOnDisk(game, new ProjectFileSection[0]), Is.Empty);
            Assert.That(script.Text, Is.EqualTo("// memory, saved by the editor\n"));
        }

        // The refresh leaves both texts; a save still writes the memory's (the refusal is the server's)
        [TestCase("tap.asc")]
        [TestCase("tap.ash")]
        public void AModifiedScriptEditedOutsideIsAConflict(string fileName)
        {
            Game game = LoadAndSaveProject();
            Script script = ScriptByFile(game, fileName);
            script.Text = "// memory\n";
            EditOutside(fileName, External(fileName));

            ScriptRefresh refresh = ProjectScripts.RefreshFromDisk(game);

            Assert.That(refresh.Conflicts, Is.EqualTo(new IScript[] { script }));
            Assert.That(refresh.ReadAgain, Is.Empty);
            Assert.That(script.Text, Is.EqualTo("// memory\n"));
            Assert.That(script.Modified, Is.True);
            Assert.That(File.ReadAllText(fileName), Is.EqualTo(External(fileName)));
            Assert.That(ProjectFile.ChangedOnDisk(game, new ProjectFileSection[0]), Is.EqualTo(new[] { fileName }));

            Assert.That(Save(game), Is.True);
            Assert.That(File.ReadAllText(fileName), Is.EqualTo("// memory\n"), "memory wins");
            Assert.That(ProjectFile.ChangedOnDisk(game, new ProjectFileSection[0]), Is.Empty);
        }

        [Test]
        public void AScriptWhoseFileIsGoneIsReportedAndKeepsItsText()
        {
            Game game = LoadAndSaveProject();
            Script script = ScriptByFile(game, "tap.asc");
            File.Delete("tap.asc");

            ScriptRefresh refresh = ProjectScripts.RefreshFromDisk(game);

            Assert.That(refresh.Unreadable, Is.EqualTo(new IScript[] { script }));
            Assert.That(refresh.ReadAgain, Is.Empty);
            Assert.That(script.Text, Is.EqualTo(Original("tap.asc")), "not emptied");
            Assert.That(script.Modified, Is.False);
        }

        [Test]
        public void ALoadAgainReadsTheExternalText()
        {
            Game game = LoadAndSaveProject();
            EditOutside("tap.asc", External("tap.asc"));
            Game again = Load(Path.Combine(game.DirectoryPath, ProjectFormat.GAME_FILE_NAME));
            Assert.That(ScriptByFile(again, "tap.asc").Text, Is.EqualTo(External("tap.asc")));
        }

        // The speech numbering, the translations and the text format rewrite every script from memory
        // (SaveToDisk(true) or a text that differs); after a refresh, memory holds the external text
        [Test]
        public void APassThatWritesEveryScriptFromMemoryKeepsTheExternalTextAfterARefresh()
        {
            Game game = LoadAndSaveProject();
            Dialog dialog = game.Dialogs[0];
            EditOutside("tap.asc", External("tap.asc"));
            EditOutside(dialog.ScriptFileName, External(dialog.ScriptFileName));

            ProjectScripts.RefreshFromDisk(game);
            foreach (Script script in game.RootScriptFolder.AllScriptsFlat)
            {
                script.SaveToDisk(true);
            }
            foreach (Dialog each in game.Dialogs)
            {
                each.Script.SaveToDisk(true);
            }

            Assert.That(File.ReadAllText("tap.asc"), Is.EqualTo(External("tap.asc")));
            Assert.That(File.ReadAllText(dialog.ScriptFileName), Is.EqualTo(External(dialog.ScriptFileName)));
        }

        // --- room scripts (UnloadedRoom.Script): not read by the load; a loaded one is refreshed ---

        [Test]
        public void ARoomsScriptIsNotReadByTheLoad()
        {
            Game game = LoadAndSaveProject();
            foreach (UnloadedRoom room in game.RootRoomFolder.AllItemsFlat)
            {
                Assert.That(room.Script, Is.Null, "room " + room.Number);
            }
        }

        [Test]
        public void AnUnloadedRoomsScriptIsLeftAlone()
        {
            Game game = LoadAndSaveProject();
            UnloadedRoom room = (UnloadedRoom)game.RootRoomFolder.AllItemsFlat.First();
            EditOutside(room.ScriptFileName, External(room.ScriptFileName));

            AssertNothing(ProjectScripts.RefreshFromDisk(game));
            Assert.That(room.Script, Is.Null);
            Assert.That(Save(game), Is.True);
            Assert.That(File.ReadAllText(room.ScriptFileName), Is.EqualTo(External(room.ScriptFileName)));
        }

        [Test]
        public void ALoadedRoomScriptEditedOutsideIsReadAgain()
        {
            Game game = LoadAndSaveProject();
            UnloadedRoom room = (UnloadedRoom)game.RootRoomFolder.AllItemsFlat.First();
            room.LoadScript();
            Assert.That(room.Script.Text, Is.EqualTo(Original(room.ScriptFileName)));
            EditOutside(room.ScriptFileName, External(room.ScriptFileName));

            ScriptRefresh refresh = ProjectScripts.RefreshFromDisk(game);

            Assert.That(refresh.ReadAgain, Is.EqualTo(new IScript[] { room.Script }));
            Assert.That(room.Script.Text, Is.EqualTo(External(room.ScriptFileName)));
            Assert.That(room.Script.Modified, Is.False);
        }

        // ProjectFile.Save does not write room scripts; LoadScript drops a modified one without asking
        [Test]
        public void AModifiedRoomScriptEditedOutsideIsAConflictAndNotWrittenByTheCoresSave()
        {
            Game game = LoadAndSaveProject();
            UnloadedRoom room = (UnloadedRoom)game.RootRoomFolder.AllItemsFlat.First();
            room.LoadScript();
            room.Script.Text = "// memory\n";
            EditOutside(room.ScriptFileName, External(room.ScriptFileName));

            Assert.That(ProjectScripts.RefreshFromDisk(game).Conflicts, Is.EqualTo(new IScript[] { room.Script }));
            Assert.That(Save(game), Is.True);

            Assert.That(File.ReadAllText(room.ScriptFileName), Is.EqualTo(External(room.ScriptFileName)));
            Assert.That(room.Script.Modified, Is.True);
            room.LoadScript();
            Assert.That(room.Script.Text, Is.EqualTo(External(room.ScriptFileName)), "LoadScript drops the memory's change without asking");
            Assert.That(room.Script.Modified, Is.False);
        }

        // --- dialogs: the .dasc as a module script, the .xml compared with memory by FindUnsavedChange ---

        [Test]
        public void AnUnmodifiedDialogScriptEditedOutsideIsReadAgain()
        {
            Game game = LoadAndSaveProject();
            Dialog dialog = game.Dialogs[0];
            EditOutside(dialog.ScriptFileName, External(dialog.ScriptFileName));

            ScriptRefresh refresh = ProjectScripts.RefreshFromDisk(game);

            Assert.That(refresh.ReadAgain, Is.EqualTo(new IScript[] { dialog.Script }));
            Assert.That(dialog.Script.Text, Is.EqualTo(External(dialog.ScriptFileName)));
            Assert.That(dialog.Script.Modified, Is.False);
            Assert.That(ProjectDialogs.FindUnsavedChange(game), Is.Null);
            Assert.That(Save(game), Is.True);
            Assert.That(File.ReadAllText(dialog.ScriptFileName), Is.EqualTo(External(dialog.ScriptFileName)));
        }

        [Test]
        public void AModifiedDialogScriptEditedOutsideIsAConflict()
        {
            Game game = LoadAndSaveProject();
            Dialog dialog = game.Dialogs[0];
            dialog.Script.Text = "// memory\n";
            EditOutside(dialog.ScriptFileName, External(dialog.ScriptFileName));

            Assert.That(ProjectScripts.RefreshFromDisk(game).Conflicts, Is.EqualTo(new IScript[] { dialog.Script }));
            Assert.That(dialog.Script.Text, Is.EqualTo("// memory\n"));
            Assert.That(ProjectFile.ChangedOnDisk(game, new ProjectFileSection[0]), Is.EqualTo(new[] { dialog.ScriptFileName }));

            Assert.That(Save(game), Is.True);
            Assert.That(File.ReadAllText(dialog.ScriptFileName), Is.EqualTo("// memory\n"), "memory wins");
        }

        [Test]
        public void ADialogsXmlEditedOutsideIsListedAndOverwrittenByASave()
        {
            Game game = LoadAndSaveProject();
            Dialog dialog = game.Dialogs[0];
            string written = File.ReadAllText(dialog.DataFileName);
            string external = written.Replace("Option of " + dialog.ScriptName, "Edited outside");
            Assert.That(external, Is.Not.EqualTo(written));
            EditOutside(dialog.DataFileName, external);

            Assert.That(ProjectFile.ChangedOnDisk(game, new ProjectFileSection[0]), Is.EqualTo(new[] { dialog.DataFileName }));
            Assert.That(ProjectDialogs.FindUnsavedChange(game), Is.EqualTo("The dialog " + dialog.ScriptName + " differs from its file."));
            AssertNothing(ProjectScripts.RefreshFromDisk(game));
            Assert.That(Save(game), Is.True);

            Assert.That(File.ReadAllText(dialog.DataFileName), Is.EqualTo(written), "memory wins: the external edit is lost");
            Assert.That(ProjectFile.ChangedOnDisk(game, new ProjectFileSection[0]), Is.Empty);
        }

        [Test]
        public void AModifiedDialogOverwritesAnExternalEditOfItsXml()
        {
            Game game = LoadAndSaveProject();
            Dialog dialog = game.Dialogs[0];
            string written = File.ReadAllText(dialog.DataFileName);
            dialog.Options[0].Text = "memory";
            EditOutside(dialog.DataFileName, written.Replace("Option of " + dialog.ScriptName, "Edited outside"));

            Assert.That(Save(game), Is.True);

            Assert.That(File.ReadAllText(dialog.DataFileName), Does.Contain("memory").And.Not.Contain("Edited outside"));
        }

        // --- the game file ---

        [Test]
        public void NothingIsChangedOnDiskAfterALoadAndAfterASave()
        {
            Game game = LoadAndSaveProject();
            Assert.That(ProjectFile.ChangedOnDisk(game, new ProjectFileSection[0]), Is.Empty, "after the save");

            Game again = Load(Path.Combine(game.DirectoryPath, ProjectFormat.GAME_FILE_NAME));
            Assert.That(ProjectFile.ChangedOnDisk(again, new ProjectFileSection[0]), Is.Empty, "after the load");
            AssertNothing(ProjectScripts.RefreshFromDisk(again));
        }

        [Test]
        public void AGameFileEditedOutsideIsListedUntilASave()
        {
            Game game = LoadAndSaveProject();
            string text = File.ReadAllText(ProjectFormat.GAME_FILE_NAME);
            EditOutside(ProjectFormat.GAME_FILE_NAME, text + "<!-- edited outside -->");

            Assert.That(ProjectFile.ChangedOnDisk(game, new ProjectFileSection[0]), Is.EqualTo(new[] { ProjectFormat.GAME_FILE_NAME }));
            Assert.That(ProjectFile.GameFileIsCurrent(game, new ProjectFileSection[0]), Is.False);
            Assert.That(Save(game), Is.True);
            Assert.That(ProjectFile.ChangedOnDisk(game, new ProjectFileSection[0]), Is.Empty);
        }

        // A file whose stamp differs and whose bytes are what a save would write now is not changed (round 1): its
        // stamp is recorded again, so that the next call compares the stamps alone (memory changed then is not
        // compared with the file); a file of other content stays listed, call after call
        [Test]
        public void AGameFileTouchedOrPutBackIsNotListedAndItsStampIsRecordedAgain()
        {
            Game game = LoadAndSaveProject();
            byte[] saved = File.ReadAllBytes(ProjectFormat.GAME_FILE_NAME);
            File.SetLastWriteTimeUtc(ProjectFormat.GAME_FILE_NAME, new DateTime(2021, 6, 7, 8, 9, 10, DateTimeKind.Utc));

            Assert.That(ProjectFile.ChangedOnDisk(game, new ProjectFileSection[0]), Is.Empty, "touched");
            Assert.That(game.GameFileStamp, Is.EqualTo(FileStamp.Read(ProjectFormat.GAME_FILE_NAME)));

            EditOutside(ProjectFormat.GAME_FILE_NAME, File.ReadAllText(ProjectFormat.GAME_FILE_NAME) + "<!-- edited outside -->");
            Assert.That(ProjectFile.ChangedOnDisk(game, new ProjectFileSection[0]), Is.EqualTo(new[] { ProjectFormat.GAME_FILE_NAME }));
            Assert.That(ProjectFile.ChangedOnDisk(game, new ProjectFileSection[0]), Is.EqualTo(new[] { ProjectFormat.GAME_FILE_NAME }), "again");

            File.WriteAllBytes(ProjectFormat.GAME_FILE_NAME, saved);
            Assert.That(ProjectFile.ChangedOnDisk(game, new ProjectFileSection[0]), Is.Empty, "put back");
            game.Settings.GameName = "Changed past the stack";
            Assert.That(ProjectFile.ChangedOnDisk(game, new ProjectFileSection[0]), Is.Empty, "the stamps alone");
        }

        // What a save would write needs the game file's text, which writes a modified script (Script.ToXml): while a
        // script is modified the game file is not compared, and a file whose stamp differs stays listed
        [Test]
        public void AGameFileIsNotComparedWhileAScriptIsModified()
        {
            Game game = LoadAndSaveProject();
            Script script = ScriptByFile(game, "tap.asc");
            script.Text = "// memory\n";
            File.SetLastWriteTimeUtc(ProjectFormat.GAME_FILE_NAME, new DateTime(2021, 6, 7, 8, 9, 10, DateTimeKind.Utc));

            Assert.That(ProjectFile.ChangedOnDisk(game, new ProjectFileSection[0]), Is.EqualTo(new[] { ProjectFormat.GAME_FILE_NAME }));
            Assert.That(File.ReadAllText("tap.asc"), Is.EqualTo(Original("tap.asc")), "the script is not written");
            Assert.That(script.Modified, Is.True);
        }

        // A dialog's xml document put back: not listed, its stamp recorded again
        [Test]
        public void ADialogsXmlPutBackIsNotListed()
        {
            Game game = LoadAndSaveProject();
            Dialog dialog = game.Dialogs[0];
            byte[] saved = File.ReadAllBytes(dialog.DataFileName);
            EditOutside(dialog.DataFileName, File.ReadAllText(dialog.DataFileName) + "<!-- -->");
            Assert.That(ProjectFile.ChangedOnDisk(game, new ProjectFileSection[0]), Is.EqualTo(new[] { dialog.DataFileName }));

            File.WriteAllBytes(dialog.DataFileName, saved);

            Assert.That(ProjectFile.ChangedOnDisk(game, new ProjectFileSection[0]), Is.Empty);
            Assert.That(dialog.DataFileStamp, Is.EqualTo(FileStamp.Read(dialog.DataFileName)));
        }

        // A script whose file holds the text memory holds (touched, or put back): an unmodified one is not read again
        // for nothing, a modified one is no conflict; the stamp is recorded again
        [Test]
        public void AScriptWhoseFileHoldsItsTextIsNeitherReadAgainNorAConflict()
        {
            Game game = LoadAndSaveProject();
            Script unmodified = ScriptByFile(game, "tap.asc");
            File.SetLastWriteTimeUtc("tap.asc", new DateTime(2021, 6, 7, 8, 9, 10, DateTimeKind.Utc));
            Script modified = ScriptByFile(game, "GlobalScript.asc");
            modified.Text = "// memory\n";
            EditOutside("GlobalScript.asc", "// memory\n");
            Dialog dialog = game.Dialogs[0];
            File.SetLastWriteTimeUtc(dialog.ScriptFileName, new DateTime(2021, 6, 7, 8, 9, 10, DateTimeKind.Utc));

            AssertNothing(ProjectScripts.RefreshFromDisk(game));

            Assert.That(ProjectFile.ChangedOnDisk(game, new ProjectFileSection[0]), Is.Empty);
            Assert.That(unmodified.FileChangedOnDisk(), Is.False);
            Assert.That(modified.Modified, Is.True, "a save writes the same text");
            Assert.That(dialog.Script.FileChangedOnDisk(), Is.False);
        }

        [Test]
        public void EverythingChangedIsListedInItsOrder()
        {
            Game game = LoadAndSaveProject();
            Dialog dialog = game.Dialogs[1];
            EditOutside(ProjectFormat.GAME_FILE_NAME, File.ReadAllText(ProjectFormat.GAME_FILE_NAME) + "<!-- -->");
            EditOutside(dialog.DataFileName, File.ReadAllText(dialog.DataFileName) + "<!-- -->");
            Script script = ScriptByFile(game, "GlobalScript.asc");
            script.Text = "// memory\n";
            EditOutside("GlobalScript.asc", External("GlobalScript.asc"));
            EditOutside("tap.asc", External("tap.asc"));

            Assert.That(ProjectFile.ChangedOnDisk(game, new ProjectFileSection[0]), Is.EqualTo(new[] { ProjectFormat.GAME_FILE_NAME, dialog.DataFileName, "GlobalScript.asc" }),
                "an unmodified script changed on disk is no conflict: the refresh reads it");
        }
    }
}
