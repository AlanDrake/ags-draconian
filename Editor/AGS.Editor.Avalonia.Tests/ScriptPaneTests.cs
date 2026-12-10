using System;
using System.IO;
using System.Linq;
using AGS.Editor.ViewModels;
using AGS.Editor.Views;
using AGS.Types;
using Avalonia.Headless;
using Avalonia.Headless.NUnit;
using Avalonia.Input;
using Avalonia.VisualTree;
using AvaloniaEdit.Highlighting;
using NUnit.Framework;

namespace AGS.Editor
{
    /// <summary>
    /// The script pane on the same copy of the sample, its two modules given scripts of the test's own (the sample has
    /// none): a script opens from the tree with its text; typing marks it, Save writes it; the pane's undo is the text's;
    /// the completion list after "player.", the call tip after "(" and ",", no list in a comment; go to definition in
    /// another module, the switch to the header, the comment toggle; an event's button makes the function; a file
    /// changed on disk is read again; the colors of a keyword and a comment.
    /// </summary>
    public partial class ProjectViewsTests
    {
        private const string TAP_HEADER = "import function TapTwice(int a, int b);\r\n";
        private const string TAP_SCRIPT = "// tap\r\nfunction TapTwice(int a, int b)\r\n{\r\n}\r\n";
        private const string GLOBAL_HEADER = "// the global header\r\n";
        private const string GLOBAL_SCRIPT = "// the global script\r\nfunction game_start()\r\n{\r\n  \r\n}\r\n";

        // The modules' files, before the project is loaded
        private void WriteScripts()
        {
            File.WriteAllText(Path.Combine(_projectDir, "tap.ash"), TAP_HEADER);
            File.WriteAllText(Path.Combine(_projectDir, "tap.asc"), TAP_SCRIPT);
            File.WriteAllText(Path.Combine(_projectDir, "GlobalScript.ash"), GLOBAL_HEADER);
            File.WriteAllText(Path.Combine(_projectDir, "GlobalScript.asc"), GLOBAL_SCRIPT);
        }

        private ScriptDocumentViewModel OpenModule(string module, string leaf)
        {
            ProjectTreeNode node = Descendants(Node("Scripts")).First(n => n.Label == module && n.Item is ScriptAndHeader)
                .Children.First(n => n.Label == leaf);
            var document = (ScriptDocumentViewModel)Model.OpenNode(node);
            Settle();
            return document;
        }

        private static System.Collections.Generic.IEnumerable<ProjectTreeNode> Descendants(ProjectTreeNode node)
        {
            foreach (ProjectTreeNode child in node.Children)
            {
                yield return child;
                foreach (ProjectTreeNode deeper in Descendants(child))
                {
                    yield return deeper;
                }
            }
        }

        private ScriptDocumentView ScriptView(ScriptDocumentViewModel document)
        {
            Settle();
            return _window.GetVisualDescendants().OfType<ScriptDocumentView>().Single(view => view.DataContext == document);
        }

        // The caret put at the offset in the view, which has the focus
        private ScriptDocumentView CaretAt(ScriptDocumentViewModel document, int offset)
        {
            ScriptDocumentView view = ScriptView(document);
            view.Editor.TextArea.Focus();
            view.Editor.TextArea.Caret.Offset = offset;
            Settle();
            return view;
        }

        private void Type(string text)
        {
            foreach (char c in text)
            {
                _window.KeyTextInput(c.ToString());
                Settle();
            }
        }

        // Where the global script's game_start has its empty line
        private static int InGameStart(ScriptDocumentViewModel document)
        {
            return document.Document.Text.IndexOf("{\r\n  ", StringComparison.Ordinal) + 5;
        }

        [AvaloniaTest]
        public void AModulesScriptOpensFromTheTreeWithItsTextOnce()
        {
            WriteScripts();
            Show();

            ScriptDocumentViewModel document = OpenModule("GlobalScript", "Edit Script");

            Assert.That(document.Document.Text, Is.EqualTo(GLOBAL_SCRIPT));
            Assert.That(Model.ActiveDocument, Is.SameAs(document));
            Assert.That(Model.IsScriptActive, Is.True);
            Assert.That(document.Title, Is.EqualTo("GlobalScript.asc"));
            Assert.That(ScriptView(document).Editor.Text, Is.EqualTo(GLOBAL_SCRIPT));
            Assert.That(OpenModule("GlobalScript", "Edit Script"), Is.SameAs(document), "opened again: the same document");
            Assert.That(Model.Documents.Count, Is.EqualTo(1));
        }

