using AGS.Types;
using NUnit.Framework;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Threading;

namespace AGS.Editor.Build
{
    /// <summary>
    /// The build's steps of the core (ProjectBuild) on the sample project loaded and saved once in a folder of the
    /// test's own: the checks before the tools run, the audio cache's upkeep, the rooms' pass of a program without
    /// components (LinkAndCheckRooms), and a build whose save fails. No tool runs here (AgsbuildRunTests run agsbuild).
    /// </summary>
    [TestFixture]
    public class ProjectBuildTests
    {
        private string _oldDirectory;
        private string _testDir;
        private TestProject _project;

        [SetUp]
        public void SetUp()
        {
            _oldDirectory = Directory.GetCurrentDirectory();
            _testDir = Path.Combine(Path.GetTempPath(), "ags-build-test-" + Path.GetRandomFileName());
            _project = TestProject.Load(Path.Combine(_testDir, "Project"));
            _project.Enter();
            // Every clip has its cache file, so that the checks find none missing
            foreach (AudioClip clip in AllClips())
            {
                WriteFile(clip.CacheFileName, "cache");
            }
        }

        [TearDown]
        public void TearDown()
        {
            Directory.SetCurrentDirectory(_oldDirectory);
            Directory.Delete(_testDir, true);
            ProjectSamples.ResetSharedState();
        }

        private IList<AudioClip> AllClips()
        {
            return _project.Game.RootAudioClipFolder.GetAllAudioClipsFromAllSubFolders();
        }

        private static void WriteFile(string file, string text)
        {
            string folder = Path.GetDirectoryName(file);
            if (!string.IsNullOrEmpty(folder))
            {
                Directory.CreateDirectory(folder);
            }
            File.WriteAllText(file, text);
        }

        private List<string> Checks()
        {
            var messages = new CompileMessages();
            ProjectBuild.RunPreCompilationChecks(_project.Game, messages);
            return messages.Select(m => m.Message).ToList();
        }

        // --- the checks before the tools run ---

        [Test]
        public void TheSampleHasNoErrorBeforeTheTools()
        {
            Assert.That(Checks(), Is.Empty);
        }

        [Test]
        public void AGameWithoutAPlayerCharacterIsAnError()
        {
            _project.Game.PlayerCharacter = null;

            Assert.That(Checks(), Is.EqualTo(new[] { "No character has been set as the player character" }));
        }

        [Test]
        public void TwoViewsOfOneNameAreAnError()
        {
            AGS.Types.View first = _project.Game.RootViewFolder.AllItemsFlat.First(v => !string.IsNullOrEmpty(v.ScriptName));
            var twin = new AGS.Types.View { ID = 100, ScriptName = first.ScriptName.ToLowerInvariant() };
            _project.Game.RootViewFolder.Views.Add(twin);

            Assert.That(Checks().Single(), Does.StartWith("There are two or more views with the same name '"));
        }

        [Test]
        public void TheAudioTypesChannelsOverTheLimitAreAnError()
        {
            AudioClipType type = _project.Game.AudioClipTypes[0];
            type.MaxChannels = Game.MAX_USER_SOUND_CHANNELS + 2;

            Assert.That(Checks().First(), Does.StartWith("Audio type " + type.Name + " exceeds the limit of sound channels by 2."));
        }

        [Test]
        public void AClipWithoutItsCacheFileIsAnError()
        {
            AudioClip clip = AllClips().First();
            File.Delete(clip.CacheFileName);

            Assert.That(Checks(), Is.EqualTo(new[] { "Audio file missing for " + clip.ScriptName + ": " + clip.CacheFileName }));
        }

        // --- the audio cache's upkeep ---

        [Test]
        public void ASourceOfAnotherTimeThanItsCacheFileIsCopied()
        {
            IList<AudioClip> clips = AllClips();
            foreach (AudioClip clip in clips)
            {
                File.SetLastWriteTimeUtc(clip.CacheFileName, new DateTime(2020, 1, 1, 0, 0, 0, DateTimeKind.Utc));
                WriteFile(clip.SourceFileName, "source");
            }
            var messages = new CompileMessages();
            var user = new TestProject.SaveHost();

            Assert.That(ProjectBuild.UpdateAudioCache(_project.Game, false, messages, user), Is.True);

            Assert.That(messages, Is.Empty);
            Assert.That(user.Messages, Is.Empty);
            Assert.That(clips.Select(c => File.ReadAllText(c.CacheFileName)), Is.All.EqualTo("source"));
        }

