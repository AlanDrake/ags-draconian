using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Threading.Tasks;
using AGS.Editor.ViewModels;
using AGS.Types;
using Avalonia.Headless.NUnit;
using NUnit.Framework;

namespace AGS.Editor
{
    /// <summary>
    /// The audio's commands of the tree, without a display: their menu entries and the Speech node's message; Add audio
    /// file(s) with a file dialog that the test answers (two files and one refused), its undo, the save copying into the
    /// cache; Force reimport; Replace source paths as one undo step; the clip's source as the grid's file cell.
    /// </summary>
    public partial class ProjectViewsTests
    {
        private static readonly byte[] OggBytes = { 0x4F, 0x67, 0x67, 0x53, 1, 2, 3 };

        private string WriteProjectFile(string relative, byte[] bytes)
        {
            string file = Path.Combine(_projectDir, relative);
            Directory.CreateDirectory(Path.GetDirectoryName(file));
            File.WriteAllBytes(file, bytes);
            return file;
        }

        private ProjectTreeNode ClipNode(string scriptName)
        {
            return Descendants(Node("Audio")).First(n => n.Item is AudioClip clip && clip.ScriptName == scriptName);
        }

        private static T Ran<T>(Task<T> task)
        {
            Assert.That(task.IsCompleted, Is.True, "the command ran to its end");
            return task.Result;
        }

        [AvaloniaTest]
        public void TheAudiosNodesHaveTheirMenuEntries()
        {
            Show();
            Assert.That(MenuHeaders(Node("Audio")), Is.EqualTo(new[]
            {
                MainWindowViewModel.NEW_FOLDER, "-", "Add audio file(s)...", "Replace source paths for audio clips...", "Force reimport all file(s)",
            }));
            Assert.That(MenuHeaders(ClipNode("aSilence_1sec_01")), Is.EqualTo(new[]
            {
                MainWindowViewModel.RENAME, MainWindowViewModel.DELETE, "-", "Force Reimport",
            }));
            ProjectTreeNode speech = Node("Audio", "Speech");
            Assert.That(MenuHeaders(speech), Is.EqualTo(new[] { "How do I import speech?" }));
            Assert.That(Model.OpenNode(speech), Is.Null);
            Assert.That(_dialogs.Shown.Last(), Is.EqualTo(ProjectTreeCommands.SPEECH_HELP));
        }

        // Two files and one refused: the two are clips of the folder, one undo step; the refused one named in a message;
        // the save copies the sources into the cache
        [AvaloniaTest]
        public void AudioFilesAreAddedFromTheFileDialog()
        {
            Show();
            _dialogs.FilesAnswer = new[]
            {
                WriteProjectFile(Path.Combine("Imports", "door.ogg"), OggBytes),
                WriteProjectFile(Path.Combine("Imports", "notes.txt"), new byte[] { 1 }),
                WriteProjectFile(Path.Combine("Imports", "bell.ogg"), OggBytes.Reverse().ToArray()),
            };
            AudioClipFolder root = Model.Project.Game.RootAudioClipFolder;
            int count = root.Items.Count;

            MenuEntry(Node("Audio"), "Add audio file(s)...").Run();
            Settle();
            Assert.That(_dialogs.FilePatterns, Has.Member("*.ogg").And.Member("*.mid"), "the core's table of audio types");
            Assert.That(root.Items.Skip(count).Select(c => c.ScriptName), Is.EqualTo(new[] { "aDoor", "aBell" }));
            Assert.That(_dialogs.Shown.Last(), Does.StartWith(MainWindowViewModel.FILES_NOT_ADDED).And.Contain("notes.txt"));
            Assert.That(Node("Audio").Children.Any(n => n.Item is AudioClip clip && clip.ScriptName == "aDoor"), Is.True);

            Model.Undo();
            Settle();
            Assert.That(root.Items.Count, Is.EqualTo(count), "one undo takes both out");
            Model.Redo();
            Settle();
            Assert.That(Model.Save(), Is.True);
            AudioClip door = root.Items.Single(c => c.ScriptName == "aDoor");
            AudioClip bell = root.Items.Single(c => c.ScriptName == "aBell");
            Assert.That(File.ReadAllBytes(Path.Combine(_projectDir, door.CacheFileName)), Is.EqualTo(OggBytes));
            Assert.That(File.ReadAllBytes(Path.Combine(_projectDir, bell.CacheFileName)), Is.EqualTo(OggBytes.Reverse().ToArray()));
        }

