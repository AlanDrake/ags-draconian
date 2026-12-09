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
    /// The save of a project in the core, with only the core and AGS.Types: the write access check
    /// (FileOperations.CanWriteFiles), the custom properties' sync with the schema
    /// (ProjectCustomProperties), the user data file and the game file (ProjectFile.SaveUserData,
    /// SaveGameFile) and the whole save (ProjectFile.Save) of a project that ProjectFile.Load loaded,
    /// the dialogs' files and properties through that load and save included (ProjectDialogs); the
    /// messages that the user would see and the calls of the save's host are recorded.
    ///
    /// Each test works in a project folder of its own in the temporary directory, which it makes the
    /// current directory, as the editor does with a project's folder; the TearDown restores the current
    /// directory and deletes the folder, read-only files included. The process's temporary directory
    /// (TMP) is a folder of the test's while it runs, so that the temporary file of a game file that
    /// could not be written goes with it.
    /// </summary>
    [TestFixture]
    public class ProjectSaveTests
    {
        private string _oldDirectory;
        private string _oldTemp;
        private string _projectDir;

        [SetUp]
        public void SetUp()
        {
            _oldDirectory = Directory.GetCurrentDirectory();
            _projectDir = Path.Combine(Path.GetTempPath(), "ags-core-test-" + Path.GetRandomFileName());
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

        private static void WriteReadOnly(string fileName)
        {
            File.WriteAllText(fileName, "");
            File.SetAttributes(fileName, FileAttributes.ReadOnly);
        }

        private static string ReadOnlyMessage(string fileName)
        {
            return "ShowMessage Warning: Unable to edit file '" + Path.GetFullPath(fileName) + "' because it is read-only.";
        }

        // --- the write access check ---

        [Test]
        public void FilesThatDoNotExistAreNotChecked()
        {
            var messages = new RecordingMessages();

            bool canWrite = FileOperations.CanWriteFiles(new[] { "Missing.txt", Path.Combine("NoFolder", "Missing.txt") }, messages);

            Assert.That(canWrite, Is.True);
            Assert.That(messages.Calls, Is.Empty);
            Assert.That(File.Exists("Missing.txt"), Is.False, "the check makes no file");
        }

        [Test]
        public void AWritableFileCanBeWritten()
        {
            File.WriteAllText("Writable.txt", "");
            var messages = new RecordingMessages();

            bool canWrite = FileOperations.CanWriteFiles(new[] { "Writable.txt" }, messages);

            Assert.That(canWrite, Is.True);
            Assert.That(messages.Calls, Is.Empty);
        }

        [Test]
        public void EachReadOnlyFileIsReported()
        {
            WriteReadOnly("First.txt");
            File.WriteAllText("Writable.txt", "");
            WriteReadOnly("Second.txt");
            var messages = new RecordingMessages();

            bool canWrite = FileOperations.CanWriteFiles(new List<string> { "First.txt", "Writable.txt", "Missing.txt", "Second.txt" }, messages);

            Assert.That(canWrite, Is.False);
            Assert.That(messages.Calls, Is.EqualTo(new[] { ReadOnlyMessage("First.txt"), ReadOnlyMessage("Second.txt") }));
        }

        // --- the custom properties ---

        // A game whose schema has the property "Weight"; the static schema of CustomProperties is the
        // last game's that was made, which is this one
        private static Game MakeGameWithSchema()
        {
            var game = new Game();
            var item = new CustomPropertySchemaItem();
            item.Name = "Weight";
            game.PropertySchema.PropertyDefinitions.Add(item);
            return game;
        }

        private static void SetProperties(CustomProperties properties, params string[] names)
        {
            foreach (string name in names)
            {
                properties.PropertyValues.Add(name, new CustomProperty(name, "value of " + name));
            }
        }

        [Test]
        public void ACharactersPropertiesTakeTheSchemasNames()
        {
            Game game = MakeGameWithSchema();
            var character = new Character();
            SetProperties(character.Properties, "weight", "Height");
            game.Characters.Add(character);

            ProjectCustomProperties.SyncWithSchema(game);

            Assert.That(character.Properties.PropertyValues.Keys, Is.EqualTo(new[] { "Weight" }), "the name of the schema, the other removed");
            Assert.That(character.Properties["Weight"].Name, Is.EqualTo("Weight"));
            Assert.That(character.Properties["Weight"].Value, Is.EqualTo("value of weight"));
        }

        [Test]
        public void AnInventoryItemsPropertiesTakeTheSchemasNames()
        {
            Game game = MakeGameWithSchema();
            var item = new InventoryItem();
            SetProperties(item.Properties, "Weight", "Colour");
            game.InventoryItems.Add(item);

            ProjectCustomProperties.SyncWithSchema(game);

            Assert.That(item.Properties.PropertyValues.Keys, Is.EqualTo(new[] { "Weight" }));
            Assert.That(item.Properties["Weight"].Value, Is.EqualTo("value of Weight"));
        }

        [Test]
        public void PropertiesThatMatchTheSchemaStay()
        {
            Game game = MakeGameWithSchema();
            var character = new Character();
            SetProperties(character.Properties, "Weight");
            CustomProperty property = character.Properties["Weight"];
            game.Characters.Add(character);

            ProjectCustomProperties.SyncWithSchema(game);

            Assert.That(character.Properties["Weight"], Is.SameAs(property));
        }

        // --- the save ---

        // The load's host of a test that only needs a loaded project; the upgrade does what AtUpgradeGame
        // does, if anything
        private class LoadHost : RecordingMessages, IProjectLoadHost
        {
            public Action<Game, CompileMessages> AtUpgradeGame;
            // The sections of the files, read where a front end without the WinForms components reads them; null: not read
            public ProjectSections Sections;

            public void UserDataLoaded(XmlNode rootNode)
            {
                if (Sections != null)
                {
                    Sections.ReadUserData(rootNode);
                }
            }

            public void GameFileLoaded(XmlNode rootNode)
            {
                if (Sections != null)
                {
                    Sections.ReadGameFile(rootNode);
                }
            }

            public bool UpgradeGame(Game game, CompileMessages errors, out bool forceSave)
            {
                forceSave = false;
                if (AtUpgradeGame != null)
                {
                    AtUpgradeGame(game, errors);
                }
                return true;
            }

            public void LoadSpriteFile(Game game, CompileMessages errors)
            {
            }

            public void GameLoaded(Game game)
            {
            }
        }

        private class RecordingSaveHost : RecordingMessages, IProjectSaveHost
        {
            public bool BeforeSaveResult = true;
            public bool SpritesModified;
            public Action<Game> AtBeforeSave;
            public readonly List<ProjectFileSection> UserSections = new List<ProjectFileSection>();
            public readonly List<ProjectFileSection> GameSections = new List<ProjectFileSection>();

            public bool BeforeSave(Game game)
            {
                Calls.Add("BeforeSave");
                if (AtBeforeSave != null)
                {
                    AtBeforeSave(game);
                }
                return BeforeSaveResult;
            }

            public bool SavesRoom(Room room)
            {
                return false;
            }

            public IEnumerable<ProjectFileSection> UserDataSections
            {
                get
                {
                    Calls.Add("UserDataSections");
                    return UserSections;
                }
            }

            public IEnumerable<ProjectFileSection> GameFileSections
            {
                get
                {
                    Calls.Add("GameFileSections");
                    return GameSections;
                }
            }

            public bool SpriteFileModified
            {
                get
                {
                    Calls.Add("SpriteFileModified");
                    return SpritesModified;
                }
            }

            public void SaveSpriteFile(Game game)
            {
                Calls.Add("SaveSpriteFile");
            }

            public bool WriteFiles(Func<bool> write)
            {
                Calls.Add("WriteFiles");
                bool result = write();
                Calls.Add("WriteFiles returned " + result);
                return result;
            }
        }

        private static readonly string[] SavedCalls = { "BeforeSave", "SpriteFileModified", "WriteFiles", "UserDataSections",
            "GameFileSections", "SaveSpriteFile", "WriteFiles returned True" };

        // Writes the sample game file into the folder Project of the test's folder and loads it with
        // ProjectFile.Load, which makes that folder the current directory
        private Game LoadProject()
        {
            string dir = Path.Combine(_projectDir, "Project");
            Directory.CreateDirectory(dir);
            string gameFile = Path.Combine(dir, ProjectFormat.GAME_FILE_NAME);
            File.Copy(ProjectSamples.FindFile(ProjectSamples.GameFile), gameFile);
            return Load(gameFile);
        }

        private static Game Load(string gameFile)
        {
            return Load(gameFile, new LoadHost());
        }

        private static Game Load(string gameFile, LoadHost host)
        {
            var game = new Game();
            bool needToSave;
            Assert.That(ProjectFile.Load(gameFile, game, host, new CompileMessages(), out needToSave), Is.True);
            return game;
        }

        private static string GameFilePath(Game game)
        {
            return Path.Combine(game.DirectoryPath, ProjectFormat.GAME_FILE_NAME);
        }

        private static string GameXml(Game game)
        {
            return ProjectSamples.WriteIndented(game.ToXml);
        }

        private static string[] ComponentNames(XmlNode root)
        {
            return root.SelectNodes("Component").Cast<XmlElement>().Select(e => e.GetAttribute("Name")).ToArray();
        }

        [Test]
        public void AProjectIsSavedInTheEditorsOrder()
        {
            Game game = LoadProject();
            byte[] before = File.ReadAllBytes(ProjectFormat.GAME_FILE_NAME);
            game.FilesAddedOrRemoved = true;
            var host = new RecordingSaveHost();
            host.GameSections.Add(new ProjectFileSection("First", w => w.WriteElementString("Value", "1")));
            host.GameSections.Add(new ProjectFileSection("Second", w => { }));
            host.UserSections.Add(new ProjectFileSection("Preferences", w => w.WriteElementString("Zoom", "2")));
            game.WorkspaceState.RequiresRebuild = true;

            bool saved = ProjectFile.Save(game, host);

            Assert.That(saved, Is.True);
            Assert.That(host.Calls, Is.EqualTo(SavedCalls));
            Assert.That(File.ReadAllBytes(ProjectFormat.GAME_FILE_NAME + "." + ProjectFormat.BACKUP_EXTENSION), Is.EqualTo(before),
                "the backup is the game file that was there before");

            XmlDocument gameDoc = ProjectSamples.LoadDocument(ProjectFormat.GAME_FILE_NAME);
            XmlElement root = gameDoc.DocumentElement;
            Assert.That(((XmlDeclaration)gameDoc.FirstChild).Encoding, Is.EqualTo("utf-8"));
            Assert.That(root.Name, Is.EqualTo(ProjectFormat.XML_ROOT_NODE_NAME));
            Assert.That(root.GetAttribute(ProjectFormat.XML_ATTRIBUTE_VERSION), Is.EqualTo(ProjectFormat.LATEST_XML_VERSION));
            Assert.That(root.GetAttribute(ProjectFormat.XML_ATTRIBUTE_EDITOR_VERSION), Is.EqualTo(AGS.Types.Version.AGS_EDITOR_VERSION));
            Assert.That(root.ChildNodes.OfType<XmlElement>().Select(e => e.Name), Is.EqualTo(new[] { "Game", "Component", "Component" }),
                "the game, then the sections");
            Assert.That(ComponentNames(root), Is.EqualTo(new[] { "First", "Second" }));
            Assert.That(root.SelectSingleNode("Component[@Name='First']/Value").InnerText, Is.EqualTo("1"));
            Assert.That(root.SelectSingleNode("Component[@Name='Second']").HasChildNodes, Is.False);

            XmlElement userRoot = ProjectSamples.LoadDocument(ProjectFormat.USER_DATA_FILE_NAME).DocumentElement;
            Assert.That(userRoot.Name, Is.EqualTo(ProjectFormat.XML_USER_DATA_ROOT_NODE_NAME));
            Assert.That(userRoot.GetAttribute(ProjectFormat.XML_ATTRIBUTE_VERSION), Is.EqualTo(ProjectFormat.LATEST_USER_DATA_VERSION));
            Assert.That(userRoot.ChildNodes.OfType<XmlElement>().Select(e => e.Name), Is.EqualTo(new[] { "Component", "WorkspaceState" }),
                "the sections, then the workspace state");
            Assert.That(ComponentNames(userRoot), Is.EqualTo(new[] { "Preferences" }));
            Assert.That(userRoot.SelectSingleNode("Component[@Name='Preferences']/Zoom").InnerText, Is.EqualTo("2"));
            Assert.That(userRoot.SelectSingleNode("WorkspaceState/RequiresRebuild").InnerText, Is.EqualTo("True"));

            Assert.That(game.SavedXmlVersion, Is.EqualTo(new System.Version(ProjectFormat.LATEST_XML_VERSION)));
            Assert.That(game.SavedXmlVersionIndex, Is.EqualTo(0));
            Assert.That(game.SavedXmlEncodingCodePage, Is.EqualTo(Encoding.UTF8.CodePage));
            Assert.That(game.FilesAddedOrRemoved, Is.False);
        }

        [Test]
        public void TheGameFileIsWrittenInTheGamesTextEncoding()
        {
            Game game = LoadProject();
            game.Settings.GameTextEncoding = "windows-1252";
            game.Settings.GameName = "Café";

            Assert.That(ProjectFile.Save(game, new RecordingSaveHost()), Is.True);

            XmlDocument gameDoc = ProjectSamples.LoadDocument(ProjectFormat.GAME_FILE_NAME);
            Assert.That(((XmlDeclaration)gameDoc.FirstChild).Encoding, Is.EqualTo("Windows-1252"));
            Assert.That(gameDoc.SelectSingleNode("AGSEditorDocument/Game/Settings/GameName").InnerText, Is.EqualTo("Café"));
            Assert.That(File.ReadAllBytes(ProjectFormat.GAME_FILE_NAME).Contains((byte)0xE9), Is.True, "one byte for the e with its accent");
            Assert.That(game.SavedXmlEncodingCodePage, Is.EqualTo(1252));
        }

        // The files of a save have the system's line end: CRLF on Windows, LF on Linux and macOS
        // (decided, PLAN.md 6.0 step 3; a script is written as it is held)
        [Test]
        public void ASaveWritesTheSystemsLineEnd()
        {
            Game game = LoadProject();

            Assert.That(ProjectFile.Save(game, new RecordingSaveHost()), Is.True);

            foreach (string file in new[] { ProjectFormat.GAME_FILE_NAME, ProjectFormat.USER_DATA_FILE_NAME })
            {
                string text = File.ReadAllText(file, Encoding.UTF8);
                Assert.That(text, Does.Contain(">" + Environment.NewLine + "  <"), file);
                Assert.That(text.Replace(Environment.NewLine, string.Empty), Does.Not.Contain("\n").And.Not.Contain("\r"),
                    file + " has no other line end");
            }
        }

        [Test]
        public void AProjectSavedAndLoadedAgainIsTheSameGame()
        {
            Game game = LoadProject();
            string gameFile = Path.Combine(game.DirectoryPath, ProjectFormat.GAME_FILE_NAME);
            var host = new RecordingSaveHost();
            host.GameSections.Add(new ProjectFileSection("First", w => w.WriteElementString("Value", "1")));

            Assert.That(ProjectFile.Save(game, host), Is.True);
            string saved = GameXml(game);
            Game loaded = Load(gameFile);

            string reloaded = GameXml(loaded);
            Assert.That(reloaded == saved, Is.True, ProjectSamples.FirstDifferences(saved, reloaded));
            Assert.That(ProjectSamples.LoadDocument(gameFile).SelectSingleNode("AGSEditorDocument/Game/Settings/BuildTargets").InnerText,
                Is.EqualTo(game.Settings.BuildTargets));
        }

        // The sample was written by the WinForms editor: its sections are that editor's components, in their order
        [Test]
        public void TheSectionsOfTheComponentsAreTheSamples()
        {
            XmlElement root = ProjectSamples.LoadDocument(ProjectSamples.FindFile(ProjectSamples.GameFile)).DocumentElement;

            Assert.That(ProjectSections.GameFileNames, Is.EqualTo(ComponentNames(root)));
            Assert.That(ProjectSections.GameFileNames.Count, Is.EqualTo(26));
            Assert.That(ProjectSections.UserDataNames, Is.EqualTo(new[] { "DebugLog" }));
        }

        // The part of a project file from its first section to the end of its root
        private static string SectionsText(string text)
        {
            int start = text.IndexOf("  <Component ", StringComparison.Ordinal);
            return text.Substring(start, text.LastIndexOf("</", StringComparison.Ordinal) - start);
        }

        // The sections that a front end without the WinForms components writes (ProjectSections) are those components':
        // empty, but MusicAndSpeech's PamFiles as SpeechComponent writes it (an obsolete SpeechVoxFiles goes, a missing
        // PamFiles is written empty); a section of another name (a WinForms plugin's) is dropped, as the WinForms editor
        // without that plugin drops it
        [TestCase(false)]
        [TestCase(true)]
        public void TheSectionsAreThoseTheComponentsWrite(bool speechWithContent)
        {
            string dir = Path.Combine(_projectDir, "Project");
            Directory.CreateDirectory(dir);
            string gameFile = Path.Combine(dir, ProjectFormat.GAME_FILE_NAME);
            string nl = Environment.NewLine;
            string sample = File.ReadAllText(ProjectSamples.FindFile(ProjectSamples.GameFile)).Replace("\r\n", "\n").Replace("\n", nl);
            string emptySpeech = "  <Component Name=\"MusicAndSpeech\"></Component>";
            Assert.That(sample, Does.Contain(emptySpeech));
            string pamFiles = "    <PamFiles>" + nl + "      <Folder Name=\"Speech\">" + nl +
                "        <File Name=\"ego1.pam\" FileTime=\"2026-01-02 03:04:05Z\" />" + nl + "      </Folder>" + nl + "    </PamFiles>" + nl;
            string voxFiles = "    <SpeechVoxFiles>" + nl + "      <Folder Name=\"Speech\" />" + nl + "    </SpeechVoxFiles>" + nl;
            string plugin = "  <Component Name=\"SomePlugin\">" + nl + "    <Value>1</Value>" + nl + "  </Component>" + nl;
            string input = sample.Replace("  <Component Name=\"Welcome\" />", plugin + "  <Component Name=\"Welcome\" />");
            string expected;
            if (speechWithContent)
            {
                input = input.Replace(emptySpeech, "  <Component Name=\"MusicAndSpeech\">" + nl + voxFiles + pamFiles + "  </Component>");
                expected = sample.Replace(emptySpeech, "  <Component Name=\"MusicAndSpeech\">" + nl + pamFiles + "  </Component>");
            }
            else
            {
                expected = sample.Replace(emptySpeech, "  <Component Name=\"MusicAndSpeech\">" + nl + "    <PamFiles />" + nl + "  </Component>");
            }
            File.WriteAllText(gameFile, input, new UTF8Encoding(false));

            var sections = new ProjectSections();
            Game game = Load(gameFile, new LoadHost { Sections = sections });
            var host = new RecordingSaveHost();
            host.GameSections.AddRange(sections.GameFileSections);
            Assert.That(ProjectFile.Save(game, host), Is.True);

            Assert.That(SectionsText(File.ReadAllText(gameFile)), Is.EqualTo(SectionsText(expected)));
        }

        // The DebugLog section of Game.agf.user as DebugLogComponent has it: the model's DebugLog read from the section,
        // its defaults without the file or the section; another section is dropped
        [TestCase(true)]
        [TestCase(false)]
        public void TheUserDataHasTheDebugLogOfItsFileElseTheDefaults(bool withSection)
        {
            Game game = LoadProject();
            var changed = new DebugLog();
            changed.LogOutput.Main = AGS.Types.Enums.LogLevel.Debug;
            changed.LogFilter.Script = AGS.Types.Enums.LogLevel.Warn;
            var written = new List<ProjectFileSection> { new ProjectFileSection("SomePlugin", w => w.WriteElementString("Value", "2")) };
            if (withSection)
            {
                written.Insert(0, new ProjectFileSection("DebugLog", changed.ToXml));
            }
            ProjectFile.SaveUserData(game, written, new RecordingMessages());
            // What the section is when DebugLogComponent writes the expected log
            Func<DebugLog, string> sectionOf = log =>
            {
                string reference = Path.Combine(_projectDir, "Reference");
                Directory.CreateDirectory(reference);
                string current = Directory.GetCurrentDirectory();
                Directory.SetCurrentDirectory(reference);
                ProjectFile.SaveUserData(new Game(), new[] { new ProjectFileSection("DebugLog", log.ToXml) }, new RecordingMessages());
                Directory.SetCurrentDirectory(current);
                return ProjectSamples.LoadDocument(Path.Combine(reference, ProjectFormat.USER_DATA_FILE_NAME))
                    .SelectSingleNode("//Component[@Name='DebugLog']").OuterXml;
            };
            string expected = sectionOf(withSection ? changed : new DebugLog());

            var sections = new ProjectSections();
            Game loaded = Load(GameFilePath(game), new LoadHost { Sections = sections });
            var host = new RecordingSaveHost();
            host.UserSections.AddRange(sections.UserDataSections);
            Assert.That(ProjectFile.Save(loaded, host), Is.True);

            XmlDocument saved = ProjectSamples.LoadDocument(Path.Combine(loaded.DirectoryPath, ProjectFormat.USER_DATA_FILE_NAME));
            Assert.That(saved.SelectSingleNode("//Component[@Name='DebugLog']").OuterXml, Is.EqualTo(expected));
            Assert.That(saved.SelectSingleNode("//Component[@Name='SomePlugin']"), Is.Null);
            Assert.That(expected.Contains(">Debug<"), Is.EqualTo(withSection), "the section's own values");
        }

        [Test]
        public void WithoutAFileTheSectionsAreTheComponentsEmptyOnes()
        {
            var sections = new ProjectSections();
            sections.ReadGameFile(null);
            sections.ReadUserData(null);
            var host = new RecordingSaveHost();
            host.GameSections.AddRange(sections.GameFileSections);
            Game game = LoadProject();

            Assert.That(ProjectFile.Save(game, host), Is.True);

            XmlElement root = ProjectSamples.LoadDocument(GameFilePath(game)).DocumentElement;
            Assert.That(ComponentNames(root), Is.EqualTo(ProjectSections.GameFileNames));
            Assert.That(root.SelectNodes("Component").Cast<XmlElement>().Where(e => !e.IsEmpty).Select(e => e.GetAttribute("Name") + ": " + e.InnerXml),
                Is.EqualTo(new[] { "MusicAndSpeech: <PamFiles />" }));
            Assert.That(sections.UserDataSections.Select(s => s.Name), Is.EqualTo(new[] { "DebugLog" }));
        }

        // A project may name a platform that the editor cannot build (one made on another system, or before
        // the editor's files were installed); no target is registered in a test, so none can be built. A load
        // keeps them, and so does the save (OPEN.md 6.6: a load dropped them).
        [Test]
        public void TheBuildTargetsAreKeptWhenNoneCanBeBuilt()
        {
            Assert.That(new Settings { BuildTargets = "Windows, Linux" }.BuildTargets, Is.EqualTo("Windows, Linux"));
            Assert.That(new Settings { BuildTargets = "DataFile,Windows,Linux" }.BuildTargets, Is.EqualTo("Windows, Linux"),
                "the data file is named only when it is the only target");

            Game game = LoadProject();
            XmlDocument doc = ProjectSamples.LoadDocument(GameFilePath(game));
            doc.SelectSingleNode("AGSEditorDocument/Game/Settings/BuildTargets").InnerText = "Windows, Linux";
            doc.Save(GameFilePath(game));

            Game loaded = Load(GameFilePath(game));
            Assert.That(loaded.Settings.BuildTargets, Is.EqualTo("Windows, Linux"));
            Assert.That(ProjectFile.Save(loaded, new RecordingSaveHost()), Is.True);
            Assert.That(ProjectSamples.LoadDocument(GameFilePath(loaded)).SelectSingleNode("AGSEditorDocument/Game/Settings/BuildTargets").InnerText,
                Is.EqualTo("Windows, Linux"));
        }

        // The editor wrote '/' whenever it made a source path relative, and left a path that it never
        // rewrote as it was: a project may hold a relative path with '\', which names no file off
        // Windows. A load holds such a path with '/' and the next save writes it so; a path that is
        // absolute on either system stays as it is.
        [Test]
        public void RelativeSourcePathsWithBackslashesAreLoadedAndSavedWithSlashes()
        {
            Game game = LoadProject();
            XmlDocument doc = ProjectSamples.LoadDocument(GameFilePath(game));
            XmlNodeList sprites = doc.SelectNodes("//Sprite/Source/FileName");
            XmlNodeList clips = doc.SelectNodes("//AudioClip/SourceFileName");
            XmlNodeList fonts = doc.SelectNodes("//FontFile/SourceFilename");
            sprites[0].InnerText = @"Sprites\DrawingSurfaceTests\circle.png";
            sprites[1].InnerText = @"C:\Art\line.png";
            clips[0].InnerText = @"Sounds\silence-1sec.ogg";
            clips[1].InnerText = @"\\server\share\silence-1sec.ogg";
            fonts[0].InnerText = @"..\Fonts\agsfnt0.wfn";
            fonts[1].InnerText = @"/usr/share/fonts\agsfnt1.wfn";
            doc.Save(GameFilePath(game));

            Game loaded = Load(GameFilePath(game));

            string[] expected = { "Sprites/DrawingSurfaceTests/circle.png", @"C:\Art\line.png", "Sounds/silence-1sec.ogg",
                @"\\server\share\silence-1sec.ogg", "../Fonts/agsfnt0.wfn", @"/usr/share/fonts\agsfnt1.wfn" };
            List<Sprite> loadedSprites = loaded.RootSpriteFolder.GetAllSpritesFromAllSubFolders().ToList();
            List<AudioClip> loadedClips = loaded.RootAudioClipFolder.GetAllAudioClipsFromAllSubFolders().ToList();
            Assert.That(new[] { loadedSprites[0].SourceFile, loadedSprites[1].SourceFile, loadedClips[0].SourceFileName,
                loadedClips[1].SourceFileName, loaded.FontFiles[0].SourceFilename, loaded.FontFiles[1].SourceFilename },
                Is.EqualTo(expected), "in memory");
            Assert.That(loadedClips[0].CacheFileName, Is.EqualTo(Path.Combine("AudioCache", string.Format("au{0:X6}.ogg", loadedClips[0].Index))));

            Assert.That(ProjectFile.Save(loaded, new RecordingSaveHost()), Is.True);

            doc = ProjectSamples.LoadDocument(GameFilePath(loaded));
            sprites = doc.SelectNodes("//Sprite/Source/FileName");
            clips = doc.SelectNodes("//AudioClip/SourceFileName");
            fonts = doc.SelectNodes("//FontFile/SourceFilename");
            Assert.That(new[] { sprites[0].InnerText, sprites[1].InnerText, clips[0].InnerText, clips[1].InnerText,
                fonts[0].InnerText, fonts[1].InnerText }, Is.EqualTo(expected), "in the saved file");
        }

        // Moves the last item of a list in the game file one ID up, which leaves a gap before it
        private static void MakeGap(XmlDocument doc, string itemPath, string idElement)
        {
            XmlNodeList items = doc.SelectNodes("AGSEditorDocument/Game/" + itemPath);
            XmlNode id = items[items.Count - 1].SelectSingleNode(idElement);
            id.InnerText = (Convert.ToInt32(id.InnerText) + 1).ToString();
        }

        // The sample has gaps in its characters, inventory items and GUIs; the others are made here.
        // Every list's fillers are saved and read again by the next load.
        [Test]
        public void AProjectWithGapsInItsListsIsLoadedAgainAfterItsSave()
        {
            string dir = Path.Combine(_projectDir, "Project");
            Directory.CreateDirectory(dir);
            string gameFile = Path.Combine(dir, ProjectFormat.GAME_FILE_NAME);
            XmlDocument doc = ProjectSamples.LoadDocument(ProjectSamples.FindFile(ProjectSamples.GameFile));
            MakeGap(doc, "AudioClips//AudioClip", "ID");
            MakeGap(doc, "AudioClipTypes/AudioClipType", "TypeID");
            MakeGap(doc, "Cursors/MouseCursor", "ID");
            MakeGap(doc, "Fonts/Font", "ID");
            MakeGap(doc, "GUIs//GUIMain[NormalGUI]/Controls/*", "ID");
            doc.Save(gameFile);
            Game game = Load(gameFile);
            Assert.That(game.GUIs.OfType<NormalGUI>().Count(g => !g.Visible), Is.GreaterThan(0), "the sample has GUI fillers");

            Assert.That(ProjectFile.Save(game, new RecordingSaveHost()), Is.True);
            Game loaded = Load(gameFile);

            System.Drawing.Size size = NormalGUI.DefaultSize(game.Settings.CustomResolution);
            Assert.That(size.Width, Is.GreaterThan(0));
            Assert.That(size.Height, Is.GreaterThan(0));
            foreach (NormalGUI filler in loaded.GUIs.OfType<NormalGUI>().Where(g => g.ScriptName.StartsWith("filler")))
            {
                Assert.That(filler.Width, Is.EqualTo(size.Width));
                Assert.That(filler.Height, Is.EqualTo(size.Height));
            }
            var reloaded = new Game();
            ProjectFile.ReadGameFile(gameFile, reloaded);
            Assert.That(ObjectIDRepair.FillGapsAndRenumberDuplicates(reloaded), Is.Null, "every filler was saved");
        }

        [Test]
        public void TheDefaultSizeOfAGUIIsTheGamesAtMost640x480()
        {
            Assert.That(NormalGUI.DefaultSize(new System.Drawing.Size(320, 200)), Is.EqualTo(new System.Drawing.Size(320, 200)));
            Assert.That(NormalGUI.DefaultSize(new System.Drawing.Size(1920, 1080)), Is.EqualTo(new System.Drawing.Size(640, 480)));
            Assert.That(NormalGUI.DefaultSize(new System.Drawing.Size(1920, 240)), Is.EqualTo(new System.Drawing.Size(640, 240)));
        }

        [Test]
        public void TheCustomPropertiesAreSyncedAfterBeforeSave()
        {
            Game game = LoadProject();
            Character character = game.Characters[0];
            var host = new RecordingSaveHost();
            host.AtBeforeSave = g => SetProperties(g.Characters[0].Properties, "NotInTheSchema");

            Assert.That(ProjectFile.Save(game, host), Is.True);

            Assert.That(character.Properties.PropertyValues.ContainsKey("NotInTheSchema"), Is.False);
            Assert.That(File.ReadAllText(ProjectFormat.GAME_FILE_NAME), Does.Not.Contain("NotInTheSchema"));
        }

        [Test]
        public void ModifiedScriptsAreWrittenAndOthersLeftAsTheyAre()
        {
            Game game = LoadProject();
            Script[] scripts = game.RootScriptFolder.AllScriptsFlat.ToArray();
            Script modified = scripts[0];
            Script unmodified = scripts[1];
            File.WriteAllText(unmodified.FileName, "// on disk");
            DateTime stamp = new DateTime(2020, 1, 2, 3, 4, 5);
            File.SetLastWriteTime(unmodified.FileName, stamp);
            modified.Text = "// changed";
            Assert.That(modified.Modified, Is.True);
            Assert.That(unmodified.Modified, Is.False);
            var host = new RecordingSaveHost();

            Assert.That(ProjectFile.Save(game, host), Is.True);

            Assert.That(File.ReadAllText(modified.FileName), Is.EqualTo("// changed"));
            Assert.That(modified.Modified, Is.False);
            Assert.That(File.ReadAllText(unmodified.FileName), Is.EqualTo("// on disk"));
            Assert.That(File.GetLastWriteTime(unmodified.FileName), Is.EqualTo(stamp));
            Assert.That(scripts.Skip(2).Any(s => File.Exists(s.FileName)), Is.False, "no other script is written");
            Assert.That(host.Calls, Is.EqualTo(SavedCalls));
        }

        // The script is reported and left, but Game.ToXml writes every modified script (Script.ToXml
        // calls SaveToDisk): the write of the game file throws, out of the host's WriteFiles, after the
        // user data file was written and before the game file (the editor's WriteFiles reports the
        // exception and the save fails)
        [Test]
        public void AModifiedReadOnlyScriptIsReportedThenFailsTheGameFile()
        {
            Game game = LoadProject();
            byte[] gameFile = File.ReadAllBytes(ProjectFormat.GAME_FILE_NAME);
            Script script = game.RootScriptFolder.AllScriptsFlat.First();
            WriteReadOnly(script.FileName);
            script.Text = "// changed";
            var host = new RecordingSaveHost();

            Assert.Throws<UnauthorizedAccessException>(() => ProjectFile.Save(game, host));

            Assert.That(host.Calls, Is.EqualTo(new[] { "BeforeSave", ReadOnlyMessage(script.FileName) }.Concat(SavedCalls.Skip(1).Take(4))));
            Assert.That(script.Modified, Is.True);
            Assert.That(File.ReadAllText(script.FileName), Is.Empty);
            Assert.That(File.Exists(ProjectFormat.USER_DATA_FILE_NAME), Is.True);
            Assert.That(File.ReadAllBytes(ProjectFormat.GAME_FILE_NAME), Is.EqualTo(gameFile));
        }

        [TestCase(ProjectFormat.GAME_FILE_NAME)]
        [TestCase(ProjectFormat.USER_DATA_FILE_NAME)]
        public void AReadOnlyProjectFileEndsTheSaveBeforeTheWriting(string fileName)
        {
            Game game = LoadProject();
            byte[] gameFile = File.ReadAllBytes(ProjectFormat.GAME_FILE_NAME);
            if (!File.Exists(fileName))
            {
                File.WriteAllText(fileName, "");
            }
            File.SetAttributes(fileName, FileAttributes.ReadOnly);
            game.FilesAddedOrRemoved = true;
            var host = new RecordingSaveHost();

            bool saved = ProjectFile.Save(game, host);

            Assert.That(saved, Is.False);
            Assert.That(host.Calls, Is.EqualTo(new[] { "BeforeSave", "SpriteFileModified", ReadOnlyMessage(fileName) }));
            Assert.That(File.ReadAllBytes(ProjectFormat.GAME_FILE_NAME), Is.EqualTo(gameFile));
            Assert.That(File.Exists(ProjectFormat.GAME_FILE_NAME + "." + ProjectFormat.BACKUP_EXTENSION), Is.False);
            Assert.That(game.FilesAddedOrRemoved, Is.True);
        }

        [TestCase(false)]
        [TestCase(true)]
        public void TheSpriteFilesAreCheckedOnlyWhenModified(bool modified)
        {
            Game game = LoadProject();
            WriteReadOnly(ProjectFormat.SPRITE_FILE_NAME);
            WriteReadOnly(ProjectFormat.SPRITE_INDEX_FILE_NAME);
            var host = new RecordingSaveHost();
            host.SpritesModified = modified;

            bool saved = ProjectFile.Save(game, host);

            if (modified)
            {
                Assert.That(saved, Is.False);
                Assert.That(host.Calls, Is.EqualTo(new[] { "BeforeSave", "SpriteFileModified",
                    ReadOnlyMessage(ProjectFormat.SPRITE_FILE_NAME), ReadOnlyMessage(ProjectFormat.SPRITE_INDEX_FILE_NAME) }));
            }
            else
            {
                Assert.That(saved, Is.True);
                Assert.That(host.Calls, Is.EqualTo(SavedCalls));
            }
        }

        [Test]
        public void ABeforeSaveThatFailsLetsTheFilesBeWrittenAndFailsTheSave()
        {
            Game game = LoadProject();
            game.FilesAddedOrRemoved = true;
            var host = new RecordingSaveHost();
            host.BeforeSaveResult = false;

            bool saved = ProjectFile.Save(game, host);

            Assert.That(saved, Is.False);
            Assert.That(host.Calls, Is.EqualTo(SavedCalls));
            Assert.That(File.Exists(ProjectFormat.GAME_FILE_NAME + "." + ProjectFormat.BACKUP_EXTENSION), Is.True);
            Assert.That(File.Exists(ProjectFormat.USER_DATA_FILE_NAME), Is.True);
            Assert.That(game.FilesAddedOrRemoved, Is.False);
        }

        // --- the stack of commands that the save marks saved ---

        // A command that changes nothing and names the game file
        private class GameCommand : IProjectCommand
        {
            public string Description
            {
                get { return "a change of the game"; }
            }

            public IReadOnlyList<ProjectDocument> Documents
            {
                get { return new[] { ProjectDocument.Game }; }
            }

            public void Do()
            {
            }

            public void Undo()
            {
            }
        }

        private static CommandStack UnsavedChanges()
        {
            var changes = new CommandStack();
            changes.Execute(new GameCommand());
            Assert.That(changes.IsUnsaved(ProjectDocument.Game), Is.True);
            return changes;
        }

        [Test]
        public void ASaveThatSucceedsMarksTheChangesSaved()
        {
            Game game = LoadProject();
            CommandStack changes = UnsavedChanges();
            var host = new RecordingSaveHost();

            Assert.That(ProjectFile.Save(game, host, changes), Is.True);

            Assert.That(host.Calls, Is.EqualTo(SavedCalls));
            Assert.That(changes.UnsavedDocuments, Is.Empty);
            Assert.That(changes.Done.Count, Is.EqualTo(1), "the change log stays");
        }

        [Test]
        public void ASaveWhoseBeforeSaveFailsLeavesTheChangesUnsaved()
        {
            Game game = LoadProject();
            CommandStack changes = UnsavedChanges();
            var host = new RecordingSaveHost();
            host.BeforeSaveResult = false;

            Assert.That(ProjectFile.Save(game, host, changes), Is.False);

            Assert.That(host.Calls, Is.EqualTo(SavedCalls), "the files were written");
            Assert.That(changes.IsUnsaved(ProjectDocument.Game), Is.True);
        }

        [Test]
        public void ASaveRefusedByTheWriteCheckLeavesTheChangesUnsaved()
        {
            Game game = LoadProject();
            File.SetAttributes(ProjectFormat.GAME_FILE_NAME, FileAttributes.ReadOnly);
            CommandStack changes = UnsavedChanges();
            var host = new RecordingSaveHost();

            Assert.That(ProjectFile.Save(game, host, changes), Is.False);

            Assert.That(host.Calls, Is.EqualTo(new[] { "BeforeSave", "SpriteFileModified", ReadOnlyMessage(ProjectFormat.GAME_FILE_NAME) }));
            Assert.That(changes.IsUnsaved(ProjectDocument.Game), Is.True);
        }

        [Test]
        public void ASaveWhoseGameFileCannotBeWrittenLeavesTheChangesUnsaved()
        {
            ProjectSamples.NeedsAnOpenFileToBeHeld();
            Game game = LoadProject();
            string backupFile = Path.Combine(game.DirectoryPath, ProjectFormat.GAME_FILE_NAME + "." + ProjectFormat.BACKUP_EXTENSION);
            File.WriteAllText(backupFile, "older");
            CommandStack changes = UnsavedChanges();
            var host = new RecordingSaveHost();

            bool saved;
            using (new FileStream(backupFile, FileMode.Open, FileAccess.Read, FileShare.None))
            {
                saved = ProjectFile.Save(game, host, changes);
            }

            Assert.That(saved, Is.False);
            Assert.That(host.Calls.Last(), Is.EqualTo("WriteFiles returned False"));
            Assert.That(changes.IsUnsaved(ProjectDocument.Game), Is.True);
        }

        [Test]
        public void ASaveWithoutAStackSavesAndMarksNothing()
        {
            Game game = LoadProject();
            CommandStack changes = UnsavedChanges();
            var host = new RecordingSaveHost();

            Assert.That(ProjectFile.Save(game, host), Is.True);
            Assert.That(ProjectFile.Save(game, host, null), Is.True);

            Assert.That(host.Calls, Is.EqualTo(SavedCalls.Concat(SavedCalls)));
            Assert.That(changes.IsUnsaved(ProjectDocument.Game), Is.True, "a stack not given to the save");
        }

        [Test]
        public void AnUnwritableUserDataFileIsReported()
        {
            var game = new Game();
            WriteReadOnly(ProjectFormat.USER_DATA_FILE_NAME);
            var messages = new RecordingMessages();

            ProjectFile.SaveUserData(game, new ProjectFileSection[0], messages);

            Assert.That(messages.Calls.Count, Is.EqualTo(1));
            string nl = Environment.NewLine;
            Assert.That(messages.Calls[0], Does.StartWith("ShowMessage Warning: " +
                "Unable to write the user data file. Ensure that you have write access to the game folder, and that the file is not already open." +
                nl + "Error: "));
            Assert.That(messages.Calls[0], Does.Contain(nl + nl + "Error details:" + nl + "System.UnauthorizedAccessException: "));
            Assert.That(File.ReadAllText(ProjectFormat.USER_DATA_FILE_NAME), Is.Empty);
        }

        [Test]
        public void ABackupThatCannotBeMadeKeepsTheGameFileAndTheSpriteFile()
        {
            ProjectSamples.NeedsAnOpenFileToBeHeld();
            Game game = LoadProject();
            byte[] gameFile = File.ReadAllBytes(ProjectFormat.GAME_FILE_NAME);
            string backupFile = Path.Combine(game.DirectoryPath, ProjectFormat.GAME_FILE_NAME + "." + ProjectFormat.BACKUP_EXTENSION);
            File.WriteAllText(backupFile, "older");
            game.FilesAddedOrRemoved = true;
            var host = new RecordingSaveHost();

            bool saved;
            using (new FileStream(backupFile, FileMode.Open, FileAccess.Read, FileShare.None))
            {
                saved = ProjectFile.Save(game, host);
            }

            Assert.That(saved, Is.False);
            Assert.That(host.Calls.Count, Is.EqualTo(7));
            Assert.That(host.Calls.Take(5), Is.EqualTo(SavedCalls.Take(5)));
            Assert.That(host.Calls[5], Does.StartWith("ShowMessage Warning: Unable to create the backup file '" + backupFile + "'." +
                Environment.NewLine + "Error: Unable to delete the file '" + backupFile + "'."));
            Assert.That(host.Calls[6], Is.EqualTo("WriteFiles returned False"), "no sprite file");
            Assert.That(File.ReadAllBytes(ProjectFormat.GAME_FILE_NAME), Is.EqualTo(gameFile));
            Assert.That(File.ReadAllText(backupFile), Is.EqualTo("older"));
            Assert.That(game.FilesAddedOrRemoved, Is.True);
        }

        [Test]
        public void AGameFileThatCannotBeMadeIsReported()
        {
            var game = new Game();
            game.DirectoryPath = _projectDir;
            string gameFile = Path.Combine(_projectDir, ProjectFormat.GAME_FILE_NAME);
            Directory.CreateDirectory(gameFile);
            var messages = new RecordingMessages();

            bool saved = ProjectFile.SaveGameFile(game, new ProjectFileSection[0], messages);

            Assert.That(saved, Is.False);
            Assert.That(messages.Calls.Count, Is.EqualTo(1));
            Assert.That(messages.Calls[0], Does.StartWith("ShowMessage Warning: Unable to create the game file '" + gameFile + "'." +
                Environment.NewLine + "Error: "));
            Assert.That(Directory.Exists(gameFile), Is.True);
        }

        // --- whether the files hold what a save would write ---

        private static ProjectFileSection[] OneSection(string value)
        {
            return new[] { new ProjectFileSection("First", w => w.WriteElementString("Value", value)) };
        }

        // Every file of the project folder and the temporary folder, with its bytes
        private string FilesOnDisk()
        {
            var text = new StringBuilder();
            foreach (string file in Directory.GetFiles(_projectDir, "*", SearchOption.AllDirectories).OrderBy(f => f))
            {
                text.AppendLine(file + " " + Convert.ToBase64String(File.ReadAllBytes(file)) + " " + File.GetLastWriteTimeUtc(file).Ticks);
            }
            return text.ToString();
        }

        [Test]
        public void TheGameFileIsCurrentAfterASaveAndAfterALoadOfIt()
        {
            Game game = LoadProject();
            string gameFile = Path.Combine(game.DirectoryPath, ProjectFormat.GAME_FILE_NAME);
            Assert.That(ProjectFile.GameFileIsCurrent(game, OneSection("1")), Is.False, "the sample was written by another editor");
            var host = new RecordingSaveHost();
            host.GameSections.AddRange(OneSection("1"));
            Assert.That(ProjectFile.Save(game, host), Is.True);

            Assert.That(ProjectFile.GameFileIsCurrent(game, OneSection("1")), Is.True);

            Game loaded = Load(gameFile);
            // A load without the editor's build targets (registered by the editor) reads the saved
            // DataFile as empty; the setter gives DataFile back for an empty value, as the file holds
            loaded.Settings.BuildTargets = string.Empty;
            Assert.That(ProjectFile.GameFileIsCurrent(loaded, OneSection("1")), Is.True);
        }

        [Test]
        public void TheGameFileIsNotCurrentAfterAChange()
        {
            Game game = LoadProject();
            Assert.That(ProjectFile.Save(game, new RecordingSaveHost()), Is.True);
            Assert.That(ProjectFile.GameFileIsCurrent(game, new ProjectFileSection[0]), Is.True);

            Assert.That(ProjectFile.GameFileIsCurrent(game, OneSection("1")), Is.False, "another section");

            string name = game.Settings.GameName;
            game.Settings.GameName = name + "!";
            Assert.That(ProjectFile.GameFileIsCurrent(game, new ProjectFileSection[0]), Is.False, "a setting");
            game.Settings.GameName = name;
            Assert.That(ProjectFile.GameFileIsCurrent(game, new ProjectFileSection[0]), Is.True);

            game.Settings.GameTextEncoding = "windows-1252";
            Assert.That(ProjectFile.GameFileIsCurrent(game, new ProjectFileSection[0]), Is.False, "the text encoding");
        }

        [Test]
        public void TheGameFileIsNotCurrentWhenOneByteDiffersOrItIsMissing()
        {
            Game game = LoadProject();
            Assert.That(ProjectFile.Save(game, new RecordingSaveHost()), Is.True);
            byte[] bytes = File.ReadAllBytes(ProjectFormat.GAME_FILE_NAME);
            int middle = bytes.Length / 2;

            bytes[middle] ^= 0x01;
            File.WriteAllBytes(ProjectFormat.GAME_FILE_NAME, bytes);
            Assert.That(ProjectFile.GameFileIsCurrent(game, new ProjectFileSection[0]), Is.False, "one byte");

            bytes[middle] ^= 0x01;
            File.WriteAllBytes(ProjectFormat.GAME_FILE_NAME, bytes.Concat(new byte[] { (byte)'\n' }).ToArray());
            Assert.That(ProjectFile.GameFileIsCurrent(game, new ProjectFileSection[0]), Is.False, "one byte more");

            File.Delete(ProjectFormat.GAME_FILE_NAME);
            Assert.That(ProjectFile.GameFileIsCurrent(game, new ProjectFileSection[0]), Is.False, "no file");
        }

        [Test]
        public void TheGameFilesTestWritesAndAssignsNothing()
        {
            Game game = LoadProject();
            Assert.That(ProjectFile.Save(game, new RecordingSaveHost()), Is.True);
            game.Settings.GameName = game.Settings.GameName + "!";
            game.SavedXmlVersion = new System.Version(1, 2, 3, 4);
            game.SavedXmlVersionIndex = 12345;
            game.SavedXmlEncodingCodePage = 1252;
            string before = FilesOnDisk();

            Assert.That(ProjectFile.GameFileIsCurrent(game, OneSection("1")), Is.False);
            Assert.That(ProjectFile.GameFileIsCurrent(game, new ProjectFileSection[0]), Is.False);

            Assert.That(FilesOnDisk(), Is.EqualTo(before));
            Assert.That(game.SavedXmlVersion, Is.EqualTo(new System.Version(1, 2, 3, 4)));
            Assert.That(game.SavedXmlVersionIndex, Is.EqualTo(12345));
            Assert.That(game.SavedXmlEncodingCodePage, Is.EqualTo(1252));
        }

        [Test]
        public void AGameFileInAnotherEncodingIsCurrentAfterItsSave()
        {
            Game game = LoadProject();
            game.Settings.GameTextEncoding = "windows-1252";
            game.Settings.GameName = "Café";

            Assert.That(ProjectFile.Save(game, new RecordingSaveHost()), Is.True);

            Assert.That(ProjectFile.GameFileIsCurrent(game, new ProjectFileSection[0]), Is.True);
        }

        // A dialog of the sample, with the Dialogs folder made
        private Dialog SampleDialog()
        {
            Game game = LoadProject();
            Directory.CreateDirectory(Dialog.DIALOG_FILES_DIRECTORY);
            return game.Dialogs[0];
        }

        [Test]
        public void ADialogFileIsCurrentAfterItsSaveAndNotAfterAChange()
        {
            Dialog dialog = SampleDialog();
            Assert.That(ProjectDialogs.DialogFileIsCurrent(dialog), Is.False, "no file");

            ProjectDialogs.SaveDialogToXml(dialog);
            Assert.That(ProjectDialogs.DialogFileIsCurrent(dialog), Is.True);

            dialog.ShowTextParser = !dialog.ShowTextParser;
            Assert.That(ProjectDialogs.DialogFileIsCurrent(dialog), Is.False, "a property");
            dialog.ShowTextParser = !dialog.ShowTextParser;
            Assert.That(ProjectDialogs.DialogFileIsCurrent(dialog), Is.True);

            byte[] bytes = File.ReadAllBytes(dialog.DataFileName);
            bytes[bytes.Length / 2] ^= 0x01;
            File.WriteAllBytes(dialog.DataFileName, bytes);
            Assert.That(ProjectDialogs.DialogFileIsCurrent(dialog), Is.False, "one byte");

            string before = FilesOnDisk();
            ProjectDialogs.DialogFileIsCurrent(dialog);
            Assert.That(FilesOnDisk(), Is.EqualTo(before), "the test writes nothing");
        }

        [Test]
        public void ADialogFileHasTheBytesOfTheWriterItHadBefore()
        {
            Dialog dialog = SampleDialog();
            string earlier = Path.Combine(_projectDir, "earlier.xml");
            // SaveDialogToXml as it was before it shared its writer with DialogFileIsCurrent
            using (var writer = new XmlTextWriter(earlier, AGS.Types.Utilities.UTF8))
            {
                writer.Formatting = Formatting.Indented;
                dialog.ToXmlDocument().Save(writer);
            }

            ProjectDialogs.SaveDialogToXml(dialog);

            Assert.That(File.ReadAllBytes(dialog.DataFileName), Is.EqualTo(File.ReadAllBytes(earlier)));
        }

        // --- the dialogs' files through a load and a save (OPEN.md "6.10 inventory", (a) to (c)) ---

        // The script a test gives a dialog: a speech line, so that the text passes have a line to see
        private static string ScriptOf(string dialogName)
        {
            return "// " + dialogName + "\n@S\nego: Hello from " + dialogName + ".\nreturn\n@1\nreturn\n";
        }

        // Gives each dialog of the loaded sample an option and its two files, as a project of the
        // editor holds them; the sample's Game.agf has the dialogs' references only
        private static void WriteDialogFiles(Game game)
        {
            Directory.CreateDirectory(Dialog.DIALOG_FILES_DIRECTORY);
            foreach (Dialog dialog in game.Dialogs)
            {
                var option = new DialogOption();
                option.ID = 1;
                option.Text = "Option of " + dialog.ScriptName;
                option.Say = true;
                option.Show = true;
                dialog.Options.Add(option);
                ProjectDialogs.SaveDialogToXml(dialog);
                File.WriteAllText(dialog.ScriptFileName, ScriptOf(dialog.ScriptName));
            }
        }

        // The sample with its dialogs' files, loaded by ProjectFile.Load
        private Game LoadProjectWithDialogFiles()
        {
            Game game = LoadProject();
            WriteDialogFiles(game);
            return Load(GameFilePath(game));
        }

        // The text of a new dialog's script, which a dialog without a script file keeps
        private static string PlaceholderScript()
        {
            return new Dialog().Script.Text;
        }

        // Defect (a): the load left every dialog's script the placeholder until the dialog's pane opened
        [Test]
        public void ALoadReadsEveryDialogsScriptFromItsFile()
        {
            Game game = LoadProjectWithDialogFiles();

            Assert.That(game.Dialogs.Count, Is.EqualTo(2));
            foreach (Dialog dialog in game.Dialogs)
            {
                Assert.That(dialog.Script.Text, Is.EqualTo(ScriptOf(dialog.ScriptName)), dialog.ScriptName);
                Assert.That(dialog.Script.Text, Is.EqualTo(File.ReadAllText(dialog.ScriptFileName)));
                Assert.That(dialog.Script.Modified, Is.False, dialog.ScriptName);
                Assert.That(dialog.Options[0].Text, Is.EqualTo("Option of " + dialog.ScriptName), "the data file is read too");
            }
        }

        [Test]
        public void ADialogWithoutAScriptFileKeepsTheUnmodifiedPlaceholder()
        {
            Game game = LoadProjectWithDialogFiles();
            File.Delete(game.Dialogs[1].ScriptFileName);

            Game loaded = Load(GameFilePath(game));

            Assert.That(loaded.Dialogs[1].Script.Text, Is.EqualTo(PlaceholderScript()));
            Assert.That(loaded.Dialogs[1].Script.Modified, Is.False);
            Assert.That(File.Exists(loaded.Dialogs[1].ScriptFileName), Is.False, "the load writes no file");
            Assert.That(loaded.Dialogs[0].Script.Text, Is.EqualTo(ScriptOf(loaded.Dialogs[0].ScriptName)));
        }

        // A project of a format before 4.0.0.33 keeps its dialogs in Game.agf; the upgrade writes their
        // files from memory, and the load then reads the files: the scripts were placeholders after it
        [Test]
        public void TheUpgradeOfDialogsInTheGameFileLeavesTheirScripts()
        {
            string dir = Path.Combine(_projectDir, "Project");
            Directory.CreateDirectory(dir);
            string gameFile = Path.Combine(dir, ProjectFormat.GAME_FILE_NAME);
            XmlDocument doc = ProjectSamples.LoadDocument(ProjectSamples.FindFile(ProjectSamples.GameFile));
            const string olderFormat = "4.0.0.32";
            Assert.That(new System.Version(olderFormat), Is.LessThan(new System.Version(ProjectFormat.AGS_4_0_0_XML_VERSION_OPEN_DIALOGS)));
            doc.DocumentElement.SetAttribute("Version", olderFormat);
            var dialogs = (XmlElement)doc.SelectSingleNode("AGSEditorDocument/Game/Dialogs");
            dialogs.SetAttribute("Version", olderFormat);
            foreach (XmlElement node in dialogs.SelectNodes(".//Dialog"))
            {
                XmlElement script = doc.CreateElement("Script");
                script.AppendChild(doc.CreateCDataSection(ScriptOf(node.SelectSingleNode("ScriptName").InnerText)));
                node.AppendChild(script);
                node.AppendChild(doc.CreateElement("DialogOptions"));
            }
            doc.Save(gameFile);
            var host = new LoadHost();
            host.AtUpgradeGame = (g, errors) => ProjectDialogs.ConvertDialogsToIndividualFiles(g, null, errors);

            Game game = Load(gameFile, host);

            Assert.That(game.Dialogs.Count, Is.EqualTo(2));
            foreach (Dialog dialog in game.Dialogs)
            {
                Assert.That(File.ReadAllText(dialog.ScriptFileName), Is.EqualTo(ScriptOf(dialog.ScriptName)), "the upgrade wrote the script");
                Assert.That(dialog.Script.Text, Is.EqualTo(ScriptOf(dialog.ScriptName)), dialog.ScriptName);
                Assert.That(dialog.Script.Modified, Is.False);
            }
        }

        [Test]
        public void ADialogScriptGivenTheTextItHasIsNotModified()
        {
            var script = new DialogScript("Dialogs/dTest.dasc", "@S\nreturn\n");

            script.Text = "@S\nreturn\n";
            Assert.That(script.Modified, Is.False);

            script.Text = "@S\nstop\n";
            Assert.That(script.Modified, Is.True);
        }

        // A text pass that changes nothing (the translation update, the voice acting script) assigns
        // every dialog's script its own text: no file may change, and the placeholder must not be
        // written over a script
        [Test]
        public void APassThatGivesEveryDialogScriptItsOwnTextChangesNoDialogFile()
        {
            Game game = LoadProjectWithDialogFiles();
            var stamp = new DateTime(2020, 1, 2, 3, 4, 5);
            var before = new Dictionary<string, byte[]>();
            foreach (string file in Directory.GetFiles(Dialog.DIALOG_FILES_DIRECTORY))
            {
                File.SetLastWriteTime(file, stamp);
                before[file] = File.ReadAllBytes(file);
            }
            Assert.That(before.Count, Is.EqualTo(4));

            foreach (Dialog dialog in game.Dialogs)
            {
                dialog.Script.Text = string.Copy(dialog.Script.Text);
            }
            Assert.That(ProjectFile.Save(game, new RecordingSaveHost()), Is.True);

            foreach (KeyValuePair<string, byte[]> file in before)
            {
                Assert.That(File.ReadAllBytes(file.Key), Is.EqualTo(file.Value), file.Key);
                Assert.That(File.GetLastWriteTime(file.Key), Is.EqualTo(stamp), file.Key);
            }
        }

        // Defect (b): only a dialog's pane wrote the dialog's files
        [Test]
        public void ASaveWritesTheChangedDialogsAndTheNextLoadReadsThem()
        {
            Game game = LoadProjectWithDialogFiles();
            Dialog changed = game.Dialogs[1];
            Dialog unchanged = game.Dialogs[0];
            var stamp = new DateTime(2020, 1, 2, 3, 4, 5);
            File.SetLastWriteTime(unchanged.DataFileName, stamp);
            File.SetLastWriteTime(unchanged.ScriptFileName, stamp);
            changed.Options[0].Text = "&1 Option, numbered";
            changed.Script.Text = changed.Script.Text.Replace("ego: Hello", "ego: &2 Hello");
            var host = new RecordingSaveHost();

            Assert.That(ProjectFile.Save(game, host), Is.True);

            Assert.That(host.Calls, Is.EqualTo(SavedCalls));
            Assert.That(changed.Script.Modified, Is.False);
            Assert.That(ProjectDialogs.DialogFileIsCurrent(changed), Is.True);
            Assert.That(File.GetLastWriteTime(unchanged.DataFileName), Is.EqualTo(stamp), "a current file is not written");
            Assert.That(File.GetLastWriteTime(unchanged.ScriptFileName), Is.EqualTo(stamp));
            Game loaded = Load(GameFilePath(game));
            Assert.That(loaded.Dialogs[1].Options[0].Text, Is.EqualTo("&1 Option, numbered"));
            Assert.That(loaded.Dialogs[1].Script.Text, Does.Contain("ego: &2 Hello from " + changed.ScriptName));
            Assert.That(loaded.Dialogs[0].Script.Text, Is.EqualTo(ScriptOf(unchanged.ScriptName)));
        }

        // The sample's dialogs have no files: a save gives them their data files, and their scripts stay
        // as they are (the placeholder, unmodified, is not written)
        [Test]
        public void ASaveWritesTheDataFileOfADialogThatHasNone()
        {
            Game game = LoadProject();
            Assert.That(Directory.Exists(Dialog.DIALOG_FILES_DIRECTORY), Is.False);

            Assert.That(ProjectFile.Save(game, new RecordingSaveHost()), Is.True);

            foreach (Dialog dialog in game.Dialogs)
            {
                Assert.That(ProjectDialogs.DialogFileIsCurrent(dialog), Is.True, dialog.ScriptName);
                Assert.That(File.Exists(dialog.ScriptFileName), Is.False, dialog.ScriptName);
            }
        }

        // A gap in the dialogs' IDs gets a filler in Game.Dialogs from ObjectIDRepair, without a reference
        // in the dialog folders: no save writes it (OPEN.md "6.3 cut 4")
        [Test]
        public void AFillerDialogWithoutAReferenceGetsNoFiles()
        {
            Game game = LoadProjectWithDialogFiles();
            XmlDocument doc = ProjectSamples.LoadDocument(GameFilePath(game));
            MakeGap(doc, "Dialogs//Dialog", "ID");
            doc.Save(GameFilePath(game));
            Game loaded = Load(GameFilePath(game));
            Dialog filler = loaded.Dialogs.Single(d => !loaded.DialogFlatList.Any(r => r.Dialog == d));
            filler.Script.Text = "// changed";

            Assert.That(ProjectFile.Save(loaded, new RecordingSaveHost()), Is.True);

            Assert.That(File.Exists(filler.DataFileName), Is.False);
            Assert.That(File.Exists(filler.ScriptFileName), Is.False);
        }

        [Test]
        public void AReadOnlyDialogFileIsReportedAndLeftAsAReadOnlyScriptIs()
        {
            Game game = LoadProjectWithDialogFiles();
            Dialog dialog = game.Dialogs[0];
            byte[] data = File.ReadAllBytes(dialog.DataFileName);
            byte[] script = File.ReadAllBytes(dialog.ScriptFileName);
            File.SetAttributes(dialog.DataFileName, FileAttributes.ReadOnly);
            File.SetAttributes(dialog.ScriptFileName, FileAttributes.ReadOnly);
            dialog.Options[0].Text = "changed";
            dialog.Script.Text = "// changed";
            var host = new RecordingSaveHost();

            bool saved = ProjectFile.Save(game, host);

            Assert.That(saved, Is.True, "Game.agf does not hold the dialogs' files");
            Assert.That(host.Calls, Is.EqualTo(new[] { "BeforeSave", ReadOnlyMessage(dialog.ScriptFileName),
                ReadOnlyMessage(dialog.DataFileName) }.Concat(SavedCalls.Skip(1))));
            Assert.That(dialog.Script.Modified, Is.True, "still to be written");
            Assert.That(File.ReadAllBytes(dialog.DataFileName), Is.EqualTo(data));
            Assert.That(File.ReadAllBytes(dialog.ScriptFileName), Is.EqualTo(script));
        }

        // The dialogs' part of the save question (AGSEditor.FindUnsavedChange): every dialog with a
        // reference counts, not only one with a pane
        [Test]
        public void TheDialogsDifferFromTheirFilesWhenASaveWouldWriteOne()
        {
            Game game = LoadProjectWithDialogFiles();
            Assert.That(ProjectDialogs.FindUnsavedChange(game), Is.Null, "after the load");

            game.Dialogs[1].Options[0].Text = "changed";
            Assert.That(ProjectDialogs.FindUnsavedChange(game), Is.EqualTo("The dialog dDialogWithParser differs from its file."));
            game.Dialogs[1].Options[0].Text = "Option of dDialogWithParser";
            Assert.That(ProjectDialogs.FindUnsavedChange(game), Is.Null);

            game.Dialogs[0].Script.Text = "// changed";
            Assert.That(ProjectDialogs.FindUnsavedChange(game), Is.EqualTo("The script of dialog dDialog1 has changes."));
            Assert.That(ProjectFile.Save(game, new RecordingSaveHost()), Is.True);
            Assert.That(ProjectDialogs.FindUnsavedChange(game), Is.Null, "after the save");

            File.Delete(game.Dialogs[0].DataFileName);
            Assert.That(ProjectDialogs.FindUnsavedChange(game), Is.EqualTo("The dialog dDialog1 differs from its file."), "a missing file");
        }

        [Test]
        public void AFillerDialogWithoutAReferenceIsNotAskedAbout()
        {
            Game game = LoadProjectWithDialogFiles();
            XmlDocument doc = ProjectSamples.LoadDocument(GameFilePath(game));
            MakeGap(doc, "Dialogs//Dialog", "ID");
            doc.Save(GameFilePath(game));
            Game loaded = Load(GameFilePath(game));
            Dialog filler = loaded.Dialogs.Single(d => !loaded.DialogFlatList.Any(r => r.Dialog == d));
            filler.Script.Text = "// changed";

            Assert.That(ProjectDialogs.FindUnsavedChange(loaded), Is.Null);
        }

        // --- a dialog's custom properties (defect (c)) ---

        private static void AddWeightToSchema(Game game)
        {
            var item = new CustomPropertySchemaItem();
            item.Name = "Weight";
            game.PropertySchema.PropertyDefinitions.Add(item);
        }

        [Test]
        public void ADialogsPropertyIsKeptThroughAProjectSaveAndLoad()
        {
            Game game = LoadProject();
            AddWeightToSchema(game);
            Dialog dialog = game.Dialogs[0];
            dialog.Properties.PropertyValues.Add("Weight", new CustomProperty("Weight", "7731"));
            Assert.That(dialog.Properties.AppliesTo, Is.EqualTo(CustomPropertyAppliesTo.Dialogs));

            Assert.That(ProjectFile.Save(game, new RecordingSaveHost()), Is.True);
            Game loaded = Load(GameFilePath(game));

            Assert.That(loaded.Dialogs[0].Properties["Weight"].Value, Is.EqualTo("7731"));
            Assert.That(loaded.Dialogs[0].Properties.AppliesTo, Is.EqualTo(CustomPropertyAppliesTo.Dialogs));
            Assert.That(loaded.Dialogs[1].Properties.PropertyValues, Is.Empty);
            Assert.That(File.ReadAllText(dialog.DataFileName), Does.Contain("7731"), "in the dialog's file");
            Assert.That(File.ReadAllText(GameFilePath(game)), Does.Not.Contain("7731"), "not in Game.agf");
        }

        [Test]
        public void ADialogWritesItsPropertiesAndIsReadWithThem()
        {
            Game game = LoadProject();
            AddWeightToSchema(game);
            Dialog dialog = game.Dialogs[0];
            dialog.Properties.PropertyValues.Add("Weight", new CustomProperty("Weight", "7731"));

            XmlDocument doc = dialog.ToXmlDocument();
            var read = new Dialog(doc.SelectSingleNode("Dialog"));

            Assert.That(doc.SelectSingleNode("Dialog/Properties/CustomProperty[Name='Weight']/Value").InnerText, Is.EqualTo("7731"),
                "the form of the other entities, which the tools read (agfreader.cpp kDialogFields)");
            Assert.That(read.Properties["Weight"].Value, Is.EqualTo("7731"));
            Assert.That(read.Properties.AppliesTo, Is.EqualTo(CustomPropertyAppliesTo.Dialogs));
        }

        // An element written by hand, after the options where a save does not put it, is read; the next
        // write keeps the value
        [Test]
        public void APropertiesElementWrittenByHandIsReadAndKept()
        {
            Game game = LoadProject();
            AddWeightToSchema(game);
            game.Characters[0].Properties.PropertyValues.Add("Weight", new CustomProperty("Weight", "7731"));
            string propertiesXml = ProjectSamples.WriteIndented(game.Characters[0].Properties.ToXml);
            Assert.That(ProjectFile.Save(game, new RecordingSaveHost()), Is.True);
            Directory.CreateDirectory(Dialog.DIALOG_FILES_DIRECTORY);
            ProjectDialogs.SaveDialogToXml(game.Dialogs[0]);
            string fileName = game.Dialogs[0].DataFileName;
            XmlDocument doc = ProjectSamples.LoadDocument(fileName);
            var fragment = new XmlDocument();
            fragment.LoadXml(propertiesXml);
            doc.DocumentElement.AppendChild(doc.ImportNode(fragment.DocumentElement, true));
            doc.Save(fileName);

            Game loaded = Load(GameFilePath(game));

            Assert.That(loaded.Dialogs[0].Properties["Weight"].Value, Is.EqualTo("7731"));
            ProjectDialogs.SaveDialogToXml(loaded.Dialogs[0]);
            Assert.That(File.ReadAllText(fileName), Does.Contain("7731"));
            Assert.That(ProjectDialogs.DialogFileIsCurrent(loaded.Dialogs[0]), Is.True);
            Assert.That(Load(GameFilePath(game)).Dialogs[0].Properties["Weight"].Value, Is.EqualTo("7731"));
        }

        // The data file of a dialog without property values has no Properties element: it has the bytes
        // that the editors before the fix of (c) wrote (the tag pre-6.3 included), so that a project
        // without dialog properties is saved as it was
        [Test]
        public void ADialogWithoutPropertyValuesWritesTheFileItWroteBefore()
        {
            Game game = LoadProject();
            Directory.CreateDirectory(Dialog.DIALOG_FILES_DIRECTORY);
            Dialog dialog = game.Dialogs[0];
            var option = new DialogOption();
            option.ID = 1;
            option.Text = "Hello";
            option.Say = true;
            option.Show = true;
            dialog.Options.Add(option);

            ProjectDialogs.SaveDialogToXml(dialog);

            string expected =
                "<?xml version=\"1.0\" encoding=\"utf-8\"?>\r\n" +
                "<Dialog Version=\"4.0.0.33\">\r\n" +
                "  <ID>0</ID>\r\n" +
                "  <ScriptName>dDialog1</ScriptName>\r\n" +
                "  <ShowTextParser>False</ShowTextParser>\r\n" +
                "  <DialogOptions>\r\n" +
                "    <DialogOption>\r\n" +
                "      <ID>1</ID>\r\n" +
                "      <Say>True</Say>\r\n" +
                "      <Show>True</Show>\r\n" +
                "      <Text>Hello</Text>\r\n" +
                "    </DialogOption>\r\n" +
                "  </DialogOptions>\r\n" +
                "</Dialog>";
            Assert.That(Encoding.UTF8.GetString(File.ReadAllBytes(dialog.DataFileName)),
                Is.EqualTo(expected.Replace("\r\n", Environment.NewLine)), "with the system's line end");
        }
    }
}