        [Test]
        public void AClipWithNeitherFileStopsTheBuild()
        {
            AudioClip clip = AllClips().First();
            File.Delete(clip.CacheFileName);
            var messages = new CompileMessages();

            Assert.That(ProjectBuild.UpdateAudioCache(_project.Game, false, messages, new TestProject.SaveHost()), Is.False);

            Assert.That(messages.Select(m => m.Message), Is.EqualTo(new[] { clip.ScriptName + " file missing: " + clip.SourceFileName }));
        }

        // --- the rooms' pass of a program without components ---

        // A room's empty event gets the function of its default name in its data.xml; a linked function that the script
        // lacks is a warning; the room the program has open is checked only
        [Test]
        public void TheRoomsPassLinksInTheFileAndReportsWhatIsMissing()
        {
            _project.EditRoomOutside(1, r => r.OnLoad = string.Empty);
            UnloadedRoom listed = _project.Game.FindRoomByID(1);
            WriteFile(listed.ScriptFileName, "function room_Load()\r\n{\r\n}\r\n");
            var messages = new CompileMessages();

            ProjectBuild.LinkAndCheckRooms(_project.Game, new Room[0], messages);

            Room written = _project.Room(1);
            Assert.That(written.OnLoad, Is.EqualTo("room_Load"));
            Assert.That(written.Modified, Is.False);
            Assert.That(File.ReadAllText(listed.DataFileName), Does.Contain("<OnLoad>room_Load</OnLoad>"));
            Assert.That(messages.OfType<CompileInformation>().Select(m => m.Message), Has.Some.Contain("room_Load"));
            Assert.That(messages.OfType<CompileWarning>().Select(m => m.Message),
                Has.Some.EqualTo("Room 1's event OnLeave function \"room_Leave\" not found in script " + listed.ScriptFileName + "."));
            Assert.That(messages.OfType<CompileWarning>().Select(m => m.Message),
                Has.Some.StartWith("Could not check the event handlers of room 2: "), "the sample has no file of room 2");

            _project.EditRoomOutside(1, r => r.OnLoad = string.Empty);
            ProjectRooms.Drop(_project.Game, 1);
            Room open = _project.Room(1);
            open.Script = listed.Script;
            var again = new CompileMessages();
            ProjectBuild.LinkAndCheckRooms(_project.Game, new[] { open }, again);
            Assert.That(open.OnLoad, Is.Empty, "an open room is linked by the build's command");
            Assert.That(again.OfType<CompileInformation>(), Is.Empty);
            Assert.That(again.OfType<CompileWarning>().Select(m => m.Message), Has.Some.Contain("\"room_Leave\" not found"));
        }

        // --- a build ---

        private sealed class FakeHost : IBuildHost
        {
            public readonly List<string> Calls = new List<string>();
            public readonly TestProject.SaveHost User = new TestProject.SaveHost();

            public string ToolsDirectory { get; set; }

            public IEnumerable<Room> OpenRooms
            {
                get { return new Room[0]; }
            }

            public IUserMessages UserMessages
            {
                get { return User; }
            }

            public void RefreshScripts()
            {
                Calls.Add("RefreshScripts");
            }

            public void MakeScriptDataCurrent(Script script)
            {
                AutoComplete.ConstructCacheIfStale(script, null);
            }

            public bool Save()
            {
                Calls.Add("Save");
                return false; // the save fails
            }

            public bool PrepareSources(CompileMessages messages, bool forceRebuild)
            {
                Calls.Add("PrepareSources");
                return true;
            }

            public void CheckScripts(CompileMessages messages)
            {
                Calls.Add("CheckScripts");
            }

            public IList<Script> PluginScriptHeaders()
            {
                Calls.Add("PluginScriptHeaders");
                return new List<Script>();
            }

            public void RunWithProgress(string title, Action<IWorkProgress, CancellationToken> work)
            {
                Calls.Add("RunWithProgress");
            }

            public void SaveUserData()
            {
                Calls.Add("SaveUserData");
            }

            public string MissingFileOf(IBuildTarget target)
            {
                return null;
            }
        }

        [Test]
        public void ABuildWhoseSaveFailsRunsNoTool()
        {
            var host = new FakeHost { ToolsDirectory = _testDir };

            CompileMessages messages = ProjectBuild.Build(_project.Game, new CommandStack(), host, false);

            Assert.That(messages.Where(m => m is CompileError).Select(m => m.Message),
                Is.EqualTo(new[] { "The game was not built, because the project could not be saved." }));
            Assert.That(host.Calls, Is.EqualTo(new[] { "RefreshScripts", "Save" }));
        }
    }
}
