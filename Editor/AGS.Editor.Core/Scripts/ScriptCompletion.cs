using AGS.Types;
using AGS.Types.AutoComplete;
using AGS.Types.Interfaces;
using System;
using System.Collections.Generic;

namespace AGS.Editor
{
    /// <summary>
    /// What an editor shows of a script's text, for ScriptCompletion. A position is the editor's own unit (the
    /// WinForms editor's ScintillaNET counts UTF-16 units, as a .NET string does); the rules step by one and compare
    /// with ASCII. A position or line out of range is clamped into it, as Scintilla does: CharAt gives 0 at and
    /// after the end.
    /// </summary>
    public interface IScriptText
    {
        int Length { get; }

        int Caret { get; }

        int CharAt(int position);

        int LineOf(int position);

        int LineStart(int line);

        /// <summary>
        /// The text of a line with its line end.
        /// </summary>
        string LineText(int line);

        string Text { get; }

        /// <summary>
        /// Whether the editor's lexer colors the position as a string or a comment.
        /// </summary>
        bool StyledAsStringOrComment(int position);
    }

    /// <summary>
    /// The kind of an entry of a completion list; the number is the WinForms list's icon of the kind.
    /// </summary>
    public enum CompletionKind
    {
        Property = 1,
        Method = 2,
        GlobalVariable = 3,
        EnumValue = 4,
        StaticProperty = 5,
        StaticMethod = 6,
        ReadOnlyProperty = 7,
        Struct = 8,
        Define = 9,
        Keyword = 10,
        ExtenderMethod = 11,
        LocalVariable = 12
    }

    public sealed class CompletionEntry
    {
        public CompletionEntry(string name, CompletionKind kind)
        {
            Name = name;
            Kind = kind;
        }

        public string Name { get; private set; }

        public CompletionKind Kind { get; private set; }

        /// <summary>
        /// The entry as the WinForms list takes it (name?icon), which is also what the list is sorted by.
        /// </summary>
        public override string ToString()
        {
            return Name + "?" + (int)Kind;
        }
    }

    /// <summary>
    /// A completion list to show at the caret.
    /// </summary>
    public sealed class CompletionList
    {
        public CompletionList(int charsTyped, List<CompletionEntry> entries)
        {
            CharsTyped = charsTyped;
            Entries = entries;
        }

        /// <summary>
        /// How many characters before the caret the entries complete.
        /// </summary>
        public int CharsTyped { get; private set; }

        /// <summary>
        /// The entries, sorted as their text (name?icon) by the current culture. Empty when nothing is to be shown;
        /// the WinForms pane still updates its script's data then, as before a list it shows.
        /// </summary>
        public List<CompletionEntry> Entries { get; private set; }
    }

    /// <summary>
    /// A call tip: the declaration of a function or a variable, shown at the start of its name. Or, when the
    /// parameter at the caret is of an enum type, the list of its values to show instead (EnumList; Text is then
    /// null).
    /// </summary>
    public sealed class CallTip
    {
        public CallTip(int position, string text, int highlightStart, int highlightEnd)
        {
            Position = position;
            Text = text;
            HighlightStart = highlightStart;
            HighlightEnd = highlightEnd;
        }

        public CallTip(CompletionList enumList)
        {
            EnumList = enumList;
        }

        public int Position { get; private set; }

        public string Text { get; private set; }

        /// <summary>
        /// The range of Text to highlight (the parameter at the caret); empty when none.
        /// </summary>
        public int HighlightStart { get; private set; }

        public int HighlightEnd { get; private set; }

        public CompletionList EnumList { get; private set; }
    }

    /// <summary>
    /// The rules of a script pane's completion list, call tips and "go to definition", over the text the pane
    /// shows: the expression before the caret read backwards, its type, the local variables at a position, the
    /// list's entries. The pane shows what these return and decides when to ask.
    /// </summary>
    public sealed class ScriptCompletion
    {
        private const string THIS_STRUCT = "this";
        private const int SCAN_BACK_DISTANCE = 50;
        // Max chars of a function call to parse when calculating current parameter (for autocomplete)
        private const int AUTOC_FUNCPARAMS_MAXCHARS = 256;

        private readonly IScriptText _text;
        private readonly Func<IEnumerable<IScript>> _headers;
        private readonly Func<Settings> _settings;

        /// <summary>
        /// headers: the scripts whose declarations the script sees (the WinForms editor's GetAllScriptHeaders);
        /// settings: the game's, which choose the declarations of the game's script API level.
        /// </summary>
        public ScriptCompletion(IScriptText text, Func<IEnumerable<IScript>> headers, Func<Settings> settings)
        {
            _text = text;
            _headers = headers;
            _settings = settings;
            Keywords = new List<string>();
        }

        /// <summary>
        /// The script edited, whose own declarations and local variables are added when it has autocomplete data;
        /// null for a header.
        /// </summary>
        public IScript Source { get; set; }

        /// <summary>
        /// The type of "this", when the script fixes it (a dialog script's is Dialog); otherwise it is read from the
        /// function the caret is in.
        /// </summary>
        public string FixedTypeForThis { get; set; }

        /// <summary>
        /// The keywords that the list of names offers.
        /// </summary>
        public List<string> Keywords { get; private set; }

        /// <summary>
        /// Adds the words of a space-separated list to Keywords, but for true and false, which are enum values.
        /// </summary>
        public void AddKeywords(string keyWords)
        {
            string[] keywordArray = keyWords.Split(' ');
            foreach (string keyword in keywordArray)
            {
                // "true" and "false" are actually enums, so don't list them as keywords
                if ((keyword != "true") && (keyword != "false"))
                {
                    Keywords.Add(keyword);
                }
            }
        }

