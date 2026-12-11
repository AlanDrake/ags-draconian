using System;
using System.IO;
using System.Linq;
using AGS.Editor.ViewModels;
using AGS.Editor.Views;
using AGS.Types;
using Avalonia.Controls;
using Avalonia.Headless;
using Avalonia.Headless.NUnit;
using Avalonia.Input;
using Avalonia.VisualTree;
using NUnit.Framework;

namespace AGS.Editor
{
    /// <summary>
    /// The dialog's document, without a display: the options of a dialog and its script; an in-place edit of each kind
    /// and its undo; a new option and the entry point in the script's text; the last option's delete; the text after a
    /// save is the dialog's .dasc; a build message of the dialog's script opens it at its line; a deleted dialog's
    /// document closes and the undo brings the dialog back with its text; the completion of a dialog's script.
    /// </summary>
    public partial class ProjectViewsTests
    {
        private static readonly string NL = Environment.NewLine;

        private static string DialogScriptText
        {
            get { return "// Dialog script file" + NL + "@S  // Dialog startup entry point" + NL + "return" + NL + "@1" + NL + "  cOne.Say(\"Hi\");" + NL + "return" + NL; }
        }

        // dDialog1 of the sample with two options and its script (the sample has no dialog files)
        private void WriteDialogFiles()
        {
            string folder = Path.Combine(_projectDir, Dialog.DIALOG_FILES_DIRECTORY);
            Directory.CreateDirectory(folder);
            File.WriteAllText(Path.Combine(folder, "dDialog1.xml"),
                "<?xml version=\"1.0\" encoding=\"utf-8\"?>" + NL +
                "<Dialog Version=\"" + Dialog.LATEST_XML_VERSION + "\">" + NL +
                "  <ID>0</ID>" + NL + "  <ScriptName>dDialog1</ScriptName>" + NL + "  <ShowTextParser>False</ShowTextParser>" + NL +
                "  <DialogOptions>" + NL +
                "    <DialogOption><ID>1</ID><Say>True</Say><Show>True</Show><Text>Hello there</Text></DialogOption>" + NL +
                "    <DialogOption><ID>2</ID><Say>False</Say><Show>False</Show><Text>Goodbye</Text></DialogOption>" + NL +
                "  </DialogOptions>" + NL + "</Dialog>" + NL);
            File.WriteAllText(Path.Combine(folder, "dDialog1.dasc"), DialogScriptText);
        }

        private Dialog FirstDialog
        {
            get { return Model.Project.Game.Dialogs.First(d => d.ScriptName == "dDialog1"); }
        }

        private DialogDocumentViewModel OpenFirstDialog()
        {
            ProjectTreeNode node = Descendants(Node("Dialogs")).First(n => n.Item == FirstDialog);
            var document = (DialogDocumentViewModel)Model.OpenNode(node);
            Settle();
            return document;
        }

        private DialogDocumentView DialogView(DialogDocumentViewModel document)
        {
            return _window.GetVisualDescendants().OfType<DialogDocumentView>().Single(view => view.DataContext == document);
        }

        // The options with their number, text, Show and Say, and the script below them
        [AvaloniaTest]
        public void ADialogOpensWithItsOptionsAndItsScript()
        {
            WriteDialogFiles();
            Show();
            DialogDocumentViewModel document = OpenFirstDialog();

            Assert.That(document.Options.Select(o => (o.Number, o.Text.Value, o.Show.CheckValue, o.Say.CheckValue)),
                Is.EqualTo(new[] { (1, "Hello there", (bool?)true, (bool?)true), (2, "Goodbye", (bool?)false, (bool?)false) }));
            Assert.That(document.ScriptPart.Document.Text, Is.EqualTo(DialogScriptText));
            Assert.That(_window.Docking.ActiveTabTitle, Is.EqualTo("Dialog: dDialog1"));
            DialogDocumentView view = DialogView(document);
            Assert.That(view.OptionList.GetVisualDescendants().OfType<TextBox>().Select(box => box.Text), Is.EqualTo(new[] { "Hello there", "Goodbye" }));
            Assert.That(Model.OpenNode(Descendants(Node("Dialogs")).First(n => n.Item == FirstDialog)), Is.SameAs(document));
        }

