using AGS.Types;
using AGS.Types.AutoComplete;
using AGS.Types.Interfaces;
using AGS.Controls;
using ScintillaNET;
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.RegularExpressions;
using System.Windows.Forms;

namespace AGS.Editor
{
    /// <summary>
    /// ScrintillaWrapper is a wrapper around Scintilla editor control.
    /// Hides some implementation details. Provides additional functionality.
    /// 
    /// What the completion list, the call tips and "go to definition" show is decided by the core's
    /// ScriptCompletion over the control's text (IScriptText); the control shows it.
    /// </summary>
    public partial class ScintillaWrapper : UserControl, IScriptEditorControl, IScriptText
    {
        public enum WordListType
        {
            Keywords = 0,
            Keywords2 = 1,
            Documentation = 2,
            GlobalClasses = 3,
            Preprocessor = 4,
            Marker = 5,
            MaxCount
        }

        public delegate void ConstructContextMenuHandler(ContextMenuStrip menuStrip, int clickedPositionInDocument);
        public delegate void ActivateContextMenuHandler(string commandName);

        private const string CONTEXT_MENU_CUT = "CtxCut";
        private const string CONTEXT_MENU_COPY = "CtxCopy";
        private const string CONTEXT_MENU_PASTE = "CtxPaste";

        private const int INVALID_POSITION = -1;
        private const int AUTOCOMPLETE_MINIMUM_WORD_LENGTH = 3;
        private const string AUTO_COMPLETE_CANCEL_CHARS = ")}; ";
        private const int MARKER_TYPE_BREAKPOINT = 1;
        private const int MARKER_TYPE_BREAKPOINT2 = 2;
        private const int MARKER_TYPE_CURRENT_STATEMENT = 3;
        private const int MARKER_TYPE_CURRENT_STATEMENT2 = 4;
        private const int MARKER_MASK_BREAKPOINT = 0x02;
        private const int MARKER_MASK_BREAKPOINT2 = 0x04;
        private const int MARKER_MASK_CURRENT_STATEMENT = 0x08;
        private const int MARKER_MASK_CURRENT_STATEMENT2 = 0x10;

        private static List<string> AutoCompleteIcons = new List<string>();

        public event EventHandler IsModifiedChanged;
        public event EventHandler UpdateUI;
        public event EventHandler OnBeforeShowingAutoComplete;
        public event EventHandler<ScintillaHelper.MarginClickExEventArgs> ToggleBreakpoint;
        public delegate void CharAddedHandler(int charAdded);
        public event CharAddedHandler CharAdded;
        public delegate void TextModifiedHandler(int startPos, int length, bool wasAdded);
        public event TextModifiedHandler TextModified;
        public delegate void AttemptModifyHandler(ref bool allowModify);
        public event AttemptModifyHandler AttemptModify;
        public event ConstructContextMenuHandler ConstructContextMenu;
        public event ActivateContextMenuHandler ActivateContextMenu;

        private bool _isDialogScript = false;
        // Keyword sets, grouped per type
        private List<string>[] _keywordSets = new List<string>[(int)WordListType.MaxCount];
        // Full keyword list, for convenient use
        private List<string> _keywords = new List<string>();
        // Full keyword list, dialog-specific
        private List<string> _dialogKeywords = new List<string>();
        // The rules of the completion list, the call tips and "go to definition", over this control's text
        private readonly ScriptCompletion _completion;

        private bool _skipBraceMatchOnce = false;
        private bool _doAlignIdentation = false;
        private bool _braceMatchVisible = false;
        private bool _doShowAutocomplete = false;
        private bool _doCalltip = false;
        private string _fillupKeys = string.Empty;
        private bool _autoCompleteEnabled = true;
        private bool _ignoreLinesWithoutIndent = false;
        private bool _callTipsEnabled = true;
        private bool _autoSpaceAfterComma = true;
        private bool _autoDedentClosingBrace = true;
        private bool _dwellCalltipVisible = false;
        private ErrorPopup _errorPopup = null;
        private bool _activated = false;

        private string _scriptFont = Factory.AGSEditor.Settings.ScriptFont;
        private int _scriptFontSize = Factory.AGSEditor.Settings.ScriptFontSize;
        private string _calltipFont = Factory.AGSEditor.Settings.ScriptTipFont;
        private int _calltipFontSize = Factory.AGSEditor.Settings.ScriptTipFontSize;
        private bool _toggleLineCommentAddsSpace = Factory.AGSEditor.Settings.ToggleLineCommentAddsSpace;
        private ColorTheme _theme;

        private void UpdateColorThemeStyleDefault()
        {
            if (_theme == null) return;
            ColorTheme t = _theme;

            if (!t.Has("script-editor/text-editor")) return;
            t.SetColor("script-editor/text-editor/global-default/background", c => scintillaControl1.Styles[Style.Default].BackColor = c);
            t.SetColor("script-editor/text-editor/global-default/foreground", c => scintillaControl1.Styles[Style.Default].ForeColor = c);
        }