        /// <summary>
        /// The list to show at the caret just typed after: the values of an enum after "= ", the members of what
        /// is before a dot, or the names that start with the word before the caret when it has at least
        /// minimumLength characters (0: every name). Null when there is nothing to show, in a string or a comment
        /// too.
        /// </summary>
        public CompletionList ListAtCaret(int minimumLength)
        {
            if (InsideStringOrComment(_text.Caret))
            {
                return null;
            }

            int checkAtPos = _text.Caret - 1;
            CompletionList enumList = CheckForEnumAutocomplete(checkAtPos);
            if (enumList != null)
            {
                return enumList;
            }

            string pathedExpression = GetPreviousPathedExpression(checkAtPos, false);
            if (pathedExpression.IndexOf('.') >= 0)
            {
                return StructMemberAutoComplete();
            }
            else
            {
                string previousWord = GetPreviousWord();
                if ((previousWord.Length >= minimumLength) &&
                    ((previousWord.Length == 0) || (!Char.IsDigit(previousWord[0]))))
                {
                    string needMatch = previousWord;
                    if (minimumLength == 0)
                    {
                        needMatch = null;
                    }
                    return new CompletionList(previousWord.Length, ConstructAutocompleteList(null, null, false, false, needMatch));
                }
            }
            return null;
        }

        /// <summary>
        /// The call tip of the function whose call the caret is in, with the parameter at the caret highlighted;
        /// null when none.
        /// </summary>
        public CallTip CallTipAtCaret()
        {
            int parameterIndex;
            int currentPos = FindStartOfFunctionCall(_text.Caret, out parameterIndex) - 1;
            if (currentPos > 0)
            {
                return CallTipFor(currentPos, parameterIndex, true);
            }
            return null;
        }

        /// <summary>
        /// The call tip of the function or variable whose name is at the position (under the mouse); null when none.
        /// </summary>
        public CallTip HoverTipAt(int position)
        {
            return CallTipFor(FindEndOfCurrentWord(position), -1, false);
        }

        /// <summary>
        /// Whether the position is in a string literal or a comment: as the lexer colors it, or after an odd
        /// number of quotes on its line.
        /// </summary>
        public bool InsideStringOrComment(int position)
        {
            if (_text.StyledAsStringOrComment(position))
            {
                return true;
            }

            int lineNumber = _text.LineOf(position);
            int lineStart = _text.LineStart(lineNumber);
            string curLine = _text.LineText(lineNumber);
            if (curLine.Length > 0)
            {
                int length = position - lineStart;
                if (length >= curLine.Length)
                {
                    length = curLine.Length - 1;
                }
                curLine = curLine.Substring(0, length);
            }
            if (curLine.IndexOf('"') >= 0)
            {
                int curIndex = 0;
                int numSpeechMarks = 0;
                while ((curIndex = curLine.IndexOf('"', curIndex)) >= 0)
                {
                    numSpeechMarks++;
                    curIndex++;
                }
                if (numSpeechMarks % 2 == 1)
                {
                    // in a string literal
                    return true;
                }
            }

            return false;
        }

        /// <summary>
        /// The name at the position with the path before it, its first part read as a type (Character.Walk for
        /// player.Walk): what "go to definition" looks for.
        /// </summary>
        public string FullTypeNameAt(int charIndex)
        {
            string fullTypeName;
            bool staticAccess;
            bool isThis;

            ScriptStruct foundType = ParsePreviousExpression(charIndex - 1, out fullTypeName, out staticAccess, out isThis);
            if (foundType != null)
            {
                fullTypeName = foundType.Name + "." + fullTypeName;
            }
            while (charIndex < _text.Length)
            {
                int thisChar = _text.CharAt(charIndex);
                if (Char.IsLetterOrDigit((char)thisChar) || (thisChar == '_'))
                {
                    fullTypeName += (char)thisChar;
                }
                else
                {
                    break;
                }
                charIndex++;
            }

            return fullTypeName;
        }

        /// <summary>
        /// The type of a global variable of this name, or the type of this name.
        /// </summary>
        public ScriptStruct FindGlobalVariableOrType(string type)
        {
            bool dummy = false;
            return FindGlobalVariableOrType(type, out dummy);
        }

        /// <summary>
        /// The local variables and parameters of the Source's function at the position, declared before it or
        /// anywhere in the function.
        /// </summary>
        public List<ScriptVariable> LocalVariablesAt(int currentPos, bool searchWholeFunction)
        {
            List<ScriptVariable> toReturn;

            if (Source != null && Source.AutoCompleteData != null)
            {
                string scriptExtract = _text.Text;
                foreach (ScriptFunction func in Source.AutoCompleteData.Functions)
                {
                    toReturn = CheckFunctionForLocalVariables(currentPos, func, scriptExtract, searchWholeFunction);
                    if (toReturn != null)
                    {
                        return toReturn;
                    }
                }

                foreach (ScriptStruct struc in Source.AutoCompleteData.Structs)
                {
                    foreach (ScriptFunction func in struc.Functions)
                    {
                        toReturn = CheckFunctionForLocalVariables(currentPos, func, scriptExtract, searchWholeFunction);
                        if (toReturn != null)
                        {
                            return toReturn;
                        }
                    }
                }
            }
            return new List<ScriptVariable>();
        }

        /// <summary>
        /// The local variable or parameter of this name at the caret; the last one listed when there are several.
        /// </summary>
        public ScriptToken FindLocalVariableAtCaret(string memberName, bool searchWholeFunction)
        {
            ScriptToken found = null;
            List<ScriptVariable> localVars = LocalVariablesAt(_text.Caret, searchWholeFunction);
            foreach (ScriptVariable localVar in localVars)
            {
                if (localVar.VariableName == memberName)
                {
                    found = localVar;
                }
            }
            return found;
        }

