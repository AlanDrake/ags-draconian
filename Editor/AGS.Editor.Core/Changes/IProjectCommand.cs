using System.Collections.Generic;

namespace AGS.Editor
{
    /// <summary>
    /// A change of the project that can be undone, run through a CommandStack.
    /// </summary>
    public interface IProjectCommand
    {
        /// <summary>
        /// What the command does, for the change log ("Set cEgo.SpeechColor to 14").
        /// </summary>
        string Description { get; }

        /// <summary>
        /// The documents whose files a save must write for the change.
        /// </summary>
        IReadOnlyList<ProjectDocument> Documents { get; }

        /// <summary>
        /// Makes the change; throws an AGSEditorException when it cannot, and then has changed nothing.
        /// </summary>
        void Do();

        /// <summary>
        /// Takes back the change that Do made.
        /// </summary>
        void Undo();
    }
}