        // The text typed in its box (Enter), Show and Say, each a command that Undo takes back; Escape puts the text back
        [AvaloniaTest]
        public void AnOptionsTextShowAndSayAreEditedInPlace()
        {
            WriteDialogFiles();
            Show();
            DialogDocumentViewModel document = OpenFirstDialog();
            TextBox box = DialogView(document).OptionList.GetVisualDescendants().OfType<TextBox>().First();
            box.Focus();
            box.Text = "Hello again";
            _window.KeyPress(Key.Enter, RawInputModifiers.None, PhysicalKey.Enter, null);
            Settle();
            DialogOption first = FirstDialog.Options[0];
            Assert.That(first.Text, Is.EqualTo("Hello again"));
            Assert.That(Model.UndoText, Does.Contain("Text"));

            box.Text = "Not kept";
            _window.KeyPress(Key.Escape, RawInputModifiers.None, PhysicalKey.Escape, null);
            Settle();
            Assert.That(box.Text, Is.EqualTo("Hello again"));

            document.Options[0].Show.CheckValue = false;
            document.Options[1].Say.CheckValue = true;
            Settle();
            Assert.That((first.Show, FirstDialog.Options[1].Say), Is.EqualTo((false, true)));

            Model.Undo();
            Model.Undo();
            Model.Undo();
            Settle();
            Assert.That((first.Text, first.Show, FirstDialog.Options[1].Say), Is.EqualTo(("Hello there", true, false)));
            Assert.That(box.Text, Is.EqualTo("Hello there"), "the box follows the undo");
        }

        // New option: the option, and its entry point at the end of the script's text; the option's undo leaves the
        // text. Delete last option takes the last out; its undo puts it back
        [AvaloniaTest]
        public void ANewOptionPutsItsEntryPointInTheScript()
        {
            WriteDialogFiles();
            Show();
            DialogDocumentViewModel document = OpenFirstDialog();
            DialogOption made = document.NewOption();
            Settle();
            Assert.That((made.ID, made.Say, made.Show), Is.EqualTo((3, false, false)), "numbered after the last, as the last shows and says");
            Assert.That(document.Options.Count, Is.EqualTo(3));
            string expected = DialogScriptText + "@3" + NL + "return" + NL;
            Assert.That(document.ScriptPart.Document.Text, Is.EqualTo(expected));
            Assert.That(document.ScriptPart.IsModified, Is.True);

            Model.Undo();
            Settle();
            Assert.That(document.Options.Count, Is.EqualTo(2));
            Assert.That(document.ScriptPart.Document.Text, Is.EqualTo(expected), "the undo of the option leaves the text");
            Model.Redo();
            Settle();
            Assert.That(document.NewOption().ID, Is.EqualTo(4));
            Assert.That(document.ScriptPart.Document.Text, Is.EqualTo(expected + "@4" + NL + "return" + NL));

            Assert.That(document.DeleteLastOption(), Is.True);
            Settle();
            Assert.That(FirstDialog.Options.Select(o => o.ID), Is.EqualTo(new[] { 1, 2, 3 }));
            Model.Undo();
            Settle();
            Assert.That(document.Options.Select(o => o.Number), Is.EqualTo(new[] { 1, 2, 3, 4 }));
        }

        // The script part's text after a save is the dialog's .dasc; it counts as unsaved before
        [AvaloniaTest]
        public void TheDialogsTextIsSavedToItsFile()
        {
            WriteDialogFiles();
            Show();
            DialogDocumentViewModel document = OpenFirstDialog();
            document.ScriptPart.Document.Insert(document.ScriptPart.Document.TextLength, "@2" + NL + "return" + NL);
            Settle();
            Assert.That(Model.ScriptsUnsaved, Is.True);
            Assert.That(_window.Docking.ActiveTabTitle, Is.EqualTo("Dialog: dDialog1 *"));

            Assert.That(Model.Save(), Is.True);
            Settle();
            string file = Path.Combine(_projectDir, Dialog.DIALOG_FILES_DIRECTORY, "dDialog1.dasc");
            Assert.That(File.ReadAllText(file), Is.EqualTo(document.ScriptPart.Document.Text));
            Assert.That(Model.ScriptsUnsaved, Is.False);
            Assert.That(_window.Docking.ActiveTabTitle, Is.EqualTo("Dialog: dDialog1"));
        }