        /// <summary>
        /// "Go to definition" of a name as FullTypeNameAt gives it (name, or Struct.member): the token it leads to
        /// and the script that declares it, or null. Searched in the headers, then in the script (the pane's,
        /// a header included); a token of a header is looked for in its script (scriptOf gives it, its data made, or
        /// null), which is preferred; last a local variable at the caret.
        /// </summary>
        public ScriptToken FindDefinition(string fullName, IScript script, Func<Script, Script> scriptOf, out IScript inScript)
        {
            string[] structAndMember = fullName.Split('.');
            string structName = null;
            string memberName = structAndMember[0];
            if (structAndMember.Length > 1)
            {
                structName = structAndMember[0];
                memberName = structAndMember[1];
            }

            ScriptToken found = null;
            Script foundInScript = null;
            List<IScript> scriptsToSearch = new List<IScript>();
            scriptsToSearch.AddRange(_headers()); // all scripts!
            scriptsToSearch.Add(script);

            foreach (Script searched in scriptsToSearch)
            {
                found = FindTokenInScript(searched, fullName, structName, memberName);
                foundInScript = searched;

                if ((found != null) && (searched.IsHeader))
                {
                    // Always prefer the definition in the main script to
                    // the import in the header
                    Script mainScript = scriptOf(searched);
                    if (mainScript != null)
                    {
                        ScriptToken foundInScriptBody = FindTokenInScript(mainScript, fullName, structName, memberName);
                        if (foundInScriptBody != null)
                        {
                            found = foundInScriptBody;
                            foundInScript = mainScript;
                        }
                    }
                }

                if (found != null)
                {
                    break;
                }
            }

            if ((found == null) && (structName == null))
            {
                found = FindLocalVariableAtCaret(memberName, false);
            }
            inScript = foundInScript;
            return found;
        }

        private static ScriptToken FindTokenInScript(Script script, string fullName, string structName, string memberName)
        {
            ScriptToken found = null;

            if (structName != null)
            {
                ScriptStruct struc = script.AutoCompleteData.FindStruct(structName);
                if (struc != null)
                {
                    found = struc.FindMemberFunction(memberName);
                    if (found == null)
                    {
                        found = struc.FindMemberVariable(memberName);
                    }
                }
                else
                {
                    found = script.AutoCompleteData.FindFunction(fullName.Replace(".", "::"));
                }
            }
            else
            {
                found = script.AutoCompleteData.FindFunction(memberName);
                if (found == null)
                {
                    found = script.AutoCompleteData.FindVariable(memberName);
                }
                if (found == null)
                {
                    found = script.AutoCompleteData.FindStruct(memberName);
                }
                if (found == null)
                {
                    found = script.AutoCompleteData.FindEnum(memberName);
                }
                if (found == null)
                {
                    found = script.AutoCompleteData.FindEnumValue(memberName);
                }
                if (found == null)
                {
                    found = script.AutoCompleteData.FindDefine(memberName);
                }
            }

            return found;
        }

        private int FindEndOfCurrentWord(int currentPos)
        {
            int pos = currentPos;
            while (true)
            {
                char theChar = (char)_text.CharAt(pos);
                if ((!Char.IsLetterOrDigit(theChar)) && (theChar != '_'))
                {
                    pos--;
                    break;
                }
                pos++;
            }
            return pos;
        }

        private string GetPreviousPathedExpression(int startAtPos, bool skipSpacesBeforeCursor)
        {
            bool startedParsingExpression = !skipSpacesBeforeCursor;
            if (startAtPos < 0) startAtPos = 0;
            int cursorPos = startAtPos;

            while (cursorPos > 0)
            {
                int thisChar = _text.CharAt(cursorPos);
                if (thisChar == ']')
                {
                    int bracketDepth = 1;
                    cursorPos--;
                    while ((bracketDepth > 0) && (cursorPos > 0))
                    {
                        int checkChar = _text.CharAt(cursorPos);
                        if (checkChar == ']') bracketDepth++;
                        if (checkChar == '[') bracketDepth--;
                        // FIXME: why do we stop at the linebreak? opening and closing brackets are allowed to be on separate lines!
                        if ((checkChar == '\n') || (checkChar == '\r'))
                        {
                            break; // don't advance cursorPos here, that may lead to infinite loop if ']' is a first char in the line
                        }
                        cursorPos--;
                    }
                    startedParsingExpression = true;
                }
                else if ((thisChar == '.') || (thisChar == '_') ||
                         (Char.IsLetterOrDigit((char)thisChar)))
                {
                    cursorPos--;
                    startedParsingExpression = true;
                }
                else if ((thisChar == ' ') && (!startedParsingExpression))
                {
                    // if they put a space between function name and parameter
                    // list, skip back over it
                    cursorPos--;
                }
                else
                {
                    cursorPos++;
                    break;
                }

                if (cursorPos < startAtPos - 200)
                {
                    // there is probably some invalid syntax like too many
                    // closing brackets, so abort
                    return string.Empty;
                }
            }
            if (cursorPos == 0)
            {
                // parse error
                return string.Empty;
            }
            if (startAtPos < cursorPos)
            {
                return string.Empty;
            }
            int lineNumber = _text.LineOf(cursorPos);
            int startOfLine = _text.LineStart(lineNumber);
            string lineText = _text.LineText(lineNumber);
            int startAtIndex = cursorPos - startOfLine;

            if (startAtIndex >= lineText.Length)
            {
                // can happen if the cursor is at the end of the line
                return string.Empty;
            }
            return lineText.Substring(startAtIndex, (startAtPos - cursorPos) + 1).Trim();
        }

        private string GetPreviousWord()
        {
            int cursorPos = _text.Caret;
            int lineNumber = _text.LineOf(cursorPos);
            int startOfLine = _text.LineStart(lineNumber);
            string lineText = _text.LineText(lineNumber);
            int offset = (cursorPos - startOfLine) - 1;

            if ((offset > 0) && (lineText[offset] == '.'))
            {
                offset--;
            }

            int numChars = 0;
            while (offset >= 0)
            {
                if ((lineText[offset] == '_') || Char.IsLetterOrDigit(lineText, offset))
                {
                    offset--;
                    numChars++;
                }
                else
                {
                    break;
                }
            }
            offset++;

            return lineText.Substring(offset, numChars);
        }

        private IList<IScript> GetAutoCompleteScriptList()
        {
            IList<IScript> scriptList = new List<IScript>();
            foreach (IScript script in _headers())
            {
                scriptList.Add(script);
            }

            if (Source != null &&
                Source.AutoCompleteData != null)
            {
                scriptList.Add(Source);
            }
            return scriptList;
        }

        private ScriptStruct FindGlobalType(string type)
        {
            foreach (IScript script in GetAutoCompleteScriptList())
            {
                foreach (ScriptStruct structDef in script.AutoCompleteData.Structs)
                {
                    if ((structDef.Name == type) && (structDef.FullDefinition))
                    {
                        return structDef;
                    }
                }
            }
            return null;
        }

