using System;
using System.ComponentModel;
using System.Linq;
using AGS.Editor.ViewModels;
using AGS.Types;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.Documents;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.Media;
using Avalonia.Styling;
using AvaloniaEdit.CodeCompletion;
using AvaloniaEdit.Document;
using AvaloniaEdit.Editing;
using AvaloniaEdit.Search;

namespace AGS.Editor.Views
{
    /// <summary>
    /// The script pane (ScriptDocumentView.axaml). What a binding cannot say: the caret and the selection go to the model;
    /// the model's Select moves them; the colors follow the theme; the search panel (Ctrl+F, F3, Ctrl+H); and the
    /// completion list and the call tip shown when the WinForms pane shows them (ScintillaWrapper.OnCharAdded and
    /// OnUpdateUI): a list of names after three letters, digits, '_' or a space, a member list after '.', a tip after
    /// '(' and ',' outside a string or a comment, which ')' and '}' close; Ctrl+Space lists every name; the keys
    /// AUTOCOMPLETE_ACCEPT_KEYS choose the selected entry and are typed after it, ')', '}', ';' and a space close the
    /// list; Escape closes either. A space follows a typed ',' (not in a dialog's script) and Enter indents as the line
    /// before, one step more after '{' (the WinForms pane's defaults). The view is also a dialog document's script part.
    /// </summary>
    public partial class ScriptDocumentView : UserControl
    {
        // ScintillaWrapper's AUTO_COMPLETE_CANCEL_CHARS
        private const string CANCEL_CHARS = ")}; ";

        private ScriptDocumentViewModel _model;
        private CompletionWindow _completion;
        private OverloadInsightWindow _tip;
        private readonly SearchPanel _search;

        public ScriptDocumentView()
        {
            InitializeComponent();
            Editor.Options.IndentationSize = 2;
            Editor.Options.ConvertTabsToSpaces = true;
            _search = SearchPanel.Install(Editor);
            TextArea area = Editor.TextArea;
            area.TextEntering += TextEntering;
            area.TextEntered += TextEntered;
            area.Caret.PositionChanged += (sender, e) =>
            {
                if (_model != null)
                {
                    _model.CaretOffset = area.Caret.Offset;
                }
            };
            area.SelectionChanged += (sender, e) =>
            {
                if (_model != null)
                {
                    _model.SelectionStart = area.Selection.IsEmpty ? area.Caret.Offset : area.Selection.SurroundingSegment.Offset;
                    _model.SelectionLength = area.Selection.IsEmpty ? 0 : area.Selection.SurroundingSegment.Length;
                }
            };
            AddHandler(KeyDownEvent, PaneKeyDown, RoutingStrategies.Tunnel);
            ActualThemeVariantChanged += (sender, e) => ApplyColors();
            ApplyColors();
        }

        /// <summary>
        /// The list shown, or null.
        /// </summary>
        public CompletionWindow CompletionWindow
        {
            get { return _completion; }
        }

        /// <summary>
        /// The call tip shown, or null.
        /// </summary>
        public OverloadInsightWindow TipWindow
        {
            get { return _tip; }
        }

        private void ApplyColors()
        {
            Editor.SyntaxHighlighting = ScriptSyntax.Definition(ActualThemeVariant == ThemeVariant.Dark);
        }

        protected override void OnDataContextChanged(EventArgs e)
        {
            base.OnDataContextChanged(e);
            if (_model != null)
            {
                _model.SelectRequested -= Select;
            }
            _model = DataContext as ScriptDocumentViewModel;
            if (_model != null)
            {
                _model.SelectRequested += Select;
            }
        }

        private void Select(int offset, int length)
        {
            int start = Math.Clamp(offset, 0, Editor.Document.TextLength);
            int end = Math.Clamp(offset + length, 0, Editor.Document.TextLength);
            Editor.Select(start, end - start);
            Editor.TextArea.Caret.Offset = end;
            Editor.ScrollTo(Editor.Document.GetLineByOffset(end).LineNumber, 1);
            Editor.TextArea.Focus();
        }

        private MainWindowViewModel Main
        {
            get { return TopLevel.GetTopLevel(this)?.DataContext as MainWindowViewModel; }
        }

        // The keys of the pane and of the Script menu
        private void PaneKeyDown(object sender, KeyEventArgs e)
        {
            KeyModifiers modifiers = e.KeyModifiers;
            if (e.Key == Key.Space && modifiers == KeyModifiers.Control)
            {
                ShowList(0);
                e.Handled = true;
            }
            else if (e.Key == Key.H && modifiers == KeyModifiers.Control)
            {
                _search.Open();
                _search.IsReplaceMode = true;
                e.Handled = true;
            }
            else if (Main is MainWindowViewModel main)
            {
                StackCommand command = e.Key == Key.G && modifiers == KeyModifiers.Control ? main.GoToLineCommand
                    : e.Key == Key.Q && modifiers == (KeyModifiers.Control | KeyModifiers.Shift) ? main.ToggleLineCommentCommand
                    : e.Key == Key.F12 && modifiers == KeyModifiers.None ? main.GoToDefinitionCommand
                    : e.Key == Key.M && modifiers == KeyModifiers.Control ? main.SwitchScriptCommand
                    : null;
                if (command != null)
                {
                    command.Execute(null);
                    e.Handled = true;
                }
            }
        }