        private void UpdateColorTheme()
        {
            if (_theme == null) return;
            ColorTheme t = _theme;

            if (!t.Has("script-editor/text-editor")) return;
            UpdateColorThemeStyleDefault();
            t.SetColor("script-editor/text-editor/default/background", c => scintillaControl1.Styles[Style.Cpp.Default].BackColor = c);
            t.SetColor("script-editor/text-editor/default/foreground", c => scintillaControl1.Styles[Style.Cpp.Default].ForeColor = c);
            t.SetColor("script-editor/text-editor/word-1/background", c => scintillaControl1.Styles[Style.Cpp.Word].BackColor = c);
            t.SetColor("script-editor/text-editor/word-1/foreground", c => scintillaControl1.Styles[Style.Cpp.Word].ForeColor = c);
            t.SetColor("script-editor/text-editor/word-2/background", c => scintillaControl1.Styles[Style.Cpp.Word2].BackColor = c);
            t.SetColor("script-editor/text-editor/word-2/foreground", c => scintillaControl1.Styles[Style.Cpp.Word2].ForeColor = c);
            t.SetColor("script-editor/text-editor/word-2/background", c => scintillaControl1.Styles[Style.Cpp.GlobalClass].BackColor = c);
            t.SetColor("script-editor/text-editor/word-2/foreground", c => scintillaControl1.Styles[Style.Cpp.GlobalClass].ForeColor = c);
            t.SetColor("script-editor/text-editor/identifier/background", c => scintillaControl1.Styles[Style.Cpp.Identifier].BackColor = c);
            t.SetColor("script-editor/text-editor/identifier/foreground", c => scintillaControl1.Styles[Style.Cpp.Identifier].ForeColor = c);
            t.SetColor("script-editor/text-editor/comment/background", c => scintillaControl1.Styles[Style.Cpp.Comment].BackColor = c);
            t.SetColor("script-editor/text-editor/comment/foreground", c => scintillaControl1.Styles[Style.Cpp.Comment].ForeColor = c);
            t.SetColor("script-editor/text-editor/comment-line/background", c => scintillaControl1.Styles[Style.Cpp.CommentLine].BackColor = c);
            t.SetColor("script-editor/text-editor/comment-line/foreground", c => scintillaControl1.Styles[Style.Cpp.CommentLine].ForeColor = c);
            t.SetColor("script-editor/text-editor/comment-doc/background", c => scintillaControl1.Styles[Style.Cpp.CommentDoc].BackColor = c);
            t.SetColor("script-editor/text-editor/comment-doc/foreground", c => scintillaControl1.Styles[Style.Cpp.CommentDoc].ForeColor = c);
            t.SetColor("script-editor/text-editor/comment-line-doc/background", c => scintillaControl1.Styles[Style.Cpp.CommentLineDoc].BackColor = c);
            t.SetColor("script-editor/text-editor/comment-line-doc/foreground", c => scintillaControl1.Styles[Style.Cpp.CommentLineDoc].ForeColor = c);
            t.SetColor("script-editor/text-editor/comment-doc-keyword/background", c => scintillaControl1.Styles[Style.Cpp.CommentDocKeyword].BackColor = c);
            t.SetColor("script-editor/text-editor/comment-doc-keyword/foreground", c => scintillaControl1.Styles[Style.Cpp.CommentDocKeyword].ForeColor = c);
            t.SetColor("script-editor/text-editor/comment-doc-keyword-error/background", c => scintillaControl1.Styles[Style.Cpp.CommentDocKeywordError].BackColor = c);
            t.SetColor("script-editor/text-editor/comment-doc-keyword-error/foreground", c => scintillaControl1.Styles[Style.Cpp.CommentDocKeywordError].ForeColor = c);
            t.SetColor("script-editor/text-editor/number/background", c => scintillaControl1.Styles[Style.Cpp.Number].BackColor = c);
            t.SetColor("script-editor/text-editor/number/foreground", c => scintillaControl1.Styles[Style.Cpp.Number].ForeColor = c);
            t.SetColor("script-editor/text-editor/regex/background", c => scintillaControl1.Styles[Style.Cpp.Regex].BackColor = c);
            t.SetColor("script-editor/text-editor/regex/foreground", c => scintillaControl1.Styles[Style.Cpp.Regex].ForeColor = c);
            t.SetColor("script-editor/text-editor/string/background", c => scintillaControl1.Styles[Style.Cpp.String].BackColor = c);
            t.SetColor("script-editor/text-editor/string/foreground", c => scintillaControl1.Styles[Style.Cpp.String].ForeColor = c);
            t.SetColor("script-editor/text-editor/string-eol/background", c => scintillaControl1.Styles[Style.Cpp.StringEol].BackColor = c);
            t.SetColor("script-editor/text-editor/string-eol/foreground", c => scintillaControl1.Styles[Style.Cpp.StringEol].ForeColor = c);
            t.SetColor("script-editor/text-editor/operator/background", c => scintillaControl1.Styles[Style.Cpp.Operator].BackColor = c);
            t.SetColor("script-editor/text-editor/operator/foreground", c => scintillaControl1.Styles[Style.Cpp.Operator].ForeColor = c);
            t.SetColor("script-editor/text-editor/preprocessor/background", c => scintillaControl1.Styles[Style.Cpp.Preprocessor].BackColor = c);
            t.SetColor("script-editor/text-editor/preprocessor/foreground", c => scintillaControl1.Styles[Style.Cpp.Preprocessor].ForeColor = c);
            t.SetColor("script-editor/text-editor/line-number/background", c => scintillaControl1.Styles[Style.LineNumber].BackColor = c);
            t.SetColor("script-editor/text-editor/line-number/foreground", c => scintillaControl1.Styles[Style.LineNumber].ForeColor = c);
            t.SetColor("script-editor/text-editor/indent-guide/background", c => scintillaControl1.Styles[Style.IndentGuide].BackColor = c);
            t.SetColor("script-editor/text-editor/indent-guide/foreground", c => scintillaControl1.Styles[Style.IndentGuide].ForeColor = c);
            t.SetColor("script-editor/text-editor/fold-margin", c => scintillaControl1.SetFoldMarginColor(true, c));
            t.SetColor("script-editor/text-editor/fold-margin-hi", c => scintillaControl1.SetFoldMarginHighlightColor(true, c));
            t.SetColor("script-editor/text-editor/marknum-folder/background", c => scintillaControl1.Markers[Marker.Folder].SetBackColor(c));
            t.SetColor("script-editor/text-editor/marknum-folder/foreground", c => scintillaControl1.Markers[Marker.Folder].SetForeColor(c));
            t.SetColor("script-editor/text-editor/marknum-folder-end/background", c => scintillaControl1.Markers[Marker.FolderEnd].SetBackColor(c));
            t.SetColor("script-editor/text-editor/marknum-folder-end/foreground", c => scintillaControl1.Markers[Marker.FolderEnd].SetForeColor(c));
            t.SetColor("script-editor/text-editor/marknum-folder-open/background", c => scintillaControl1.Markers[Marker.FolderOpen].SetBackColor(c));
            t.SetColor("script-editor/text-editor/marknum-folder-open/foreground", c => scintillaControl1.Markers[Marker.FolderOpen].SetForeColor(c));
            t.SetColor("script-editor/text-editor/marknum-folder-open-mid/background", c => scintillaControl1.Markers[Marker.FolderOpenMid].SetBackColor(c));
            t.SetColor("script-editor/text-editor/marknum-folder-open-mid/foreground", c => scintillaControl1.Markers[Marker.FolderOpenMid].SetForeColor(c));
            t.SetColor("script-editor/text-editor/marknum-folder-mid-tail", c => scintillaControl1.Markers[Marker.FolderMidTail].SetBackColor(c));
            t.SetColor("script-editor/text-editor/marknum-folder-sub", c => scintillaControl1.Markers[Marker.FolderSub].SetBackColor(c));
            t.SetColor("script-editor/text-editor/marknum-folder-tail", c => scintillaControl1.Markers[Marker.FolderTail].SetBackColor(c));
            t.SetColor("script-editor/text-editor/selected", c => scintillaControl1.SetSelectionBackColor(c != Color.Transparent, c)); // compatibility with old theme
            t.SetColor("script-editor/text-editor/selected/background", c => scintillaControl1.SetSelectionBackColor(c != Color.Transparent, c));
            t.SetColor("script-editor/text-editor/selected/foreground", c => scintillaControl1.SetSelectionForeColor(c != Color.Transparent, c));

            t.SetColor("script-editor/text-editor/marker-breakpoint/background", c => scintillaControl1.Markers[MARKER_TYPE_BREAKPOINT].SetBackColor(c));
            t.SetColor("script-editor/text-editor/marker-breakpoint/foreground", c => scintillaControl1.Markers[MARKER_TYPE_BREAKPOINT].SetForeColor(c));
            t.SetColor("script-editor/text-editor/marker-breakpoint2/background", c => scintillaControl1.Markers[MARKER_TYPE_BREAKPOINT2].SetBackColor(c));
            t.SetColor("script-editor/text-editor/marker-breakpoint2/foreground", c => scintillaControl1.Markers[MARKER_TYPE_BREAKPOINT2].SetForeColor(c));
            t.SetColor("script-editor/text-editor/current-statement/background", c => scintillaControl1.Markers[MARKER_TYPE_CURRENT_STATEMENT].SetBackColor(c));
            t.SetColor("script-editor/text-editor/current-statement/foreground", c => scintillaControl1.Markers[MARKER_TYPE_CURRENT_STATEMENT].SetForeColor(c));
            t.SetColor("script-editor/text-editor/current-statement2/background", c => scintillaControl1.Markers[MARKER_TYPE_CURRENT_STATEMENT2].SetBackColor(c));
            t.SetColor("script-editor/text-editor/current-statement2/foreground", c => scintillaControl1.Markers[MARKER_TYPE_CURRENT_STATEMENT2].SetForeColor(c));

            t.SetColor("script-editor/text-editor/caret", c => scintillaControl1.CaretForeColor = c); // compatibility with old theme
            t.SetColor("script-editor/text-editor/caret/caret-fore", c => scintillaControl1.CaretForeColor = c);
            t.SetColor("script-editor/text-editor/caret/caret-line-back", c => scintillaControl1.CaretLineBackColor = c);
            t.SetInt("script-editor/text-editor/caret/caret-line-back-alpha", i => scintillaControl1.CaretLineBackColorAlpha = i);

            t.SetColor("script-editor/text-editor/character/background", c => scintillaControl1.Styles[Style.Cpp.Character].BackColor = c);
            t.SetColor("script-editor/text-editor/character/foreground", c => scintillaControl1.Styles[Style.Cpp.Character].ForeColor = c);
            t.SetColor("script-editor/text-editor/brace-light/background", c => scintillaControl1.Styles[Style.BraceLight].BackColor = c);
            t.SetColor("script-editor/text-editor/brace-light/foreground", c => scintillaControl1.Styles[Style.BraceLight].ForeColor = c);
            t.SetColor("script-editor/text-editor/brace-bad/background", c => scintillaControl1.Styles[Style.BraceBad].BackColor = c);
            t.SetColor("script-editor/text-editor/brace-bad/foreground", c => scintillaControl1.Styles[Style.BraceBad].ForeColor = c);
        }

        private void UpdateColors()
        {
            this.scintillaControl1.Styles[Style.BraceBad].BackColor = Color.FromArgb(255, 0, 0);
            this.scintillaControl1.Styles[Style.BraceLight].Bold = true;
            this.scintillaControl1.Styles[Style.BraceLight].BackColor = Color.FromArgb(210, 210, 0);

            this.scintillaControl1.Styles[Style.Cpp.Word].ForeColor = Color.FromArgb(0, 0, 244);
            this.scintillaControl1.Styles[Style.Cpp.Word2].ForeColor = Color.FromArgb(43, 145, 175);
            this.scintillaControl1.Styles[Style.Cpp.GlobalClass].ForeColor = Color.FromArgb(43, 145, 175);
            this.scintillaControl1.Styles[Style.Cpp.Comment].ForeColor = Color.FromArgb(27, 127, 27);
            this.scintillaControl1.Styles[Style.Cpp.CommentLine].ForeColor = Color.FromArgb(27, 127, 27);
            this.scintillaControl1.Styles[Style.Cpp.CommentDoc].ForeColor = Color.FromArgb(27, 127, 27);
            this.scintillaControl1.Styles[Style.Cpp.CommentLineDoc].ForeColor = Color.FromArgb(27, 127, 27);
            this.scintillaControl1.Styles[Style.Cpp.Number].ForeColor = Color.FromArgb(150, 27, 27);
            this.scintillaControl1.Styles[Style.Cpp.String].ForeColor = Color.FromArgb(70, 7, 7);
            this.scintillaControl1.Styles[Style.Cpp.Operator].ForeColor = Color.FromArgb(0, 70, 0);
            this.scintillaControl1.Styles[Style.Cpp.Preprocessor].BackColor = Color.FromArgb(210, 210, 210);

            this.scintillaControl1.Styles[Style.CallTip].ForeColor = Color.Black;
            this.scintillaControl1.Styles[Style.CallTip].BackColor = Color.LightGoldenrodYellow;

            // override the selected text color
            this.scintillaControl1.SetSelectionForeColor(true, Color.FromArgb(255, 255, 255));
            this.scintillaControl1.SetSelectionBackColor(true, Color.FromArgb(0, 34, 130));

            this.scintillaControl1.CallTipSetForeHlt(Color.FromArgb(240, 0, 0));

            this.scintillaControl1.Markers[MARKER_TYPE_BREAKPOINT].SetBackColor(Color.FromArgb(255, 100, 100));
            this.scintillaControl1.Markers[MARKER_TYPE_BREAKPOINT].SetForeColor(Color.White);

            this.scintillaControl1.Markers[MARKER_TYPE_BREAKPOINT2].SetBackColor(Color.Red);
            this.scintillaControl1.Markers[MARKER_TYPE_BREAKPOINT2].SetForeColor(Color.Black);

            this.scintillaControl1.Markers[MARKER_TYPE_CURRENT_STATEMENT].SetBackColor(Color.Yellow);
            this.scintillaControl1.Markers[MARKER_TYPE_CURRENT_STATEMENT].SetForeColor(Color.White);

            this.scintillaControl1.Markers[MARKER_TYPE_CURRENT_STATEMENT2].SetBackColor(Color.Yellow);
            this.scintillaControl1.Markers[MARKER_TYPE_CURRENT_STATEMENT2].SetForeColor(Color.White);

            Color FoldingForeColor = ColorTranslator.FromHtml("#F3F3F3");
            Color FoldingBackColor = ColorTranslator.FromHtml("#808080");

            this.scintillaControl1.Markers[Marker.Folder].SetForeColor(FoldingForeColor);
            this.scintillaControl1.Markers[Marker.Folder].SetBackColor(FoldingBackColor);
            this.scintillaControl1.Markers[Marker.FolderEnd].SetForeColor(FoldingForeColor);
            this.scintillaControl1.Markers[Marker.FolderEnd].SetBackColor(FoldingBackColor);
            this.scintillaControl1.Markers[Marker.FolderOpen].SetForeColor(FoldingForeColor);
            this.scintillaControl1.Markers[Marker.FolderOpen].SetBackColor(FoldingBackColor);
            this.scintillaControl1.Markers[Marker.FolderOpenMid].SetForeColor(FoldingForeColor);
            this.scintillaControl1.Markers[Marker.FolderOpenMid].SetBackColor(FoldingBackColor);
            this.scintillaControl1.Markers[Marker.FolderMidTail].SetForeColor(FoldingForeColor);
            this.scintillaControl1.Markers[Marker.FolderMidTail].SetBackColor(FoldingBackColor);
            this.scintillaControl1.Markers[Marker.FolderEnd].SetForeColor(FoldingForeColor);
            this.scintillaControl1.Markers[Marker.FolderEnd].SetBackColor(FoldingBackColor);
            this.scintillaControl1.Markers[Marker.FolderSub].SetForeColor(FoldingForeColor);
            this.scintillaControl1.Markers[Marker.FolderSub].SetBackColor(FoldingBackColor);
            this.scintillaControl1.Markers[Marker.FolderTail].SetForeColor(FoldingForeColor);
            this.scintillaControl1.Markers[Marker.FolderTail].SetBackColor(FoldingBackColor);

            this.scintillaControl1.Styles[Style.IndentGuide].ForeColor = ColorTranslator.FromHtml("#DDDDDD");

            UpdateColorTheme();
        }

