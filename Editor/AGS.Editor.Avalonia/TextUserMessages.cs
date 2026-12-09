using System.IO;
using AGS.Types;

namespace AGS.Editor
{
    /// <summary>
    /// The core's messages and questions written as text: each message on its own line, a question too, answered yes
    /// as the WinForms editor's batch mode answers it (GUIController.ShowQuestion in console mode), with the answer
    /// below it.
    /// </summary>
    public sealed class TextUserMessages : IUserMessages
    {
        private readonly TextWriter _writer;

        public TextUserMessages(TextWriter writer)
        {
            _writer = writer;
        }

        public void ShowMessage(string message, MessageBoxIconType icon)
        {
            _writer.WriteLine(message);
        }

        public bool Confirm(string message, MessageBoxIconType icon)
        {
            _writer.WriteLine(message);
            _writer.WriteLine("\t- Yes");
            return true;
        }
    }
}