        // A room's script is loaded when its node opens, and a save writes it (ProjectFile.Save leaves the rooms' scripts to
        // the program)
        [AvaloniaTest]
        public void ARoomsScriptOpensFromItsNodeAndSaveWritesIt()
        {
            WriteScripts();
            Show();
            string file = Path.Combine(_projectDir, Model.Project.Game.FindRoomByID(1).ScriptFileName);
            File.WriteAllText(file, "// room 1\r\n");
            ProjectTreeNode node = Node("Rooms").Children.First(n => n.Item is IRoom room && room.Number == 1)
                .Children.First(n => n.Label == "Room script");

            var document = (ScriptDocumentViewModel)Model.OpenNode(node);
            Settle();

            Assert.That(document.RoomNumber, Is.EqualTo(1));
            Assert.That(document.Document.Text, Is.EqualTo("// room 1\r\n"));
            document.Document.Insert(document.Document.TextLength, "function room_Load()\r\n{\r\n}\r\n");
            Assert.That(Model.Save(), Is.True);
            Assert.That(File.ReadAllText(file), Does.EndWith("function room_Load()\r\n{\r\n}\r\n"));
            Assert.That(document.IsUnsaved, Is.False);
        }

        [AvaloniaTest]
        public void TypingMarksTheScriptAndSaveWritesIt()
        {
            WriteScripts();
            Show();
            ScriptDocumentViewModel document = OpenModule("GlobalScript", "Edit Script");
            CaretAt(document, InGameStart(document));

            Type("Wait(1);");

            Assert.That(document.IsModified, Is.True);
            Assert.That(document.Title, Is.EqualTo("GlobalScript.asc *"));
            Assert.That(Model.ScriptsUnsaved, Is.True);
            Assert.That(document.Script.Modified, Is.False, "the text goes into the script at a save");
            ClickMenu(_window.SaveItem);
            Assert.That(document.Title, Is.EqualTo("GlobalScript.asc"));
            Assert.That(Model.ScriptsUnsaved, Is.False);
            string written = File.ReadAllText(Path.Combine(_projectDir, "GlobalScript.asc"));
            Assert.That(written, Does.Contain("  Wait(1);"));
            CloseTheWindow();
            _window = null;
            using (OpenProject project = OpenProject.Load(_gameFile))
            {
                Assert.That(project.Game.ScriptsAndHeaders.GetScriptByFilename("GlobalScript.asc").Text, Is.EqualTo(written));
            }
        }

        [AvaloniaTest]
        public void CtrlZInThePaneUndoesTheTextAndLeavesTheProjectsStackAlone()
        {
            WriteScripts();
            Show();
            ChangeADelay();
            int done = Model.Project.Changes.Done.Count;
            ScriptDocumentViewModel document = OpenModule("GlobalScript", "Edit Script");
            CaretAt(document, InGameStart(document));
            Type("x");
            Assert.That(_window.UndoItem.Header, Is.EqualTo(UndoRedoMenuItems.UNDO), "the menu's Undo is the script's");

            _window.KeyPress(Key.Z, RawInputModifiers.Control, PhysicalKey.Z, "z");
            _window.KeyRelease(Key.Z, RawInputModifiers.Control, PhysicalKey.Z, "z");
            Settle();

            Assert.That(document.Document.Text, Is.EqualTo(GLOBAL_SCRIPT));
            Assert.That(Model.Project.Changes.Done.Count, Is.EqualTo(done));
            Assert.That(Model.Project.Changes.UnsavedDocuments, Is.Not.Empty, "the delay's command stays");
        }

        [AvaloniaTest]
        public void PlayerDotListsSayWithTheMethodsKindAndChoosingItInsertsIt()
        {
            WriteScripts();
            Show();
            ScriptDocumentViewModel document = OpenModule("GlobalScript", "Edit Script");
            int at = InGameStart(document);
            document.Document.Insert(at, "player");
            ScriptDocumentView view = CaretAt(document, at + "player".Length);

            Type(".");

            Assert.That(view.CompletionWindow, Is.Not.Null, "a list after the dot");
            ScriptCompletionData say = view.CompletionWindow.CompletionList.CompletionData.OfType<ScriptCompletionData>()
                .First(d => d.Text == "Say");
            Assert.That(say.Entry.Kind, Is.EqualTo(CompletionKind.Method));
            Assert.That(say.Image, Is.Not.Null, "the kind's icon");
            view.CompletionWindow.CompletionList.SelectedItem = say;
            view.CompletionWindow.CompletionList.RequestInsertion(EventArgs.Empty);
            Settle();
            Assert.That(document.Document.Text, Does.Contain("player.Say"));
        }

