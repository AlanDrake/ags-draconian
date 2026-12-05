using AGS.Types;
using NUnit.Framework;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// The save of a project in the core, with only the core and AGS.Types: the write access check
    /// (FileOperations.CanWriteFiles) and the custom properties' sync with the schema
    /// (ProjectCustomProperties); the messages that the user would see are recorded.
    ///
    /// Each test works in a project folder of its own in the temporary directory, which it makes the
    /// current directory, as the editor does with a project's folder; the TearDown restores the current
    /// directory and deletes the folder, read-only files included.
    /// </summary>
    [TestFixture]
    public class ProjectSaveTests
    {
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
            foreach (string file in Directory.GetFiles(_projectDir, "*", SearchOption.AllDirectories))
            {
                File.SetAttributes(file, FileAttributes.Normal);
            }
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
    }
}