        // A build's message of "Dialog 0" opens the dialog's document at the message's line
        [AvaloniaTest]
        public void ABuildMessageOfADialogScriptOpensItsDocumentAtTheLine()
        {
            WriteDialogFiles();
            WriteScripts();
            ShowWithTools(ToolsFolder(new[]
            {
                @"{""event"":""start"",""tasks"":1}",
                @"{""event"":""diagnostic"",""severity"":""warning"",""tool"":""agscc"",""task"":""agscc:Dialog 0"",""file"":""Dialog 0"",""line"":5,""message"":""a dialog's warning""}",
                @"{""event"":""end"",""result"":""success"",""errors"":0,""warnings"":1}",
            }));
            CompileMessages messages = Model.Build(false);
            Settle();
            Assert.That(messages.HasErrors, Is.False, string.Join(NL, messages.Select(m => m.AsString)));
            OutputLineViewModel line = Model.Output.Lines.Single(l => l.Text == "a dialog's warning");
            Assert.That(line.CanOpen, Is.True);
            _window.Output.List.SelectedItem = line;
            Assert.That(_window.Output.OpenSelected(), Is.True);
            Settle();
            var document = (DialogDocumentViewModel)Model.ActiveDocument;
            Assert.That(document.Dialog, Is.SameAs(FirstDialog));
            ScriptDocumentViewModel script = document.ScriptPart;
            Assert.That(script.Document.GetLineByOffset(script.CaretOffset).LineNumber, Is.EqualTo(5));
        }

        // A dialog deleted by a command closes its document, its text put into its script; the undo brings the dialog
        // back with that text and does not open the document
        [AvaloniaTest]
        public void ADeletedDialogsDocumentClosesAndItsTextComesBack()
        {
            WriteDialogFiles();
            Show();
            DialogDocumentViewModel document = OpenFirstDialog();
            Dialog dialog = FirstDialog;
            document.ScriptPart.ReplaceText("// typed in the dialog" + NL);
            ProjectTreeNode node = Descendants(Node("Dialogs")).First(n => n.Item == dialog);
            Assert.That(Model.DeleteTreeNodes(new[] { node }), Is.True);
            Settle();
            Assert.That(Model.Documents, Does.Not.Contain(document));
            Model.Undo();
            Settle();
            Assert.That(Model.Project.Game.Dialogs, Has.Member(dialog));
            Assert.That(dialog.Script.Text, Is.EqualTo("// typed in the dialog" + NL));
            Assert.That(Model.Documents.OfType<DialogDocumentViewModel>(), Is.Empty);
        }

        // The completion of a dialog's script: the names on an indented line, none on a dialog command's line; "this" is
        // a Dialog; the Edit menu's Undo is the script's while it has the focus
        [AvaloniaTest]
        public void ADialogsScriptCompletesOnIndentedLinesOnly()
        {
            WriteDialogFiles();
            Show();
            DialogDocumentViewModel document = OpenFirstDialog();
            ScriptDocumentViewModel script = document.ScriptPart;
            Assert.That(script.SpaceAfterComma, Is.False);

            script.ReplaceText(script.Document.Text + "  cOn");
            script.CaretOffset = script.Document.TextLength;
            Assert.That(script.ListAtCaret(3).Entries.Select(e => e.Name), Has.Member("cOne"));
            script.ReplaceText(script.Document.Text + NL + "  this.");
            script.CaretOffset = script.Document.TextLength;
            Assert.That(script.ListAtCaret(3).Entries.Select(e => e.Name), Has.Member("SetOptionState"), "this is a Dialog");
            script.ReplaceText(script.Document.Text + NL + "cOn");
            script.CaretOffset = script.Document.TextLength;
            Assert.That(script.ListAtCaret(3), Is.Null, "a dialog command's line");
            Assert.That(script.CallTipAtCaret(), Is.Null);

            Assert.That(Model.ActiveScript, Is.Null, "the project's undo while the options have the focus");
            DialogView(document).ScriptView.Editor.TextArea.Focus();
            Settle();
            Assert.That(document.ScriptFocused, Is.True);
            Assert.That(Model.ActiveScript, Is.SameAs(script));
            Assert.That(Model.CanUndo, Is.True, "the script's edits");
        }
    }
}