        private ScriptVariable FindGlobalVariableWithName(string name)
        {
            foreach (IScript script in GetAutoCompleteScriptList())
            {
                foreach (ScriptVariable varDef in script.AutoCompleteData.Variables)
                {
                    if (varDef.VariableName == name)
                    {
                        return varDef;
                    }
                }
            }
            return null;
        }

        private ScriptStruct FindGlobalVariableOrType(string type, out bool staticAccess)
        {
            // First try search for a type that has this name
            var foundType = FindGlobalType(type);
            if (foundType != null)
            {
                staticAccess = true;
                return foundType;
            }

            // Then, search for a variable that has this name, and try retrieving its type
            staticAccess = false;
            ScriptVariable var = FindGlobalVariableWithName(type);
            if (var != null)
            {
                return FindGlobalType(var.Type);
            }
            return null;
        }

        // FIXME: this function basically parses a variable access, idk why it's called ReadNextWord
        private static string ReadNextWord(ref string pathedExpression, out bool indexedAccess, out int dimAccess)
        {
            string thisWord = string.Empty;
            indexedAccess = false;
            dimAccess = 0;
            while ((pathedExpression.Length > 0) &&
                pathedExpression[0].IsScriptWordChar())
            {
                thisWord += pathedExpression[0];
                pathedExpression = pathedExpression.Substring(1);
            }
            pathedExpression = pathedExpression.TrimStart();
            // TODO: this ugly code parses multi-dimensional array access;
            // probably could be merged with similar parsing in autocomplete?
            while (pathedExpression.Length > 0 && (pathedExpression[0] == '['))
            {
                indexedAccess = true;
                dimAccess++;
                int bracketDepth = 1;
                int cursorPos = 1;
                while ((bracketDepth > 0) && (cursorPos < pathedExpression.Length))
                {
                    int checkChar = pathedExpression[cursorPos];
                    if (checkChar == ']') bracketDepth--;
                    if (checkChar == '[') bracketDepth++;
                    cursorPos++;
                }
                pathedExpression = pathedExpression.Substring(cursorPos);
                pathedExpression = pathedExpression.TrimStart();
            }
            if ((pathedExpression.Length > 0) && (pathedExpression[0] == '.'))
            {
                pathedExpression = pathedExpression.Substring(1);
            }
            return thisWord;
        }

        private string FindTypeForThis(int startAtPos)
        {
            if (FixedTypeForThis != null)
            {
                return FixedTypeForThis;
            }
            int lineNumber = _text.LineOf(startAtPos) - 1;
            int searchBackUntil = (lineNumber > SCAN_BACK_DISTANCE) ? lineNumber - SCAN_BACK_DISTANCE : 0;
            while (lineNumber > searchBackUntil)
            {
                string lineText = _text.LineText(lineNumber);
                int structNameEnd = lineText.IndexOf("::");
                if (structNameEnd >= 0)
                {
                    int structNameStart = structNameEnd - 1;
                    while ((structNameStart >= 0) && (Char.IsLetterOrDigit(lineText[structNameStart]) || (lineText[structNameStart] == '_')))
                    {
                        structNameStart--;
                    }
                    structNameStart++;
                    return lineText.Substring(structNameStart, structNameEnd - structNameStart);
                }
                int extenderFunction = lineText.IndexOf("(this ");
                if (extenderFunction >= 0)
                {
                    int structNameStart = extenderFunction + 5;
                    while (lineText[structNameStart] == ' ')
                    {
                        structNameStart++;
                    }
                    structNameEnd = structNameStart + 1;
                    while (Char.IsLetterOrDigit(lineText[structNameEnd]))
                    {
                        structNameEnd++;
                    }
                    return lineText.Substring(structNameStart, structNameEnd - structNameStart);
                }
                if (lineText.IndexOf("function ") >= 0)
                {
                    // we're in a function that wasn't a struct member
                    break;
                }
                lineNumber--;
            }
            return string.Empty;
        }

        private ScriptStruct ParsePreviousExpression(int startAtPos, out string charactersAfterDot, out bool staticAccess, out bool isThis)
        {
            isThis = false;

            string pathedExpression = GetPreviousPathedExpression(startAtPos, true);
            // strip off anything after the last dot (since that's what they're typing now)
            int lastIndex = pathedExpression.LastIndexOf('.');
            charactersAfterDot = string.Empty;
            if (lastIndex >= 0)
            {
                charactersAfterDot = pathedExpression.Substring(lastIndex + 1);
                pathedExpression = pathedExpression.Substring(0, lastIndex);
            }
            else
            {
                charactersAfterDot = pathedExpression;
                pathedExpression = string.Empty;
            }

            bool indexedAccess = false;
            int dimAccess = 0;
            staticAccess = false;
            string thisWord = ReadNextWord(ref pathedExpression, out indexedAccess, out dimAccess);
            ScriptStruct foundType = null;

            if (thisWord == THIS_STRUCT)
            {
                thisWord = FindTypeForThis(startAtPos);
                foundType = FindGlobalVariableOrType(thisWord, out staticAccess);
                isThis = true;
                // force this to false for the "this" variable
                staticAccess = false;
            }
            else if (thisWord.Length > 0)
            {
                // First try search for a type that has this name
                foundType = FindGlobalType(thisWord);
                if (foundType != null)
                {
                    if (indexedAccess)
                        return null; // element access of type? bad syntax...
                    staticAccess = true;
                }
                else
                {
                    // Then lookup for a global variable of this name
                    ScriptVariable var = FindGlobalVariableWithName(thisWord);
                    if (var != null)
                    {
                        foundType = ProcessVariableAccess(var, indexedAccess, dimAccess);
                    }
                }

                // Not a type or global variable? try if that's a local variable
                if (foundType == null)
                {
                    ScriptVariable var = FindLocalVariableWithName(startAtPos, thisWord);
                    if (var != null)
                    {
                        foundType = ProcessVariableAccess(var, indexedAccess, dimAccess);
                    }
                }
            }

            while ((pathedExpression.Length > 0) && (foundType != null))
            {
                thisWord = ReadNextWord(ref pathedExpression, out indexedAccess, out dimAccess);
                ScriptVariable memberVar = foundType.FindMemberVariable(thisWord);
                if (memberVar != null)
                {
                    foundType = ProcessVariableAccess(memberVar, indexedAccess, dimAccess);
                    if (foundType == null)
                        return null;
                    staticAccess = false;
                }
                else
                {
                    foundType = null;
                }
            }
            return foundType;
        }

