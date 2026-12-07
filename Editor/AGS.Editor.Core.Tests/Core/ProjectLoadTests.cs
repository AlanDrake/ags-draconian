using AGS.Types;
using NUnit.Framework;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Xml;

namespace AGS.Editor
{
    /// <summary>
    /// The load of a project in the core (ProjectFile): the lock file, the user data file, the game file
    /// and the whole load (Load), with only the core and AGS.Types; the messages that the user would
    /// see and the calls of the load's host are recorded.
    ///
    /// Each test works in a project folder of its own in the temporary directory, which it makes the
    /// current directory, as the editor does with a project's folder; the TearDown restores the current
    /// directory and deletes the folder.
    /// </summary>
    [TestFixture]
    public class ProjectLoadTests
    {
        private const string UserDataFile = ProjectFormat.GAME_FILE_NAME + ProjectFormat.USER_DATA_FILE_SUFFIX;

        private string _oldDirectory;
        private string _projectDir;

        [SetUp]
        public void SetUp()
        {
            _oldDirectory = Directory.GetCurrentDirectory();
            _projectDir = Path.Combine(Path.GetTempPath(), "ags-core-test-" + Path.GetRandomFileName());
            Directory.CreateDirectory(_projectDir);
            Directory.SetCurrentDirectory(_projectDir);
        }

        [TearDown]
        public void TearDown()
        {
            Directory.SetCurrentDirectory(_oldDirectory);
            Directory.Delete(_projectDir, true);
        }

        private class RecordingMessages : IUserMessages
        {
            public readonly List<string> Calls = new List<string>();

            public void ShowMessage(string message, MessageBoxIconType icon)
            {
                Calls.Add("ShowMessage " + icon + ": " + message);
            }

            public bool Confirm(string message, MessageBoxIconType icon)
            {
                Calls.Add("Confirm " + icon + ": " + message);
                return true;
            }
        }

        private static void WriteText(string fileName, string text)
        {
            File.WriteAllText(fileName, text, new UTF8Encoding(false));
        }

        // --- the lock file ---

        [Test]
        public void AProjectWithoutALockFileIsNotOpenElsewhere()
        {
            ProjectFile.CheckNotOpenInAnotherEditor();

            Assert.That(File.Exists(ProjectFormat.LOCK_FILE_NAME), Is.False);
        }

        [Test]
        public void AStaleLockFileIsDeleted()
        {
            WriteText(ProjectFormat.LOCK_FILE_NAME, "");

            ProjectFile.CheckNotOpenInAnotherEditor();

            Assert.That(File.Exists(ProjectFormat.LOCK_FILE_NAME), Is.False);
        }

        [Test]
        public void AStaleReadOnlyLockFileIsDeleted()
        {
            WriteText(ProjectFormat.LOCK_FILE_NAME, "");
            File.SetAttributes(ProjectFormat.LOCK_FILE_NAME, FileAttributes.ReadOnly);

            ProjectFile.CheckNotOpenInAnotherEditor();

            Assert.That(File.Exists(ProjectFormat.LOCK_FILE_NAME), Is.False);
        }

        [Test]
        public void ALockTakenByAnotherEditorRefusesTheLoad()
        {
            using (FileStream lockFile = ProjectFile.TakeLock())
            {
                Assert.That(lockFile, Is.Not.Null);

                var ex = Assert.Throws<AGSEditorException>(() => ProjectFile.CheckNotOpenInAnotherEditor());
                Assert.That(ex.Message, Is.EqualTo("Cannot load the game, because it is already open in another copy of the AGS Editor"));
                Assert.That(File.Exists(ProjectFormat.LOCK_FILE_NAME), Is.True);
            }
            Assert.That(File.Exists(ProjectFormat.LOCK_FILE_NAME), Is.False, "the lock file goes with its stream");
        }

        // --- the user data file ---

        [Test]
        public void AnExceptionIsAppendedToAMessage()
        {
            Exception ex = Thrown(new AGSEditorException("Broken."));

            string text = UserMessageText.WithException("It failed.", ex);

            Assert.That(text, Is.EqualTo("It failed." + Environment.NewLine + "Error: Broken." + Environment.NewLine + Environment.NewLine +
                "Error details:" + Environment.NewLine + ex.ToString()));
            Assert.That(ex.ToString(), Does.StartWith("AGS.Types.AGSEditorException: Broken."));
        }

