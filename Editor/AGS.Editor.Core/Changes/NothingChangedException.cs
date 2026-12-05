using AGS.Types;

namespace AGS.Editor
{
    /// <summary>
    /// A command's Do found that it changed nothing (a setter kept every old value) and took back what
    /// it wrote: CommandStack.Execute lets it through with the stack as it was.
    /// </summary>
    public sealed class NothingChangedException : AGSEditorException
    {
        public NothingChangedException(string message)
            : base(message)
        {
        }
    }
}
