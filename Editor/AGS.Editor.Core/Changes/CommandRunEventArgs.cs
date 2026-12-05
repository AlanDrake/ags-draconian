using System;

namespace AGS.Editor
{
    /// <summary>
    /// A command that ran on a CommandStack (CommandStack.CommandRun), and whether it was taken back.
    /// </summary>
    public sealed class CommandRunEventArgs : EventArgs
    {
        public CommandRunEventArgs(IProjectCommand command, bool undone)
        {
            Command = command;
            Undone = undone;
        }

        public IProjectCommand Command { get; }

        /// <summary>
        /// Undo ran the command's Undo; false for Execute and Redo, which ran its Do.
        /// </summary>
        public bool Undone { get; }
    }
}
