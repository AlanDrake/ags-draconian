using AGS.Types;
using NUnit.Framework;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// What is particular to the rows of the lists without files (EntityPaths), on the sample project loaded and saved
    /// once: cursors (the built-in ones, the counter of the event UIDs, the interaction schema), audio types (what names
    /// a type by its ID), the text parser's words (the word groups that the parser needs, a synonym), a dialog's
    /// options (only the last is deleted; their documents are the dialog's), and ListChangeCommand.Insert. The sweep of
    /// ChangesAgainstFilesTests covers every list's create, delete and undo against the files.
    /// </summary>
    [TestFixture]
    public class ListRowsTests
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
            _testDir = Path.Combine(Path.GetTempPath(), "ags-rows-test-" + Path.GetRandomFileName());
            _project = TestProject.Load(Path.Combine(_testDir, "Project"));
            _game = _project.Game;
            _stack = new CommandStack();
        }

        [TearDown]
        public void TearDown()
        {
            Directory.SetCurrentDirectory(_oldDirectory);
            Directory.Delete(_testDir, true);
            ProjectSamples.ResetSharedState();
        }

        private static readonly IList<IList<KeyValuePair<string, object>>> OneWithDefaults =
            new List<IList<KeyValuePair<string, object>>> { new List<KeyValuePair<string, object>>() };

        private ListChangeCommand Create(string listPath, params KeyValuePair<string, object>[] values)
        {
            ListChangeCommand command = ListChangeCommand.Create(_game, listPath, null, null,
                values.Length == 0 ? OneWithDefaults : new List<IList<KeyValuePair<string, object>>> { values });
            _stack.Execute(command);
            return command;
        }

        private static KeyValuePair<string, object> Value(string name, object value)
        {
            return new KeyValuePair<string, object>(name, value);
        }

        private string Refusal(string path)
        {
            return EntityPaths.RemoveRefusal(_game, EntityPaths.Resolve(_game, path));
        }

        [Test]
        public void TheListsWithoutFilesAreChangeable()
        {
            Assert.That(EntityPaths.ChangeableLists, Does.Contain("Cursors").And.Contain("AudioClipTypes").And.Contain("TextParser")
                .And.Contain("Dialogs/*/Options"));
        }

        // A new cursor is named after its ID and takes the next event UID, which the counter gets at the insert and gives
        // back at the undo; the built-in cursors are not deleted, a cursor made among them is by the undo of its create
        [Test]
        public void ACursorTakesTheNextEventUIDAndTheBuiltInOnesAreNotDeleted()
        {
            int counter = _game.Settings.CursorEventIndexer;
            var probe = (MouseCursor)EntityPaths.New(_game, "Cursors", null);
            Assert.That(_game.Settings.CursorEventIndexer, Is.EqualTo(counter), "New takes no UID");

            ListChangeCommand create = Create("Cursors", Value("CreateEvent", true));
            var cursor = (MouseCursor)create.Items.Single();
            Assert.That(cursor.ID, Is.EqualTo(3));
            Assert.That(cursor.Name, Is.EqualTo("Cursor3"));
            Assert.That(cursor.EventUID, Is.EqualTo(probe.EventUID).And.EqualTo(Game.CursorEventUID(counter + 1)));
            Assert.That(_game.Settings.CursorEventIndexer, Is.EqualTo(counter + 1));
            Assert.That(InteractionSchema.Instance.Events.Select(e => e.UID), Does.Contain(cursor.EventUID));
            Assert.That(Refusal("Cursors/3"), Does.Contain("built-in"), "a cursor at 3 is a built-in one");
            Assert.That(Refusal("Cursors/0"), Does.Contain("built-in").And.Contain("delete a cursor of your own"));

            _stack.Undo();
            Assert.That(_game.Cursors.Count, Is.EqualTo(3));
            Assert.That(_game.Settings.CursorEventIndexer, Is.EqualTo(counter), "the undo gives the UID back");
            Assert.That(InteractionSchema.Instance.Events.Select(e => e.UID), Does.Not.Contain(cursor.EventUID));
            _stack.Redo();
            Assert.That(_game.Settings.CursorEventIndexer, Is.EqualTo(counter + 1));
            Assert.That(_game.Cursors[3], Is.SameAs(cursor));

            AGSEditorException refused = Assert.Throws<AGSEditorException>(() => _stack.Execute(ListChangeCommand.Delete(_game, "Cursors/3")));
            Assert.That(refused.Message, Does.Contain("built-in"));
        }

        // A cursor of the game's own: those above it move down, their events with them; the undo puts back the same object,
        // the schema's events as they were
        [Test]
        public void ACursorsDeleteMovesTheOthersAndItsUndoGivesTheEventsBack()
        {
            while (_game.Cursors.Count < EntityPaths.BUILT_IN_CURSORS + 2)
            {
                Create("Cursors", Value("CreateEvent", true));
            }
            MouseCursor first = _game.Cursors[EntityPaths.BUILT_IN_CURSORS];
            MouseCursor second = _game.Cursors[EntityPaths.BUILT_IN_CURSORS + 1];
            string[] events = InteractionSchema.Instance.Events.Select(e => e.Index + " " + e.UID + " " + e.EventName).ToArray();

            ListChangeCommand delete = ListChangeCommand.Delete(_game, "Cursors/" + first.ID);
            _stack.Execute(delete);
            Assert.That(second.ID, Is.EqualTo(EntityPaths.BUILT_IN_CURSORS));
            Assert.That(delete.Renumbered, Is.EqualTo(1));
            Assert.That(InteractionSchema.Instance.Events.Single(e => e.UID == second.EventUID).Index, Is.EqualTo(EntityPaths.BUILT_IN_CURSORS));
            Assert.That(InteractionSchema.Instance.Events.Select(e => e.UID), Does.Not.Contain(first.EventUID));

            _stack.Undo();
            Assert.That(_game.Cursors[EntityPaths.BUILT_IN_CURSORS], Is.SameAs(first));
            Assert.That(InteractionSchema.Instance.Events.Select(e => e.Index + " " + e.UID + " " + e.EventName), Is.EqualTo(events));
        }

        // A cursor made or deleted moves the events that a held room's data.xml names by index: the room is marked
        // modified and the change names it
        [Test]
        public void ACursorsCreateNamesTheHeldRooms()
        {
            Room room = _project.Room(1);
            ListChangeCommand create = Create("Cursors", Value("CreateEvent", true));
            Assert.That(create.Documents, Does.Contain(ProjectDocument.Game).And.Contain(ProjectDocument.Room(1)));
            Assert.That(room.Modified, Is.True, "the schema's events changed");
        }

        // The only audio type and one that clips have are not deleted; a delete moves the types above it down, and with
        // them the clips' types and the folders' default types, a folder whose default it was gets the first type; the undo
        // gives all three back
        [Test]
        public void AnAudioTypesDeleteMovesWhatNamesTheTypesAndItsUndoGivesItBack()
        {
            Assert.That(Refusal("AudioClipTypes/1"), Does.Contain("1 audio clip").And.Contain("another type first"));
            Create("AudioClipTypes");
            Create("AudioClipTypes");
            AudioClipType third = _game.AudioClipTypes.Single(t => t.TypeID == 3);
            AudioClipType fourth = _game.AudioClipTypes.Single(t => t.TypeID == 4);
            Assert.That(third.Name, Is.EqualTo("New audio type"));
            AudioClip clip = _game.RootAudioClipFolder.GetAllAudioClipsFromAllSubFolders().First();
            clip.Type = 4;
            AudioClipFolder[] folders = _game.RootAudioClipFolder.SubFolders.ToArray();
            folders[0].DefaultType = 3;
            folders[1].DefaultType = 4;
            folders[2].DefaultType = 2;
            folders[3].DefaultType = 7;

            _stack.Execute(ListChangeCommand.Delete(_game, "AudioClipTypes/3"));
            Assert.That(fourth.TypeID, Is.EqualTo(3));
            Assert.That(clip.Type, Is.EqualTo(3));
            Assert.That(folders.Select(f => f.DefaultType), Is.EqualTo(new[] { 1, 3, 2, 7 }), "the type's own folder gets the first type; a number past the types stays");

            _stack.Undo();
            Assert.That(_game.AudioClipTypes.Select(t => t.TypeID), Is.EqualTo(new[] { 1, 2, 3, 4 }));
            Assert.That(_game.AudioClipTypes[2], Is.SameAs(third));
            Assert.That(clip.Type, Is.EqualTo(4));
            Assert.That(folders.Select(f => f.DefaultType), Is.EqualTo(new[] { 3, 4, 2, 7 }));

            while (_game.AudioClipTypes.Count > 1)
            {
                AudioClipType last = _game.AudioClipTypes.Last();
                foreach (AudioClip each in _game.RootAudioClipFolder.GetAllAudioClipsFromAllSubFolders())
                {
                    each.Type = 1;
                }
                _stack.Execute(ListChangeCommand.Delete(_game, "AudioClipTypes/" + last.TypeID));
            }
            Assert.That(Refusal("AudioClipTypes/1"), Does.Contain("only one"));
        }

        // A new word is in the lowest free word group; the last word of a group that the parser needs is not deleted; a
        // synonym is made by NewSynonym and put in by ListChangeCommand.Insert, which undo takes out
        [Test]
        public void TheParsersWordsKeepTheirSpecialGroupsAndASynonymIsInserted()
        {
            ListChangeCommand create = Create("TextParser", Value("Word", "Take"));
            var word = (TextParserWord)create.Items.Single();
            Assert.That(word.WordGroup, Is.EqualTo(1), "the sample's words are all in group 0");
            Assert.That(word.Word, Is.EqualTo("take"));
            Assert.That(word.Type, Is.EqualTo(TextParserWordType.Normal));

            TextParserWord synonym = EntityPaths.NewSynonym(word);
            ListChangeCommand insert = ListChangeCommand.Insert(_game, "TextParser", new object[] { synonym }, null);
            _stack.Execute(insert);
            Assert.That(_game.TextParser.Words.Last(), Is.SameAs(synonym));
            Assert.That(synonym.WordGroup, Is.EqualTo(1));
            Assert.That(insert.Description, Is.EqualTo("Add TextParser/" + (_game.TextParser.Words.Count - 1)));
            Assert.That(_stack.UnsavedDocuments, Is.EqualTo(new[] { ProjectDocument.Game }));
            _stack.Undo();
            Assert.That(_game.TextParser.Words, Does.Not.Contain(synonym));
            _stack.Redo();
            Assert.That(_game.TextParser.Words.Last(), Is.SameAs(synonym));

            List<TextParserWord> ignored = _game.TextParser.Words.Where(w => w.WordGroup == TextParser.WORD_GROUP_ID_IGNORE).ToList();
            for (int i = 0; i < ignored.Count - 1; ++i)
            {
                _stack.Execute(ListChangeCommand.Delete(_game, "TextParser/" + _game.TextParser.Words.IndexOf(ignored[i])));
            }
            string refusal = Refusal("TextParser/" + _game.TextParser.Words.IndexOf(ignored.Last()));
            Assert.That(refusal, Does.Contain("last of the word group 0").And.Contain("add a synonym"));
        }

        // A dialog's option is reached by its number; its documents are its dialog's; a new option shows and says as the
        // last one; only the last is deleted
        [Test]
        public void ADialogsOptionsAreReachedAndOnlyTheLastIsDeleted()
        {
            Dialog dialog = _game.Dialogs.Single(d => d.ScriptName == "dDialog1");
            Create("Dialogs/dDialog1/Options", Value("Text", "Hello"), Value("Say", false));
            ListChangeCommand second = Create("Dialogs/dDialog1/Options");
            var option = (DialogOption)second.Items.Single();
            Assert.That(option.ID, Is.EqualTo(2));
            Assert.That(option.Say, Is.False, "the last option's");
            Assert.That(option.Show, Is.True);
            Assert.That(second.Documents, Is.EqualTo(new[] { ProjectDocument.Dialog(dialog.ID) }));

            Assert.That(EntityPaths.Resolve(_game, "Dialogs/dDialog1/Options/2"), Is.SameAs(option));
            Assert.That(EntityPaths.PathOf(_game, option), Is.EqualTo("Dialogs/dDialog1/Options/2"));
            Assert.That(PropertyAccess.Describe(option).Where(p => p.Settable).Select(p => p.Name), Is.EquivalentTo(new[] { "Text", "Show", "Say" }));
            SetPropertiesCommand set = SetPropertiesCommand.Create(_game, "Dialogs/dDialog1/Options/2",
                new[] { Value("Text", "Goodbye"), Value("Show", false) });
            Assert.That(set.Documents, Is.EqualTo(new[] { ProjectDocument.Dialog(dialog.ID) }));
            _stack.Execute(set);
            Assert.That(_project.DialogIsCurrent(dialog), Is.False);

            Assert.That(Refusal("Dialogs/dDialog1/Options/1"), Does.Contain("not its last").And.Contain("@1"));
            ListChangeCommand delete = ListChangeCommand.Delete(_game, "Dialogs/dDialog1/Options/2");
            _stack.Execute(delete);
            Assert.That(dialog.Options.Count, Is.EqualTo(1));
            Assert.That(delete.Documents, Is.EqualTo(new[] { ProjectDocument.Dialog(dialog.ID) }));
            _stack.Undo();
            Assert.That(dialog.Options.Last(), Is.SameAs(option));
        }

        // An insert's element whose script name another element took is refused, and nothing is put in
        [Test]
        public void AnInsertOfATakenScriptNameIsRefused()
        {
            var character = new Character { ScriptName = _game.Characters[0].ScriptName, ID = _game.Characters.Count };
            ListChangeCommand insert = ListChangeCommand.Insert(_game, "Characters", new object[] { character }, null);
            AGSEditorException refused = Assert.Throws<AGSEditorException>(() => _stack.Execute(insert));
            Assert.That(refused.Message, Does.StartWith("Nothing was added to Characters: the script name"));
            Assert.That(_game.Characters, Does.Not.Contain(character));
        }
    }
}
