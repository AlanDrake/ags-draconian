using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using AGS.Types;
using AGS.Types.AutoComplete;
using AGS.Types.Interfaces;
using AvaloniaEdit.Document;

namespace AGS.Editor.ViewModels
{
    /// <summary>
    /// A script open as a document, as the WinForms editor's script pane: a module's header or script, or a room's script;
    /// or a dialog's script, the script part of its document (DialogDocumentViewModel).
    /// The document holds its text and its own undo; the text goes into the script's Text (which marks the script
    /// modified) through CopyIntoScript alone, which the window's model calls at a save, at a refresh of the scripts and
    /// when the document closes. A script edit is no command of the project's stack. The completion list, the call tips
    /// and "go to definition" are ScriptCompletion's over the document (ScriptText), whose declarations come from a copy of
    /// the script made from the document's text when it changed and a list or a tip is asked, as the WinForms pane makes
    /// its script's before a list. A dialog's script has what the WinForms dialog pane's editor has of these
    /// (DialogEditor.InitScintilla): the list and the tips on an indented line only (its other lines are the dialog's own
    /// commands), "this" of the type Dialog, the game's headers' names and the script's keywords, no declarations of its
    /// own, no space typed after a comma; no tip under the pointer.
    /// </summary>
    public sealed class ScriptDocumentViewModel : DocumentViewModel, IDisposable
    {
        public const string ID_PREFIX = "Script:";
        // The WinForms pane's (ScintillaWrapper): a list of names after this many letters, and toggle line comment
        public const int AUTOCOMPLETE_MINIMUM_WORD_LENGTH = 3;
        private const string COMMENT_LINE = "//";

        // The type of "this" in a dialog's script (DialogEditor.InitScintilla)
        private const string DIALOG_THIS_TYPE = "Dialog";

        private readonly ScriptHeaders _headers;
        private readonly ScriptText _text;
        private Script _data;
        private bool _dataStale = true;
        private int _caretOffset;

        /// <summary>
        /// script: a module's or a room's Script, or a dialog's DialogScript; roomNumber: the room of a room's script.
        /// </summary>
        public ScriptDocumentViewModel(Game game, ScriptHeaders headers, IScript script, int? roomNumber)
        {
            Game = game;
            _headers = headers;
            Source = script;
            RoomNumber = roomNumber;
            Document = new TextDocument(script.Text ?? string.Empty);
            Document.UndoStack.MarkAsOriginalFile();
            Document.UndoStack.PropertyChanged += (sender, e) =>
            {
                OnPropertyChanged(nameof(Title));
                UndoChanged?.Invoke(this, EventArgs.Empty);
            };
            Document.Changed += (sender, e) => _dataStale = true;
            _text = new ScriptText(Document, () => CaretOffset);
            Completion = new ScriptCompletion(_text, () => _headers.All(RoomNumber).Select(h => (IScript)(h == Script && _data != null ? _data : h)),
                () => Game.Settings);
            Completion.AddKeywords(Constants.SCRIPT_KEY_WORDS);
            if (IsDialogScript)
            {
                Completion.FixedTypeForThis = DIALOG_THIS_TYPE;
            }
        }

        public Game Game { get; }

        /// <summary>
        /// The script edited: a Script, or a dialog's DialogScript.
        /// </summary>
        public IScript Source { get; }

        /// <summary>
        /// The module's or the room's script; null for a dialog's.
        /// </summary>
        public Script Script
        {
            get { return Source as Script; }
        }

        /// <summary>
        /// The script is a dialog's.
        /// </summary>
        public bool IsDialogScript
        {
            get { return Source is DialogScript; }
        }

        /// <summary>
        /// A space follows a typed ',' (the WinForms panes' default; not in a dialog's script).
        /// </summary>
        public bool SpaceAfterComma
        {
            get { return !IsDialogScript; }
        }

        // The script's text and its modified mark, of either class
        private string SourceText
        {
            get { return Source.Text; }
            set
            {
                if (Source is DialogScript dialogScript)
                {
                    dialogScript.Text = value;
                }
                else
                {
                    Script.Text = value;
                }
            }
        }

        private bool SourceModified
        {
            get { return Source is DialogScript dialogScript ? dialogScript.Modified : Script.Modified; }
        }

        /// <summary>
        /// The room whose script this is; null for a module's.
        /// </summary>
        public int? RoomNumber { get; }

        public TextDocument Document { get; }

        public ScriptCompletion Completion { get; }

        /// <summary>
        /// The text read as ScriptCompletion reads it.
        /// </summary>
        public IScriptText Text
        {
            get { return _text; }
        }

        /// <summary>
        /// The document's undo history changed (the Edit menu's Undo and Redo follow it).
        /// </summary>
        public event EventHandler UndoChanged;

        public static string IdOf(IScript script)
        {
            return ID_PREFIX + script.FileName.Replace('\\', '/');
        }

        public override string Id
        {
            get { return IdOf(Source); }
        }