        [Test]
        public void BracesInTheExceptionAreKeptAsTheyAre()
        {
            Exception ex = Thrown(new AGSEditorException("Bad {0}, { and }} here."));

            string text = UserMessageText.WithException("It failed.", ex);

            Assert.That(text, Is.EqualTo("It failed." + Environment.NewLine + "Error: Bad {0}, { and }} here." + Environment.NewLine + Environment.NewLine +
                "Error details:" + Environment.NewLine + ex.ToString()));
        }

        [Test]
        public void BracesInTheMessageAreKeptAsTheyAre()
        {
            Exception ex = Thrown(new AGSEditorException("Broken."));

            string text = UserMessageText.WithException("The file {name}.agf {{0}} failed.", ex);

            Assert.That(text, Does.StartWith("The file {name}.agf {{0}} failed." + Environment.NewLine + "Error: Broken." + Environment.NewLine));
        }

        // The exception after it was thrown, with its stack trace
        private static Exception Thrown(Exception thrown)
        {
            try
            {
                throw thrown;
            }
            catch (Exception caught)
            {
                return caught;
            }
        }

        [Test]
        public void AMissingUserDataFileGivesNullAndLeavesTheWorkspaceState()
        {
            var game = new Game();
            game.WorkspaceState.RequiresRebuild = true;
            var loaded = new List<XmlNode>();
            var messages = new RecordingMessages();

            ProjectFile.LoadUserData(UserDataFile, game, loaded.Add, messages);

            Assert.That(loaded, Is.EqualTo(new XmlNode[] { null }));
            Assert.That(game.WorkspaceState.RequiresRebuild, Is.True, "a missing file does not reset the workspace state");
            Assert.That(messages.Calls, Is.Empty);
        }

        [Test]
        public void AGoodUserDataFileIsRead()
        {
            WriteText(UserDataFile, "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<AGSEditorUserData Version=\"" + ProjectFormat.LATEST_USER_DATA_VERSION +
                "\" EditorVersion=\"4.0.0.34\"><WorkspaceState><RequiresRebuild>True</RequiresRebuild></WorkspaceState></AGSEditorUserData>");
            var game = new Game();
            var loaded = new List<XmlNode>();
            var messages = new RecordingMessages();

            ProjectFile.LoadUserData(UserDataFile, game, loaded.Add, messages);

            Assert.That(loaded.Count, Is.EqualTo(1));
            Assert.That(loaded[0].Name, Is.EqualTo(ProjectFormat.XML_USER_DATA_ROOT_NODE_NAME));
            Assert.That(game.WorkspaceState.RequiresRebuild, Is.True);
            Assert.That(messages.Calls, Is.Empty);
            Assert.That(File.Exists(UserDataFile), Is.True);
        }

        [Test]
        public void AnUnreadableUserDataFileIsReportedResetAndDeleted()
        {
            WriteText(UserDataFile, "<AGSEditorDocument Version=\"4.0.0.34\" />");
            var game = new Game();
            game.WorkspaceState.RequiresRebuild = true;
            var loaded = new List<XmlNode>();
            var messages = new RecordingMessages();

            ProjectFile.LoadUserData(UserDataFile, game, loaded.Add, messages);

            Assert.That(loaded, Is.EqualTo(new XmlNode[] { null }));
            Assert.That(game.WorkspaceState.RequiresRebuild, Is.False, "the workspace state starts from defaults");
            Assert.That(File.Exists(UserDataFile), Is.False);
            Assert.That(messages.Calls.Count, Is.EqualTo(1));
            string nl = Environment.NewLine;
            Assert.That(messages.Calls[0], Does.StartWith("ShowMessage Warning: " +
                "Unable to read the user preferences file for this project (Game.agf.user). The file has been reset, so the editor's preferences for this project start from defaults." +
                nl + "Error: Invalid user data file. This is not a valid AGS user data file." + nl + nl +
                "Error details:" + nl + "AGS.Types.AGSEditorException: Invalid user data file. This is not a valid AGS user data file." + nl));
        }

        [Test]
        public void AUserDataHandlerThatThrowsIsReportedLikeAnUnreadableFile()
        {
            WriteText(UserDataFile, "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<AGSEditorUserData Version=\"" + ProjectFormat.LATEST_USER_DATA_VERSION + "\" />");
            var game = new Game();
            var loaded = new List<XmlNode>();
            var messages = new RecordingMessages();

            ProjectFile.LoadUserData(UserDataFile, game, node =>
            {
                loaded.Add(node);
                if (node != null)
                    throw new InvalidOperationException("A component failed.");
            }, messages);

            Assert.That(loaded.Count, Is.EqualTo(2));
            Assert.That(loaded[1], Is.Null);
            Assert.That(messages.Calls.Count, Is.EqualTo(1));
            Assert.That(messages.Calls[0], Does.Contain("Error: A component failed."));
            Assert.That(File.Exists(UserDataFile), Is.False);
        }

