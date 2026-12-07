using AGS.Types;

namespace AGS.Editor
{
    /// <summary>
    /// A command's Undo, or its Do at a redo, found that the game no longer holds an object the command
    /// changed (deleted or replaced in the editor's window since) and wrote nothing: the command can never
    /// run again, and CommandStack.Undo and Redo cut the history for it.
    /// </summary>
    public sealed class ObjectGoneException : AGSEditorException
    {
        public ObjectGoneException(string message)
            : base(message)
        {
        }
    }
}