        // Force reimport all: the failures (no source on disk) as warnings in the output panel; with the sources, the
        // cache files get their bytes; a clip's Force Reimport
        [AvaloniaTest]
        public void ForceReimportCopiesTheSourcesAndListsTheFailures()
        {
            Show();
            IReadOnlyList<AudioClip> failed = Model.ReimportAllAudio();
            Assert.That(failed.Count, Is.EqualTo(2), "the sample's sources are not on disk");
            Assert.That(Model.Output.Lines.Select(l => l.Text), Has.All.StartsWith("Failed audio clip reimport of"));

            WriteProjectFile(Path.Combine("Sounds", "silence-1sec.ogg"), OggBytes);
            MenuEntry(Node("Audio"), "Force reimport all file(s)").Run();
            Settle();
            Assert.That(Model.Output.Lines, Is.Empty);
            AudioClip first = (AudioClip)ClipNode("aSilence_1sec_01").Item;
            Assert.That(File.ReadAllBytes(Path.Combine(_projectDir, first.CacheFileName)), Is.EqualTo(OggBytes));

            WriteProjectFile(Path.Combine("Sounds", "silence-1sec.ogg"), new byte[] { 0x4F, 0x67, 0x67, 0x53, 9 });
            MenuEntry(ClipNode("aSilence_1sec_01"), "Force Reimport").Run();
            Assert.That(File.ReadAllBytes(Path.Combine(_projectDir, first.CacheFileName)).Last(), Is.EqualTo(9));
        }

        // Replace source paths: two prompts, one command over both clips, which one undo takes back
        [AvaloniaTest]
        public void TheSourcePathsAreReplacedAsOneUndoStep()
        {
            Show();
            WriteProjectFile(Path.Combine("Moved", "silence-1sec.ogg"), OggBytes);
            _dialogs.PromptAnswers.Enqueue("Sounds");
            _dialogs.PromptAnswers.Enqueue("Moved");
            Assert.That(Ran(Model.ReplaceAudioSourcePaths()), Is.True);
            Assert.That(_dialogs.Shown, Has.Member(MainWindowViewModel.REPLACE_PATH_OLD).And.Member(MainWindowViewModel.REPLACE_PATH_NEW));
            Assert.That(_dialogs.Shown.Last(), Is.EqualTo("2 audio clip(s) had their source paths updated."));
            AudioClip[] clips = Model.Project.Game.RootAudioClipFolder.AllItemsFlat.ToArray();
            Assert.That(clips.Select(c => c.SourceFileName), Is.All.EqualTo("Moved/silence-1sec.ogg"));
            Model.Undo();
            Assert.That(clips.Select(c => c.SourceFileName), Is.All.EqualTo("Sounds/silence-1sec.ogg"));

            _dialogs.PromptAnswers.Enqueue("Elsewhere");
            _dialogs.PromptAnswers.Enqueue("Moved");
            Assert.That(Ran(Model.ReplaceAudioSourcePaths()), Is.False);
            Assert.That(_dialogs.Shown.Last(), Is.EqualTo(MainWindowViewModel.NO_MATCHING_PATHS));
        }

        // A clip's Replace Source File is the grid's file cell of its source; a source not on disk is refused there
        [AvaloniaTest]
        public void AClipsSourceIsTheGridsFileCell()
        {
            Show();
            ClickNode(ClipNode("aSilence_1sec_01"));
            PropertyRowViewModel source = Grid.FindRow("SourceFileName");
            Assert.That(source.Kind, Is.EqualTo(CellKind.File));
            source.Commit("Sounds/missing.ogg");
            Assert.That(source.Error, Does.Contain("is not on disk"));
        }
    }
}