        // --- the game file ---

        private static string CopySampleGameFile()
        {
            File.Copy(ProjectSamples.FindFile(ProjectSamples.GameFile), ProjectFormat.GAME_FILE_NAME);
            return Path.Combine(Directory.GetCurrentDirectory(), ProjectFormat.GAME_FILE_NAME);
        }

        [Test]
        public void TheGameFileIsReadIntoTheGame()
        {
            string gameFile = CopySampleGameFile();
            var game = new Game();

            XmlNode root = ProjectFile.ReadGameFile(gameFile, game);

            Assert.That(root.Name, Is.EqualTo(ProjectFormat.XML_ROOT_NODE_NAME));
            Assert.That(game.SavedXmlVersion, Is.EqualTo(new System.Version("4.0.0.34")));
            Assert.That(game.SavedXmlEditorVersion, Is.EqualTo(new System.Version("4.00.00.34")));
            Assert.That(game.SavedXmlVersionIndex, Is.GreaterThan(0), "derived from the version");
            Assert.That(game.SavedXmlEncodingCodePage, Is.EqualTo(Encoding.UTF8.CodePage));
            Assert.That(game.Settings.GameName, Is.EqualTo(root.SelectSingleNode("Game/Settings/GameName").InnerText));
            Assert.That(game.Dialogs.Count, Is.EqualTo(root.SelectNodes("Game/Dialogs//Dialog").Count));
        }

        // A project of an editor whose text was not UTF-8 yet. The sample is ASCII, and the e with its
        // accent is the byte 0xE9 in Latin-1 as in Windows-1252
        [Test]
        public void AGameFileInACodePageIsRead()
        {
            string text = File.ReadAllText(ProjectSamples.FindFile(ProjectSamples.GameFile), Encoding.UTF8)
                .Replace("encoding=\"utf-8\"", "encoding=\"Windows-1252\"")
                .Replace("<GameName>ags4-auto-test</GameName>", "<GameName>Café</GameName>");
            string gameFile = Path.Combine(Directory.GetCurrentDirectory(), ProjectFormat.GAME_FILE_NAME);
            File.WriteAllBytes(gameFile, Encoding.GetEncoding("iso-8859-1").GetBytes(text));
            var game = new Game();

            ProjectFile.ReadGameFile(gameFile, game);

            Assert.That(game.Settings.GameName, Is.EqualTo("Café"));
            Assert.That(game.SavedXmlEncodingCodePage, Is.EqualTo(1252));
        }

        [Test]
        public void AnotherDocumentIsNotAGameFile()
        {
            WriteText(ProjectFormat.GAME_FILE_NAME, "<AGSEditorUserData Version=\"4.0.0.34\" EditorVersion=\"4.0.0.34\" />");

            var ex = Assert.Throws<AGSEditorException>(() => ProjectFile.ReadGameFile(ProjectFormat.GAME_FILE_NAME, new Game()));
            Assert.That(ex.Message, Is.EqualTo("Invalid game data file. This is not a valid AGS game."));
        }

        [Test]
        public void AGameFileWithAnInvalidVersionIsRefused()
        {
            WriteText(ProjectFormat.GAME_FILE_NAME, "<AGSEditorDocument Version=\"four\" EditorVersion=\"4.0.0.34\" />");

            var ex = Assert.Throws<AGSEditorException>(() => ProjectFile.ReadGameFile(ProjectFormat.GAME_FILE_NAME, new Game()));
            Assert.That(ex.Message, Is.EqualTo("Game data file has an invalid version identifier."));
        }

        // --- the load ---

        private class RecordingHost : RecordingMessages, IProjectLoadHost
        {
            private readonly Game _game;
            public bool UpgradeResult = true;
            public bool ForceSave;
            // The game's DirectoryPath and the current directory at UserDataLoaded and GameFileLoaded
            public readonly List<string> Directories = new List<string>();
            public bool StandardFoldersAtSpriteFile;
            public bool FontsFolderAtSpriteFile;
            public Action<Game> AtGameLoaded;

            public RecordingHost(Game game)
            {
                _game = game;
            }

