using System;
using AvaloniaEdit.Document;
using AvaloniaEdit.Highlighting;

namespace AGS.Editor.ViewModels
{
    /// <summary>
    /// A script pane's text as ScriptCompletion reads it (IScriptText), over the pane's document: UTF-16 offsets, as
    /// AvaloniaEdit's are; lines from 0, a line's text with its line end; a position or a line out of range clamped,
    /// CharAt 0 out of range; strings and comments as the highlighter colors them (ScriptSyntax).
    /// </summary>
    public sealed class ScriptText : IScriptText, IDisposable
    {
        private readonly TextDocument _document;
        private readonly Func<int> _caret;
        private DocumentHighlighter _highlighter;

        public ScriptText(TextDocument document, Func<int> caret)
        {
            _document = document;
            _caret = caret;
        }

        public int Length
        {
            get { return _document.TextLength; }
        }

        public int Caret
        {
            get { return Math.Clamp(_caret(), 0, _document.TextLength); }
        }

        public int CharAt(int position)
        {
            return position < 0 || position >= _document.TextLength ? 0 : _document.GetCharAt(position);
        }

        public int LineOf(int position)
        {
            return _document.GetLineByOffset(Math.Clamp(position, 0, _document.TextLength)).LineNumber - 1;
        }

        public int LineStart(int line)
        {
            return Line(line).Offset;
        }

        public string LineText(int line)
        {
            DocumentLine documentLine = Line(line);
            return _document.GetText(documentLine.Offset, documentLine.TotalLength);
        }

        public string Text
        {
            get { return _document.Text; }
        }

        public bool StyledAsStringOrComment(int position)
        {
            _highlighter ??= new DocumentHighlighter(_document, ScriptSyntax.Definition(false));
            return ScriptSyntax.StyledAsStringOrComment(_highlighter, _document, position);
        }

        private DocumentLine Line(int line)
        {
            return _document.GetLineByNumber(Math.Clamp(line + 1, 1, _document.LineCount));
        }

        public void Dispose()
        {
            _highlighter?.Dispose();
            _highlighter = null;
        }
    }
}
