using System.Collections.Generic;
using System.Linq;
using System.Threading.Tasks;
using AGS.Editor.ViewModels;
using Avalonia.Controls;
using Avalonia.Input.Platform;
using Avalonia.Platform.Storage;

namespace AGS.Editor.Views
{
    /// <summary>
    /// The program's messages and questions as dialogs over its main window (MessageWindow). While an MCP server call
    /// runs, a message or a question goes to the call's capture instead (MessageCapture: a question is answered No, a
    /// prompt closed without a value), so that a call never opens a window.
    /// </summary>
    public sealed class WindowDialogs : IUserDialogs
    {
        public const string NO = "No";

        private readonly Window _owner;
        private int _open;

        public WindowDialogs(Window owner)
        {
            _owner = owner;
        }

        public bool IsShowing
        {
            get { return _open > 0; }
        }

        public Task ShowMessage(string text)
        {
            if (MessageCapture.TryCaptureMessage(text))
            {
                return Task.CompletedTask;
            }
            return Ask(text, new[] { MessageViewModel.OK });
        }

        public Task<string> Ask(string text, IReadOnlyList<string> choices)
        {
            if (MessageCapture.TryCaptureQuestion(text))
            {
                return Task.FromResult(choices.FirstOrDefault(choice => choice == NO));
            }
            var window = new MessageWindow { DataContext = new MessageViewModel(text, choices) };
            return Showing(window.ShowDialog<string>(_owner));
        }

        public Task<string> Prompt(string text, string value)
        {
            if (MessageCapture.TryCaptureQuestion(text))
            {
                return Task.FromResult<string>(null);
            }
            var window = new PromptWindow { DataContext = new PromptViewModel(text, value) };
            return Showing(window.ShowDialog<string>(_owner));
        }

        public async Task<IReadOnlyList<string>> OpenFiles(string title, string filterName, IReadOnlyList<string> patterns)
        {
            if (MessageCapture.TryCaptureQuestion(title))
            {
                return new string[0];
            }
            var options = new FilePickerOpenOptions
            {
                Title = title,
                AllowMultiple = true,
                FileTypeFilter = new[] { new FilePickerFileType(filterName) { Patterns = patterns.ToList() } },
            };
            _open++;
            try
            {
                IReadOnlyList<IStorageFile> files = await _owner.StorageProvider.OpenFilePickerAsync(options);
                return files.Select(file => file.TryGetLocalPath()).Where(path => path != null).ToList();
            }
            finally
            {
                _open--;
            }
        }

        public async Task<string> SaveFile(string title, string filterName, IReadOnlyList<string> patterns, string suggestedName)
        {
            if (MessageCapture.TryCaptureQuestion(title))
            {
                return null;
            }
            var options = new FilePickerSaveOptions
            {
                Title = title,
                SuggestedFileName = suggestedName,
                FileTypeChoices = new[] { new FilePickerFileType(filterName) { Patterns = patterns.ToList() } },
            };
            _open++;
            try
            {
                IStorageFile file = await _owner.StorageProvider.SaveFilePickerAsync(options);
                return file?.TryGetLocalPath();
            }
            finally
            {
                _open--;
            }
        }

        public Task SetClipboardText(string text)
        {
            return _owner.Clipboard != null ? _owner.Clipboard.SetTextAsync(text) : Task.CompletedTask;
        }

        // Counts the dialog as open until it closed
        private async Task<string> Showing(Task<string> shown)
        {
            _open++;
            try
            {
                return await shown;
            }
            finally
            {
                _open--;
            }
        }
    }
}