        /// <summary>
        /// The script is a module's of the game, a room's, or a dialog's of the game.
        /// </summary>
        public override bool IsHeldBy(Game game)
        {
            if (IsDialogScript)
            {
                return game.Dialogs.Any(dialog => dialog.Script == Source);
            }
            return game.RootScriptFolder.AllScriptsFlat.Contains(Script) ||
                game.RootRoomFolder.AllItemsFlat.Any(room => room.Script == Script);
        }

        /// <summary>
        /// The script's file name, marked while the document or the script is not saved.
        /// </summary>
        public override string Title
        {
            get { return Path.GetFileName(Source.FileName) + (IsUnsaved ? " *" : string.Empty); }
        }

        /// <summary>
        /// The document's text differs from what went into the script last.
        /// </summary>
        public bool IsModified
        {
            get { return !Document.UndoStack.IsOriginalFile; }
        }

        /// <summary>
        /// The document or its script holds what the script's file does not: the question at close counts it.
        /// </summary>
        public bool IsUnsaved
        {
            get { return IsModified || SourceModified; }
        }

        /// <summary>
        /// The caret as the view has it.
        /// </summary>
        public int CaretOffset
        {
            get { return _caretOffset; }
            set
            {
                if (SetField(ref _caretOffset, Math.Clamp(value, 0, Document.TextLength)))
                {
                    OnPropertyChanged(nameof(PositionText));
                }
            }
        }

        /// <summary>
        /// The caret's place for the window's status area: "Line 3, Column 7", both from 1, the column in characters.
        /// </summary>
        public string PositionText
        {
            get
            {
                TextLocation location = Document.GetLocation(Math.Clamp(_caretOffset, 0, Document.TextLength));
                return "Line " + location.Line + ", Column " + location.Column;
            }
        }

        public int SelectionStart { get; set; }

        public int SelectionLength { get; set; }

        /// <summary>
        /// The model put the caret somewhere (offset, length of the selection): the view shows it.
        /// </summary>
        public event Action<int, int> SelectRequested;

        public void Select(int offset, int length = 0)
        {
            CaretOffset = offset + length;
            SelectionStart = offset;
            SelectionLength = length;
            SelectRequested?.Invoke(offset, length);
        }

        /// <summary>
        /// Puts the document's text into the script when it changed since the last time; the script is then modified
        /// until a save writes it.
        /// </summary>
        public void CopyIntoScript()
        {
            if (IsModified)
            {
                SourceText = Document.Text;
                Document.UndoStack.MarkAsOriginalFile();
            }
            OnPropertyChanged(nameof(Title));
        }

        /// <summary>
        /// The script was read again from its file (ProjectScripts.RefreshFromDisk): an unmodified document shows the
        /// new text, its undo history gone; a modified one keeps its text.
        /// </summary>
        public void ScriptReadAgain()
        {
            if (!IsModified && Document.Text != SourceText)
            {
                Document.Text = SourceText;
                Document.UndoStack.ClearAll();
                Document.UndoStack.MarkAsOriginalFile();
            }
            OnPropertyChanged(nameof(Title));
        }

        /// <summary>
        /// The script's state changed outside the document (a save): the title says it again.
        /// </summary>
        public void ScriptStateChanged()
        {
            OnPropertyChanged(nameof(Title));
        }

        /// <summary>
        /// The game's names changed (a command): the declarations are made again before the next list.
        /// </summary>
        public void HeadersChanged()
        {
            _dataStale = true;
        }

        // The declarations of the document's text, as the WinForms pane makes its script's before a list; a dialog's
        // script has none of its own (its pane's source has no declarations made)
        private void MakeDataCurrent()
        {
            if (!_dataStale && _data != null)
            {
                return;
            }
            if (IsDialogScript)
            {
                _data = new Script(Source.FileName, string.Empty, false);
                AutoComplete.ConstructCache(_data, null);
                Completion.Source = _data;
            }
            else
            {
                _data = new Script(Script.FileName, Document.Text, Script.IsHeader);
                AutoComplete.ConstructCache(_data, _headers.ImportedFor(Script, RoomNumber));
                Completion.Source = Script.IsHeader ? null : _data;
            }
            _dataStale = false;
        }

        // A dialog script's line that does not start with a space or a tab is a dialog command: no list and no tip
        // there (ScintillaWrapper.IgnoringCurrentLine)
        private bool IgnoresCaretLine()
        {
            if (!IsDialogScript)
            {
                return false;
            }
            DocumentLine line = Document.GetLineByOffset(Math.Clamp(CaretOffset, 0, Document.TextLength));
            char first = line.Length > 0 ? Document.GetCharAt(line.Offset) : ' ';
            return line.Length == 0 || (first != ' ' && first != '\t');
        }

        /// <summary>
        /// The list to show at the caret (ScriptCompletion.ListAtCaret); null for none.
        /// </summary>
        public CompletionList ListAtCaret(int minimumLength)
        {
            if (IgnoresCaretLine())
            {
                return null;
            }
            MakeDataCurrent();
            return Completion.ListAtCaret(minimumLength);
        }

        public CallTip CallTipAtCaret()
        {
            if (IgnoresCaretLine())
            {
                return null;
            }
            MakeDataCurrent();
            return Completion.CallTipAtCaret();
        }

