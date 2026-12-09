using AGS.Types;
using NUnit.Framework;
using System.Collections.Generic;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// A group of commands as one step of the stack (CommandGroup): the order of Do and Undo, a member that
    /// changes nothing, a member that fails in Do or in Undo and what the stack holds then, and the documents.
    /// </summary>
    [TestFixture]
    public class CommandGroupTests
    {
        private List<string> _log;
        private CommandStack _stack;
        private CommandStackTests.RecordingCommand _a;
        private CommandStackTests.RecordingCommand _b;
        private CommandStackTests.RecordingCommand _c;
        private CommandGroup _group;

        [SetUp]
        public void SetUp()
        {
            _log = new List<string>();
            _stack = new CommandStack();
            _a = new CommandStackTests.RecordingCommand("a", _log, ProjectDocument.Game);
            _b = new CommandStackTests.RecordingCommand("b", _log, ProjectDocument.Room(1));
            _c = new CommandStackTests.RecordingCommand("c", _log, ProjectDocument.Game, ProjectDocument.Room(2));
            _group = new CommandGroup("Set Name of 3 objects", new IProjectCommand[] { _a, _b, _c });
        }

        [Test]
        public void TheMembersAreDoneInOrderAndUndoneInReverseAsOneStep()
        {
            _stack.Execute(_group);
            _stack.Undo();
            _stack.Redo();

            Assert.That(_log, Is.EqualTo(new[] { "Do a", "Do b", "Do c", "Undo c", "Undo b", "Undo a", "Do a", "Do b", "Do c" }));
            Assert.That(_stack.Done, Is.EqualTo(new[] { _group }));
            Assert.That(_group.Documents, Is.EqualTo(new[] { ProjectDocument.Game, ProjectDocument.Room(1), ProjectDocument.Room(2) }));
            Assert.That(_stack.UnsavedDocuments, Is.EquivalentTo(_group.Documents));
        }

        // A member whose value was its own already changes nothing and is left out, of the undo and of the documents
        [Test]
        public void AMemberThatChangesNothingIsLeftOut()
        {
            _b.NothingChanged = true;

            _stack.Execute(_group);
            _stack.Undo();

            Assert.That(_log, Is.EqualTo(new[] { "Do a", "Do c", "Undo c", "Undo a" }));
            Assert.That(_group.Documents, Is.EqualTo(new[] { ProjectDocument.Game, ProjectDocument.Room(2) }));
        }

        [Test]
        public void AGroupWhereNothingChangedLeavesTheStackAsItWas()
        {
            _a.NothingChanged = true;
            _b.NothingChanged = true;
            _c.NothingChanged = true;

            Assert.Throws<NothingChangedException>(() => _stack.Execute(_group));
            Assert.That(_stack.CanUndo, Is.False);
            Assert.That(_log, Is.Empty);
        }

        // A member that fails: those done before it are taken back, the error goes on and the stack is as it was
        [Test]
        public void AMemberThatFailsInDoTakesTheOthersBack()
        {
            _c.ThrowInDo = true;

            string message = Assert.Throws<AGSEditorException>(() => _stack.Execute(_group)).Message;

            Assert.That(message, Is.EqualTo("Do of c failed"));
            Assert.That(_log, Is.EqualTo(new[] { "Do a", "Do b", "Undo b", "Undo a" }));
            Assert.That(_stack.CanUndo, Is.False);
            Assert.That(_stack.UnsavedDocuments, Is.Empty);
        }

        // A member that fails in Undo: those taken back before it are done again, so that the group is done whole
        // and the stack keeps it at its place, to be undone again
        [Test]
        public void AMemberThatFailsInUndoLeavesTheGroupDone()
        {
            _stack.Execute(_group);
            _a.ThrowInUndo = true;
            _log.Clear();

            Assert.Throws<AGSEditorException>(() => _stack.Undo());

            Assert.That(_log, Is.EqualTo(new[] { "Undo c", "Undo b", "Do b", "Do c" }));
            Assert.That(_stack.Done, Is.EqualTo(new[] { _group }), "the position stays");
            _a.ThrowInUndo = false;
            _stack.Undo();
            Assert.That(_stack.CanUndo, Is.False);
        }

        // A member whose object is gone: the group is done whole again and the stack cuts its history, as for one command
        [Test]
        public void AMemberWhoseObjectIsGoneCutsTheHistoryWithTheGroupDone()
        {
            _stack.Execute(_group);
            _b.Gone = true;
            _log.Clear();

            string message = Assert.Throws<AGSEditorException>(() => _stack.Undo()).Message;

            Assert.That(message, Does.EndWith(CommandStack.HISTORY_CUT));
            Assert.That(_log, Is.EqualTo(new[] { "Undo c", "Do c" }));
            Assert.That(_stack.CanUndo || _stack.CanRedo, Is.False);
            Assert.That(_stack.UnsavedDocuments, Is.EquivalentTo(_group.Documents), "the changes stay unsaved");
        }

        // When the group cannot be done whole again either, no position of the stack holds the game: the history is cut
        [Test]
        public void AFailureWhileTheGroupIsPutBackCutsTheHistory()
        {
            _stack.Execute(_group);
            _a.ThrowInUndo = true;
            _c.ThrowInDo = true;
            _log.Clear();

            string message = Assert.Throws<AGSEditorException>(() => _stack.Undo()).Message;

            Assert.That(message, Does.StartWith("Undo of a failed").And.Contain("Do of c failed").And.EndWith(CommandStack.HISTORY_CUT));
            Assert.That(_log, Is.EqualTo(new[] { "Undo c", "Undo b", "Do b" }));
            Assert.That(_stack.CanUndo || _stack.CanRedo, Is.False);
        }
    }
}