        [AvaloniaTest]
        public void AnOpeningParenthesisShowsTheTipWithTheFirstParameterAndACommaTheSecond()
        {
            WriteScripts();
            Show();
            ScriptDocumentViewModel document = OpenModule("GlobalScript", "Edit Script");
            int at = InGameStart(document);
            document.Document.Insert(at, "TapTwice");
            ScriptDocumentView view = CaretAt(document, at + "TapTwice".Length);

            Type("(");

            Assert.That(view.TipWindow, Is.Not.Null);
            CallTip tip = ((ScriptDocumentView.TipProvider)view.TipWindow.Provider).Tip;
            Assert.That(tip.Text.Substring(tip.HighlightStart, tip.HighlightEnd - tip.HighlightStart), Is.EqualTo("int a"));

            Type("1,");

            tip = ((ScriptDocumentView.TipProvider)view.TipWindow.Provider).Tip;
            Assert.That(tip.Text.Substring(tip.HighlightStart, tip.HighlightEnd - tip.HighlightStart), Is.EqualTo("int b"));
            Assert.That(document.Document.Text, Does.Contain("TapTwice(1, "), "a space after the comma");
        }

        [AvaloniaTest]
        public void NoListIsShownInAComment()
        {
            WriteScripts();
            Show();
            ScriptDocumentViewModel document = OpenModule("GlobalScript", "Edit Script");
            int at = InGameStart(document);
            document.Document.Insert(at, "// pla");
            ScriptDocumentView view = CaretAt(document, at + "// pla".Length);

            Type("y");
            Assert.That(view.CompletionWindow, Is.Null);

            // the same letters outside the comment list names
            document.Document.Insert(document.Document.TextLength, "pla");
            CaretAt(document, document.Document.TextLength);
            Type("y");
            Assert.That(view.CompletionWindow, Is.Not.Null);
        }

        [AvaloniaTest]
        public void F12OnAFunctionOfAnotherModuleOpensThatScriptAtItsLine()
        {
            WriteScripts();
            Show();
            ScriptDocumentViewModel document = OpenModule("GlobalScript", "Edit Script");
            int at = InGameStart(document);
            document.Document.Insert(at, "TapTwice(1, 2);");
            CaretAt(document, at + 3);

            _window.KeyPress(Key.F12, RawInputModifiers.None, PhysicalKey.F12, null);
            _window.KeyRelease(Key.F12, RawInputModifiers.None, PhysicalKey.F12, null);
            Settle();

            var tap = (ScriptDocumentViewModel)Model.ActiveDocument;
            Assert.That(tap.Script.FileName, Is.EqualTo("tap.asc"));
            Assert.That(tap.Document.GetLineByOffset(tap.CaretOffset).LineNumber, Is.EqualTo(2), "the function's line");
        }

        [AvaloniaTest]
        public void CtrlMSwitchesBetweenTheScriptAndItsHeader()
        {
            WriteScripts();
            Show();
            ScriptDocumentViewModel script = OpenModule("tap", "Edit Script");
            CaretAt(script, 0);

            _window.KeyPress(Key.M, RawInputModifiers.Control, PhysicalKey.M, "m");
            Settle();
            var header = (ScriptDocumentViewModel)Model.ActiveDocument;
            Assert.That(header.Script.FileName, Is.EqualTo("tap.ash"));

            Model.SwitchScriptCommand.Execute(null);
            Assert.That(Model.ActiveDocument, Is.SameAs(script));
        }