        private ScriptStruct ProcessVariableAccess(ScriptVariable var, bool indexedAccess, int accessDims = 1)
        {
            if (indexedAccess && !var.IsArray && !var.IsIndexedAttribute)
                return null; // accessing element of non-array (and not indexed attrib), bad syntax...

            if (!indexedAccess && ((var.IsArray && !var.IsDynamicArray) || (var.IsIndexedAttribute)))
                return null; // accessing member of static array (or indexed attribute), no result

            ScriptStruct foundType = FindGlobalType(var.Type);
            if (foundType == null)
                return null;

            // Dynamic array variable has a type of T[]; and in case of a
            // indexed access we have to resolve that to the base type,
            // following a number of dimensions.
            if (var.IsDynamicArray && indexedAccess)
            {
                for (int i = 0; i < accessDims; ++i)
                {
                    foundType = FindGlobalType(foundType.BaseType);
                }
            }

            return foundType;
        }

        private CompletionList StructMemberAutoComplete()
        {
            string charactersAfterDot;
            bool staticAccess;
            bool isThis;

            ScriptStruct foundType = ParsePreviousExpression(_text.Caret - 1, out charactersAfterDot, out staticAccess, out isThis);

            if (foundType != null)
            {
                // NOTE: we display members not just for 1 struct, but for all registered structs
                // with the matching names, because of how local script's extender functions are registered:
                // they are gathered separately into a locally declared struct, which may duplicate existing global struct.
                var allStructs = GetAllStructs();
                var forStructs = GetAllStructsWithMatchingName(foundType.Name);
                return new CompletionList(charactersAfterDot.Length, ConstructAutocompleteList(forStructs, allStructs, staticAccess, isThis, null));
            }
            return null;
        }

        private List<ScriptStruct> GetAllStructs()
        {
            List<ScriptStruct> allTypes = new List<ScriptStruct>();
            foreach (IScript script in GetAutoCompleteScriptList())
            {
                foreach (ScriptStruct structDef in script.AutoCompleteData.Structs)
                {
                    allTypes.Add(structDef);
                }
            }
            return allTypes;
        }

        private List<ScriptStruct> GetAllStructsWithMatchingName(string structName)
        {
            List<ScriptStruct> matchingTypes = new List<ScriptStruct>();
            foreach (IScript script in GetAutoCompleteScriptList())
            {
                foreach (ScriptStruct structDef in script.AutoCompleteData.Structs)
                {
                    if (structDef.Name == structName)
                    {
                        matchingTypes.Add(structDef);
                    }
                }
            }
            return matchingTypes;
        }

        private CompletionList CheckForEnumAutocomplete(int checkAtPos)
        {
            if (_text.CharAt(checkAtPos) == ' ')
            {
                // potential enum autocomplete
                bool atLeastOneEquals = false;
                checkAtPos--;
                while (checkAtPos > 0 && ((_text.CharAt(checkAtPos) == ' ') ||
                       (_text.CharAt(checkAtPos) == '=')))
                {
                    if (_text.CharAt(checkAtPos) == '=')
                    {
                        atLeastOneEquals = true;
                    }
                    checkAtPos--;
                }

                if (atLeastOneEquals)
                {
                    ScriptStruct structType;
                    ScriptToken token = GetFinalPartOfExpression(checkAtPos, out structType, false);
                    if (token != null)
                    {
                        string checkForType = null;
                        if (token is ScriptVariable)
                        {
                            checkForType = ((ScriptVariable)token).Type;
                        }
                        else if (token is ScriptFunction)
                        {
                            checkForType = ((ScriptFunction)token).Type;
                        }

                        CompletionList enumList = AutoCompleteForEnum(checkForType);
                        if (enumList != null)
                        {
                            return enumList;
                        }
                    }
                }
            }
            return null;
        }

        private ScriptFunction FindGlobalFunction(string name)
        {
            foreach (IScript script in GetAutoCompleteScriptList())
            {
                foreach (ScriptFunction func in script.AutoCompleteData.Functions)
                {
                    if (func.FunctionName == name)
                    {
                        return func;
                    }
                }
            }
            return null;
        }

        /// <summary>
        /// Parses the assumed function call *backwards*, returns the found start of
        /// the function call and the assumed parameter index under currentPos.
        /// Returns -1 if the call start was not found within AUTOC_FUNCPARAMS_MAXCHARS.
        /// </summary>
        private int FindStartOfFunctionCall(int currentPos, out int parameterIndex)
        {
            int bracketDepth = 0;
            parameterIndex = 0;
            if ((char)_text.CharAt(currentPos) == ')')
            {
                // if they already have   Func(1);  and insert a comma after
                // the 1, don't count it as opening a new sub-function
                currentPos--;
            }

            int charsCounted = 0;
            // This parses the function call *backwards* from the current cursor pos
            // trying to find the start of the call (an opening bracket at level 0)
            while (currentPos > 0)
            {
                char thisChar = (char)_text.CharAt(currentPos);
                if ((thisChar == '(' || thisChar == ')' || thisChar == ',') &&
                    !_text.StyledAsStringOrComment(currentPos))
                {
                    if ((thisChar == '(') && (bracketDepth == 0))
                    {
                        break;
                    }
                    else if (thisChar == '(') bracketDepth--;
                    else if (thisChar == ')') bracketDepth++;
                    else if ((thisChar == ',') && (bracketDepth == 0))
                    {
                        parameterIndex++;
                    }
                }
                currentPos--;
                charsCounted++;

                if (charsCounted > AUTOC_FUNCPARAMS_MAXCHARS)
                {
                    // not inside function parmaeters
                    return -1;
                }
            }
            return currentPos;
        }