        private void TextEntering(object sender, TextInputEventArgs e)
        {
            if (_completion == null || string.IsNullOrEmpty(e.Text))
            {
                return;
            }
            char typed = e.Text[0];
            if (Constants.AUTOCOMPLETE_ACCEPT_KEYS.IndexOf(typed) >= 0)
            {
                // the selected entry goes in, then the key
                _completion.CompletionList.RequestInsertion(e);
            }
            else if (CANCEL_CHARS.IndexOf(typed) >= 0)
            {
                _completion.Hide();
            }
        }

        private void TextEntered(object sender, TextInputEventArgs e)
        {
            if (_model == null || string.IsNullOrEmpty(e.Text))
            {
                return;
            }
            char typed = e.Text[e.Text.Length - 1];
            TextArea area = Editor.TextArea;
            if (typed == '\n' || typed == '\r')
            {
                IndentAfterEnter();
            }
            else if (typed == '}' || typed == ')')
            {
                _tip?.Hide();
            }
            else if (typed == '(' || typed == ',')
            {
                bool inside = _model.InsideStringOrComment(area.Caret.Offset - 1);
                if (typed == ',' && !inside && _model.SpaceAfterComma)
                {
                    area.Document.Insert(area.Caret.Offset, " ");
                }
                if (!inside)
                {
                    ShowTip();
                }
            }
            else if (_completion == null && (typed == '.' || char.IsLetterOrDigit(typed) || typed == '_' || typed == ' '))
            {
                ShowList(ScriptDocumentViewModel.AUTOCOMPLETE_MINIMUM_WORD_LENGTH);
            }
        }

        // ScintillaWrapper.OnCharAdded for Enter: the line before's indentation, one step more after '{'
        private void IndentAfterEnter()
        {
            TextDocument document = Editor.Document;
            DocumentLine line = document.GetLineByOffset(Editor.TextArea.Caret.Offset);
            if (line.PreviousLine == null)
            {
                return;
            }
            string previous = document.GetText(line.PreviousLine);
            string indentation = new string(previous.TakeWhile(c => c == ' ' || c == '\t').ToArray());
            if (previous.TrimEnd().EndsWith("{", StringComparison.Ordinal))
            {
                indentation += new string(' ', Editor.Options.IndentationSize);
            }
            string current = document.GetText(line);
            int currentIndentation = current.TakeWhile(c => c == ' ' || c == '\t').Count();
            document.Replace(line.Offset, currentIndentation, indentation);
            Editor.TextArea.Caret.Offset = line.Offset + indentation.Length;
        }

        /// <summary>
        /// Shows the list at the caret when ScriptCompletion has one: names of at least minimumLength letters (0: all).
        /// </summary>
        public void ShowList(int minimumLength)
        {
            if (_model == null)
            {
                return;
            }
            ShowList(_model.ListAtCaret(minimumLength));
        }

        private void ShowList(CompletionList list)
        {
            if (list == null || list.Entries.Count == 0)
            {
                return;
            }
            _completion?.Hide();
            var window = new CompletionWindow(Editor.TextArea);
            window.StartOffset = Editor.TextArea.Caret.Offset - list.CharsTyped;
            foreach (CompletionEntry entry in list.Entries)
            {
                window.CompletionList.CompletionData.Add(new ScriptCompletionData(entry));
            }
            if (list.CharsTyped > 0)
            {
                window.CompletionList.SelectItem(Editor.Document.GetText(window.StartOffset, list.CharsTyped));
            }
            window.Closed += (sender, e) =>
            {
                if (_completion == window)
                {
                    _completion = null;
                }
            };
            _completion = window;
            window.Show();
        }

        private void ShowTip()
        {
            CallTip tip = _model.CallTipAtCaret();
            if (tip == null)
            {
                return;
            }
            if (tip.EnumList != null)
            {
                ShowList(tip.EnumList);
                return;
            }
            _tip?.Hide();
            var window = new OverloadInsightWindow(Editor.TextArea) { Provider = new TipProvider(tip) };
            window.Closed += (sender, e) =>
            {
                if (_tip == window)
                {
                    _tip = null;
                }
            };
            _tip = window;
            window.Show();
        }

        /// <summary>
        /// A call tip as the insight window shows it: one overload, its text with the parameter at the caret in bold.
        /// </summary>
        public sealed class TipProvider : IOverloadProvider
        {
            public TipProvider(CallTip tip)
            {
                Tip = tip;
                var text = new TextBlock();
                int start = Math.Clamp(tip.HighlightStart, 0, tip.Text.Length);
                int end = Math.Clamp(tip.HighlightEnd, start, tip.Text.Length);
                text.Inlines = new InlineCollection
                {
                    new Run(tip.Text.Substring(0, start)),
                    new Run(tip.Text.Substring(start, end - start)) { FontWeight = FontWeight.Bold },
                    new Run(tip.Text.Substring(end)),
                };
                CurrentHeader = text;
            }

            public CallTip Tip { get; }

            public int SelectedIndex
            {
                get { return 0; }
                set { }
            }

            public int Count
            {
                get { return 1; }
            }

            public string CurrentIndexText
            {
                get { return null; }
            }

            public object CurrentHeader { get; }

            public object CurrentContent
            {
                get { return null; }
            }

            public event PropertyChangedEventHandler PropertyChanged
            {
                add { }
                remove { }
            }
        }
    }
}