            public void UserDataLoaded(XmlNode rootNode)
            {
                Calls.Add("UserDataLoaded " + (rootNode == null ? "null" : rootNode.Name));
                Directories.Add(_game.DirectoryPath + " | " + Directory.GetCurrentDirectory());
            }

            public void GameFileLoaded(XmlNode rootNode)
            {
                Calls.Add("GameFileLoaded " + rootNode.Name);
                Directories.Add(_game.DirectoryPath + " | " + Directory.GetCurrentDirectory());
            }

            public bool UpgradeGame(Game game, CompileMessages errors, out bool forceSave)
            {
                Calls.Add("UpgradeGame");
                forceSave = ForceSave;
                return UpgradeResult;
            }

            public void LoadSpriteFile(Game game, CompileMessages errors)
            {
                Calls.Add("LoadSpriteFile");
                StandardFoldersAtSpriteFile = Directory.Exists("Speech") && Directory.Exists("AudioCache") &&
                    Directory.Exists(Path.Combine("Compiled", "Data"));
                FontsFolderAtSpriteFile = Directory.Exists("Fonts");
            }

            public void GameLoaded(Game game)
            {
                Calls.Add("GameLoaded");
                if (AtGameLoaded != null)
                {
                    AtGameLoaded(game);
                }
            }
        }

        // Writes the sample game file, changed by edit, into the folder Project of the test's folder, and
        // returns its full path; the current directory stays the test's folder
        private string MakeProject(Action<XmlDocument> edit = null)
        {
            string dir = Path.Combine(_projectDir, "Project");
            Directory.CreateDirectory(dir);
            XmlDocument doc = ProjectSamples.LoadDocument(ProjectSamples.FindFile(ProjectSamples.GameFile));
            if (edit != null)
            {
                edit(doc);
            }
            string gameFile = Path.Combine(dir, ProjectFormat.GAME_FILE_NAME);
            doc.Save(gameFile);
            return gameFile;
        }

        // The report of the object ID repair that a load of the game file shows, or null
        private static string IDRepairReport(string gameFile)
        {
            var game = new Game();
            ProjectFile.ReadGameFile(gameFile, game);
            return ObjectIDRepair.FillGapsAndRenumberDuplicates(game);
        }

        [Test]
        public void AProjectIsLoadedInTheEditorsOrder()
        {
            string gameFile = MakeProject();
            string projectDir = Path.GetDirectoryName(gameFile);
            WriteText(Path.Combine(projectDir, UserDataFile), "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<AGSEditorUserData Version=\"" +
                ProjectFormat.LATEST_USER_DATA_VERSION + "\" EditorVersion=\"4.0.0.34\"><WorkspaceState /></AGSEditorUserData>");
            // A dialog's file that differs from the game file: the load reads it into the dialog
            Directory.SetCurrentDirectory(projectDir);
            var saved = new Game();
            ProjectFile.ReadGameFile(gameFile, saved);
            Directory.CreateDirectory(Dialog.DIALOG_FILES_DIRECTORY);
            saved.Dialogs[0].ShowTextParser = !saved.Dialogs[0].ShowTextParser;
            ProjectDialogs.SaveDialogToXml(saved.Dialogs[0]);
            Directory.SetCurrentDirectory(_projectDir);
            string report = IDRepairReport(gameFile);

            var game = new Game();
            var host = new RecordingHost(game);
            bool dialogReadAtGameLoaded = false;
            host.AtGameLoaded = g => dialogReadAtGameLoaded = g.Dialogs[0].ShowTextParser == saved.Dialogs[0].ShowTextParser;
            bool needToSave;
            bool loaded = ProjectFile.Load(gameFile, game, host, new CompileMessages(), out needToSave);

            Assert.That(loaded, Is.True);
            Assert.That(needToSave, Is.False);
            var expected = new List<string> { "UserDataLoaded AGSEditorUserData", "GameFileLoaded AGSEditorDocument", "UpgradeGame" };
            if (report != null)
            {
                expected.Add("ShowMessage Warning: " + report);
            }
            expected.Add("LoadSpriteFile");
            expected.Add("GameLoaded");
            Assert.That(host.Calls, Is.EqualTo(expected));
            Assert.That(host.Directories, Is.EqualTo(new[] { projectDir + " | " + projectDir, projectDir + " | " + projectDir }),
                "the game's folder and the current directory are the project's from the start");
            Assert.That(game.DirectoryPath, Is.EqualTo(projectDir));
            Assert.That(Directory.GetCurrentDirectory(), Is.EqualTo(projectDir));
            Assert.That(host.StandardFoldersAtSpriteFile, Is.True, "the standard folders are made before the sprite file");
            Assert.That(host.FontsFolderAtSpriteFile, Is.False, "the fonts come after the sprite file");
            Assert.That(dialogReadAtGameLoaded, Is.True, "the dialogs' files are read before GameLoaded");
            Assert.That(game.Fonts, Is.Not.Empty);
            Assert.That(game.Fonts.All(f => f.FontFile == game.FontFiles.FirstOrDefault(ff => ff.FileName == f.FontFileName)), Is.True);
            Assert.That(File.Exists(Path.Combine(projectDir, "Fonts", "AGSFNT0.WFN")), Is.False, "a game with fonts gets no default font");
            Assert.That(game.WorkspaceState.RequiresRebuild, Is.False, "the rooms are in the current format");
        }

