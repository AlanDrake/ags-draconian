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
    /// depth remaps the game's colors and its undo puts every value back; a new resolution alone, or with the GUIs
    /// resized (ProjectSettings.ResizeAllGUIs) in one step, and their undo; the scripts converted to a new text format
    /// and the save after it (ProjectSettings.ConvertTextEncoding); on the sample loaded and saved once, against the
    /// saved files.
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

        // A module's script and header and a room's script written in Latin-1, read in it and written in UTF-8, the game's
        // format; a room's script loaded before keeps its object; the save after it, and a save that fails
        [Test]
        public void TheScriptsAreConvertedToTheGamesTextFormatAndSaved()
        {
            System.Text.Encoding latin1 = System.Text.Encoding.GetEncoding("iso-8859-1");
            ScriptAndHeader module = _game.RootScriptFolder.AllItemsFlat.First(m => m.Name != "GlobalScript");
            File.WriteAllBytes(module.Script.FileName, latin1.GetBytes("// café\r\n"));
            File.WriteAllBytes(module.Header.FileName, latin1.GetBytes("// en-tête\r\n"));
            UnloadedRoom room = _game.FindRoomByID(1);
            File.WriteAllBytes(room.ScriptFileName, latin1.GetBytes("// pièce\r\n"));
            room.LoadScript();
            Script roomScript = room.Script;
            // the sample lists a room 2 without files: its folder, which the write of its script needs
            Directory.CreateDirectory(Path.GetDirectoryName(_game.FindRoomByID(2).ScriptFileName));
            Assert.That(_game.TextEncoding.WebName, Is.EqualTo("utf-8"));
            int saves = 0;

            CompileMessages messages = ProjectSettings.ConvertTextEncoding(_game, latin1, null, () =>
            {
                saves++;
                return _project.Save(null);
            });

            Assert.That(messages, Is.Empty);
            Assert.That(saves, Is.EqualTo(1));
            Assert.That(File.ReadAllBytes(module.Script.FileName), Is.EqualTo(System.Text.Encoding.UTF8.GetBytes("// café\r\n")));
            Assert.That(File.ReadAllBytes(module.Header.FileName), Is.EqualTo(System.Text.Encoding.UTF8.GetBytes("// en-tête\r\n")));
            Assert.That(File.ReadAllBytes(room.ScriptFileName), Is.EqualTo(System.Text.Encoding.UTF8.GetBytes("// pièce\r\n")));
            Assert.That(module.Script.Text, Is.EqualTo("// café\r\n"));
            Assert.That(room.Script, Is.SameAs(roomScript), "a room's script that was loaded stays loaded");
            Assert.That(_game.FindRoomByID(2).Script, Is.Null, "one that was not is let go");
            Assert.That(Script.TextEncoding.WebName, Is.EqualTo("utf-8"));

            messages = ProjectSettings.ConvertTextEncoding(_game, System.Text.Encoding.UTF8, null, () => false);
            Assert.That(messages.Single().Message, Is.EqualTo(ProjectSettings.NOT_SAVED));
        }

        // The build targets' check: a name this editor knows or the project names now is taken, another refused; the data
        // file stays out of a list of other targets (the setter)
        [Test]
        public void TheBuildTargetsAreChecked()
        {
            Settings settings = _game.Settings;
            settings.BuildTargets = "Windows, Linux";
            Assert.That(EditRules.Check(_game, settings, nameof(Settings.BuildTargets), "Linux"), Is.Null, "a target the project names");
            Assert.That(EditRules.Check(_game, settings, nameof(Settings.BuildTargets), "DataFile"), Is.Null);
            Assert.That(EditRules.Check(_game, settings, nameof(Settings.BuildTargets), "Linux, Nowhere"),
                Does.Contain("There is no build target \"Nowhere\""));
            Set(nameof(Settings.BuildTargets), "Linux");
            Assert.That(settings.BuildTargets, Is.EqualTo("Linux"));
            Assert.That(() => Set(nameof(Settings.BuildTargets), "Nowhere"), Throws.TypeOf<AGSEditorException>());
            _stack.Undo();
            Assert.That(settings.BuildTargets, Is.EqualTo("Windows, Linux"));
        }

        // A new title owes the removal of the compiled translations at the next save; its undo owes them back
        [Test]
        public void ANewTitleRemovesTheCompiledTranslationsAtTheSave()
        {
            var translation = new Translation("French", _game.Settings.GameTextLanguage);
            _game.Translations.Add(translation);
            string compiled = Path.Combine(ProjectFormat.OUTPUT_DIRECTORY, ProjectFormat.DATA_OUTPUT_DIRECTORY, translation.CompiledFileName);
            Directory.CreateDirectory(Path.GetDirectoryName(compiled));
            File.WriteAllBytes(compiled, new byte[] { 1, 2, 3 });
            Assert.That(_project.Save(null), Is.True);

            Set("GameName", "Another title");
            Assert.That(File.Exists(compiled), Is.True, "nothing removed before the save");
            Assert.That(_project.Save(null), Is.True);
            Assert.That(File.Exists(compiled), Is.False);

            _stack.Undo();
            Assert.That(_project.Save(null), Is.True);
            Assert.That(File.ReadAllBytes(compiled), Is.EqualTo(new byte[] { 1, 2, 3 }), "the undo's save puts it back");
        }

        // The graphics driver's setter writes the filter: the undo puts the filter back too
        [Test]
        public void TheGraphicsDriversUndoPutsTheFilterBack()
        {
            RuntimeSetup setup = _game.DefaultSetup;
            setup.GraphicsFilter = "a filter no driver has";
            GraphicsDriver driver = setup.GraphicsDriver;
            GraphicsDriver other = driver == GraphicsDriver.OpenGL ? GraphicsDriver.Software : GraphicsDriver.OpenGL;
            _stack.Execute(SetPropertiesCommand.Create(_game, "DefaultSetup", new[] { new KeyValuePair<string, object>("GraphicsDriver", other.ToString()) }));
            Assert.That(setup.GraphicsFilter, Is.Not.EqualTo("a filter no driver has"), "the driver's default filter");
            _stack.Undo();
            Assert.That(setup.GraphicsDriver, Is.EqualTo(driver));
            Assert.That(setup.GraphicsFilter, Is.EqualTo("a filter no driver has"));
        }

        // Each normal GUI's and control's size and place
        private List<string> GuiPlaces()
        {
            return _game.RootGUIFolder.AllItemsFlat.OfType<NormalGUI>().SelectMany(gui => new[] { gui.Width + "x" + gui.Height + "@" + gui.Left + "," + gui.Top }
                .Concat(gui.Controls.Select(c => c.Width + "x" + c.Height + "@" + c.Left + "," + c.Top))).ToList();
        }

        [Test]
        public void ANewResolutionAloneOrWithTheGUIsResizedIsUndone()
        {
            System.Drawing.Size old = _game.Settings.CustomResolution;
            var doubled = new System.Drawing.Size(old.Width * 2, old.Height * 2);
            List<string> places = GuiPlaces();
            byte[] gameFile = File.ReadAllBytes(ProjectFormat.GAME_FILE_NAME);

            Set(nameof(Settings.CustomResolution), "" + doubled.Width + " x " + doubled.Height);
            Assert.That(_game.Settings.CustomResolution, Is.EqualTo(doubled));
            Assert.That(GuiPlaces(), Is.EqualTo(places), "the resolution alone");
            _stack.Undo();
            Assert.That(_game.Settings.CustomResolution, Is.EqualTo(old));

            IProjectCommand resize = ProjectSettings.ResizeAllGUIs(_game, old, doubled);
            _stack.Execute(new CommandGroup("resolution and GUIs", new[]
            {
                SetPropertiesCommand.Create(_game, "Settings", new[] { new KeyValuePair<string, object>(nameof(Settings.CustomResolution), Types.Utilities.ResolutionToUserString(doubled)) }),
                resize,
            }));
            NormalGUI first = _game.RootGUIFolder.AllItemsFlat.OfType<NormalGUI>().First();
            Assert.That(GuiPlaces(), Is.Not.EqualTo(places));
            Assert.That(GuiPlaces()[0], Is.EqualTo(places[0].Split('x', '@', ',').Select(int.Parse).ToArray() is int[] p ?
                (p[0] * 2) + "x" + (p[1] * 2) + "@" + (p[2] * 2) + "," + (p[3] * 2) : null), "the first GUI doubled");
            _stack.Undo();
            Assert.That(GuiPlaces(), Is.EqualTo(places));
            Assert.That(_project.Save(null), Is.True);
            Assert.That(File.ReadAllBytes(ProjectFormat.GAME_FILE_NAME), Is.EqualTo(gameFile));

            Assert.That(EditRules.Check(_game, _game.Settings, nameof(Settings.CustomResolution), new System.Drawing.Size(0, 200)), Does.Contain("at least 1"));
            Assert.That(ProjectSettings.ResizeAllGUIs(_game, old, old), Is.Null, "nothing to resize");
        }
    }
}