        private ScriptToken GetFinalPartOfExpression(int currentPos, out ScriptStruct memberOfStruct, bool functionsOnly)
        {
            string charactersAfterDot;
            bool staticAccess;
            bool isThis;

            ScriptStruct foundType = ParsePreviousExpression(currentPos, out charactersAfterDot, out staticAccess, out isThis);
            memberOfStruct = foundType;

            ScriptToken functionTyped = null;
            if (charactersAfterDot.IndexOf('(') > 0)
            {
                charactersAfterDot = charactersAfterDot.Substring(0, charactersAfterDot.IndexOf('('));
            }

            if (foundType != null)
            {
                foreach (ScriptStruct thisStruct in GetAllStructsWithMatchingName(foundType.Name))
                {
                    functionTyped = thisStruct.FindMemberFunction(charactersAfterDot);

                    if ((!functionsOnly) && (functionTyped == null))
                    {
                        functionTyped = thisStruct.FindMemberVariable(charactersAfterDot);
                    }

                    if (functionTyped != null)
                    {
                        break;
                    }
                }
            }
            else
            {
                functionTyped = FindGlobalFunction(charactersAfterDot);

                if (functionTyped == null)
                {
                    functionTyped = FindLocalVariableWithName(currentPos, charactersAfterDot);
                }
            }
            return functionTyped;
        }

        private CallTip CallTipFor(int openingBracketPos, int parameterIndex, bool functionsOnly)
        {
            ScriptStruct foundType;

            ScriptToken tokenFound = GetFinalPartOfExpression(openingBracketPos, out foundType, functionsOnly);
            if (tokenFound != null)
            {
                int nameLength = 0;
                if (tokenFound is ScriptFunction)
                {
                    nameLength = ((ScriptFunction)tokenFound).FunctionName.Length;
                }
                else if (tokenFound is ScriptVariable)
                {
                    nameLength = ((ScriptVariable)tokenFound).VariableName.Length;
                }

                return ConstructCalltip((openingBracketPos - nameLength) + 1, parameterIndex, foundType, tokenFound);
            }
            return null;
        }

        private string ConstructFunctionCalltipText(ScriptFunction func, ScriptStruct owningStruct, int selectedParameter, out int selectionStart, out int selectionEnd,
            out CompletionList enumList)
        {
            string callTip = func.Type + " ";
            if (owningStruct != null)
            {
                callTip += owningStruct.Name + ".";
            }
            callTip += func.FunctionName + "(";

            selectionStart = 0;
            selectionEnd = 0;
            enumList = null;

            string[] paramList = func.ParamList.Split(',');
            for (int i = 0; i < paramList.Length; i++)
            {
                string thisParam = paramList[i].Trim();
                if (thisParam.IndexOf('=') > 0)
                {
                    thisParam = "optional " + thisParam.Substring(0, thisParam.IndexOf('='));
                }
                if (i == selectedParameter)
                {
                    selectionStart = callTip.Length;
                    selectionEnd = callTip.Length + thisParam.Length;

                    enumList = EnumForParameterIfAppropriate(thisParam);
                    if (enumList != null)
                    {
                        // showing enum list rather than calltip
                        return null;
                    }
                }
                callTip += thisParam;
                if (i < paramList.Length - 1)
                {
                    callTip += ", ";
                }
            }

            callTip += ")";
            return callTip;
        }

        private static string ConstructVariableCalltipText(ScriptVariable variable, ScriptStruct owningStruct)
        {
            string callTip = "";
            if (variable.IsReadOnly)
            {
                callTip += "readonly ";
            }
            callTip += variable.Type;
            callTip += " ";
            if (owningStruct != null)
            {
                callTip += owningStruct.Name + ".";
            }
            callTip += variable.VariableName;
            if (variable.IsArray && !variable.IsDynamicArray)
            {
                for (int i = 0; i < variable.ArrayDimensions; ++i)
                    callTip += "[]";
            }
            // Replace all "[]" with "[ ]" because "[]" looks bad in the Calltip's font
            callTip = callTip.Replace("[]", "[ ]");
            return callTip;
        }

        private CallTip ConstructCalltip(int currentPos, int selectedParameter, ScriptStruct owningStruct, ScriptToken func)
        {
            int selectionStart = 0, selectionEnd = 0;
            string callTip;

            if (func is ScriptFunction)
            {
                CompletionList enumList;
                callTip = ConstructFunctionCalltipText((ScriptFunction)func, owningStruct, selectedParameter, out selectionStart, out selectionEnd, out enumList);
                if (enumList != null)
                {
                    return new CallTip(enumList);
                }
            }
            else
            {
                callTip = ConstructVariableCalltipText((ScriptVariable)func, owningStruct);
            }

            if (callTip != null)
            {
                if (!string.IsNullOrEmpty(func.Description))
                {
                    callTip += "\n" + func.Description;
                }

                return new CallTip(currentPos, callTip, selectionStart, selectionEnd);
            }
            return null;
        }

        private CompletionList EnumForParameterIfAppropriate(string parameter)
        {
            if (parameter.StartsWith("optional "))
            {
                parameter = parameter.Substring(9);
            }

            int spaceLocation = parameter.IndexOf(' ');
            if (spaceLocation > 0)
            {
                parameter = parameter.Substring(0, spaceLocation);
            }

            return AutoCompleteForEnum(parameter);
        }

        private CompletionList AutoCompleteForEnum(string typeName)
        {
            foreach (IScript script in GetAutoCompleteScriptList())
            {
                foreach (ScriptEnum scEnum in script.AutoCompleteData.Enums)
                {
                    if (scEnum.Name == typeName)
                    {
                        List<CompletionEntry> enumMembers = new List<CompletionEntry>();
                        AddEnumValuesToAutocompleteList(enumMembers, scEnum);
                        return new CompletionList(0, SortAutocompleteList(enumMembers));
                    }
                }
            }

            return null;
        }

        private static ScriptAPIVersion? GetAPIVersionFromString(String s)
        {
            try
            {
                return (ScriptAPIVersion)Enum.Parse(typeof(ScriptAPIVersion), s);
            }
            catch (ArgumentException)
            {
                return null;
            }
        }