        [Test]
        public void AProjectWithoutFontsGetsTheDefaultFont()
        {
            string gameFile = MakeProject(doc =>
            {
                doc.SelectSingleNode("AGSEditorDocument/Game/FontFiles").RemoveAll();
                doc.SelectSingleNode("AGSEditorDocument/Game/Fonts").RemoveAll();
            });
            var game = new Game();
            bool needToSave;

            ProjectFile.Load(gameFile, game, new RecordingHost(game), new CompileMessages(), out needToSave);

            Assert.That(File.ReadAllBytes(Path.Combine(Path.GetDirectoryName(gameFile), "Fonts", "AGSFNT0.WFN")),
                Is.EqualTo(ProjectFilesTests.DefaultFontFile()));
            Assert.That(game.FontFiles.Select(ff => ff.FileName), Is.EqualTo(new[] { "AGSFNT0.WFN" }));
            Assert.That(game.Fonts.Count, Is.EqualTo(1));
        }

        [Test]
        public void AnOlderRoomFormatAsksForARebuild()
        {
            string gameFile = MakeProject(doc =>
                ((XmlElement)doc.SelectSingleNode("AGSEditorDocument/Game/Rooms")).SetAttribute("Version", "4.0.0.20"));
            var game = new Game();
            bool needToSave;

            ProjectFile.Load(gameFile, game, new RecordingHost(game), new CompileMessages(), out needToSave);

            Assert.That(game.WorkspaceState.RequiresRebuild, Is.True);
        }

        [Test]
        public void TheUpgradesRequestOfASaveIsPassedOn()
        {
            string gameFile = MakeProject();
            var game = new Game();
            var host = new RecordingHost(game);
            host.ForceSave = true;
            bool needToSave;

            bool loaded = ProjectFile.Load(gameFile, game, host, new CompileMessages(), out needToSave);

            Assert.That(loaded, Is.True);
            Assert.That(needToSave, Is.True);
        }

        [Test]
        public void AnUpgradeThatFailsEndsTheLoadBeforeTheSpriteFile()
        {
            string gameFile = MakeProject();
            var game = new Game();
            var host = new RecordingHost(game);
            host.UpgradeResult = false;
            host.ForceSave = true;
            bool needToSave;

            bool loaded = ProjectFile.Load(gameFile, game, host, new CompileMessages(), out needToSave);

            Assert.That(loaded, Is.False);
            Assert.That(needToSave, Is.False);
            Assert.That(host.Calls, Is.EqualTo(new[] { "UserDataLoaded null", "GameFileLoaded AGSEditorDocument", "UpgradeGame" }));
            Assert.That(Directory.Exists(Path.Combine(Path.GetDirectoryName(gameFile), "Speech")), Is.False);
        }

        [Test]
        public void AProjectOpenInAnotherEditorIsNotRead()
        {
            string gameFile = MakeProject();
            string projectDir = Path.GetDirectoryName(gameFile);
            var game = new Game();
            var host = new RecordingHost(game);
            bool needToSave;

            using (File.Create(Path.Combine(projectDir, ProjectFormat.LOCK_FILE_NAME), 32, FileOptions.DeleteOnClose))
            {
                Assert.Throws<AGSEditorException>(() => ProjectFile.Load(gameFile, game, host, new CompileMessages(), out needToSave));
            }

            Assert.That(host.Calls, Is.Empty);
            Assert.That(game.DirectoryPath, Is.EqualTo(projectDir), "set with the current directory, before the check");
        }
    }
}