        public void UpdateAllStyles()
        {
            scintillaControl1.StyleResetDefault();

            this.scintillaControl1.Styles[Style.Default].Font = _scriptFont;
            this.scintillaControl1.Styles[Style.Default].Size = _scriptFontSize;
            UpdateColorThemeStyleDefault();

            scintillaControl1.StyleClearAll(); // propagates default style to other styles

            this.scintillaControl1.Styles[Style.BraceBad].Font = _scriptFont;
            this.scintillaControl1.Styles[Style.BraceBad].Size = _scriptFontSize;
            this.scintillaControl1.Styles[Style.BraceLight].Font = _scriptFont;
            this.scintillaControl1.Styles[Style.BraceLight].Size = _scriptFontSize;

            this.scintillaControl1.Styles[Style.CallTip].Font = _calltipFont;
            this.scintillaControl1.Styles[Style.CallTip].Size = _calltipFontSize;

            if(this.scintillaControl1.Margins[0].Width > 0) EnableLineNumbers();
            UpdateColors();
        }

        public ScintillaWrapper()
        {
            _completion = new ScriptCompletion(this, () => Factory.AGSEditor.GetAllScriptHeaders(), () => Factory.AGSEditor.CurrentGame.Settings);

            // Scintilla is statically linked to our AGS.Native, therefore point to it
            ScintillaNET.Scintilla.SetModulePath("AGS.Native.dll");

            InitializeComponent();

            if (AutoCompleteIcons.Count == 0)
            {
                AutoCompleteIcons.Add(Resources.ResourceManager.GetResourceAsString("prop.xpm"));
                AutoCompleteIcons.Add(Resources.ResourceManager.GetResourceAsString("method.xpm"));
                AutoCompleteIcons.Add(Resources.ResourceManager.GetResourceAsString("gvar.xpm"));
                AutoCompleteIcons.Add(Resources.ResourceManager.GetResourceAsString("enum.xpm"));
                AutoCompleteIcons.Add(Resources.ResourceManager.GetResourceAsString("statprop.xpm"));
                AutoCompleteIcons.Add(Resources.ResourceManager.GetResourceAsString("statmeth.xpm"));
                AutoCompleteIcons.Add(Resources.ResourceManager.GetResourceAsString("roprop.xpm"));
                AutoCompleteIcons.Add(Resources.ResourceManager.GetResourceAsString("struct.xpm"));
                AutoCompleteIcons.Add(Resources.ResourceManager.GetResourceAsString("define.xpm"));
                AutoCompleteIcons.Add(Resources.ResourceManager.GetResourceAsString("keyword.xpm"));
                AutoCompleteIcons.Add(Resources.ResourceManager.GetResourceAsString("methodext.xpm"));
                AutoCompleteIcons.Add(Resources.ResourceManager.GetResourceAsString("localvar.xpm"));
            }

            for (int i = 0; i < AutoCompleteIcons.Count; i++)
            {
                RegisterXPMImage(i + 1, AutoCompleteIcons[i]);
            }

            this.scintillaControl1.EolMode = Eol.CrLf;
            this.scintillaControl1.WrapMode = WrapMode.None;
            this.scintillaControl1.WrapIndentMode = WrapIndentMode.Indent;
            this.scintillaControl1.ClearAll();
            this.scintillaControl1.Lexer = Lexer.Cpp;
            // Disable preprocessor styling for now;
            // to make this work properly we need to supply keywords for preprocessor,
            // otherwise lexer will not know about external defines.
            scintillaControl1.SetProperty("lexer.cpp.track.preprocessor", "0");
            // avoid confusing comment fold feature, see https://github.com/adventuregamestudio/ags/issues/2323
            scintillaControl1.SetProperty("fold.cpp.comment.explicit", "0");

            Factory.GUIController.ColorThemes.Apply(LoadColorTheme);
            UpdateAllStyles();

            this.scintillaControl1.Markers[MARKER_TYPE_BREAKPOINT].Symbol = MarkerSymbol.Background;
            this.scintillaControl1.Markers[MARKER_TYPE_BREAKPOINT2].Symbol = MarkerSymbol.Circle;
            this.scintillaControl1.Markers[MARKER_TYPE_CURRENT_STATEMENT].Symbol = MarkerSymbol.Arrow;
            this.scintillaControl1.Markers[MARKER_TYPE_CURRENT_STATEMENT2].Symbol = MarkerSymbol.Background;

            this.scintillaControl1.CallTipTabSize(0);

            this.scintillaControl1.AutoCIgnoreCase = true;
            this.scintillaControl1.AutoCCancelAtStart = false;
            this.scintillaControl1.AutoCAutoHide = false;
            this.scintillaControl1.AutoCMaxHeight = 8;
            this.scintillaControl1.AutoCMaxWidth = 100;
            this.scintillaControl1.AutoCStops(AUTO_COMPLETE_CANCEL_CHARS);
            this.scintillaControl1.MouseDwellTime = 500;

            this.scintillaControl1.ClearCmdKey(Keys.Control | Keys.Space);
            this.scintillaControl1.ClearCmdKey(Keys.T | Keys.Space);

            this.scintillaControl1.TabWidth = Factory.AGSEditor.Settings.TabSize;
            this.scintillaControl1.UseTabs = Factory.AGSEditor.Settings.IndentUseTabs;
            this.scintillaControl1.UsePopup(false);

            // remove the default margins
            this.scintillaControl1.Margins[0].Width = 0;
            this.scintillaControl1.Margins[1].Width = 16;

            this.scintillaControl1.Margins[1].Sensitive = true;

            SetModEventMask();

            this.scintillaControl1.SavePointLeft += OnSavePointLeft;
            this.scintillaControl1.SavePointReached += OnSavePointReached;
            this.scintillaControl1.CharAdded += OnCharAdded;
            this.scintillaControl1.UpdateUI += OnUpdateUI;
            this.scintillaControl1.ModifyAttempt += OnModifyAttemptOnReadOnly;
            this.scintillaControl1.KeyPress += ScintillaControl1_KeyPress;
            this.scintillaControl1.Insert += ScintillaControl1_Insert;
            this.scintillaControl1.Delete += ScintillaControl1_Delete;
            this.scintillaControl1.MouseUp += ScintillaWrapper_MouseUp;
            this.scintillaControl1.DwellStart += scintillaControl1_DwellStart;
            this.scintillaControl1.DwellEnd += scintillaControl1_DwellEnd;
            this.scintillaControl1.MarginClick += scintillaControl1_MarginClick;

            SetFolding();

            // Prettier folding markers
            this.scintillaControl1.Markers[Marker.Folder].Symbol = MarkerSymbol.BoxPlus;
            this.scintillaControl1.Markers[Marker.FolderOpen].Symbol = MarkerSymbol.BoxMinus;
            this.scintillaControl1.Markers[Marker.FolderEnd].Symbol = MarkerSymbol.BoxPlusConnected;
            this.scintillaControl1.Markers[Marker.FolderMidTail].Symbol = MarkerSymbol.TCorner;
            this.scintillaControl1.Markers[Marker.FolderOpenMid].Symbol = MarkerSymbol.BoxMinusConnected;
            this.scintillaControl1.Markers[Marker.FolderSub].Symbol = MarkerSymbol.VLine;
            this.scintillaControl1.Markers[Marker.FolderTail].Symbol = MarkerSymbol.LCorner;

            // Indentation guides
            this.scintillaControl1.IndentationGuides = IndentView.LookBoth;

            this.scintillaControl1.ReadOnly = true;
        }