        private bool ShouldShowThis(ScriptToken token, List<ScriptDefine> defines)
        {
            Settings gameSettings = _settings();
            // Some settings have become obsolete and now have default values
            // EnforceObjectBasedScript => true
            if (token.IfNDefOnly == "STRICT")
            {
                return false;
            }
            // EnforceNewStrings => true
            if (token.IfNDefOnly == "STRICT_STRINGS")
            {
                return false;
            }
            // EnforceNewAudio => true
            if (token.IfNDefOnly == "STRICT_AUDIO")
            {
                return false;
            }
            // UseOldCustomDialogOptionsAPI => false
            if (token.IfNDefOnly == "NEW_DIALOGOPTS_API")
            {
                return false;
            }
            if ((token.IfNDefOnly == "NEW_KEYINPUT_API") && (!gameSettings.UseOldKeyboardHandling))
            {
                return false;
            }
            if ((token.IfDefOnly == "NEW_KEYINPUT_API") && (gameSettings.UseOldKeyboardHandling))
            {
                return false;
            }
            if (token.IfNDefOnly != null && token.IfNDefOnly.StartsWith("SCRIPT_API_"))
            {
                ScriptAPIVersion? v = GetAPIVersionFromString(token.IfNDefOnly.Substring("SCRIPT_API_".Length));
                if (v.HasValue && v <= gameSettings.ScriptAPIVersionReal)
                    return false;
            }
            if (token.IfDefOnly != null && token.IfDefOnly.StartsWith("SCRIPT_API_"))
            {
                ScriptAPIVersion? v = GetAPIVersionFromString(token.IfDefOnly.Substring("SCRIPT_API_".Length));
                if (v.HasValue && v > gameSettings.ScriptAPIVersionReal)
                    return false;
            }
            if (token.IfNDefOnly != null && token.IfNDefOnly.StartsWith("SCRIPT_COMPAT_"))
            {
                ScriptAPIVersion? v = GetAPIVersionFromString(token.IfNDefOnly.Substring("SCRIPT_COMPAT_".Length));
                if (v.HasValue && v >= gameSettings.ScriptCompatLevelReal)
                    return false;
            }
            if (token.IfDefOnly != null && token.IfDefOnly.StartsWith("SCRIPT_COMPAT_"))
            {
                ScriptAPIVersion? v = GetAPIVersionFromString(token.IfDefOnly.Substring("SCRIPT_COMPAT_".Length));
                if (v.HasValue && v < gameSettings.ScriptCompatLevelReal)
                    return false;
            }
            // Some settings have become obsolete and now have default values
            // EnforceObjectBasedScript => true
            return true;
        }

        private static void AddEnumValuesToAutocompleteList(List<CompletionEntry> list, ScriptEnum se)
        {
            foreach (ScriptEnumValue enumValue in se.EnumValues)
            {
                list.Add(new CompletionEntry(enumValue.Name, CompletionKind.EnumValue));
            }
        }

        private void AddGlobalsFromScript(List<CompletionEntry> globalsList, IScript script, Dictionary<string, object> addedNames, int onlyShowIfDefinitionBeforePos)
        {
            List<ScriptDefine> defines = script.AutoCompleteData.Defines;
            foreach (ScriptVariable sv in script.AutoCompleteData.Variables)
            {
                if (!addedNames.ContainsKey(sv.VariableName))
                {
                    if (ShouldShowThis(sv, defines))
                    {
                        globalsList.Add(new CompletionEntry(sv.VariableName, CompletionKind.GlobalVariable));
                        addedNames.Add(sv.VariableName, null);
                    }
                }
            }
            foreach (ScriptFunction sf in script.AutoCompleteData.Functions)
            {
                if (!addedNames.ContainsKey(sf.FunctionName))
                {
                    if ((ShouldShowThis(sf, defines)) &&
                        (sf.StartsAtCharacterIndex < onlyShowIfDefinitionBeforePos) &&
                        (!sf.HideOnMainFunctionList))
                    {
                        globalsList.Add(new CompletionEntry(sf.FunctionName, CompletionKind.Method));
                        addedNames.Add(sf.FunctionName, null);
                    }
                }
            }
            foreach (ScriptDefine sd in script.AutoCompleteData.Defines)
            {
                if (ShouldShowThis(sd, defines))
                {
                    globalsList.Add(new CompletionEntry(sd.Name, CompletionKind.Define));
                }
            }
            foreach (ScriptEnum se in script.AutoCompleteData.Enums)
            {
                if (ShouldShowThis(se, defines))
                {
                    globalsList.Add(new CompletionEntry(se.Name, CompletionKind.Struct));
                    AddEnumValuesToAutocompleteList(globalsList, se);
                }
            }
            foreach (ScriptStruct ss in script.AutoCompleteData.Structs)
            {
                // Display only basic types that have full definition AND are not derived types,
                // i.e. not dynamic arrays of T or pointer to T.
                if ((ShouldShowThis(ss, defines)) && (ss.FullDefinition) && (string.IsNullOrEmpty(ss.BaseType)))
                {
                    globalsList.Add(new CompletionEntry(ss.Name, CompletionKind.Struct));
                }
            }
        }

        private void AddMembersOfStruct(List<CompletionEntry> autoCompleteList, List<ScriptStruct> scriptStructs, List<ScriptStruct> allStructsRef, bool staticOnly, bool extenderOnly, bool isThis)
        {
            Dictionary<string, object> alreadyAdded = new Dictionary<string, object>();
            AddMembersOfStruct(autoCompleteList, alreadyAdded, scriptStructs, allStructsRef, staticOnly, extenderOnly, isThis);
        }