        [AvaloniaTest]
        public void TheCommentToggleCommentsTwoLinesAndTakesTheCommentsBack()
        {
            WriteScripts();
            Show();
            ScriptDocumentViewModel document = OpenModule("tap", "Edit Script");
            int second = document.Document.GetLineByNumber(2).Offset;
            int third = document.Document.GetLineByNumber(3).Offset;
            ScriptDocumentView view = CaretAt(document, second);
            view.Editor.Select(second, third + 1 - second);
            Settle();

            Model.ToggleLineCommentCommand.Execute(null);

            Assert.That(document.Document.Text, Is.EqualTo("// tap\r\n//function TapTwice(int a, int b)\r\n//{\r\n}\r\n"));
            Model.ToggleLineCommentCommand.Execute(null);
            Assert.That(document.Document.Text, Is.EqualTo(TAP_SCRIPT));
            document.Document.UndoStack.Undo();
            Assert.That(document.Document.Text, Does.StartWith("// tap\r\n//function"), "one undo step for the two lines");
        }

        // The button of cOne's Look event: the function of the default name in GlobalScript.asc, the event linked; one Undo
        // of the project takes the link back and the text stays (as the WinForms editor's Events tab does)
        [AvaloniaTest]
        public void AnEventsButtonMakesTheFunctionAndLinksIt()
        {
            WriteScripts();
            Show();
            ClickNode(CharacterNode("cOne"));
            PropertyRowViewModel look = Grid.Rows.First(row => row.Event != null && row.Event.DefaultName == "cOne_Look");
            Assert.That(look.Kind, Is.EqualTo(CellKind.Event));
            Assert.That(look.Value, Is.Empty);

            look.MakeOrOpenFunction();
            Settle();

            var document = (ScriptDocumentViewModel)Model.ActiveDocument;
            Assert.That(document.Script.FileName, Is.EqualTo("GlobalScript.asc"));
            Assert.That(document.Document.Text, Does.Contain("function cOne_Look(Character *theCharacter, CursorMode mode)"));
            // the function's lines end as the system's (ScriptGeneration.InsertFunction: Environment.NewLine)
            Assert.That(document.Document.Text.Substring(0, document.CaretOffset),
                Does.EndWith("cOne_Look(Character *theCharacter, CursorMode mode)" + Environment.NewLine + "{"));
            Assert.That(Grid.Rows.First(row => row.Event != null && row.Event.DefaultName == "cOne_Look").Value, Is.EqualTo("cOne_Look"));

            Model.Project.Changes.Undo();
            Settle();

            Assert.That(Grid.Rows.First(row => row.Event != null && row.Event.DefaultName == "cOne_Look").Value, Is.Empty);
            Assert.That(document.Document.Text, Does.Contain("function cOne_Look("), "the text stays");
        }

        [AvaloniaTest]
        public void AScriptChangedOnDiskShowsItsNewTextWhileItsDocumentIsUnmodified()
        {
            WriteScripts();
            Show();
            ScriptDocumentViewModel document = OpenModule("tap", "Edit Script");
            string file = Path.Combine(_projectDir, "tap.asc");
            File.WriteAllText(file, "// changed outside\r\n");
            File.SetLastWriteTimeUtc(file, new DateTime(2021, 6, 7, 8, 9, 10, DateTimeKind.Utc));

            Model.RefreshFromDisk();

            Assert.That(document.Document.Text, Is.EqualTo("// changed outside\r\n"));
            Assert.That(document.IsModified, Is.False);
            Assert.That(document.Document.UndoStack.CanUndo, Is.False);
        }

        [AvaloniaTest]
        public void AKeywordAndACommentHaveTheirColors()
        {
            WriteScripts();
            Show();
            ScriptDocumentViewModel document = OpenModule("tap", "Edit Script");
            IHighlightingDefinition definition = ScriptView(document).Editor.SyntaxHighlighting;
            using (var highlighter = new DocumentHighlighter(document.Document, definition))
            {
                HighlightedSection comment = highlighter.HighlightLine(1).Sections.Single();
                Assert.That(comment.Color.Name, Is.EqualTo(ScriptSyntax.COMMENT));
                Assert.That(comment.Color.Foreground.ToString(), Does.Contain("1b7f1b").IgnoreCase);
                HighlightedSection keyword = highlighter.HighlightLine(2).Sections.First();
                Assert.That(document.Document.GetText(keyword.Offset, keyword.Length), Is.EqualTo("function"));
                Assert.That(keyword.Color.Name, Is.EqualTo(ScriptSyntax.KEYWORD));
                Assert.That(keyword.Color.Foreground.ToString(), Does.Contain("0000f4").IgnoreCase);
            }
        }
    }
}