        private void RegisterXPMImage(int type, string xpm)
        {
            scintillaControl1.DirectMessage(ScintillaHelper.SCI_REGISTERIMAGE, type, xpm);
        }

        private void SetModEventMask()
        {
            // Insert/Delete text only
            scintillaControl1.DirectMessage(ScintillaHelper.SCI_SETMODEVENTMASK, (IntPtr)3, (IntPtr)0);
        }

        private void SetFolding()
        {
            scintillaControl1.SetProperty("fold", "1");
            scintillaControl1.SetProperty("fold.compact", "0");
            scintillaControl1.SetProperty("fold.comment", "1");
            scintillaControl1.SetProperty("fold.preprocessor", "1");

            scintillaControl1.Margins[2].Width = 16;
            scintillaControl1.Margins[2].Type = MarginType.Symbol;
            scintillaControl1.Margins[2].Mask = Marker.MaskFolders;

            scintillaControl1.Markers[Marker.Folder].Symbol = MarkerSymbol.Plus;
            scintillaControl1.Markers[Marker.FolderOpen].Symbol = MarkerSymbol.Minus;
            scintillaControl1.Markers[Marker.FolderEnd].Symbol = MarkerSymbol.Empty;
            scintillaControl1.Markers[Marker.FolderMidTail].Symbol = MarkerSymbol.Empty;
            scintillaControl1.Markers[Marker.FolderOpenMid].Symbol = MarkerSymbol.Empty;
            scintillaControl1.Markers[Marker.FolderSub].Symbol = MarkerSymbol.Empty;
            scintillaControl1.Markers[Marker.FolderTail].Symbol = MarkerSymbol.Empty;

            scintillaControl1.SetFoldFlags(FoldFlags.LineAfterContracted); // Draw line below if collapsed
            scintillaControl1.Margins[2].Sensitive = true;

            scintillaControl1.AutomaticFold = ScintillaNET.AutomaticFold.Show | ScintillaNET.AutomaticFold.Change;
        }

        void scintillaControl1_MarginClick(object sender, MarginClickEventArgs e)
        {
            int lineNumber = scintillaControl1.LineFromPosition(e.Position);
            if (e.Margin == 1)
            {
                if (ToggleBreakpoint != null)
                    ToggleBreakpoint(this, new ScintillaHelper.MarginClickExEventArgs(scintillaControl1, e));
            }
            else if (e.Margin == 2)
            {
                this.scintillaControl1.Lines[lineNumber].ToggleFold();
            }

            this.scintillaControl1.Invalidate();
        }

        public bool AutoCompleteEnabled
        {
            get { return _autoCompleteEnabled; }
            set { _autoCompleteEnabled = value; }
        }

        public bool IgnoreLinesWithoutIndent
        {
            get { return _ignoreLinesWithoutIndent; }
            set { _ignoreLinesWithoutIndent = value; }
        }

        public bool AutoSpaceAfterComma
        {
            get { return _autoSpaceAfterComma; }
            set { _autoSpaceAfterComma = value; }
        }

        public string FixedTypeForThisKeyword
        {
            get { return _completion.FixedTypeForThis; }
            set { _completion.FixedTypeForThis = value; }
        }

        /// <summary>
        /// The rules of the completion list, the call tips and "go to definition" over this control's text.
        /// </summary>
        public ScriptCompletion Completion
        {
            get { return _completion; }
        }

        public bool CallTipsEnabled
        {
            get { return _callTipsEnabled; }
            set { _callTipsEnabled = value; }
        }

        public void EnableLineNumbers()
        {
            // set up line numbers in left margin
            int marginWidth = this.scintillaControl1.TextWidth(Style.Default, "12345");
            this.scintillaControl1.Margins[0].Type = MarginType.Number;
            this.scintillaControl1.Margins[0].Width = marginWidth + 4;
        }

        public void UndoLastModification()
        {
            this.scintillaControl1.Undo();
        }

        public void ActivateTextEditor()
        {
            _activated = true;
            this.Focus();
            this.scintillaControl1.Focus();
        }

        public void DeactivateTextEditor()
        {
            _activated = false;
        }

        public int CurrentPos
        {
            get { return scintillaControl1.CurrentPosition; }
        }

        public int CurrentLine
        {
            get { return scintillaControl1.LineFromPosition(scintillaControl1.CurrentPosition); }
        }

        public int FirstVisibleLine
        {
            get { return scintillaControl1.FirstVisibleLine; }
        }

        /// <summary>
        /// Whether to style the contents as dialog script, as opposed to regular script.
        /// </summary>
        public bool DialogScriptStyle
        {
            get { return _isDialogScript; }
            set
            {
                _isDialogScript = value;
                scintillaControl1.Lexer = value ? Lexer.Container : Lexer.Cpp;
                if (value)
                    this.scintillaControl1.StyleNeeded += ScintillaControl1_StyleNeeded;
                else
                    this.scintillaControl1.StyleNeeded -= ScintillaControl1_StyleNeeded;
            }
        }

        public void ToggleLineComment()
        {
            // There are essentially two modes of comment/uncomment here
            // addsSpace == false:
            //   comment is inserted as the first character of the line,
            //   uncommenting will not modify space characters
            // addsSpace == true:
            //   comment is inserted as the first indentation character with and additional space after,
            //   uncommenting will remove one space character after if it exists.
            const string commentLineSymbol = "//";
            bool addsSpace = _toggleLineCommentAddsSpace;
            string comment = commentLineSymbol + (addsSpace ? " " : "");
            bool setSelectionAtEnd = false;
            int selStart, selEnd;

            if (string.IsNullOrEmpty(scintillaControl1.SelectedText))
            {
                int tmpline = scintillaControl1.LineFromPosition(scintillaControl1.CurrentPosition);
                selStart = scintillaControl1.Lines[tmpline].Position;
                selEnd = scintillaControl1.Lines[tmpline].EndPosition;
            }
            else
            {
                int tmplineStart = scintillaControl1.LineFromPosition(scintillaControl1.SelectionStart);
                int tmplineEnd = scintillaControl1.LineFromPosition(scintillaControl1.SelectionEnd);

                selStart = scintillaControl1.Lines[tmplineStart].Position;
                selEnd = scintillaControl1.Lines[tmplineEnd].EndPosition;
                setSelectionAtEnd = true;
            }

            int lineSelStart = scintillaControl1.LineFromPosition(selStart);
            int lineSelEnd = scintillaControl1.LineFromPosition(selEnd);

            string firstLine = scintillaControl1.Lines[lineSelStart].Text;
            bool isUncomment = firstLine.Trim().StartsWith(commentLineSymbol);

            scintillaControl1.BeginUndoAction();

            for (int i = lineSelStart; i < lineSelEnd; i++)
            {
                Line line = scintillaControl1.Lines[i];
                int lineStartPos = line.Position;
                int lineEndPos = line.EndPosition;
                int lineIndentPos = scintillaControl1.GetLineIndentationPosition(i);

                string lineText = scintillaControl1.GetTextRange(lineIndentPos, lineEndPos - lineIndentPos);

                if (isUncomment)
                {
                    bool canUncommentLine = lineText.StartsWith(commentLineSymbol);
                    if (!canUncommentLine) continue;

                    int len = commentLineSymbol.Length;
                    for (; len < lineText.Length; len++)
                    {
                        if (lineText[len] != '/') break;
                    }

                    if(addsSpace && len < lineText.Length && lineText[len] == ' ')
                    {
                        len++;
                    }

                    scintillaControl1.SetSel(lineIndentPos, lineIndentPos + len);
                    scintillaControl1.ReplaceSelection("");
                }
                else
                {
                    if (addsSpace)
                    {
                        if (string.IsNullOrEmpty(lineText.Trim()))
                            this.scintillaControl1.InsertText(lineIndentPos, commentLineSymbol);
                        else
                            this.scintillaControl1.InsertText(lineIndentPos, comment);
                    } 
                    else
                    {
                        this.scintillaControl1.InsertText(lineStartPos, comment);
                    }
                }
            }

            if (setSelectionAtEnd)
            {
                selStart = scintillaControl1.Lines[lineSelStart].Position;
                selEnd = scintillaControl1.Lines[lineSelEnd - 1].EndPosition;
                scintillaControl1.SetSel(selStart, selEnd - 1);
            }
            else
            {
                scintillaControl1.GotoPosition(selEnd);
                scintillaControl1.CurrentPosition = selStart;
                scintillaControl1.SetEmptySelection(scintillaControl1.CurrentPosition);
            }

            scintillaControl1.EndUndoAction();
        }

        public void GoToPosition(int newPos)
        {
            int lineNum = scintillaControl1.LineFromPosition(newPos);
            if ((lineNum <= scintillaControl1.FirstVisibleLine) ||
                (lineNum >= scintillaControl1.FirstVisibleLine + scintillaControl1.LinesOnScreen))
            {
                int bottomLine = lineNum + (scintillaControl1.LinesOnScreen / 2);
                if (bottomLine > scintillaControl1.Lines.Count)
                {
                    bottomLine = scintillaControl1.Lines.Count - 1;
                }
                int topLine = lineNum - (scintillaControl1.LinesOnScreen / 2);
                if (topLine < 0)
                {
                    topLine = 0;
                }
                scintillaControl1.Lines[bottomLine].Goto();
                scintillaControl1.Lines[topLine].Goto();
            }

            scintillaControl1.GotoPosition(newPos);
        }