        private void AddMembersOfStruct(List<CompletionEntry> autoCompleteList, Dictionary<string, object> alreadyAdded,
            List<ScriptStruct> scriptStructs, List<ScriptStruct> allStructsRef, bool staticOnly, bool extenderOnly, bool isThis)
        {
            foreach (ScriptStruct scriptStruct in scriptStructs)
            {
                /// NOTE: as AGS script allows to call static struct members from the instance,
                /// autocomplete must display static members for the instance by default, unless
                /// these are tagged with "$AUTOCOMPLETESTATICONLY$"

                foreach (ScriptFunction sf in scriptStruct.Functions)
                {
                    if ((!staticOnly || sf.IsStatic) &&
                        (staticOnly || !sf.IsStaticOnly) &&
                        (!extenderOnly || sf.IsExtenderMethod) &&
                        (isThis || !sf.IsProtected) &&
                        ShouldShowThis(sf, null) &&
                        !alreadyAdded.ContainsKey(sf.FunctionName))
                    {
                        CompletionKind kind = CompletionKind.Method;
                        if (sf.IsStatic)
                        {
                            kind = CompletionKind.StaticMethod;
                        }
                        else if (sf.IsExtenderMethod)
                        {
                            kind = CompletionKind.ExtenderMethod;
                        }
                        autoCompleteList.Add(new CompletionEntry(sf.FunctionName, kind));
                        alreadyAdded.Add(sf.FunctionName, null);
                    }
                }
                foreach (ScriptVariable sv in scriptStruct.Variables)
                {
                    if ((!staticOnly || sv.IsStatic) &&
                        (staticOnly || !sv.IsStaticOnly) &&
                        // TODO: support extender attributes here
                        (!extenderOnly) && // variables cannot be extenders
                        (isThis || !sv.IsProtected) &&
                        ShouldShowThis(sv, null))
                    {
                        autoCompleteList.Add(new CompletionEntry(sv.VariableName, sv.IsStatic ? CompletionKind.StaticProperty : CompletionKind.Property));
                    }
                }

                // Add extenders of parent types separately, because they are not listed
                // as child type members when parsing the script.
                if (!string.IsNullOrEmpty(scriptStruct.ParentType))
                {
                    var parentStructs = allStructsRef.FindAll((s) => { return s.Name == scriptStruct.ParentType; });
                    if (parentStructs.Count > 0)
                    {
                        AddMembersOfStruct(autoCompleteList, alreadyAdded, parentStructs, allStructsRef, staticOnly, true, isThis);
                    }
                }
            }
        }

        private ScriptVariable FindLocalVariableWithName(int startAtPos, string nameToFind)
        {
            List<ScriptVariable> localVars = LocalVariablesAt(startAtPos, false);
            foreach (ScriptVariable var in localVars)
            {
                if (var.VariableName == nameToFind)
                {
                    return var;
                }
            }
            return null;
        }

        private List<ScriptVariable> CheckFunctionForLocalVariables(int currentPos, ScriptFunction func, string scriptExtract, bool searchWholeFunction)
        {
            if ((func.EndsAtCharacterIndex > currentPos) &&
                (func.StartsAtCharacterIndex >= 0))
            {
                if ((scriptExtract.Length > currentPos) &&
                    (currentPos > func.StartsAtCharacterIndex))
                {
                    int startPos = func.StartsAtCharacterIndex;
                    int endPos = searchWholeFunction ? func.EndsAtCharacterIndex :
                        currentPos;
                    scriptExtract = scriptExtract.Substring(func.StartsAtCharacterIndex, (endPos - func.StartsAtCharacterIndex));
                    int openBracketOffset = scriptExtract.IndexOf("{");
                    if (openBracketOffset > 0)
                    {
                        startPos += openBracketOffset;
                        scriptExtract = scriptExtract.Substring(openBracketOffset);
                    }

                    var localStructs = Source.AutoCompleteData.Structs;
                    List<ScriptVariable> localVars = AutoComplete.GetLocalVariableDeclarations(func, localStructs, scriptExtract, startPos);
                    return localVars;
                }
            }
            return null;
        }

        private List<CompletionEntry> ConstructAutocompleteList(List<ScriptStruct> onlyMembersOf, List<ScriptStruct> allStructsRef, bool staticOnly, bool isThis, string onlyIfMatchForThis)
        {
            List<CompletionEntry> globalsList = new List<CompletionEntry>();

            if (onlyMembersOf != null)
            {
                AddMembersOfStruct(globalsList, onlyMembersOf, allStructsRef, staticOnly, false, isThis);
            }
            else
            {
                foreach (string keyword in Keywords)
                {
                    globalsList.Add(new CompletionEntry(keyword, CompletionKind.Keyword));
                }

                Dictionary<string, object> addedNames = new Dictionary<string, object>();

                foreach (IScript script in GetAutoCompleteScriptList())
                {
                    int onlyShowIfDefinitionBeforePos = Int32.MaxValue;
                    if (script == Source)
                    {
                        onlyShowIfDefinitionBeforePos = _text.Caret;
                    }
                    AddGlobalsFromScript(globalsList, script, addedNames, onlyShowIfDefinitionBeforePos);
                }

                List<ScriptVariable> variables = LocalVariablesAt(_text.Caret, false);
                foreach (ScriptVariable var in variables)
                {
                    globalsList.Add(new CompletionEntry(var.VariableName, CompletionKind.LocalVariable));
                }
            }

            if (onlyIfMatchForThis != null)
            {
                onlyIfMatchForThis = onlyIfMatchForThis.ToLower();
                int matchLength = onlyIfMatchForThis.Length;
                bool foundMatch = false;
                foreach (CompletionEntry entry in globalsList)
                {
                    string entryText = entry.ToString();
                    if (entryText.Length >= matchLength)
                    {
                        if (entryText.Substring(0, matchLength).ToLower() == onlyIfMatchForThis)
                        {
                            foundMatch = true;
                            break;
                        }
                    }
                }
                if (!foundMatch)
                {
                    return new List<CompletionEntry>();
                }
            }

            return SortAutocompleteList(globalsList);
        }

        // Sorts as the WinForms list sorted its text (name?icon), with the current culture
        private static List<CompletionEntry> SortAutocompleteList(List<CompletionEntry> list)
        {
            var texts = new List<KeyValuePair<string, CompletionEntry>>(list.Count);
            foreach (CompletionEntry entry in list)
            {
                texts.Add(new KeyValuePair<string, CompletionEntry>(entry.ToString(), entry));
            }
            Comparer<string> comparer = Comparer<string>.Default;
            texts.Sort((a, b) => comparer.Compare(a.Key, b.Key));
            var sorted = new List<CompletionEntry>(texts.Count);
            foreach (KeyValuePair<string, CompletionEntry> text in texts)
            {
                sorted.Add(text.Value);
            }
            return sorted;
        }
    }
}
