using System.Collections.Generic;
using System.Threading.Tasks;

namespace AGS.Editor.ViewModels
{
    /// <summary>
    /// The program's messages and questions to the user, the one way a view model opens a window: the main window's
    /// implementation shows a dialog (Views/WindowDialogs), a test's records what it was told.
    /// </summary>
    public interface IUserDialogs
    {
        Task ShowMessage(string text);

        /// <summary>
        /// The choice the user made, one of choices; null when the question was closed without one.
        /// </summary>
        Task<string> Ask(string text, IReadOnlyList<string> choices);
    }

    /// <summary>
    /// A message or a question as its window shows it: the text and a button for each choice.
    /// </summary>
    public sealed class MessageViewModel
    {
        public const string OK = "OK";

        public MessageViewModel(string text, IReadOnlyList<string> choices)
        {
            Text = text;
            Choices = choices;
        }

        public string Text { get; }

        public IReadOnlyList<string> Choices { get; }
    }
}