        public void SelectCurrentLine()
        {
			scintillaControl1.GotoPosition(scintillaControl1.Lines[this.CurrentLine].Position);
			scintillaControl1.ExecuteCmd(Command.LineEndExtend);
			scintillaControl1.LineScroll(0, 0 - scintillaControl1.SelectedText.Length);
        }

        public void AddBreakpoint(int lineNumber)
        {
            scintillaControl1.Lines[lineNumber].MarkerAdd(MARKER_TYPE_BREAKPOINT);
            scintillaControl1.Lines[lineNumber].MarkerAdd(MARKER_TYPE_BREAKPOINT2);
        }

        public bool IsBreakpointOnLine(int lineNumber)
        {
            return (scintillaControl1.Lines[lineNumber].MarkerGet() & MARKER_MASK_BREAKPOINT) != 0;
        }

        public void RemoveBreakpoint(int lineNumber)
        {
            scintillaControl1.Lines[lineNumber].MarkerDelete(MARKER_TYPE_BREAKPOINT);
            scintillaControl1.Lines[lineNumber].MarkerDelete(MARKER_TYPE_BREAKPOINT2);
        }

        public int[] GetLineNumbersForAllBreakpoints()
        {
            List<int> breakpointLines = new List<int>();
            int line = 0;
            while (line >= 0)
            {
                int next_line = scintillaControl1.Lines[line].MarkerNext(MARKER_MASK_BREAKPOINT);
                if (next_line <= line) break;

                line = next_line + 1;
                breakpointLines.Add(line);

            }
            return breakpointLines.ToArray();
        }

        public void ShowCurrentExecutionPoint(int lineNumber)
        {
            scintillaControl1.Lines[lineNumber - 1].MarkerAdd(MARKER_TYPE_CURRENT_STATEMENT);
            scintillaControl1.Lines[lineNumber - 1].MarkerAdd(MARKER_TYPE_CURRENT_STATEMENT2);
        }

        public void HideCurrentExecutionPoint()
        {
            scintillaControl1.MarkerDeleteAll(MARKER_TYPE_CURRENT_STATEMENT);
            scintillaControl1.MarkerDeleteAll(MARKER_TYPE_CURRENT_STATEMENT2);
        }

        public void ShowErrorMessagePopup(string errorMessage)
        {
            Form activeForm = Form.ActiveForm;

            _errorPopup = new ErrorPopup(errorMessage);
            int x = scintillaControl1.PointXFromPosition(this.scintillaControl1.CurrentPosition) + 200;
            int y = scintillaControl1.PointYFromPosition(this.scintillaControl1.CurrentPosition) + 40;
            Point mainWindowOffset = this.PointToScreen(new Point(0, 0));
            _errorPopup.Location = new Point(mainWindowOffset.X + x, mainWindowOffset.Y + y);
            _errorPopup.Show(this);

            // don't allow the popup to steal the focus
            if (activeForm != null)
            {
                activeForm.Activate();
            }
        }

        public void HideErrorMessagePopup()
        {
            if (_errorPopup != null)
            {
                _errorPopup.Hide();
                _errorPopup.Dispose();
                _errorPopup = null;
            }
        }

        public void ClearAllKeyWords()
        {
            for (WordListType type = WordListType.Keywords; type <= WordListType.Marker; ++type)
            {
                scintillaControl1.SetKeywords((int)type, "");
            }
            foreach (var set in _keywordSets) set.Clear();
            _keywords.Clear();
            _completion.Keywords.Clear();
        }

        // We need this to comply to the IScriptEditorControl
        public void SetKeyWords(string keyWords)
        {
            SetKeyWords(keyWords, WordListType.Keywords, false);
        }

        public void SetKeyWords(string keyWords, WordListType type, bool dialogKeywords = false)
        {
            scintillaControl1.SetKeywords((int)type, keyWords);

            // Remove previous set keywords of the given type, then add new ones
            if (_keywordSets[(int)type] == null) _keywordSets[(int)type] = new List<string>();
            if (type == WordListType.Keywords) // other words are added differently
            {
                _completion.AddKeywords(keyWords);
            }
            // Need to remove keywords from the full list, only corresponding to the given kind and set
            var thisKeyList = dialogKeywords ? _dialogKeywords : _keywords;
            foreach (var k in _keywordSets[(int)type])
                thisKeyList.Remove(k);
            _keywordSets[(int)type].Clear();
            SetNormalKeywords(keyWords, type, dialogKeywords);
        }

        private void SetNormalKeywords(string keyWords, WordListType type, bool dialogKeywords)
        {
            string[] arr = keyWords.Split(' ');
            var thisKeyList = dialogKeywords ? _dialogKeywords : _keywords;
            foreach (string s in arr)
            {
                string s_trimmed = s.Trim();
                if (!string.IsNullOrEmpty(s_trimmed))
                {
                    _keywordSets[(int)type].Add(s_trimmed);
                    thisKeyList.Add(s_trimmed);
                }
            }
        }

        public void SetFillupKeys(string fillupKeys)
        {
            // pressing ( [ or . will auto-complete
            this.scintillaControl1.AutoCSetFillUps(fillupKeys);
            _fillupKeys = fillupKeys;
        }

        public void SetSavePoint()
        {
            this.scintillaControl1.SetSavePoint();
            this.scintillaControl1.ReadOnly = true;
        }

        public void SetText(string newText)
        {
            SetText(newText, true);
        }

        public void SetTextModified(string newText)
        {
            SetText(newText, false);
        }

        public void SetText(string newText, bool clearModified)
        {
            bool shouldBeReadOnly = this.scintillaControl1.ReadOnly;
            this.scintillaControl1.ReadOnly = false;

            this.scintillaControl1.Text = newText;
            this.scintillaControl1.ConvertEols(Eol.CrLf);
            if (clearModified)
            {
                this.scintillaControl1.SetSavePoint();
                this.scintillaControl1.EmptyUndoBuffer();
            }

            this.scintillaControl1.ReadOnly = shouldBeReadOnly;
        }

        public void SetAutoCompleteSource(IScript script)
        {
            _completion.Source = script;
        }

        public void ModifyText(string newText)
        {
            this.scintillaControl1.Text = newText;
        }

        public string GetText()
        {
            string text = this.scintillaControl1.Text;

            while (text.EndsWith("\0"))
            {
                text = text.Substring(0, text.Length - 1);
            }

            return text;
        }

        public bool IsModified
        {
            get { return this.scintillaControl1.Modified; }
        }

        /// <summary>
        /// Search for the exact text match in the script, and returns
        /// the corresponding line number. Returns -1 if no such text was found.
        /// plainCodeOnly tells if comments and string literals should be ignored.
        /// </summary>
        public int FindLineNumberForText(string text, bool plainCodeOnly)
        {
            // Here's a problem: InsideStringOrComment relies on scintilla styling;
            // but styling is not necessarily present at the time if we just loaded a document.
            // So we force the styling in case it was not done here yet.
            string currentText = this.scintillaControl1.Text;
            int pos;
            for (pos = currentText.IndexOf(text);
                pos >= 0 && plainCodeOnly && InsideStringOrCommentForceStyling(pos, text.Length);
                pos = currentText.IndexOf(text, pos + text.Length))
            {
            }

            if (pos >= 0)
            {
                return FindLineNumberForCharacterIndex(pos);
            }
            return -1;
        }

        /// <summary>
        /// Search the script for the regex pattern, and returns
        /// the corresponding line number. Returns -1 if no such text was found.
        /// plainCodeOnly tells if comments and string literals should be ignored.
        /// </summary>
        public int FindLineNumberForPattern(string pattern, bool plainCodeOnly)
        {
            // Here's a problem: InsideStringOrComment relies on scintilla styling;
            // but styling is not necessarily present at the time if we just loaded a document.
            // So we force the styling in case it was not done here yet.
            string currentText = this.scintillaControl1.Text;
            Regex regex = new Regex(pattern);
            Match match;
            for (match = regex.Match(currentText);
                match.Success && plainCodeOnly && InsideStringOrCommentForceStyling(match.Index, match.Length);
                match = regex.Match(currentText, match.Index + match.Length))
            {
            }

            if (match.Success)
            {
                return FindLineNumberForCharacterIndex(match.Index);
            }
            return -1;
        }

        public int FindLineNumberForCharacterIndex(int pos)
        {
            return this.scintillaControl1.LineFromPosition(pos) + 1;
        }

        public void GoToLine(int lineNum)
        {
            this.scintillaControl1.Lines[lineNum].EnsureVisible();
            if (lineNum > 0)
            {
                this.scintillaControl1.Lines[lineNum - 1].EnsureVisible();
            }

            int bottomLine = lineNum + (scintillaControl1.LinesOnScreen / 2);
            if (bottomLine > scintillaControl1.Lines.Count)
            {
                bottomLine = scintillaControl1.Lines.Count - 1;
            }
            int topLine = lineNum - (scintillaControl1.LinesOnScreen / 2);
            if (topLine < 0)
            {
                topLine = 0;
            }
            scintillaControl1.Lines[bottomLine].Goto();
            scintillaControl1.Lines[topLine].Goto();
            this.scintillaControl1.Lines[lineNum - 1].Goto();
        }

        public void Cut()
        {
            this.scintillaControl1.Cut();
        }

        public void Copy()
        {
            this.scintillaControl1.Copy();
        }

        public bool CanCutAndCopy()
        {
            return IsSomeSelectedText();
        }

        public bool IsSomeSelectedText()
        {
            return (this.scintillaControl1.SelectionStart != this.scintillaControl1.SelectionEnd);
        }

        public string SelectedText
        {
            get { return this.scintillaControl1.SelectedText; }
        }

