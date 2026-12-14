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

        /// <summary>
        /// A line of text the user typed after the text, the value given at first; null when the question was closed
        /// without one (a dialogs' object without prompts answers so).
        /// </summary>
        Task<string> Prompt(string text, string value)
        {
            return Task.FromResult<string>(null);
        }

        /// <summary>
        /// The files the user chose to open, several allowed, of the patterns ("*.ogg") under the filter's name; empty when
        /// the dialog was closed without a choice (a dialogs' object without file dialogs answers so).
        /// </summary>
        Task<IReadOnlyList<string>> OpenFiles(string title, string filterName, IReadOnlyList<string> patterns)
        {
            return Task.FromResult<IReadOnlyList<string>>(new string[0]);
        }

        /// <summary>
        /// The file the user chose to save to, of the patterns under the filter's name, suggested the name given; null when
        /// the dialog was closed without a choice (a dialogs' object without file dialogs answers so).
        /// </summary>
        Task<string> SaveFile(string title, string filterName, IReadOnlyList<string> patterns, string suggestedName)
        {
            return Task.FromResult<string>(null);
        }

        /// <summary>
        /// Puts the text on the clipboard (the window's); a dialogs' object without one does nothing.
        /// </summary>
        Task SetClipboardText(string text)
        {
            return Task.CompletedTask;
        }

        /// <summary>
        /// A dialog is open (an MCP server call is refused meanwhile); a dialogs' object that opens none says no.
        /// </summary>
        bool IsShowing
        {
            get { return false; }
        }
    }

    /// <summary>
    /// A prompt as its window shows it: the text and the value the user changes.
    /// </summary>
    public sealed class PromptViewModel
    {
        public PromptViewModel(string text, string value)
        {
            Text = text;
            Value = value;
        }

        public string Text { get; }

        public string Value { get; set; }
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
