using System.Collections.Generic;

namespace AGS.Editor
{
    /// <summary>
    /// The texts and states of the Undo and Redo items of the editor's File menu, from the stack: "Undo: " and
    /// the description of the command that Undo would take back, "Redo: " and that of the command that Redo
    /// would make again; the plain "Undo" and "Redo", disabled, when there is none.
    /// </summary>
    public sealed class UndoRedoMenuItems
    {
        public const string UNDO = "Undo";
        public const string REDO = "Redo";

        public UndoRedoMenuItems(CommandStack changes)
        {
            IReadOnlyList<IProjectCommand> done = changes.Done;
            UndoEnabled = done.Count > 0;
            UndoText = UndoEnabled ? UNDO + ": " + done[done.Count - 1].Description : UNDO;
            RedoEnabled = changes.NextRedo != null;
            RedoText = RedoEnabled ? REDO + ": " + changes.NextRedo.Description : REDO;
        }

        public string UndoText { get; }

        public bool UndoEnabled { get; }

        public string RedoText { get; }

        public bool RedoEnabled { get; }
    }
}
