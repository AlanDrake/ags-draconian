using AGS.Types;

namespace AGS.Editor
{
    /// <summary>
    /// What the editor's logic asks of the user while it works: to read a message, or to answer a
    /// yes/no question. The front end shows them (in console mode it prints them and answers yes).
    /// </summary>
    public interface IUserMessages
    {
        void ShowMessage(string message, MessageBoxIconType icon);

        /// <summary>
        /// Asks a yes/no question; returns true for yes.
        /// </summary>
        bool Confirm(string message, MessageBoxIconType icon);
    }
}
