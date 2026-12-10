using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.Linq;
using AGS.Editor.Build;
using AGS.Types;

namespace AGS.Editor.ViewModels
{
    /// <summary>
    /// The output panel: the messages of the last build, the errors first and the rest in their order, as the WinForms
    /// editor's panel sorts them (OutputPanel.SortErrorsFirst). A message with a script and a line, or a warning about an
    /// event's function, opens its script there (Open, a double click or Enter); the opening is the window's model's.
    /// </summary>
    public sealed class OutputViewModel : ViewModelBase
    {
        private readonly Func<OutputLineViewModel, bool> _open;
        private OutputLineViewModel _selected;

        /// <summary>
        /// open: shows the script of a line at its place; whether it did.
        /// </summary>
        public OutputViewModel(Func<OutputLineViewModel, bool> open)
        {
            _open = open;
        }

        public ObservableCollection<OutputLineViewModel> Lines { get; } = new ObservableCollection<OutputLineViewModel>();

        public OutputLineViewModel Selected
        {
            get { return _selected; }
            set { SetField(ref _selected, value); }
        }

        /// <summary>
        /// The panel is asked to come to the front: a build ended with messages.
        /// </summary>
        public event EventHandler ShowRequested;

        /// <summary>
        /// The build's messages in place of the ones before; the panel comes to the front when there is one.
        /// </summary>
        public void Show(IEnumerable<CompileMessage> messages)
        {
            Lines.Clear();
            Selected = null;
            List<CompileMessage> sorted = messages.Select((message, index) => (message, index))
                .OrderBy(pair => pair.message is CompileError ? 0 : 1).ThenBy(pair => pair.index)
                .Select(pair => pair.message).ToList();
            foreach (CompileMessage message in sorted)
            {
                Lines.Add(new OutputLineViewModel(message));
            }
            if (Lines.Count > 0)
            {
                ShowRequested?.Invoke(this, EventArgs.Empty);
            }
        }

        public void Clear()
        {
            Lines.Clear();
            Selected = null;
        }

        /// <summary>
        /// Opens the line's script at its place, when it has one (OutputLineViewModel.CanOpen); whether it did.
        /// </summary>
        public bool Open(OutputLineViewModel line)
        {
            return line != null && line.CanOpen && _open(line);
        }
    }

    /// <summary>
    /// A message of the output panel: its kind (Error, Warning, Information), its text, and the script and the line it
    /// names, when it names them.
    /// </summary>
    public sealed class OutputLineViewModel
    {
        public OutputLineViewModel(CompileMessage message)
        {
            Message = message;
            Kind = message is CompileError ? "Error" : message is CompileWarning ? "Warning" : "Information";
        }

        public CompileMessage Message { get; }

        public string Kind { get; }

        public bool IsError
        {
            get { return Message is CompileError; }
        }

        public bool IsWarning
        {
            get { return Message is CompileWarning; }
        }

        public bool IsInformation
        {
            get { return !IsError && !IsWarning; }
        }

        public string Text
        {
            get { return Message.Message; }
        }

        public string ScriptName
        {
            get { return Message.ScriptName ?? string.Empty; }
        }

        public int LineNumber
        {
            get { return Message.LineNumber; }
        }

        public string LineText
        {
            get { return ScriptName.Length > 0 && LineNumber > 0 ? LineNumber.ToString(System.Globalization.CultureInfo.InvariantCulture) : string.Empty; }
        }

        /// <summary>
        /// The event's function a warning names (CompileWarningWithFunction), which opens where it has no line.
        /// </summary>
        public string FunctionName
        {
            get { return (Message as CompileWarningWithFunction)?.FunctionName; }
        }

        /// <summary>
        /// The message names a script, with a line or an event's function (OutputPanelItem's "Go to Script").
        /// </summary>
        public bool CanOpen
        {
            get { return ScriptName.Length > 0 && (LineNumber > 0 || !string.IsNullOrEmpty(FunctionName)); }
        }
    }
}
