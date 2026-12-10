using System.IO;
using System.Linq;
using System.Xml;
using AGS.Types;
using AvaloniaEdit.Document;
using AvaloniaEdit.Highlighting;
using AvaloniaEdit.Highlighting.Xshd;

namespace AGS.Editor.ViewModels
{
    /// <summary>
    /// The colors of AGS script in the script pane: comments, strings and characters, numbers, preprocessor lines and the
    /// keywords (Constants.SCRIPT_KEY_WORDS, which the WinForms pane gives Scintilla), as an AvaloniaEdit highlighting
    /// definition for the light and for the dark theme. The light colors are the WinForms pane's defaults
    /// (ScintillaWrapper.UpdateColors; its preprocessor lines have a gray background there, a gray text here); the dark
    /// ones are of the same hues, light enough on the dark theme's background. The text's own color is the theme's.
    /// </summary>
    public static class ScriptSyntax
    {
        public const string COMMENT = "Comment";
        public const string STRING = "String";
        public const string CHARACTER = "Character";
        public const string NUMBER = "Number";
        public const string PREPROCESSOR = "Preprocessor";
        public const string KEYWORD = "Keyword";

        private static IHighlightingDefinition _light;
        private static IHighlightingDefinition _dark;

        /// <summary>
        /// The definition for the theme: the dark one's colors, or the light one's.
        /// </summary>
        public static IHighlightingDefinition Definition(bool dark)
        {
            if (dark)
            {
                return _dark ??= Load("#57A64A", "#D69D85", "#B5CEA8", "#9B9B9B", "#569CD6");
            }
            return _light ??= Load("#1B7F1B", "#460707", "#961B1B", "#6F6F6F", "#0000F4");
        }

        private static IHighlightingDefinition Load(string comment, string text, string number, string preprocessor, string keyword)
        {
            string words = string.Join("", Constants.SCRIPT_KEY_WORDS.Split(' ').Where(w => w.Length > 0).Select(w => "<Word>" + w + "</Word>"));
            string xshd = $@"<SyntaxDefinition name=""AGS Script"" xmlns=""http://icsharpcode.net/sharpdevelop/syntaxdefinition/2008"">
  <Color name=""{COMMENT}"" foreground=""{comment}"" />
  <Color name=""{STRING}"" foreground=""{text}"" />
  <Color name=""{CHARACTER}"" foreground=""{text}"" />
  <Color name=""{NUMBER}"" foreground=""{number}"" />
  <Color name=""{PREPROCESSOR}"" foreground=""{preprocessor}"" />
  <Color name=""{KEYWORD}"" foreground=""{keyword}"" />
  <RuleSet>
    <Span color=""{COMMENT}"" begin=""//"" />
    <Span color=""{COMMENT}"" multiline=""true"" begin=""/\*"" end=""\*/"" />
    <Span color=""{STRING}"">
      <Begin>""</Begin>
      <End>""</End>
      <RuleSet><Span begin=""\\"" end=""."" /></RuleSet>
    </Span>
    <Span color=""{CHARACTER}"">
      <Begin>'</Begin>
      <End>'</End>
      <RuleSet><Span begin=""\\"" end=""."" /></RuleSet>
    </Span>
    <Span color=""{PREPROCESSOR}"" begin=""^\s*\#"" />
    <Keywords color=""{KEYWORD}"">{words}</Keywords>
    <Rule color=""{NUMBER}"">\b0[xX][0-9a-fA-F]+|(\b\d+(\.[0-9]+)?|\.[0-9]+)([eE][+-]?[0-9]+)?</Rule>
  </RuleSet>
</SyntaxDefinition>";
            using (var reader = XmlReader.Create(new StringReader(xshd)))
            {
                return HighlightingLoader.Load(reader, HighlightingManager.Instance);
            }
        }

        /// <summary>
        /// Whether the position is colored as a string or a comment, as Scintilla's C++ lexer styles it for the WinForms
        /// pane (IScriptText.StyledAsStringOrComment): a line comment includes its line end, a block comment its lines; a
        /// string literal only when it is closed on its line; a character literal is neither.
        /// </summary>
        public static bool StyledAsStringOrComment(DocumentHighlighter highlighter, TextDocument document, int position)
        {
            if (position < 0 || position >= document.TextLength)
            {
                return false;
            }
            DocumentLine line = document.GetLineByOffset(position);
            HighlightedLine highlighted = highlighter.HighlightLine(line.LineNumber);
            if (position >= line.EndOffset)
            {
                // the line end: a comment that runs to it, or a block comment open after the line
                HighlightedSection last = highlighted.Sections.LastOrDefault(s => s.Offset + s.Length == line.EndOffset && s.Length > 0);
                if (last != null && last.Color?.Name == COMMENT)
                {
                    return true;
                }
                return highlighter.GetSpanStack(line.LineNumber).Any(span => span.SpanColor?.Name == COMMENT);
            }
            HighlightedSection section = highlighted.Sections.LastOrDefault(s => s.Offset <= position && position < s.Offset + s.Length &&
                (s.Color?.Name == COMMENT || s.Color?.Name == STRING));
            if (section == null)
            {
                return false;
            }
            if (section.Color.Name == STRING)
            {
                return section.Length >= 2 && document.GetCharAt(section.Offset + section.Length - 1) == '"';
            }
            return true;
        }
    }
}