        public bool CanPaste()
        {
            try
            {
                return Clipboard.ContainsText();
            }
            catch (ExternalException)
            {
                return false;
            }
        }

        public void Paste()
        {
            this.scintillaControl1.Paste();
        }

        public bool CanUndo()
        {
            bool shouldBeReadOnly = scintillaControl1.ReadOnly;
            scintillaControl1.ReadOnly = false;
            bool res = scintillaControl1.CanUndo;
            scintillaControl1.ReadOnly = shouldBeReadOnly;
            return res;
        }

        public void Undo()
        {
            this.scintillaControl1.Undo();
        }

        public bool CanRedo()
        {
            bool shouldBeReadOnly = scintillaControl1.ReadOnly;
            scintillaControl1.ReadOnly = false;
            bool res = scintillaControl1.CanRedo;
            scintillaControl1.ReadOnly = shouldBeReadOnly;
            return res;
        }

        public void Redo()
        {
            this.scintillaControl1.Redo();
        }

        public void ShowAutocompleteNow()
        {
            ShowAutoCompleteIfAppropriate(0);
        }

        public void SetSelection(int pos, int length)
        {
            scintillaControl1.Lines[scintillaControl1.LineFromPosition(pos)].EnsureVisible();
            scintillaControl1.SetSel(pos, pos + length);
        }

        public ScriptTokenReference FindNextOccurrence(string text, bool caseSensitive, bool jumpToStart)
        {
            StringComparison comparisonType = StringComparison.CurrentCulture;
            if (!caseSensitive)
            {
                comparisonType = StringComparison.CurrentCultureIgnoreCase;
            }
            string documentText = GetText();
            int currentPos = this.scintillaControl1.CurrentPosition;
            int nextPos = -1;
            if (currentPos < documentText.Length)
            {
                nextPos = documentText.IndexOf(text, currentPos, comparisonType);
            }
            if (nextPos < 0)
            {
                if (!jumpToStart)
                {
                    return null;
                }
                nextPos = documentText.IndexOf(text, 0, comparisonType);
                if (nextPos < 0)
                {
                    return null;
                }
            }

            SetSelection(nextPos, text.Length);

            return GetTokenReferenceForCurrentState();
        }

        public ScriptTokenReference GetTokenReferenceForCurrentState()
        {
            int nextPos = scintillaControl1.SelectionStart;
            int lineIndex = scintillaControl1.LineFromPosition(nextPos);
            string line = scintillaControl1.Lines[lineIndex].Text;
            return new ScriptTokenReference
            {
                CharacterIndex = nextPos,
                CurrentLine = line,
                LineIndex = lineIndex,
                Token = this.SelectedText,
                Script = _completion.Source
            };
        }

        public void ReplaceSelectedText(string withText)
        {
            scintillaControl1.ReplaceSelection(withText);
        }

        public string GetFullTypeNameAtCursor()
        {
            return GetFullTypeNameAtPosition(scintillaControl1.CurrentPosition);
        }

        public string GetFullTypeNameAtPosition(int charIndex)
        {
            return _completion.FullTypeNameAt(charIndex);
        }

        public void OnSavePointLeft(object sender, EventArgs e)
        {
            if (IsModifiedChanged != null)
            {
                IsModifiedChanged(sender, e);
            }
        }

        public void OnSavePointReached(object sender, EventArgs e)
        {
            if (IsModifiedChanged != null)
            {
                IsModifiedChanged(sender, e);
            }
        }

        private Tuple<int, int> GetBraceAndMatchingBracePositions()
        {
            if (InsideStringOrComment(false))
                return Tuple.Create(INVALID_POSITION, INVALID_POSITION);
            if (_isDialogScript && !scintillaControl1.Lines[scintillaControl1.CurrentLine].Text.StartsWith(" "))
                return Tuple.Create(INVALID_POSITION, INVALID_POSITION);

            int currentPos = scintillaControl1.CurrentPosition;
            int prevChar = scintillaControl1.GetCharAt(currentPos - 1);
            int curChar = scintillaControl1.GetCharAt(currentPos);
            bool isBraceBefore = (prevChar == '{' || prevChar == '}' || prevChar == '(' || prevChar == ')');
            bool isBraceAfter = (curChar == '{' || curChar == '}' || curChar == '(' || curChar == ')');
            
            if (isBraceBefore)
            {
                return Tuple.Create(currentPos - 1, scintillaControl1.BraceMatch(currentPos - 1));
            }
            if (isBraceAfter)
            {
                return Tuple.Create(currentPos, scintillaControl1.BraceMatch(currentPos));
            }
            return Tuple.Create(INVALID_POSITION, INVALID_POSITION);
        }

        public void DoIdentationAlignAfterBrace()
        {
            Tuple<int, int> pos = GetBraceAndMatchingBracePositions();
            int currentPos = pos.Item1;
            int matchPos = pos.Item2;
            if (matchPos >= 0)
            {
                AlignIndentation(currentPos, matchPos);
            }
            _doAlignIdentation = false;
        }

        public void ShowMatchingBraceIfPossible()
        {
            Tuple<int, int> pos = GetBraceAndMatchingBracePositions();
            if (pos.Item1 < 0 && pos.Item2 < 0)
                return; // no braces found under cursor

            int currentPos = pos.Item1;
            int matchPos = pos.Item2;
            if (matchPos >= 0)
            {
                scintillaControl1.BraceHighlight(matchPos, currentPos);
            }
            else
            {
                scintillaControl1.BraceBadLight(currentPos);
            }
            _braceMatchVisible = true;
        }

        private void AlignIndentation(int posToAlign, int posToAlignWith)
        {
            int lineToAlign = scintillaControl1.LineFromPosition(posToAlign);
            int lineToAlignWith = scintillaControl1.LineFromPosition(posToAlignWith);
            int indentOfPosToAlignWith = scintillaControl1.Lines[lineToAlignWith].Indentation;
            scintillaControl1.Lines[lineToAlign].Indentation = indentOfPosToAlignWith;
        }

        private void OnUpdateUI(object sender, EventArgs e)
        {
            if (_braceMatchVisible)
            {
                scintillaControl1.BraceBadLight(INVALID_POSITION);
                _braceMatchVisible = false;
            }

            if (_doAlignIdentation)
            {
                DoIdentationAlignAfterBrace();
            }

            if (_doShowAutocomplete)
            {
                if (_autoCompleteEnabled)
                {
                    ShowAutoCompleteIfAppropriate(AUTOCOMPLETE_MINIMUM_WORD_LENGTH);
                }
                _doShowAutocomplete = false;
            }

            if (_doCalltip)
            {
                if ((_callTipsEnabled) && (!IgnoringCurrentLine()))
                {
                    ShowFunctionCalltip();
                }
                _doCalltip = false;
            }

            if (UpdateUI != null)
            {
                UpdateUI(this, null);
            }

            UpdateStatusText();

            if(_skipBraceMatchOnce)
            {
                _skipBraceMatchOnce = false;
            }
            else
            {
                ShowMatchingBraceIfPossible();
            }
        }

        private void UpdateStatusText()
        {
            var currentPos = this.scintillaControl1.CurrentPosition;
            var currentLine = this.scintillaControl1.LineFromPosition(currentPos);
            var currentColumn = currentPos - this.scintillaControl1.Lines[currentLine].Position;
            var selected = this.scintillaControl1.SelectionEnd - this.scintillaControl1.SelectionStart;
            var selectedLineStart = this.scintillaControl1.LineFromPosition(this.scintillaControl1.SelectionStart);
            var selectedLineEnd = this.scintillaControl1.LineFromPosition(this.scintillaControl1.SelectionEnd);
            var selectedLines = selectedLineEnd - selectedLineStart;
            if (selected > 0)
                GUIController.Instance.UpdateStatusBarText((selectedLines>0 ? (selectedLines+1) + " lines, " : "") + selected + " characters selected");
            else
                GUIController.Instance.UpdateStatusBarText("Line " + (currentLine+1) + ", Column " + (currentColumn+1));
        }

        private void OnCharAdded(object sender, ScintillaNET.CharAddedEventArgs e)
        {
            // Reset to normal fillups
            this.scintillaControl1.AutoCSetFillUps(_fillupKeys);

            if((e.Char == '(') || (e.Char == '{'))
            {
                _skipBraceMatchOnce = true;
            }

            if (e.Char == 10) // Enter/Return
            {
                int lineNumber = scintillaControl1.LineFromPosition(scintillaControl1.CurrentPosition);
                if (lineNumber > 0)
                {
                    int previousLineIndent = scintillaControl1.Lines[lineNumber - 1].Indentation;
                    string previousLine = scintillaControl1.Lines[lineNumber - 1].Text.Trim('\r', '\n', '\0');
                    if (previousLine.EndsWith("{"))
                    {
                        previousLineIndent += scintillaControl1.TabWidth;
                    }
                    scintillaControl1.Lines[lineNumber].Indentation = previousLineIndent;
                    scintillaControl1.GotoPosition(scintillaControl1.GetLineIndentationPosition(lineNumber));
                }
            }
            // The following events must be piped to the UpdateUI event,
            // otherwise they don't work properly
            else if ((e.Char == '}') || (e.Char == ')'))
            {
                if (!InsideStringOrComment(true))
                {
                    if (_autoDedentClosingBrace) _doAlignIdentation = true;
                }

                if (scintillaControl1.CallTipActive)
                {
                    scintillaControl1.CallTipCancel();
                }
            }
            else if ((e.Char == '(') || (e.Char == ','))
            {
                bool insideString = InsideStringOrComment(true);
                if ((e.Char == ',') && (!insideString) &&
                    (_autoSpaceAfterComma))
                {
                    scintillaControl1.AddText(" ");
                }

                _doCalltip = !insideString;
            }
            else if ((e.Char == '.') && (!scintillaControl1.AutoCActive))
            {
                _doShowAutocomplete = true;
            }
            else if (((Char.IsLetterOrDigit((char)e.Char) || (e.Char == '_') || (e.Char == ' ')) && (!scintillaControl1.AutoCActive)))
            {
                _doShowAutocomplete = true;
            }
            if (CharAdded != null)
            {
                CharAdded(e.Char);
            }
        }