        public CallTip HoverTipAt(int position)
        {
            if (IsDialogScript)
            {
                return null;
            }
            MakeDataCurrent();
            return Completion.HoverTipAt(position);
        }

        public bool InsideStringOrComment(int position)
        {
            return Completion.InsideStringOrComment(position);
        }

        /// <summary>
        /// "Go to definition" of the name at the caret: the script that declares it (this one for its own text) and the
        /// position of the declaration; null when nothing is found, or for a declaration of the script API's header.
        /// </summary>
        public (Script Script, int Position)? DefinitionAtCaret()
        {
            MakeDataCurrent();
            string name = Completion.FullTypeNameAt(CaretOffset);
            if (string.IsNullOrEmpty(name))
            {
                return null;
            }
            ScriptToken token = Completion.FindDefinition(name, _data, header => _headers.ScriptOf(header == _data ? Script : header),
                out IScript found);
            Script inScript = found == _data ? Script : found as Script;
            if (token == null || inScript == null)
            {
                return null;
            }
            return (inScript, token.StartsAtCharacterIndex);
        }

        /// <summary>
        /// Puts the caret at the start of the line (from 1), clamped into the document.
        /// </summary>
        public void GoToLine(int line)
        {
            DocumentLine documentLine = Document.GetLineByNumber(Math.Clamp(line, 1, Document.LineCount));
            Select(documentLine.Offset);
        }

        /// <summary>
        /// Comments the selected lines (the caret's line without a selection) out with "//" at their start, or, when the
        /// first of them is commented, takes the "//" (and the slashes after it) away from each that has it: the WinForms
        /// pane's rule (ScintillaWrapper.ToggleLineComment) with its default, no space added. One undo step.
        /// </summary>
        public void ToggleLineComment()
        {
            int selStart, selEnd;
            bool setSelectionAtEnd = false;
            if (SelectionLength == 0)
            {
                DocumentLine caretLine = Document.GetLineByOffset(CaretOffset);
                selStart = caretLine.Offset;
                selEnd = caretLine.Offset + caretLine.TotalLength;
            }
            else
            {
                DocumentLine first = Document.GetLineByOffset(SelectionStart);
                DocumentLine last = Document.GetLineByOffset(SelectionStart + SelectionLength);
                selStart = first.Offset;
                selEnd = last.Offset + last.TotalLength;
                setSelectionAtEnd = true;
            }
            // As Scintilla: the lines from the first to the one at the end position, that one left out
            int lineSelStart = Document.GetLineByOffset(selStart).LineNumber;
            int lineSelEnd = Document.GetLineByOffset(selEnd).LineNumber;
            if (lineSelEnd == lineSelStart)
            {
                // the end at the end of the document: Scintilla's last line takes no line end, so it is left out too
                return;
            }
            string firstLine = Document.GetText(Document.GetLineByNumber(lineSelStart));
            bool isUncomment = firstLine.Trim().StartsWith(COMMENT_LINE, StringComparison.Ordinal);

            Document.BeginUpdate();
            try
            {
                for (int i = lineSelStart; i < lineSelEnd; i++)
                {
                    DocumentLine line = Document.GetLineByNumber(i);
                    int lineIndentPos = line.Offset;
                    while (lineIndentPos < line.EndOffset && (Document.GetCharAt(lineIndentPos) == ' ' || Document.GetCharAt(lineIndentPos) == '\t'))
                    {
                        lineIndentPos++;
                    }
                    string lineText = Document.GetText(lineIndentPos, line.EndOffset + line.DelimiterLength - lineIndentPos);
                    if (isUncomment)
                    {
                        if (!lineText.StartsWith(COMMENT_LINE, StringComparison.Ordinal))
                        {
                            continue;
                        }
                        int len = COMMENT_LINE.Length;
                        while (len < lineText.Length && lineText[len] == '/')
                        {
                            len++;
                        }
                        Document.Remove(lineIndentPos, len);
                    }
                    else
                    {
                        Document.Insert(line.Offset, COMMENT_LINE);
                    }
                }
            }
            finally
            {
                Document.EndUpdate();
            }

            if (setSelectionAtEnd)
            {
                int start = Document.GetLineByNumber(lineSelStart).Offset;
                DocumentLine lastLine = Document.GetLineByNumber(lineSelEnd - 1);
                int end = lastLine.Offset + lastLine.TotalLength - 1;
                Select(start, Math.Max(0, end - start));
            }
            else
            {
                Select(Document.GetLineByNumber(lineSelStart).Offset);
            }
        }

        /// <summary>
        /// Puts the text into the document as an edit (undone in the document): what ScriptGeneration made of its text.
        /// </summary>
        public void ReplaceText(string text)
        {
            string old = Document.Text;
            if (text == old)
            {
                return;
            }
            if (text.StartsWith(old, StringComparison.Ordinal))
            {
                Document.Insert(old.Length, text.Substring(old.Length));
            }
            else
            {
                Document.Replace(0, old.Length, text);
            }
        }

        public void Dispose()
        {
            _text.Dispose();
        }
    }
}
