using AGS.Types;
using NUnit.Framework;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// The follow-ups of the general settings that the WinForms pane ran after its question, in the core: a new color
    /// depth remaps the game's colors and its undo puts every value back; on the sample loaded and saved once, against
    /// the saved files.
    /// </summary>
    [TestFixture]
    public class SettingsFollowUpsTests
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
            _testDir = Path.Combine(Path.GetTempPath(), "ags-settings-test-" + Path.GetRandomFileName());
            _project = TestProject.Load(Path.Combine(_testDir, "Project"));
            _game = _project.Game;
            _project.Enter();
            _stack = new CommandStack();
        }

        [TearDown]
        public void TearDown()
        {
            Directory.SetCurrentDirectory(_oldDirectory);
            Directory.Delete(_testDir, true);
            ProjectSamples.ResetSharedState();
        }

        private void Set(string property, object value)
        {
            _stack.Execute(SetPropertiesCommand.Create(_game, "Settings", new[] { new KeyValuePair<string, object>(property, value) }));
        }

        // Every color property of the game, in the order the remap goes through them
        private List<int> Colors()
        {
            var colors = new List<int>();
            GameColors.RemapColorProperties(_game, (color, isBackgroundColor) =>
            {
                colors.Add(color);
                return color;
            });
            return colors;
        }

        [Test]
        public void ANewColorDepthRemapsTheColorsAndItsUndoPutsEachBack()
        {
            Assert.That(_game.Settings.ColorDepth, Is.Not.EqualTo(GameColorDepth.Palette), "the sample is not of 256 colors");
            // colors that a palette has not, which the remap cannot bring back
            _game.Characters[0].SpeechColor = unchecked((int)0xFF123457);
            _game.GUIs[0].BackgroundColor = unchecked((int)0xFFA0B1C3);
            Assert.That(_project.Save(null), Is.True);
            List<int> before = Colors();
            byte[] gameFile = File.ReadAllBytes(ProjectFormat.GAME_FILE_NAME);

            Set(nameof(Settings.ColorDepth), GameColorDepth.Palette);
            List<int> remapped = Colors();
            Assert.That(remapped, Is.Not.EqualTo(before));
            Assert.That(remapped, Is.All.InRange(0, 255), "palette indexes");

            _stack.Undo();
            Assert.That(Colors(), Is.EqualTo(before), "every value back, not remapped back");
            Assert.That(_project.Save(null), Is.True);
            Assert.That(File.ReadAllBytes(ProjectFormat.GAME_FILE_NAME), Is.EqualTo(gameFile));

            _stack.Redo();
            Assert.That(Colors(), Is.EqualTo(remapped));
        }
    }
}
