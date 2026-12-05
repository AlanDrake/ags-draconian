using AGS.Types;
using NUnit.Framework;
using System;
using System.Collections.Generic;
using System.IO;
using System.Text;
using System.Xml;

namespace AGS.Editor
{
    /// <summary>
    /// The load of a project in the core (ProjectFile): the lock file, the user data file and the game
    /// file, with only the core and AGS.Types; the messages that the user would see are recorded.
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
            Exception ex;
            try
            {
                throw new AGSEditorException("Broken.");
            }
            catch (Exception caught)
            {
                ex = caught;
            }

            string text = UserMessageText.WithException("It failed.", ex);

            Assert.That(text, Is.EqualTo("It failed." + Environment.NewLine + "Error: Broken." + Environment.NewLine + Environment.NewLine +
                "Error details:" + Environment.NewLine + ex.ToString()));
            Assert.That(ex.ToString(), Does.StartWith("AGS.Types.AGSEditorException: Broken."));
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
    }
}
