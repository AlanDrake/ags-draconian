using AGS.Types;
using NUnit.Framework;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// The pass over all game texts with the core's pass over the rooms (TextProcessingHelper.ProcessAllGameText with
    /// ProjectRooms.ProcessAllRoomTexts), on the sample loaded and saved once: a processor that collects reaches the
    /// room's texts and leaves the rooms as they were; one that makes changes marks the room and its script modified,
    /// and the next save writes the room's file with the changed texts. Room 2 of the sample has no file: an error, the
    /// other rooms passed.
    /// </summary>
    [TestFixture]
    public class GameTextPassTests
    {
        private string _oldDirectory;
        private string _testDir;
        private TestProject _project;
        private Game _game;

        [SetUp]
        public void SetUp()
        {
            _oldDirectory = Directory.GetCurrentDirectory();
            _testDir = Path.Combine(Path.GetTempPath(), "ags-gametextpass-test-" + Path.GetRandomFileName());
            _project = TestProject.Load(Path.Combine(_testDir, "Project"));
            _game = _project.Game;
            _project.Enter();
        }

        [TearDown]
        public void TearDown()
        {
            Directory.SetCurrentDirectory(_oldDirectory);
            Directory.Delete(_testDir, true);
            ProjectSamples.ResetSharedState();
        }

        private void ProcessRooms(IGameTextProcessor processor, CompileMessages errors)
        {
            ProjectRooms.ProcessAllRoomTexts(_game, processor, errors);
        }

        // Names in upper case, a line added to a script, the rest as it is
        private sealed class UpperCaseNames : IGameTextProcessor
        {
            public bool MakesChanges
            {
                get { return true; }
            }

            public string ProcessText(string text, GameTextType textType)
            {
                return text;
            }

            public string ProcessText(string text, string sourceRef, GameTextType textType)
            {
                return text;
            }

            public string ProcessText(GameTextLine textLine, GameTextType textType)
            {
                if (textType == GameTextType.Script)
                {
                    return textLine.Text + "// passed\r\n";
                }
                return textType == GameTextType.ItemDescription && textLine.Text != null ? textLine.Text.ToUpperInvariant() : textLine.Text;
            }
        }

        private static string RoomFile
        {
            get { return Path.Combine("Rooms", "1", "data.xml"); }
        }

        [Test]
        public void ACollectingPassReachesTheRoomsAndChangesNoFile()
        {
            byte[] before = File.ReadAllBytes(RoomFile);
            var generator = new TranslationGenerator();
            CompileMessages errors = generator.CreateTranslationList(_game, null, ProcessRooms);

            Assert.That(generator.LinesForTranslation.Select(line => line.Text), Has.Member("A door").And.Member("A window"));
            Assert.That(generator.LinesForTranslation.Where(line => line.Text == "A door").Select(line => line.SourceRef),
                Has.Some.StartsWith("Room:1/"));
            Assert.That(errors.Select(e => e.Message), Has.Some.Contains("Room 2 cannot be opened"), "the sample's room 2 has no file");
            Assert.That(_game.HeldRooms, Is.Empty, "the room read for the pass is let go");

            Assert.That(_project.Save(null), Is.True);
            Assert.That(File.ReadAllBytes(RoomFile), Is.EqualTo(before));
            Assert.That(File.Exists(_game.FindRoomByID(1).ScriptFileName), Is.False, "no script written");
        }

        [Test]
        public void AChangingPassMarksTheRoomAndItsScriptForTheSave()
        {
            File.WriteAllText(_game.FindRoomByID(1).ScriptFileName, "// room 1\r\n");
            Room heldBefore = ProjectRooms.Open(_game, 1);
            var errors = new CompileMessages();
            TextProcessingHelper.ProcessAllGameText(new UpperCaseNames(), _game, errors, ProcessRooms);

            Room room = _game.HeldRooms[1];
            Assert.That(room, Is.SameAs(heldBefore));
            Assert.That(room.Modified, Is.True);
            Assert.That(room.Script.Text, Is.EqualTo("// room 1\r\n// passed\r\n"), "the script read for the pass");
            Assert.That(room.Script.Modified, Is.True, "for the program's save, which writes a modified room script");
            Assert.That(File.ReadAllText(RoomFile), Does.Contain("A door"), "the pass writes nothing");

            Assert.That(_project.Save(null), Is.True);
            string saved = File.ReadAllText(RoomFile);
            Assert.That(saved, Does.Contain("A DOOR").And.Contain("A WINDOW").And.Not.Contain("A door"));
            Assert.That(room.Modified, Is.False);
            Assert.That(_game.InventoryItems.Select(i => i.DisplayName), Is.All.Matches<string>(name => name == name.ToUpperInvariant()),
                "the game's own names too");
        }
    }
}
