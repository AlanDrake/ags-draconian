using AGS.Types;
using System;
using System.Collections.Generic;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// The project's commands with undo and redo, and which documents differ from their files: those
    /// that the commands between the current position and the position of the last save name, and
    /// those whose saved state no undo or redo reaches any more. For the UI thread only; the number of
    /// commands has no limit.
    /// </summary>
    public sealed class CommandStack
    {
        /// <summary>
        /// What the error of an undo or redo says after the command's own words, when the history was cut for it.
        /// </summary>
        public const string HISTORY_CUT = "The undo history was cut: the changes made so far stay; they can no longer be undone or redone.";

        private readonly List<IProjectCommand> _commands = new List<IProjectCommand>();
        // The count of the commands done
        private int _position;
        // The position at the last save
        private int _savedPosition;
        // The documents of the commands that an execute dropped from the redo tail while the saved
        // position lay in it: their saved state cannot be reached again until the next save
        private readonly HashSet<ProjectDocument> _lost = new HashSet<ProjectDocument>();

        /// <summary>
        /// Raised after every change of the commands, the position or the saved position.
        /// </summary>
        public event EventHandler Changed;

        /// <summary>
        /// Raised after a command ran: done by Execute or Redo, or taken back by Undo; before Changed.
        /// </summary>
        public event EventHandler<CommandRunEventArgs> CommandRun;

        /// <summary>
        /// Raised when every command went (Clear, a history cut), before Changed: no undo reaches what a command kept,
        /// such as the files that a save removed and keeps aside (ProjectFileChanges.ReleaseHeld).
        /// </summary>
        public event EventHandler HistoryForgotten;

        public bool CanUndo
        {
            get { return _position > 0; }
        }

        public bool CanRedo
        {
            get { return _position < _commands.Count; }
        }

        /// <summary>
        /// The command that Redo would do; null when there is none.
        /// </summary>
        public IProjectCommand NextRedo
        {
            get { return CanRedo ? _commands[_position] : null; }
        }

        /// <summary>
        /// The change log: the commands up to the position, the first done first.
        /// </summary>
        public IReadOnlyList<IProjectCommand> Done
        {
            get { return _commands.Take(_position).ToList().AsReadOnly(); }
        }

        /// <summary>
        /// Runs the command's Do, then puts the command on the stack in place of the commands undone,
        /// which can no longer be redone. When Do throws, the stack is left as it was: also with a
        /// NothingChangedException, from a command that found nothing changed.
        /// </summary>
        public void Execute(IProjectCommand command)
        {
            if (command == null)
            {
                throw new ArgumentNullException("command");
            }

            command.Do();

            if (_position < _commands.Count)
            {
                if (_savedPosition > _position)
                {
                    for (int i = _position; i < _savedPosition; i++)
                    {
                        _lost.UnionWith(_commands[i].Documents);
                    }
                    _savedPosition = _position;
                }
                _commands.RemoveRange(_position, _commands.Count - _position);
            }
            _commands.Add(command);
            _position++;
            OnCommandRun(command, false);
            OnChanged();
        }

        /// <summary>
        /// Runs the Undo of the last command done. When it throws, the position stays; but an
        /// ObjectGoneException (the game no longer holds an object of the command, which can never run
        /// again) cuts the history as ForgetHistory does, and goes on as an AGSEditorException that says so.
        /// Throws an InvalidOperationException when there is no command to undo.
        /// </summary>
        public void Undo()
        {
            if (!CanUndo)
            {
                throw new InvalidOperationException("There is no change to undo.");
            }

            IProjectCommand command = _commands[_position - 1];
            try
            {
                command.Undo();
            }
            catch (ObjectGoneException ex)
            {
                throw CutHistoryFor(ex);
            }
            _position--;
            OnCommandRun(command, true);
            OnChanged();
        }

        /// <summary>
        /// Runs the Do of the first command undone. When it throws, the position stays; an
        /// ObjectGoneException cuts the history, as in Undo. Throws an InvalidOperationException when there
        /// is no command to redo.
        /// </summary>
        public void Redo()
        {
            if (!CanRedo)
            {
                throw new InvalidOperationException("There is no change to redo.");
            }

            IProjectCommand command = _commands[_position];
            try
            {
                command.Do();
            }
            catch (ObjectGoneException ex)
            {
                throw CutHistoryFor(ex);
            }
            _position++;
            OnCommandRun(command, false);
            OnChanged();
        }

        /// <summary>
        /// The project's files hold the state at the position (ProjectFile.Save, after a save that
        /// succeeded).
        /// </summary>
        public void MarkSaved()
        {
            _savedPosition = _position;
            _lost.Clear();
            OnChanged();
        }

        /// <summary>
        /// Forgets every command, for a game that was loaded: its files hold its state.
        /// </summary>
        public void Clear()
        {
            _commands.Clear();
            _position = 0;
            _savedPosition = 0;
            _lost.Clear();
            OnHistoryForgotten();
            OnChanged();
        }

        /// <summary>
        /// The document was dropped from memory and is its file again (a room abandoned without a save, or
        /// read again after another program changed it): when a command names it, every command goes, the
        /// redo tail too, since they hold objects that are gone; the documents that were unsaved stay
        /// unsaved, but this one. When no command names it, the commands stay and only this document is no
        /// longer unsaved. Returns whether the commands went.
        /// </summary>
        public bool ForgetHistory(ProjectDocument document)
        {
            bool cut = _commands.Any(c => c.Documents.Contains(document));
            if (cut)
            {
                CutHistory();
            }
            _lost.Remove(document);
            OnChanged();
            return cut;
        }

        // Every command goes, the redo tail too; the documents that were unsaved stay unsaved
        private void CutHistory()
        {
            var unsaved = new HashSet<ProjectDocument>(UnsavedDocuments);
            _commands.Clear();
            _position = 0;
            _savedPosition = 0;
            _lost.Clear();
            _lost.UnionWith(unsaved);
            OnHistoryForgotten();
        }

        // The history cut for a command whose object is gone, and the error that says both
        private AGSEditorException CutHistoryFor(ObjectGoneException ex)
        {
            CutHistory();
            OnChanged();
            return new AGSEditorException(ex.Message + " " + HISTORY_CUT, ex);
        }

        public bool IsUnsaved(ProjectDocument document)
        {
            return _lost.Contains(document) || CommandsSinceSave().Any(c => c.Documents.Contains(document));
        }

        /// <summary>
        /// The documents that differ from their files, each once.
        /// </summary>
        public IEnumerable<ProjectDocument> UnsavedDocuments
        {
            get
            {
                var documents = new HashSet<ProjectDocument>(_lost);
                foreach (IProjectCommand command in CommandsSinceSave())
                {
                    documents.UnionWith(command.Documents);
                }
                return documents.ToList();
            }
        }

        // The commands between the position and the saved position, which a save has not written or
        // which were undone after it
        private IEnumerable<IProjectCommand> CommandsSinceSave()
        {
            int from = Math.Min(_position, _savedPosition);
            int to = Math.Max(_position, _savedPosition);
            return _commands.Skip(from).Take(to - from);
        }

        private void OnCommandRun(IProjectCommand command, bool undone)
        {
            EventHandler<CommandRunEventArgs> commandRun = CommandRun;
            if (commandRun != null)
            {
                commandRun(this, new CommandRunEventArgs(command, undone));
            }
        }

        private void OnHistoryForgotten()
        {
            EventHandler forgotten = HistoryForgotten;
            if (forgotten != null)
            {
                forgotten(this, EventArgs.Empty);
            }
        }

        private void OnChanged()
        {
            EventHandler changed = Changed;
            if (changed != null)
            {
                changed(this, EventArgs.Empty);
            }
        }
    }
}
