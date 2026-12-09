using System;
using System.Collections.Generic;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// Several commands as one step of the stack (an edit of several objects at once): Do runs them in
    /// order, Undo takes them back in reverse.
    /// </summary>
    public sealed class CommandGroup : IProjectCommand
    {
        private readonly IProjectCommand[] _commands;
        // The members that the last Do did; null before the first
        private List<IProjectCommand> _done;

        public CommandGroup(string description, IEnumerable<IProjectCommand> commands)
        {
            if (commands == null)
            {
                throw new ArgumentNullException("commands");
            }
            _commands = commands.ToArray();
            if (_commands.Length == 0 || _commands.Contains(null))
            {
                throw new ArgumentException("A group needs commands, and no null among them.", "commands");
            }
            Description = description;
        }

        public string Description { get; }

        public IReadOnlyList<IProjectCommand> Commands
        {
            get { return _commands; }
        }

        // Those of the members that the last Do did (all before the first), each once
        public IReadOnlyList<ProjectDocument> Documents
        {
            get { return (_done ?? (IEnumerable<IProjectCommand>)_commands).SelectMany(c => c.Documents).Distinct().ToList().AsReadOnly(); }
        }

        /// <summary>
        /// Runs the members in order; a member that throws a NothingChangedException is left out, and when every
        /// member is, the group throws one. When a member throws anything else, the members done are taken back in
        /// reverse and the exception goes on: the group has changed nothing. Should a take-back throw too, the
        /// group throws an ObjectGoneException, so that a redo of the stack cuts the history.
        /// </summary>
        public void Do()
        {
            var done = new List<IProjectCommand>();
            foreach (IProjectCommand command in _commands)
            {
                try
                {
                    command.Do();
                    done.Add(command);
                }
                catch (NothingChangedException)
                {
                    // The member took back what it wrote: it is left out of the group's step
                    continue;
                }
                catch (Exception ex)
                {
                    Restore(done.AsEnumerable().Reverse(), c => c.Undo(), ex);
                    throw;
                }
            }
            if (done.Count == 0)
            {
                throw new NothingChangedException("No change of \"" + Description + "\" changed anything.");
            }
            _done = done;
        }

        /// <summary>
        /// Takes back in reverse the members that Do did. When a member throws, the members already taken back are
        /// done again and the exception goes on: the group stays done (an ObjectGoneException of a member: the stack
        /// cuts its history, the changes stay). Should a member done again throw too, the group throws an
        /// ObjectGoneException, so that the stack cuts the history.
        /// </summary>
        public void Undo()
        {
            if (_done == null)
            {
                throw new InvalidOperationException("The group was not done.");
            }
            var undone = new List<IProjectCommand>();
            foreach (IProjectCommand command in _done.AsEnumerable().Reverse())
            {
                try
                {
                    command.Undo();
                    undone.Add(command);
                }
                catch (Exception ex)
                {
                    Restore(undone.AsEnumerable().Reverse(), c => c.Do(), ex);
                    throw;
                }
            }
        }

        // Runs the action on each command to put back the state before the failed member; when that fails too,
        // no state of the stack holds the game any more
        private void Restore(IEnumerable<IProjectCommand> commands, Action<IProjectCommand> action, Exception failure)
        {
            foreach (IProjectCommand command in commands.ToList())
            {
                try
                {
                    action(command);
                }
                catch (Exception ex)
                {
                    throw new ObjectGoneException(failure.Message + " Putting back the other changes of \"" + Description +
                        "\" failed too: " + ex.Message);
                }
            }
        }
    }
}
