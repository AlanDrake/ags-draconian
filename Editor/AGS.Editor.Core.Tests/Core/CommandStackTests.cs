using AGS.Types;
using NUnit.Framework;
using System;
using System.Collections.Generic;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// The stack of the project's commands (CommandStack): execute, undo and redo, the saved position
    /// and which documents differ from their files, the redo tail that an execute drops, and the
    /// Changed event. The commands are the test's own and change nothing but a log.
    /// </summary>
    [TestFixture]
    public class CommandStackTests
    {
        // A command that records its calls in a log shared by the test; it throws in Do or Undo when told
        internal class RecordingCommand : IProjectCommand
        {
            private readonly List<string> _log;
            private readonly ProjectDocument[] _documents;

            public bool ThrowInDo;
            public bool ThrowInUndo;
            // The command's object is no longer in the game: Do and Undo throw an ObjectGoneException
            public bool Gone;
            // Do finds that it changes nothing and throws a NothingChangedException
            public bool NothingChanged;

            public RecordingCommand(string description, List<string> log, params ProjectDocument[] documents)
            {
                Description = description;
                _log = log;
                _documents = documents;
            }

            public string Description { get; }

            public IReadOnlyList<ProjectDocument> Documents
            {
                get { return _documents; }
            }

            public void Do()
            {
                if (Gone)
                {
                    throw new ObjectGoneException("The object of " + Description + " is gone.");
                }
                if (ThrowInDo)
                {
                    throw new AGSEditorException("Do of " + Description + " failed");
                }
                if (NothingChanged)
                {
                    throw new NothingChangedException(Description + " changed nothing");
                }
                _log.Add("Do " + Description);
            }

            public void Undo()
            {
                if (Gone)
                {
                    throw new ObjectGoneException("The object of " + Description + " is gone.");
                }
                if (ThrowInUndo)
                {
                    throw new AGSEditorException("Undo of " + Description + " failed");
                }
                _log.Add("Undo " + Description);
            }
        }

        private List<string> _log;
        private CommandStack _stack;
        private int _changedCount;

        private static readonly ProjectDocument Dialog3 = ProjectDocument.Dialog(3);
        private static readonly ProjectDocument Room5 = ProjectDocument.Room(5);

        [SetUp]
        public void SetUp()
        {
            _log = new List<string>();
            _stack = new CommandStack();
            _changedCount = 0;
            _stack.Changed += (sender, e) =>
            {
                Assert.That(sender, Is.SameAs(_stack));
                _changedCount++;
            };
        }

        private RecordingCommand Command(string description, params ProjectDocument[] documents)
        {
            return new RecordingCommand(description, _log, documents);
        }

        private RecordingCommand Execute(string description, params ProjectDocument[] documents)
        {
            RecordingCommand command = Command(description, documents);
            _stack.Execute(command);
            return command;
        }

        private string[] DoneDescriptions()
        {
            return _stack.Done.Select(c => c.Description).ToArray();
        }

        [Test]
        public void ANewStackHasNothingUnsavedAndNothingToUndoOrRedo()
        {
            Assert.That(_stack.CanUndo, Is.False);
            Assert.That(_stack.CanRedo, Is.False);
            Assert.That(_stack.Done, Is.Empty);
            Assert.That(_stack.UnsavedDocuments, Is.Empty);
            Assert.That(_stack.IsUnsaved(ProjectDocument.Game), Is.False);
            Assert.That(_stack.IsUnsaved(Dialog3), Is.False);
        }

        [Test]
        public void ExecuteRunsDoOnceAndTheDocumentIsUnsaved()
        {
            RecordingCommand command = Execute("a", ProjectDocument.Game);

            Assert.That(_log, Is.EqualTo(new[] { "Do a" }));
            Assert.That(_stack.Done, Is.EqualTo(new[] { command }));
            Assert.That(_stack.CanUndo, Is.True);
            Assert.That(_stack.CanRedo, Is.False);
            Assert.That(_stack.IsUnsaved(ProjectDocument.Game), Is.True);
            Assert.That(_stack.UnsavedDocuments, Is.EqualTo(new[] { ProjectDocument.Game }));
        }

        [Test]
        public void ADoThatThrowsLeavesTheStackAsItWas()
        {
            Execute("a", ProjectDocument.Game);
            _stack.MarkSaved();
            Execute("b", Dialog3);
            _stack.Undo();
            _changedCount = 0;
            RecordingCommand failing = Command("c", Room5);
            failing.ThrowInDo = true;

            Assert.Throws<AGSEditorException>(() => _stack.Execute(failing));

            Assert.That(_changedCount, Is.EqualTo(0), "no Changed for a Do that throws");
            Assert.That(DoneDescriptions(), Is.EqualTo(new[] { "a" }));
            Assert.That(_stack.CanRedo, Is.True, "the redo tail stays");
            Assert.That(_stack.UnsavedDocuments, Is.Empty);
            Assert.That(_stack.IsUnsaved(Room5), Is.False);
            _stack.Redo();
            Assert.That(DoneDescriptions(), Is.EqualTo(new[] { "a", "b" }));
        }

        [Test]
        public void UndoAndRedoCallTheCommandAndMoveThroughDone()
        {
            Execute("a", ProjectDocument.Game);
            Execute("b", Dialog3);

            _stack.Undo();
            Assert.That(DoneDescriptions(), Is.EqualTo(new[] { "a" }));
            Assert.That(_stack.CanRedo, Is.True);
            _stack.Undo();
            Assert.That(DoneDescriptions(), Is.Empty);
            Assert.That(_stack.CanUndo, Is.False);
            _stack.Redo();
            Assert.That(DoneDescriptions(), Is.EqualTo(new[] { "a" }));
            _stack.Redo();
            Assert.That(DoneDescriptions(), Is.EqualTo(new[] { "a", "b" }));
            Assert.That(_stack.CanRedo, Is.False);

            Assert.That(_log, Is.EqualTo(new[] { "Do a", "Do b", "Undo b", "Undo a", "Do a", "Do b" }));
        }

        [Test]
        public void UndoBackToTheSavedPositionIsNotUnsavedAndBelowItIsAgain()
        {
            Execute("a", ProjectDocument.Game);
            _stack.MarkSaved();
            Execute("b", Dialog3);
            Assert.That(_stack.IsUnsaved(Dialog3), Is.True);
            Assert.That(_stack.IsUnsaved(ProjectDocument.Game), Is.False);

            _stack.Undo();
            Assert.That(_stack.UnsavedDocuments, Is.Empty, "back at the saved position");

            _stack.Undo();
            Assert.That(_stack.UnsavedDocuments, Is.EqualTo(new[] { ProjectDocument.Game }), "the command undone below the save names the game");
            Assert.That(_stack.IsUnsaved(Dialog3), Is.False);

            _stack.Redo();
            Assert.That(_stack.UnsavedDocuments, Is.Empty);
            _stack.Redo();
            Assert.That(_stack.UnsavedDocuments, Is.EqualTo(new[] { Dialog3 }));
        }

        [Test]
        public void ACommandMakesOnlyItsOwnDocumentsUnsaved()
        {
            Execute("dialog", Dialog3);
            Assert.That(_stack.IsUnsaved(Dialog3), Is.True);
            Assert.That(_stack.IsUnsaved(ProjectDocument.Game), Is.False, "a dialog's command does not touch Game.agf");
            Assert.That(_stack.IsUnsaved(ProjectDocument.Dialog(4)), Is.False);

            Execute("both", ProjectDocument.Game, Room5);
            Assert.That(_stack.IsUnsaved(ProjectDocument.Game), Is.True);
            Assert.That(_stack.IsUnsaved(Room5), Is.True);
            Assert.That(_stack.UnsavedDocuments, Is.EquivalentTo(new[] { Dialog3, ProjectDocument.Game, Room5 }));
        }

        [Test]
        public void MarkSavedInTheMiddleOfTheCommands()
        {
            Execute("a", ProjectDocument.Game);
            Execute("b", Dialog3);
            Execute("c", Room5);
            _stack.Undo();

            _stack.MarkSaved();

            Assert.That(_stack.UnsavedDocuments, Is.Empty);
            _stack.Redo();
            Assert.That(_stack.UnsavedDocuments, Is.EqualTo(new[] { Room5 }), "above the saved position");
            _stack.Undo();
            _stack.Undo();
            Assert.That(_stack.UnsavedDocuments, Is.EqualTo(new[] { Dialog3 }), "below the saved position");
        }

        // The saved state of the documents of the dropped commands cannot be reached again by undo or
        // redo: they stay unsaved until a save, whatever is undone
        [Test]
        public void TheDocumentsOfADroppedTailWithTheSavedPositionStayUnsaved()
        {
            Execute("a", ProjectDocument.Game);
            Execute("b", Dialog3);
            Execute("c", Room5);
            _stack.MarkSaved();
            _stack.Undo();
            _stack.Undo();

            Execute("d", ProjectDocument.Script("GlobalScript.asc"));

            Assert.That(DoneDescriptions(), Is.EqualTo(new[] { "a", "d" }));
            Assert.That(_stack.CanRedo, Is.False);
            Assert.That(_stack.UnsavedDocuments, Is.EquivalentTo(new[] { Dialog3, Room5, ProjectDocument.Script("GlobalScript.asc") }));

            _stack.Undo();
            Assert.That(_stack.UnsavedDocuments, Is.EquivalentTo(new[] { Dialog3, Room5 }), "still after the new command is undone");
            Assert.That(_stack.IsUnsaved(ProjectDocument.Game), Is.False);

            _stack.MarkSaved();
            Assert.That(_stack.UnsavedDocuments, Is.Empty);
            _stack.Redo();
            Assert.That(_stack.UnsavedDocuments, Is.EqualTo(new[] { ProjectDocument.Script("GlobalScript.asc") }));
        }

        [Test]
        public void ADroppedTailWithoutTheSavedPositionLosesNothing()
        {
            Execute("a", ProjectDocument.Game);
            _stack.MarkSaved();
            Execute("b", Dialog3);
            Execute("c", Room5);
            _stack.Undo();

            Execute("d", ProjectDocument.Room(6));

            Assert.That(DoneDescriptions(), Is.EqualTo(new[] { "a", "b", "d" }));
            Assert.That(_stack.UnsavedDocuments, Is.EquivalentTo(new[] { Dialog3, ProjectDocument.Room(6) }));
            Assert.That(_stack.IsUnsaved(Room5), Is.False, "c was undone before it was saved");
            _stack.Undo();
            _stack.Undo();
            Assert.That(_stack.UnsavedDocuments, Is.Empty);
        }

        [Test]
        public void ADroppedTailThatStartsAtTheSavedPositionLosesNothing()
        {
            Execute("a", ProjectDocument.Game);
            Execute("b", Dialog3);
            _stack.Undo();
            _stack.MarkSaved();

            Execute("c", Room5);

            Assert.That(_stack.UnsavedDocuments, Is.EqualTo(new[] { Room5 }));
            _stack.Undo();
            Assert.That(_stack.UnsavedDocuments, Is.Empty);
        }

        [Test]
        public void AnUndoThatThrowsLeavesThePosition()
        {
            Execute("a", ProjectDocument.Game);
            RecordingCommand b = Execute("b", Dialog3);
            b.ThrowInUndo = true;
            _changedCount = 0;

            Assert.Throws<AGSEditorException>(() => _stack.Undo());

            Assert.That(DoneDescriptions(), Is.EqualTo(new[] { "a", "b" }));
            Assert.That(_stack.CanRedo, Is.False);
            Assert.That(_changedCount, Is.EqualTo(0));
        }

        [Test]
        public void ARedoThatThrowsLeavesThePosition()
        {
            Execute("a", ProjectDocument.Game);
            RecordingCommand b = Execute("b", Dialog3);
            _stack.Undo();
            b.ThrowInDo = true;
            _changedCount = 0;

            Assert.Throws<AGSEditorException>(() => _stack.Redo());

            Assert.That(DoneDescriptions(), Is.EqualTo(new[] { "a" }));
            Assert.That(_stack.CanRedo, Is.True);
            Assert.That(_changedCount, Is.EqualTo(0));
        }

        // A command whose object is no longer in the game can never run again: its undo cuts the history as
        // ForgetHistory does (every command and the redo tail go, what was unsaved stays unsaved) and the error
        // says both; nothing runs
        [Test]
        public void AnUndoOfACommandWhoseObjectIsGoneCutsTheHistory()
        {
            Execute("a", ProjectDocument.Game);
            _stack.MarkSaved();
            RecordingCommand b = Execute("b", Dialog3);
            Execute("c", Room5);
            _stack.Undo();
            b.Gone = true;
            _changedCount = 0;
            _log.Clear();

            AGSEditorException error = Assert.Throws<AGSEditorException>(() => _stack.Undo());

            Assert.That(error.Message, Is.EqualTo("The object of b is gone. " + CommandStack.HISTORY_CUT));
            Assert.That(_stack.Done, Is.Empty);
            Assert.That(_stack.CanUndo, Is.False);
            Assert.That(_stack.CanRedo, Is.False, "the redo tail too");
            Assert.That(_stack.UnsavedDocuments, Is.EquivalentTo(new[] { Dialog3 }));
            Assert.That(_changedCount, Is.EqualTo(1));
            Assert.That(_log, Is.Empty);
        }

        [Test]
        public void ARedoOfACommandWhoseObjectIsGoneCutsTheHistory()
        {
            Execute("a", ProjectDocument.Game);
            RecordingCommand b = Execute("b", Dialog3);
            _stack.MarkSaved();
            _stack.Undo();
            b.Gone = true;
            _changedCount = 0;

            AGSEditorException error = Assert.Throws<AGSEditorException>(() => _stack.Redo());

            Assert.That(error.Message, Does.StartWith("The object of b is gone.").And.EndWith(CommandStack.HISTORY_CUT));
            Assert.That(_stack.CanUndo, Is.False);
            Assert.That(_stack.CanRedo, Is.False);
            Assert.That(_stack.UnsavedDocuments, Is.EquivalentTo(new[] { Dialog3 }), "the undo after the save");
            Assert.That(_changedCount, Is.EqualTo(1));
        }

        [Test]
        public void UndoOrRedoWithNothingToDoThrows()
        {
            Assert.Throws<InvalidOperationException>(() => _stack.Undo());
            Assert.Throws<InvalidOperationException>(() => _stack.Redo());

            Execute("a", ProjectDocument.Game);
            Assert.Throws<InvalidOperationException>(() => _stack.Redo());
            _stack.Undo();
            Assert.Throws<InvalidOperationException>(() => _stack.Undo());

            Assert.That(_log, Is.EqualTo(new[] { "Do a", "Undo a" }));
        }

        [Test]
        public void ClearForgetsTheCommandsAndTheUnsavedDocuments()
        {
            Execute("a", ProjectDocument.Game);
            Execute("b", Dialog3);
            _stack.MarkSaved();
            _stack.Undo();
            _stack.Undo();
            Execute("c", Room5);

            _stack.Clear();

            Assert.That(_stack.Done, Is.Empty);
            Assert.That(_stack.CanUndo, Is.False);
            Assert.That(_stack.CanRedo, Is.False);
            Assert.That(_stack.UnsavedDocuments, Is.Empty, "the lost documents too");
            Execute("d", ProjectDocument.Game);
            _stack.Undo();
            Assert.That(_stack.UnsavedDocuments, Is.Empty, "the saved position is the start");
        }

        // A room dropped from memory (abandoned, or read again from its file): its commands hold objects that
        // are gone, so every command and the redo tail go; the documents that were unsaved stay unsaved, but
        // the dropped one, whose memory is its file again
        [Test]
        public void ForgetHistoryDropsTheCommandsAndKeepsWhatWasUnsaved()
        {
            Execute("a", ProjectDocument.Game);
            Execute("b", Room5);
            _stack.MarkSaved();
            Execute("c", Dialog3);
            Execute("d", Room5);
            Execute("e", ProjectDocument.Script("GlobalScript.asc"));
            _stack.Undo();
            _changedCount = 0;

            _stack.ForgetHistory(Room5);

            Assert.That(_stack.Done, Is.Empty);
            Assert.That(_stack.CanUndo, Is.False);
            Assert.That(_stack.CanRedo, Is.False, "the redo tail too");
            Assert.That(_stack.UnsavedDocuments, Is.EquivalentTo(new[] { Dialog3 }));
            Assert.That(_stack.IsUnsaved(Room5), Is.False);
            Assert.That(_changedCount, Is.EqualTo(1));
            Assert.That(_log, Is.EqualTo(new[] { "Do a", "Do b", "Do c", "Do d", "Do e", "Undo e" }), "nothing runs");
            _stack.MarkSaved();
            Assert.That(_stack.UnsavedDocuments, Is.Empty);
        }

        [Test]
        public void ForgetHistoryOfADocumentThatOnlyTheSavedStateNamesKeepsTheCommandsUnsaved()
        {
            Execute("a", ProjectDocument.Game);
            Execute("b", Room5);
            _stack.MarkSaved();
            _stack.Undo();
            _stack.Undo();

            _stack.ForgetHistory(Room5);

            Assert.That(_stack.Done, Is.Empty);
            Assert.That(_stack.UnsavedDocuments, Is.EquivalentTo(new[] { ProjectDocument.Game }), "undone after the save");
        }

        // No command names the document: the history stays; a document lost before is current again
        [Test]
        public void ForgetHistoryOfADocumentThatNoCommandNamesKeepsTheHistory()
        {
            Execute("b", Room5);
            _stack.MarkSaved();
            _stack.Undo();
            Execute("c", ProjectDocument.Game);
            Assert.That(_stack.UnsavedDocuments, Is.EquivalentTo(new[] { Room5, ProjectDocument.Game }), "b's room is lost");

            _stack.ForgetHistory(Room5);

            Assert.That(DoneDescriptions(), Is.EqualTo(new[] { "c" }));
            Assert.That(_stack.UnsavedDocuments, Is.EqualTo(new[] { ProjectDocument.Game }));
            _stack.Undo();
            Assert.That(_stack.UnsavedDocuments, Is.Empty);
        }

        [Test]
        public void ChangedIsRaisedOncePerChange()
        {
            Execute("a", ProjectDocument.Game);
            Assert.That(_changedCount, Is.EqualTo(1), "Execute");
            _stack.Undo();
            Assert.That(_changedCount, Is.EqualTo(2), "Undo");
            _stack.Redo();
            Assert.That(_changedCount, Is.EqualTo(3), "Redo");
            _stack.MarkSaved();
            Assert.That(_changedCount, Is.EqualTo(4), "MarkSaved");
            _stack.Clear();
            Assert.That(_changedCount, Is.EqualTo(5), "Clear");

            RecordingCommand failing = Command("b", Dialog3);
            failing.ThrowInDo = true;
            Assert.Throws<AGSEditorException>(() => _stack.Execute(failing));
            Assert.That(_changedCount, Is.EqualTo(5), "a Do that throws");
        }

        [Test]
        public void UnsavedDocumentsListsEachDocumentOnce()
        {
            Execute("a", ProjectDocument.Game, Dialog3);
            Execute("b", Dialog3, ProjectDocument.Game);
            Execute("c", ProjectDocument.Dialog(3));
            Execute("d", ProjectDocument.Script("GlobalScript.asc"));
            Execute("e", ProjectDocument.Script("globalscript.ASC"));

            Assert.That(_stack.UnsavedDocuments.Count(), Is.EqualTo(3));
            Assert.That(_stack.UnsavedDocuments, Is.EquivalentTo(new[] { ProjectDocument.Game, Dialog3, ProjectDocument.Script("GlobalScript.asc") }));

            _stack.MarkSaved();
            _stack.Undo();
            _stack.Undo();
            _stack.Undo();
            _stack.Undo();
            Execute("f", Dialog3);
            Assert.That(_stack.UnsavedDocuments.Count(), Is.EqualTo(3), "a document both lost and in a command");
            Assert.That(_stack.UnsavedDocuments, Is.EquivalentTo(new[] { ProjectDocument.Game, Dialog3, ProjectDocument.Script("GlobalScript.asc") }));
        }

        [Test]
        public void ANullCommandIsRefused()
        {
            Assert.Throws<ArgumentNullException>(() => _stack.Execute(null));
            Assert.That(_changedCount, Is.EqualTo(0));
        }

        // What ran, for the editor to show what a command changed: the command and whether it was
        // taken back, raised before Changed
        [Test]
        public void CommandRunTellsWhatRanAndWhetherItWasTakenBack()
        {
            var events = new List<string>();
            _stack.CommandRun += (sender, e) =>
            {
                Assert.That(sender, Is.SameAs(_stack));
                events.Add((e.Undone ? "undone " : "done ") + e.Command.Description);
            };
            _stack.Changed += (sender, e) => events.Add("changed");

            Execute("a", ProjectDocument.Game);
            _stack.Undo();
            _stack.Redo();
            _stack.MarkSaved();
            _stack.Clear();
            RecordingCommand failing = Command("b", Dialog3);
            failing.ThrowInDo = true;
            Assert.Throws<AGSEditorException>(() => _stack.Execute(failing));
            Execute("c", Room5).ThrowInUndo = true;
            Assert.Throws<AGSEditorException>(() => _stack.Undo());

            Assert.That(events, Is.EqualTo(new[] { "done a", "changed", "undone a", "changed", "done a", "changed", "changed", "changed",
                "done c", "changed" }), "nothing for MarkSaved, Clear, a Do or an Undo that throws");
        }

        [Test]
        public void CommandRunCarriesTheCommandItself()
        {
            IProjectCommand seen = null;
            _stack.CommandRun += (sender, e) => seen = e.Command;

            RecordingCommand a = Execute("a", ProjectDocument.Game);

            Assert.That(seen, Is.SameAs(a));
        }

        // The File menu's Undo and Redo (UndoRedoMenuItems): plain and disabled without a command, the description
        // of the command that each would run, which a refused undo leaves as it was
        [Test]
        public void TheMenuItemsFollowTheStack()
        {
            var items = new UndoRedoMenuItems(_stack);
            Assert.That(new[] { items.UndoText, items.RedoText }, Is.EqualTo(new[] { "Undo", "Redo" }));
            Assert.That(new[] { items.UndoEnabled, items.RedoEnabled }, Is.EqualTo(new[] { false, false }));

            Execute("Set Characters/cOne AnimationDelay to 5", ProjectDocument.Game);
            RecordingCommand second = Execute("Set Rooms/1 Description to Hall", Room5);
            items = new UndoRedoMenuItems(_stack);
            Assert.That(items.UndoText, Is.EqualTo("Undo: Set Rooms/1 Description to Hall"));
            Assert.That(items.UndoEnabled, Is.True);
            Assert.That(new[] { items.RedoText }, Is.EqualTo(new[] { "Redo" }));
            Assert.That(items.RedoEnabled, Is.False);

            _stack.Undo();
            items = new UndoRedoMenuItems(_stack);
            Assert.That(items.UndoText, Is.EqualTo("Undo: Set Characters/cOne AnimationDelay to 5"));
            Assert.That(items.RedoText, Is.EqualTo("Redo: Set Rooms/1 Description to Hall"));
            Assert.That(items.UndoEnabled && items.RedoEnabled, Is.True);

            _stack.Undo();
            items = new UndoRedoMenuItems(_stack);
            Assert.That(items.UndoText, Is.EqualTo("Undo"));
            Assert.That(items.UndoEnabled, Is.False);
            Assert.That(items.RedoText, Is.EqualTo("Redo: Set Characters/cOne AnimationDelay to 5"));

            _stack.Redo();
            second.ThrowInDo = true;
            Assert.Throws<AGSEditorException>(() => _stack.Redo());
            Assert.That(new UndoRedoMenuItems(_stack).RedoText, Is.EqualTo("Redo: Set Rooms/1 Description to Hall"), "a refused redo leaves it");
        }
    }
}
