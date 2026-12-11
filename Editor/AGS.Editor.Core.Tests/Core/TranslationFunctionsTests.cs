using AGS.Types;
using NUnit.Framework;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// A translation's Update and Make default language as core functions (ProjectTranslations), on the sample loaded
    /// and saved once, with the core's pass over the rooms: Update saves the project, then a new text of the game gets
    /// an entry in the source, an entry whose text is gone is marked obsolete when it has a translation and removed when
    /// it has none; Make default replaces the game's texts (a room object's name, through a save) and re-keys the other
    /// translations.
    /// </summary>
    [TestFixture]
    public class TranslationFunctionsTests
    {
        private string _oldDirectory;
        private string _testDir;
        private TestProject _project;
        private Game _game;
        private int _saves;

        [SetUp]
        public void SetUp()
        {
            _saves = 0;
            _oldDirectory = Directory.GetCurrentDirectory();
            _testDir = Path.Combine(Path.GetTempPath(), "ags-translationfunctions-test-" + Path.GetRandomFileName());
            _project = TestProject.Load(Path.Combine(_testDir, "Project"));
            _game = _project.Game;
            _project.Enter();
            // The sample lists rooms 1 and 2 and has the file of room 1: room 2 is made from it
            Directory.CreateDirectory(Path.Combine("Rooms", "2"));
            File.WriteAllText(Path.Combine("Rooms", "2", "data.xml"), File.ReadAllText(Path.Combine("Rooms", "1", "data.xml"))
                .Replace("<Number>1</Number>", "<Number>2</Number>"));
        }

        [TearDown]
        public void TearDown()
        {
            Directory.SetCurrentDirectory(_oldDirectory);
            Directory.Delete(_testDir, true);
            ProjectSamples.ResetSharedState();
        }

        private bool Save()
        {
            _saves++;
            Assert.That(_project.Save(null), Is.True);
            return true;
        }

        private bool FailedSave()
        {
            _saves++;
            return false;
        }

        private void ProcessRooms(IGameTextProcessor processor, CompileMessages errors)
        {
            ProjectRooms.ProcessAllRoomTexts(_game, processor, errors);
        }

        // A translation of the game with its source written
        private Translation AddTranslation(string name, params (string Key, string Value)[] entries)
        {
            var translation = new Translation(name, _game.Settings.GameTextLanguage);
            foreach (var (key, value) in entries)
            {
                translation.TranslatedEntries.Add(key, new TranslationEntry(key, value));
            }
            translation.SaveData();
            _game.Translations.Add(translation);
            return translation;
        }

        // The source of the translation as a load reads it
        private static Dictionary<string, TranslationEntry> Read(string name)
        {
            var translation = new Translation(name, "en");
            Assert.That(translation.TryLoadData().HasErrors, Is.False);
            return translation.TranslatedEntries;
        }

        [Test]
        public void UpdateAddsTheNewTextsAndMarksOrRemovesTheGoneOnes()
        {
            Translation french = AddTranslation("French", ("A door", "Une porte"), ("Gone, translated", "Parti"), ("Gone, empty", ""));
            bool saved;
            CompileMessages messages = ProjectTranslations.Update(_game, new[] { french }, Save, () => null, ProcessRooms,
                new TestProject.SaveHost(), out saved);
            Assert.That(saved, Is.True);

            Assert.That(messages.HasErrors, Is.False, string.Join(Environment.NewLine, messages.Select(m => m.Message)));
            Assert.That(_saves, Is.EqualTo(1), "the project saved first");
            Dictionary<string, TranslationEntry> entries = Read("French");
            Assert.That(entries["A door"].Value, Is.EqualTo("Une porte"));
            Assert.That(entries["A door"].IsObsolete, Is.False);
            Assert.That(entries["A door"].SourceReference, Does.StartWith("Room:1/"), "a room's text, from the rooms' pass");
            Assert.That(entries.ContainsKey("A window") && entries["A window"].Value == string.Empty, Is.True, "a new text");
            Assert.That(entries["Gone, translated"].IsObsolete, Is.True);
            Assert.That(entries.ContainsKey("Gone, empty"), Is.False);
            Assert.That(_game.HeldRooms, Is.Empty, "no room kept for the pass");
        }

        [Test]
        public void MakeDefaultReplacesTheGamesTextsAndReKeysTheTranslations()
        {
            Translation french = AddTranslation("French", ("A door", "Une porte"));
            AddTranslation("German", ("A door", "Eine Tür"), ("A window", "Ein Fenster"));
            bool replaced;
            CompileMessages messages = ProjectTranslations.MakeDefault(_game, french, Save, ProcessRooms, new TestProject.SaveHost(),
                out replaced);

            Assert.That(replaced, Is.True);
            Assert.That(messages.HasErrors, Is.False, string.Join(Environment.NewLine, messages.Select(m => m.Message)));
            Assert.That(_saves, Is.EqualTo(1));
            Assert.That(_game.HeldRooms[1].Objects.Select(o => o.DisplayName), Has.Member("Une porte").And.No.Member("A door"));
            Save();
            Assert.That(File.ReadAllText(Path.Combine("Rooms", "1", "data.xml")), Does.Contain("Une porte").And.Not.Contain(">A door<"));

            Dictionary<string, TranslationEntry> german = Read("German");
            Assert.That(german.Keys, Is.EquivalentTo(new[] { "Une porte", "A window" }));
            Assert.That(german["Une porte"].Value, Is.EqualTo("Eine Tür"));
            Dictionary<string, TranslationEntry> frenchNow = Read("French");
            Assert.That(frenchNow["Une porte"].Value, Is.Empty, "its own text is now the source text");
        }

        // A save that fails before Update or Make default stops them: nothing read, replaced or written
        [Test]
        public void AFailedSaveStopsUpdateAndMakeDefault()
        {
            Translation french = AddTranslation("French", ("A door", "Une porte"), ("Gone, empty", ""));
            byte[] source = File.ReadAllBytes(french.FileName);
            bool saved;
            CompileMessages messages = ProjectTranslations.Update(_game, new[] { french }, FailedSave, () => null, ProcessRooms,
                new TestProject.SaveHost(), out saved);
            Assert.That(saved, Is.False);
            Assert.That(messages.Single().Message, Is.EqualTo(ProjectTranslations.NOT_SAVED));
            Assert.That(File.ReadAllBytes(french.FileName), Is.EqualTo(source));
            Assert.That(_game.HeldRooms, Is.Empty, "no room read");

            bool replaced;
            messages = ProjectTranslations.MakeDefault(_game, french, FailedSave, ProcessRooms, new TestProject.SaveHost(), out replaced);
            Assert.That(replaced, Is.False);
            Assert.That(messages.Single().Message, Is.EqualTo(ProjectTranslations.NOT_SAVED));
            Assert.That(_game.HeldRooms, Is.Empty);
            Assert.That(File.ReadAllBytes(french.FileName), Is.EqualTo(source));
            Assert.That(_saves, Is.EqualTo(2));
        }

        [Test]
        public void MakeDefaultOfATranslationThatCannotBeReadChangesNothing()
        {
            Translation french = AddTranslation("French", ("A door", "Une porte"));
            bool replaced;
            CompileMessages messages;
            // held by another program while it is read
            using (new FileStream(french.FileName, FileMode.Open, FileAccess.ReadWrite, FileShare.None))
            {
                messages = ProjectTranslations.MakeDefault(_game, french, Save, ProcessRooms, new TestProject.SaveHost(), out replaced);
            }
            Assert.That(replaced, Is.False);
            Assert.That(messages.HasErrors, Is.True);
            Assert.That(_game.HeldRooms, Is.Empty, "no room read");
        }
    }
}