        private void ScintillaControl1_Delete(object sender, ModificationEventArgs e)
        {
            if (TextModified != null)
            {
                TextModified(e.Position, e.Text.Length, false);
            }
        }

        private void ScintillaControl1_Insert(object sender, ModificationEventArgs e)
        {
            if (TextModified != null)
            {
                TextModified(e.Position, e.Text.Length, true);
            }
        }

        // prevents keyboard sending non-printable characters to scintilla text buffer
        private void ScintillaControl1_KeyPress(object sender, KeyPressEventArgs e)
        {
            if (e.KeyChar < 32)
            {
                // Prevent control characters from getting inserted
                e.Handled = true;
                return;
            }
        }

        private void OnModifyAttemptOnReadOnly(object sender, EventArgs e)
        {
            if (AttemptModify != null)
            {
                bool allowModify = true;
                AttemptModify(ref allowModify);
                if (allowModify)
                {
                    this.scintillaControl1.ReadOnly = false;
                }
            }
            else
            {
                this.scintillaControl1.ReadOnly = false;
            }
        }

        private void scintillaControl1_DwellEnd(object sender, DwellEventArgs e)
        {
            if (_dwellCalltipVisible)
            {
                scintillaControl1.CallTipCancel();
                _dwellCalltipVisible = false;
            }
        }

        private void scintillaControl1_DwellStart(object sender, ScintillaNET.DwellEventArgs e)
        {
            if ((_callTipsEnabled) && (e.Position > 0) &&
                (!scintillaControl1.CallTipActive) &&
                (!scintillaControl1.AutoCActive) &&
                (!InsideStringOrComment(e.Position)) &&
                _activated && !TabbedDocumentManager.HoveringTabs
                && !ScriptEditor.HoveringCombo)
            {
                ShowCalltip(_completion.HoverTipAt(e.Position));
                _dwellCalltipVisible = true;
            }
        }

        public ScriptStruct FindGlobalVariableOrType(string type)
        {
            return _completion.FindGlobalVariableOrType(type);
        }

        private void ShowAutoComplete(CompletionList list)
        {
            if (list == null)
            {
                return;
            }
            if (OnBeforeShowingAutoComplete != null)
            {
                OnBeforeShowingAutoComplete(this, null);
            }
            if (list.Entries.Count > 0)
            {
                scintillaControl1.AutoCShow(list.CharsTyped, string.Join(" ", list.Entries));
            }
        }

        /// <summary>
        /// Checks whether the cursor is inside a string literal or a comment.
        /// </summary>
        /// <param name="charJustAdded">Set to true if calling from OnCharAdded,
        /// because the new character won't have any formatting yet.</param>
        private bool InsideStringOrComment(bool charJustAdded)
        {
            return InsideStringOrComment(scintillaControl1.CurrentPosition - (charJustAdded ? 1 : 0));
        }

        public bool InsideStringOrComment(int position)
        {
            return _completion.InsideStringOrComment(position);
        }

        public bool InsideStringOrCommentStyleOnly(int position)
        {
            int style = this.scintillaControl1.GetStyleAt(position);
            return ((style == Style.Cpp.CommentLine) || (style == Style.Cpp.Comment) ||
                (style == Style.Cpp.CommentDoc) || (style == Style.Cpp.CommentLineDoc) ||
                (style == Style.Cpp.String));
        }

        /// <summary>
        /// Forces styling prior to testing whether this is inside comment or string literal.
        /// WARNING: may take a long time, use with care only when strictly required for the
        /// operation to work.
        /// </summary>
        public bool InsideStringOrCommentForceStyling(int position, int length)
        {
            int styledUpTo = scintillaControl1.GetEndStyled();
            if (position > styledUpTo)
            {
                scintillaControl1.Colorize(styledUpTo, position + length);
            }

            return InsideStringOrCommentStyleOnly(position);
        }

        private bool IgnoringCurrentLine()
        {
            if (_ignoreLinesWithoutIndent)
            {
                int lineNumber = scintillaControl1.LineFromPosition(scintillaControl1.CurrentPosition);
                int lineIndent = scintillaControl1.Lines[lineNumber].Indentation;
                if (lineIndent == 0)
                {
                    return true;
                }
            }
            return false;
        }

        private void ShowAutoCompleteIfAppropriate(int minimumLength)
        {
            if (IgnoringCurrentLine())
            {
                return;
            }
            ShowAutoComplete(_completion.ListAtCaret(minimumLength));
        }

        private void ShowFunctionCalltip()
        {
            ShowCalltip(_completion.CallTipAtCaret());
        }

        private void ShowCalltip(CallTip callTip)
        {
            if (callTip == null)
            {
                return;
            }
            if (callTip.EnumList != null)
            {
                ShowAutoComplete(callTip.EnumList);
                return;
            }
            this.scintillaControl1.CallTipShow(callTip.Position, callTip.Text);
            this.scintillaControl1.CallTipSetHlt(callTip.HighlightStart, callTip.HighlightEnd);
        }

        public ScriptFunction FindFunctionAtCurrentPosition()
        {
            int currentPos = this.scintillaControl1.CurrentPosition;
            ScriptFunction func = _completion.Source.AutoCompleteData.Functions.Find(
                c => c.StartsAtCharacterIndex <= currentPos && c.EndsAtCharacterIndex >= currentPos);
            return func;
        }

        public List<ScriptVariable> GetListOfLocalVariablesForCurrentPosition(bool searchWholeFunction)
        {
            return GetListOfLocalVariablesForCurrentPosition(searchWholeFunction, this.scintillaControl1.CurrentPosition);
        }

        public List<ScriptVariable> GetListOfLocalVariablesForCurrentPosition(bool searchWholeFunction, int currentPos)
        {
            return _completion.LocalVariablesAt(currentPos, searchWholeFunction);
        }

        private void ContextMenuChooseOption(object sender, EventArgs e)
        {
            ToolStripMenuItem item = (ToolStripMenuItem)sender;
            if (item.Name == CONTEXT_MENU_CUT)
            {
                this.Cut();
            }
            else if (item.Name == CONTEXT_MENU_COPY)
            {
                this.Copy();
            }
            else if (item.Name == CONTEXT_MENU_PASTE)
            {
                this.Paste();
            }

            if (ActivateContextMenu != null)
            {
                ActivateContextMenu(item.Name);
            }
        }

        private void ScintillaWrapper_MouseUp(object sender, MouseEventArgs e)
        {
            if (e.Button == MouseButtons.Right)
            {
                int clickAtPos = scintillaControl1.CharPositionFromPoint(e.X, e.Y);
                if ((clickAtPos < scintillaControl1.SelectionStart) ||
                    (clickAtPos > scintillaControl1.SelectionEnd))
                {
                    scintillaControl1.GotoPosition(clickAtPos);
                }

                EventHandler onClick = new EventHandler(ContextMenuChooseOption);
                ContextMenuStrip menu = new ContextMenuStrip();

                if (ConstructContextMenu != null)
                {
                    ConstructContextMenu(menu, clickAtPos);
                }
                if (menu.Items.Count > 0)
                {
                    menu.Items.Add(new ToolStripSeparator());
                }

                ToolStripMenuItem menuItem;

                menuItem = new ToolStripMenuItem("Cut", Factory.GUIController.ImageList.Images["CutIcon"], onClick, CONTEXT_MENU_CUT);
                menuItem.ShortcutKeys = Keys.Control | Keys.X;
                menuItem.Enabled = this.CanCutAndCopy();
                menu.Items.Add(menuItem);

                menuItem = new ToolStripMenuItem("Copy", Factory.GUIController.ImageList.Images["CopyIcon"], onClick, CONTEXT_MENU_COPY);
                menuItem.ShortcutKeys = Keys.Control | Keys.C;
                menuItem.Enabled = this.CanCutAndCopy();
                menu.Items.Add(menuItem);

                menuItem = new ToolStripMenuItem("Paste", Factory.GUIController.ImageList.Images["PasteIcon"], onClick, CONTEXT_MENU_PASTE);
                menuItem.ShortcutKeys = Keys.Control | Keys.V;
                menuItem.Enabled = this.CanPaste();
                menu.Items.Add(menuItem);

                menu.Show(this.scintillaControl1, e.X, e.Y);
            }
        }

        public int TextLength
        {
            get { return scintillaControl1.TextLength; }
        }

        public int LineCount
        {
            get { return scintillaControl1.Lines.Count; }
        }

        public string ScriptFont
        {
            set { _scriptFont = value; }
            get { return _scriptFont; }
        }

        public int ScriptFontSize
        {
            set { _scriptFontSize = value; }
            get { return _scriptFontSize; }
        }

        public string CallTipFont
        {
            set { _calltipFont = value; }
            get { return _calltipFont; }
        }

        public int CallTipFontSize
        {
            set { _calltipFontSize = value; }
            get { return _calltipFontSize; }
        }

        public bool ToggleLineCommentAddsSpace
        {
            set { _toggleLineCommentAddsSpace = value; }
            get { return _toggleLineCommentAddsSpace; }
        }

