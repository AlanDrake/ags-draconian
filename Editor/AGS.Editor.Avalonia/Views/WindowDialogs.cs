using System.Collections.Generic;
using System.Threading.Tasks;
using AGS.Editor.ViewModels;
using Avalonia.Controls;

namespace AGS.Editor.Views
{
    /// <summary>
    /// The program's messages and questions as dialogs over its main window (MessageWindow).
    /// </summary>
    public sealed class WindowDialogs : IUserDialogs
    {
        private readonly Window _owner;

        public WindowDialogs(Window owner)
        {
            _owner = owner;
        }

        public Task ShowMessage(string text)
        {
            return Ask(text, new[] { MessageViewModel.OK });
        }

        public Task<string> Ask(string text, IReadOnlyList<string> choices)
        {
            var window = new MessageWindow { DataContext = new MessageViewModel(text, choices) };
            return window.ShowDialog<string>(_owner);
        }

        public Task<string> Prompt(string text, string value)
        {
            var window = new PromptWindow { DataContext = new PromptViewModel(text, value) };
            return window.ShowDialog<string>(_owner);
        }
    }
}
