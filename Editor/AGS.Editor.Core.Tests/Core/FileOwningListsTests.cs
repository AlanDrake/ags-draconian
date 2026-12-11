using AGS.Types;
using NUnit.Framework;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// The lists whose elements own files (dialogs, script modules, translations, audio clips) on the sample project
    /// loaded and saved once: a command changes the model only, the next save moves, removes and copies the files
    /// (ProjectFileChanges). The orders inside a save that matter: a script renamed and modified, an unnamed dialog whose
    /// number moved into the place of a deleted one; a script renamed whose file has not moved is not read from disk; the
    /// checks of a rename and of an audio clip's source; an import; Force reimport. The sweep of ChangesAgainstFilesTests
    /// covers each list's create and delete, undo and redo, with their saves.
    /// </summary>
    [TestFixture]
    public class FileOwningListsTests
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
            _testDir = Path.Combine(Path.GetTempPath(), "ags-file-lists-test-" + Path.GetRandomFileName());
            _project = TestProject.Load(Path.Combine(_testDir, "Project"));
            _game = _project.Game;
            _stack = new CommandStack();
            _stack.HistoryForgotten += (sender, e) => ProjectFileChanges.ReleaseHeld(_game);
        }

        [TearDown]
        public void TearDown()
        {
            ProjectFileChanges.ReleaseHeld(null);
            Directory.SetCurrentDirectory(_oldDirectory);
            Directory.Delete(_testDir, true);
            ProjectSamples.ResetSharedState();
        }

        private string InProject(string file)
        {
            return Path.Combine(_project.Directory, file);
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

        private static IList<IList<KeyValuePair<string, object>>> Values(params object[] pairs)
        {
            var values = new List<KeyValuePair<string, object>>();
            for (int i = 0; i < pairs.Length; i += 2)
            {
                values.Add(new KeyValuePair<string, object>((string)pairs[i], pairs[i + 1]));
            }
            return new List<IList<KeyValuePair<string, object>>> { values };
        }

        private void Set(string path, string name, object value)
        {
            _stack.Execute(SetPropertiesCommand.Create(_game, path, new[] { new KeyValuePair<string, object>(name, value) }));
        }

        private string SetRefusal(string path, string name, object value)
        {
            return Assert.Throws<AGSEditorException>(() => SetPropertiesCommand.Create(_game, path, new[] { new KeyValuePair<string, object>(name, value) })).Message;
        }

        // A module renamed and modified: the save moves its files (the header with its bytes), then writes the script's
        // text under the new name
        [Test]
        public void ARenamedAndModifiedScriptIsMovedThenWritten()
        {
            ListChangeCommand create = ListChangeCommand.Create(_game, "ScriptModules", null, null, Values());
            _stack.Execute(create);
            var module = (ScriptAndHeader)create.Items.Single();
            Assert.That(_game.RootScriptFolder.Items[0], Is.SameAs(module), "at the top of its folder");
            Assert.That(_project.Save(_stack), Is.True);
            byte[] header = File.ReadAllBytes(InProject("NewScript.ash"));

            Set("ScriptModules/NewScript", "Name", "Shop");
            module.Script.Text = "// the shop";
            Assert.That(File.Exists(InProject("NewScript.asc")), Is.True, "a command moves no file");
            Assert.That(ProjectFile.ChangedOnDisk(_game, new ProjectFileSection[0]), Is.Empty, "a file the save moves is not changed on disk");
            Assert.That(_project.Save(_stack), Is.True);

            Assert.That(File.Exists(InProject("NewScript.asc")) || File.Exists(InProject("NewScript.ash")), Is.False);
            Assert.That(File.ReadAllBytes(InProject("Shop.ash")), Is.EqualTo(header), "moved, not written");
            Assert.That(File.ReadAllText(InProject("Shop.asc")), Is.EqualTo("// the shop"));
            Assert.That(module.Script.Modified, Is.False);

            _stack.Undo();
            Assert.That(module.Name, Is.EqualTo("NewScript"));
            Assert.That(_project.Save(_stack), Is.True);
            Assert.That(File.ReadAllBytes(InProject("NewScript.ash")), Is.EqualTo(header));
            Assert.That(File.Exists(InProject("Shop.asc")), Is.False);
        }

        // A module renamed and not modified, whose file has not moved yet, is neither read again from disk nor gone
        [Test]
        public void ARenamedScriptIsNotReadFromDiskBeforeItsFileMoves()
        {
            _stack.Execute(ListChangeCommand.Create(_game, "ScriptModules", null, null, Values()));
            Assert.That(_project.Save(_stack), Is.True);
            Set("ScriptModules/NewScript", "Name", "Shop");
            Script script = _game.RootScriptFolder.Items[0].Script;

            ScriptRefresh refresh = ProjectScripts.RefreshFromDisk(_game);
            Assert.That(refresh.ReadAgain.Concat(refresh.Unreadable), Is.Empty);
            Assert.That(script.Text, Is.EqualTo("// new module script"));
            Assert.That(_project.Save(_stack), Is.True);
            Assert.That(ProjectScripts.RefreshFromDisk(_game).Unreadable, Is.Empty);
        }

        [Test]
        public void AModulesNameIsChecked()
        {
            _stack.Execute(ListChangeCommand.Create(_game, "ScriptModules", null, null, Values()));
            File.WriteAllText(InProject("Other.asc"), "another program's");
            Assert.That(SetRefusal("ScriptModules/NewScript", "Name", "TAP"), Does.Contain("named TAP is in the game"));
            Assert.That(SetRefusal("ScriptModules/NewScript", "Name", "a:b"), Does.Contain("cannot name a file"));
            Assert.That(SetRefusal("ScriptModules/NewScript", "Name", "Other"), Does.Contain("Other.asc is on disk"));
            Assert.That(PropertyAccess.Describe(_game.RootScriptFolder.AllItemsFlat.Single(m => m.Name == "GlobalScript"))
                .Single(p => p.Name == "Name").Refusal, Does.Contain("global script"));
            Assert.That(EntityPaths.RemoveRefusal(_game, EntityPaths.Resolve(_game, "ScriptModules/GlobalScript")), Does.Contain("cannot be deleted"));
        }

        // Two dialogs without script names, their files named after their IDs: the first deleted, the second takes its
        // number; the save removes the first's files, then moves the second's into their place; the undo's save puts both
        // back with their bytes
        [Test]
        public void AnUnnamedDialogTakesTheFilesPlaceOfADeletedOne()
        {
            ListChangeCommand first = ListChangeCommand.Create(_game, "Dialogs", null, null, Values("ScriptName", ""));
            _stack.Execute(first);
            ListChangeCommand second = ListChangeCommand.Create(_game, "Dialogs", null, null, Values("ScriptName", ""));
            _stack.Execute(second);
            var deleted = (Dialog)first.Items.Single();
            var moved = (Dialog)second.Items.Single();
            ((DialogScript)moved.Script).Text = "// the second";
            int id = deleted.ID;
            Assert.That(moved.DataFileName, Is.EqualTo(Path.Combine("Dialogs", "@dialog" + (id + 1) + ".xml")));
            Assert.That(_project.Save(_stack), Is.True);
            SortedDictionary<string, byte[]> saved = SavedFiles();
            byte[] secondScript = File.ReadAllBytes(InProject(moved.ScriptFileName));

            _stack.Execute(ListChangeCommand.Delete(_game, "Dialogs/" + id));
            Assert.That(moved.ID, Is.EqualTo(id));
            Assert.That(moved.Script.FileName, Is.EqualTo(moved.ScriptFileName), "the script's file is the dialog's new one");
            Assert.That(_project.Save(_stack), Is.True);
            Assert.That(File.Exists(InProject(Path.Combine("Dialogs", "@dialog" + (id + 1) + ".dasc"))), Is.False);
            Assert.That(File.ReadAllBytes(InProject(Path.Combine("Dialogs", "@dialog" + id + ".dasc"))), Is.EqualTo(secondScript));
            Assert.That(_project.DialogIsCurrent(moved), Is.True);

            _stack.Undo();
            Assert.That(_project.Save(_stack), Is.True);
            Assert.That(TestProject.DifferentFiles(saved, SavedFiles()), Is.Empty);
        }

        // A translation: its new file at the save, an empty .po; a rename's checks and its move at the save
        [Test]
        public void ATranslationsFileIsMadeAndMovedByTheSave()
        {
            ListChangeCommand create = ListChangeCommand.Create(_game, "Translations", null, null, Values());
            _stack.Execute(create);
            var translation = (Translation)create.Items.Single();
            Assert.That(translation.Name, Is.EqualTo("New Translation"));
            Assert.That(File.Exists(InProject("New Translation.po")), Is.False, "a command writes no file");
            Assert.That(_project.Save(_stack), Is.True);
            Assert.That(new FileInfo(InProject("New Translation.po")).Length, Is.EqualTo(0));
            File.WriteAllText(InProject("New Translation.po"), "msgid \"\"\nmsgstr \"\"\n");

            File.WriteAllText(InProject("Stray.po"), "another program's");
            Assert.That(SetRefusal("Translations/New Translation", "Name", "Stray"), Does.Contain("Stray.po is on disk"));
            Assert.That(SetRefusal("Translations/New Translation", "Name", ""), Does.Contain("needs a name"));
            Assert.That(PropertyAccess.Describe(translation).Where(p => p.Settable).Select(p => p.Name), Is.EqualTo(new[] { "Name" }));
            Set("Translations/New Translation", "Name", "German");
            Assert.That(_project.Save(_stack), Is.True);
            Assert.That(File.ReadAllText(InProject("German.po")), Is.EqualTo("msgid \"\"\nmsgstr \"\"\n"));
            Assert.That(File.Exists(InProject("New Translation.po")), Is.False);
        }

        // An import: a ready clip for a file, with the folder's defaults, put in by the maker for ready elements; the save
        // copies its source into the cache. Delete, save: its cache file and audio.vox are gone; the source gone too, undo,
        // save: the cache file is back with its bytes
        [Test]
        public void AnImportedClipsCacheFileIsCopiedRemovedAndPutBack()
        {
            Directory.CreateDirectory(InProject("Sounds"));
            File.WriteAllBytes(InProject(Path.Combine("Sounds", "doorbell.ogg")), new byte[] { 1, 2, 3, 4 });
            string vox = InProject(Path.Combine(ProjectFormat.OUTPUT_DIRECTORY, ProjectFormat.DATA_OUTPUT_DIRECTORY, ProjectFormat.AUDIO_VOX_FILE_NAME));
            Directory.CreateDirectory(Path.GetDirectoryName(vox));
            File.WriteAllText(vox, "built");
            AudioClipFolder folder = _game.RootAudioClipFolder.SubFolders[1];
            int indexer = _game.Settings.AudioIndexer;

            IList<AudioClip> clips = ProjectAudio.NewClipsForFiles(_game, new[] { Path.Combine("Sounds", "doorbell.ogg") }, folder);
            AudioClip clip = clips.Single();
            Assert.That(new object[] { clip.ScriptName, clip.Type, clip.FileType, clip.Index }, Is.EqualTo(new object[]
                { "aDoorbell", folder.DefaultType, AudioClipFileType.OGG, indexer + 1 }));
            _stack.Execute(ListChangeCommand.Insert(_game, "AudioClips", clips.Cast<object>().ToList(), "SoundsType1Chan"));
            Assert.That(_game.Settings.AudioIndexer, Is.EqualTo(indexer + 1));
            Assert.That(folder.Items.Last(), Is.SameAs(clip));
            Assert.That(File.Exists(InProject(clip.CacheFileName)), Is.False, "a command copies nothing");
            Assert.That(_project.Save(_stack), Is.True);
            Assert.That(File.ReadAllBytes(InProject(clip.CacheFileName)), Is.EqualTo(new byte[] { 1, 2, 3, 4 }));
            Assert.That(File.Exists(vox), Is.False, "a change of the cache removes the built audio");

            _stack.Execute(ListChangeCommand.Delete(_game, "AudioClips/aDoorbell"));
            Assert.That(_project.Save(_stack), Is.True);
            Assert.That(File.Exists(InProject(clip.CacheFileName)), Is.False);
            File.Delete(InProject(clip.SourceFileName));
            _stack.Undo();
            Assert.That(_project.Save(_stack), Is.True);
            Assert.That(File.ReadAllBytes(InProject(clip.CacheFileName)), Is.EqualTo(new byte[] { 1, 2, 3, 4 }), "from where the save kept it");

            Assert.Throws<AGSEditorException>(() => ProjectAudio.NewClipsForFiles(_game, new[] { "nothing.ogg" }, folder));
        }

        // A clip that create makes in a folder takes the folder's defaults; the undo of the create gives the audio index back
        [Test]
        public void ACreatedClipTakesItsFoldersDefaultsAndItsUndoTheIndex()
        {
            AudioClipFolder folder = _game.RootAudioClipFolder.SubFolders[1];
            int indexer = _game.Settings.AudioIndexer;
            ListChangeCommand create = ListChangeCommand.Create(_game, "AudioClips", null, "SoundsType1Chan", Values());
            _stack.Execute(create);
            var clip = (AudioClip)create.Items.Single();
            Assert.That(new object[] { clip.Type, clip.BundlingType, clip.Index }, Is.EqualTo(new object[] { folder.DefaultType, folder.DefaultBundlingType, indexer + 1 }));
            Assert.That(_game.Settings.AudioIndexer, Is.EqualTo(indexer + 1));
            _stack.Undo();
            Assert.That(_game.Settings.AudioIndexer, Is.EqualTo(indexer));
        }

        // A clip's new source: checked; the model follows as the editor's Replace Source File; the save copies the source
        // into the cache and removes the cache file whose name the clip left; Force reimport copies at once
        [Test]
        public void AClipsSourceIsCheckedAndCopiedByTheSave()
        {
            Directory.CreateDirectory(InProject("Sounds"));
            File.WriteAllBytes(InProject(Path.Combine("Sounds", "a.ogg")), new byte[] { 5, 6 });
            File.WriteAllBytes(InProject(Path.Combine("Sounds", "b.wav")), new byte[] { 7, 8, 9 });
            File.WriteAllBytes(InProject(Path.Combine("Sounds", "empty.ogg")), new byte[0]);
            File.WriteAllBytes(InProject(Path.Combine("Sounds", "c.txt")), new byte[] { 1 });
            AudioClip clip = _game.AudioClips[0];
            string path = "AudioClips/" + clip.ScriptName;
            Assert.That(SetRefusal(path, "SourceFileName", Path.Combine("Sounds", "none.ogg")), Does.Contain("not on disk"));
            Assert.That(SetRefusal(path, "SourceFileName", Path.Combine("Sounds", "empty.ogg")), Does.Contain("empty"));
            Assert.That(SetRefusal(path, "SourceFileName", Path.Combine("Sounds", "c.txt")), Does.Contain("do not take"));

            Set(path, "SourceFileName", Path.Combine("Sounds", "a.ogg"));
            Assert.That(clip.FileType, Is.EqualTo(AudioClipFileType.OGG));
            string oggCache = clip.CacheFileName;
            Assert.That(_project.Save(_stack), Is.True);
            Assert.That(File.ReadAllBytes(InProject(oggCache)), Is.EqualTo(new byte[] { 5, 6 }));

            Set(path, "SourceFileName", Path.Combine("Sounds", "b.wav"));
            Assert.That(clip.FileType, Is.EqualTo(AudioClipFileType.WAV));
            Assert.That(_project.Save(_stack), Is.True);
            Assert.That(File.ReadAllBytes(InProject(clip.CacheFileName)), Is.EqualTo(new byte[] { 7, 8, 9 }));
            Assert.That(File.Exists(InProject(oggCache)), Is.False, "the cache file whose name the clip left");
            _stack.Undo();
            Assert.That(_project.Save(_stack), Is.True);
            Assert.That(File.ReadAllBytes(InProject(oggCache)), Is.EqualTo(new byte[] { 5, 6 }));
            Assert.That(clip.CacheFileName, Is.EqualTo(oggCache));

            File.WriteAllBytes(InProject(Path.Combine("Sounds", "a.ogg")), new byte[] { 9 });
            _project.Enter();
            Assert.That(ProjectAudio.Reimport(clip), Is.True);
            Assert.That(File.ReadAllBytes(InProject(oggCache)), Is.EqualTo(new byte[] { 9 }));
        }
    }
}