        void IScriptEditorControl.ShowLineNumbers()
        {
            EnableLineNumbers();
        }

        Control IScriptEditorControl.Control
        {
            get { return this; }
        }

        string IScriptEditorControl.Text
        {
            get { return GetText(); }
            set { SetText(value); }
        }

        int IScriptEditorControl.SelectionStart
        {
            get { return scintillaControl1.SelectionStart; }
        }

        int IScriptEditorControl.SelectionEnd
        {
            get { return scintillaControl1.SelectionEnd; }
        }

        string IScriptEditorControl.SelectedText
        {
            get { return scintillaControl1.SelectedText; }
        }

        int IScriptEditorControl.CursorPosition
        {
            get { return scintillaControl1.CurrentPosition; }
        }

        int IScriptEditorControl.GetLineNumberForPosition(int position)
        {
            return scintillaControl1.LineFromPosition(position) + 1;
        }

        public string GetTextForLine(int lineNumber)
        {
            return scintillaControl1.Lines[lineNumber - 1].Text;
        }

        string IScriptEditorControl.GetTypeNameAtCursor()
        {
            return GetFullTypeNameAtCursor();
        }

        public void ResetSelection()
        {
            scintillaControl1.SelectionStart = 0;
            scintillaControl1.SelectionEnd = 0;
            scintillaControl1.CurrentPosition = 0;
        }

        /// <summary>
        /// 
        /// </summary>
        /// <param name="t"></param>
        private void LoadColorTheme(ColorTheme t)
        {
            _theme = t;
            UpdateColorTheme();
        }

        /// <summary>
        /// Custom style the script, depending on a current mode.
        /// </summary>
        /// <param name="sender"></param>
        /// <param name="e"></param>
        private void ScintillaControl1_StyleNeeded(object sender, StyleNeededEventArgs e)
        {
            if (!_isDialogScript) return;

            int line_number = scintillaControl1.LineFromPosition(scintillaControl1.GetEndStyled());
            int end_pos = e.Position;

            StyleDialogScript(line_number, end_pos);
        }

        private void StyleDialogScript(int linenum, int end)
        {
            int line_length = scintillaControl1.Lines[linenum].Length;
            int start_pos = scintillaControl1.Lines[linenum].Position;
            int laststyle = start_pos;

            int stylingMode = Style.Cpp.Default;
            if (start_pos > 0) stylingMode = scintillaControl1.GetStyleAt(start_pos - 1);

            bool onNewLine = true;
            bool atNewWord = true;
            bool onScriptLine = false;
            int i;
            scintillaControl1.StartStyling(start_pos);

            for (i = start_pos; i < end; i++)
            {
                char c = (char)scintillaControl1.GetCharAt(i);

                // Handle end of line
                if (c == '\n')
                {
                    onNewLine = true;
                    atNewWord = false;
                    onScriptLine = false;
                    // The multiline comments and strings should keep their style;
                    // everything else is cut of at the end of the line
                    if (stylingMode != Style.Cpp.Comment && stylingMode != Style.Cpp.String)
                    {
                        if (laststyle < i)
                        {
                            scintillaControl1.SetStyling(i - laststyle, stylingMode);
                            laststyle = i;
                        }
                        stylingMode = Style.Cpp.Default;
                    }
                    continue;
                }

                // Handle new non-empty line
                if (onNewLine)
                {
                    // first whitespace on a new line triggers normal script
                    if (Char.IsWhiteSpace(c))
                    {
                        onScriptLine = true;
                        onNewLine = false;
                        atNewWord = true;
                        continue;
                    }
                    // first non-whitespace on a new line: switch to dialog script style
                    // (unless we are inside a multiline comment or string)
                    else if (stylingMode != Style.Cpp.CommentLine &&
                        stylingMode != Style.Cpp.String)
                    {
                        scintillaControl1.SetStyling(i - laststyle, stylingMode);
                        stylingMode = Style.Cpp.Word2;
                        laststyle = i;
                    }
                    onNewLine = false;
                    atNewWord = true;
                }

                // Handle inside comments
                if (stylingMode == Style.Cpp.CommentLine)
                {
                    // if inside a one-line comment, then just skip everything (except EOL)
                    continue;
                }
                else if (stylingMode == Style.Cpp.Comment)
                {
                    // if inside a multiline comment, then test for the comment end
                    if (c == '/' && scintillaControl1.GetCharAt(i - 1) == '*')
                    {
                        scintillaControl1.SetStyling(i - laststyle + 1, stylingMode);
                        stylingMode = Style.Cpp.Default;
                        laststyle = i + 1;
                        atNewWord = true;
                    }
                    continue;
                }

                // Handle inside strings
                if (stylingMode == Style.Cpp.String)
                {
                    // test for the string end
                    if (c == '"')
                    {
                        scintillaControl1.SetStyling(i - laststyle + 1, stylingMode);
                        laststyle = i + 1;
                        stylingMode = Style.Cpp.Default;
                        atNewWord = true;
                    }
                    continue;
                }

                if (!Char.IsLetterOrDigit(c))
                {
                    string lastword = previousWordFrom(i);
                    if (lastword.Length != 0)
                    {
                        int newMode = stylingMode;
                        if (onScriptLine && _keywords.Contains(lastword.Trim())) newMode = Style.Cpp.Word;
                        if (!onScriptLine && stylingMode == Style.Cpp.Word2) // before colon
                        {
                            if (lastword.Trim() == "return" || lastword.Trim() == "stop") newMode = Style.Cpp.Word;
                        }
                        if (newMode != stylingMode)
                        {
                            scintillaControl1.SetStyling(i - laststyle - lastword.Length, stylingMode);
                            scintillaControl1.SetStyling(lastword.Length, newMode);
                            laststyle = i;
                        }
                    }
                }

                // Handle regular script
                if (onScriptLine)
                {
                    if (isOperator(c))
                    {
                        scintillaControl1.SetStyling(i - laststyle, stylingMode);
                        scintillaControl1.SetStyling(1, Style.Cpp.Operator);
                        stylingMode = Style.Cpp.Default;
                        laststyle = i + 1;
                    }
                    // Style the numbers only when the digit is the first character in a word
                    else if (atNewWord && Char.IsDigit(c))
                    {
                        scintillaControl1.SetStyling(i - laststyle, stylingMode);
                        stylingMode = Style.Cpp.Number;
                        laststyle = i;
                    }
                    else if (c == '"')
                    {
                        stylingMode = Style.Cpp.String;
                    }
                    else if (Char.IsWhiteSpace(c) || Char.IsPunctuation(c))
                    {
                        scintillaControl1.SetStyling(i - laststyle, stylingMode);
                        stylingMode = Style.Cpp.Default;
                        laststyle = i;
                    }
                }
                // Handle dialog script
                else
                {
                    if (c == ':')
                    {
                        scintillaControl1.SetStyling(i - laststyle + 1, stylingMode);
                        laststyle = i + 1;
                        stylingMode = Style.Cpp.Number;
                    }
                    if (c == '@' && stylingMode == Style.Cpp.Word2)
                    {
                        scintillaControl1.SetStyling(i - laststyle, stylingMode);
                        stylingMode = Style.Cpp.Number;
                        laststyle = i;
                    }
                }

                // Handle comment starts
                if (c == '/')
                {
                    // multiline comment
                    if (scintillaControl1.GetCharAt(i + 1) == '*' && onScriptLine)
                    {
                        scintillaControl1.SetStyling(i - laststyle, stylingMode);
                        stylingMode = Style.Cpp.Comment;
                        laststyle = i;
                    }
                    // single-line comment
                    else if (scintillaControl1.GetCharAt(i + 1) == '/')
                    {
                        scintillaControl1.SetStyling(i - laststyle, stylingMode);
                        stylingMode = Style.Cpp.CommentLine;
                        laststyle = i;
                    }
                }

                onNewLine = false;
                atNewWord = Char.IsWhiteSpace(c) || Char.IsPunctuation(c) || isOperator(c);
            }

            scintillaControl1.SetStyling(i - laststyle, stylingMode);
        }

        private string previousWordFrom(int from)
        {
            from--;
            StringBuilder word = new StringBuilder();

            while (Char.IsLetterOrDigit((char)this.scintillaControl1.GetCharAt(from)) && from > 0)
            {
                word.Insert(0, (char)this.scintillaControl1.GetCharAt(from));
                from--;
            }

            return word.ToString();
        }


        private bool isOperator(int token)
        {
            return (token == '(' ||
                    token == ')' ||
                    token == '{' ||
                    token == '}' ||
                    token == '+' ||
                    token == '=' ||
                    token == '*');
        }

        int IScriptText.Length
        {
            get { return scintillaControl1.TextLength; }
        }

        int IScriptText.Caret
        {
            get { return scintillaControl1.CurrentPosition; }
        }

        int IScriptText.CharAt(int position)
        {
            return scintillaControl1.GetCharAt(position);
        }

        int IScriptText.LineOf(int position)
        {
            return scintillaControl1.LineFromPosition(position);
        }

        int IScriptText.LineStart(int line)
        {
            return scintillaControl1.Lines[line].Position;
        }

        string IScriptText.LineText(int line)
        {
            return scintillaControl1.Lines[line].Text;
        }

        string IScriptText.Text
        {
            get { return scintillaControl1.Text; }
        }

        bool IScriptText.StyledAsStringOrComment(int position)
        {
            return InsideStringOrCommentStyleOnly(position);
        }

        public void SetWrapMode(WrapMode wrapmode)
        {
            scintillaControl1.WrapMode = wrapmode;
        }

        public WrapMode GetWrapMode()
        {
            return scintillaControl1.WrapMode;
        }
    }
}
