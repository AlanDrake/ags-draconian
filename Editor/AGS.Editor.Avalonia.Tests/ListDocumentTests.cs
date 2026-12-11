using System.Collections.Generic;
using System.Linq;
using System.Threading.Tasks;
using AGS.Editor.ViewModels;
using AGS.Editor.Views;
using AGS.Types;
using Avalonia.Headless;
using Avalonia.Headless.NUnit;
using Avalonia.Input;
using Avalonia.VisualTree;
using NUnit.Framework;

namespace AGS.Editor
{
    /// <summary>
    /// The list documents of the global variables, the text parser and the custom property schema, and the lip sync's
    /// sheet, without a display: the rows and columns of the sample; New, Delete and their undo; a grid edit of the
    /// selected row; a refused delete; the synonym and Find word; several rows deleted in one step; the frames of the
    /// lip sync.
    /// </summary>
    public partial class ProjectViewsTests
    {
        private ListDocumentViewModel OpenList(string label)
        {
            var document = (ListDocumentViewModel)Model.OpenNode(Node(label));
            Settle();
            return document;
        }

        private static IEnumerable<string> Column(ListDocumentViewModel list, int column)
        {
            return list.Rows.Select(row => row.Cells[column]);
        }

        private ListDocumentView ListView(ListDocumentViewModel list)
        {
            return _window.GetVisualDescendants().OfType<ListDocumentView>().Single(view => view.DataContext == list);
        }

        // Each list's rows and columns on the sample
        [AvaloniaTest]
        public void EachListShowsItsRowsAndColumns()
        {
            Show();
            Game game = Model.Project.Game;
            ListDocumentViewModel variables = OpenList("Global variables");
            Assert.That(variables.Columns, Is.EqualTo(new[] { "Name", "Type", "DefaultValue" }));
            Assert.That(Column(variables, 0), Is.EqualTo(game.GlobalVariables.ToList().Select(v => v.Name)));
            Assert.That(_window.Docking.ActiveTabTitle, Is.EqualTo("Global variables"));

            ListDocumentViewModel words = OpenList("Text Parser");
            Assert.That(words.Columns, Is.EqualTo(new[] { "WordGroup", "Word", "Type" }));
            Assert.That(words.Rows.Select(row => row.Cells[1]), Is.EqualTo(new[] { "a", "all", "an", "at" }));
            Assert.That(words.Rows[0].Cells, Is.EqualTo(new[] { "0", "a", "Ignore" }));
            Assert.That(words.HasParserCommands, Is.True);

            ListDocumentViewModel schema = OpenList("Custom Properties");
            Assert.That(schema.Columns, Is.EqualTo(new[] { "Name", "Type", "Description", "DefaultValue" }));
            Assert.That(Column(schema, 0), Is.EqualTo(new[] { "Weight", "Fragile", "Comment" }));
            Assert.That(schema.HasParserCommands, Is.False);
            Assert.That(ListView(schema).Rows.ItemCount, Is.EqualTo(3));

            Assert.That(Model.OpenNode(Node("Text Parser")), Is.SameAs(words), "a second open brings it to the front");
        }

        // New of each list selects the element made, which the grid shows; Undo takes it out; Delete takes it out and
        // its undo puts it back
        [AvaloniaTest]
        public void NewAndDeleteOfEachListAndTheirUndo()
        {
            Show();
            foreach (string label in new[] { "Global variables", "Text Parser", "Custom Properties" })
            {
                ListDocumentViewModel list = OpenList(label);
                int count = list.Rows.Count;
                Assert.That(list.New(), Is.True, label);
                Settle();
                Assert.That(list.Rows.Count, Is.EqualTo(count + 1), label);
                object made = list.SelectedItems.Single();
                Assert.That(Grid.Targets, Is.EqualTo(new[] { made }), label + ": the grid shows it");
                Assert.That(ListView(list).Rows.SelectedItems.OfType<ListRowViewModel>().Single().Item, Is.SameAs(made));

                Model.Undo();
                Settle();
                Assert.That(list.Rows.Count, Is.EqualTo(count), label + ": undone");
                Assert.That(list.SelectedItems, Is.Empty);
                Model.Redo();
                Settle();
                list.Select(new[] { made });
                Assert.That(list.Delete(), Is.True, label);
                Assert.That(list.Rows.Select(row => row.Item), Has.No.Member(made));
                Model.Undo();
                Settle();
                Assert.That(list.Rows.Select(row => row.Item), Has.Member(made), label + ": the undo of the delete");
            }
        }

        // A grid edit of the selected row is a command; the row's cell follows it, and its undo
        [AvaloniaTest]
        public void AGridEditOfTheSelectedRowChangesItsCell()
        {
            Show();
            ListDocumentViewModel schema = OpenList("Custom Properties");
            schema.Select(new[] { schema.Rows[2].Item });
            Settle();
            Grid.FindRow("Description").Commit("A remark");
            Settle();
            Assert.That(schema.Rows[2].Cells[2], Is.EqualTo("A remark"));
            Assert.That(schema.SelectedItems.Single(), Is.SameAs(schema.Rows[2].Item), "the selection stays");
            Model.Undo();
            Settle();
            Assert.That(schema.Rows[2].Cells[2], Is.Not.EqualTo("A remark"));

            ListDocumentViewModel words = OpenList("Text Parser");
            words.Select(new[] { words.Rows[1].Item });
            Settle();
            Grid.FindRow("Word").Commit("ALSO");
            Settle();
            Assert.That(words.Rows[1].Cells[1], Is.EqualTo("also"), "the word in lower case, as its setter keeps it");
        }

        // The last word of the ignore group is not deleted: the refusal is a message
        [AvaloniaTest]
        public void TheLastIgnoreWordIsNotDeleted()
        {
            Show();
            ListDocumentViewModel words = OpenList("Text Parser");
            words.Select(words.Rows.Take(3).Select(row => row.Item));
            Assert.That(words.Delete(), Is.True);
            Settle();
            Assert.That(words.Rows.Select(row => row.Cells[1]), Is.EqualTo(new[] { "at" }));
            words.Select(new[] { words.Rows[0].Item });
            Assert.That(words.Delete(), Is.False);
            Assert.That(_dialogs.Shown.Last(), Does.Contain("the last of the word group 0"));
            Assert.That(words.Rows.Count, Is.EqualTo(1));
        }

        // Several rows are deleted as one undo step
        [AvaloniaTest]
        public void SeveralRowsAreDeletedInOneStep()
        {
            Show();
            ListDocumentViewModel variables = OpenList("Global variables");
            int count = variables.Rows.Count;
            variables.Select(variables.Rows.Skip(1).Take(2).Select(row => row.Item));
            Assert.That(Grid.Targets.Count, Is.EqualTo(2), "the grid shows both");
            Assert.That(variables.Delete(), Is.True);
            Settle();
            Assert.That(variables.Rows.Count, Is.EqualTo(count - 2));
            Model.Undo();
            Settle();
            Assert.That(variables.Rows.Count, Is.EqualTo(count), "one undo puts both back");
        }

        // Add synonym: a word of the selected one's group, selected; Find word selects the word, or says it is not there
        [AvaloniaTest]
        public void ASynonymIsAddedAndAWordFound()
        {
            Show();
            ListDocumentViewModel words = OpenList("Text Parser");
            var at = (TextParserWord)words.Rows[3].Item;
            words.Select(new[] { at });
            Assert.That(words.AddSynonym(), Is.True);
            Settle();
            var synonym = (TextParserWord)words.SelectedItems.Single();
            Assert.That((synonym.WordGroup, synonym.Type, synonym.Word), Is.EqualTo((at.WordGroup, at.Type, string.Empty)));
            Assert.That(words.Rows.Last().Item, Is.SameAs(synonym));

            _dialogs.PromptAnswer = "AN";
            Task<TextParserWord> found = words.FindWord();
            Assert.That(found.Result.Word, Is.EqualTo("an"));
            Assert.That(words.SelectedItems.Single(), Is.SameAs(found.Result));
            _dialogs.PromptAnswer = "nowhere";
            Assert.That(words.FindWord().Result, Is.Null);
            Assert.That(_dialogs.Shown.Last(), Does.Contain("'nowhere' is not in the list"));
        }

        // Insert and Del in the list's rows
        [AvaloniaTest]
        public void InsertAndDelRunNewAndDelete()
        {
            Show();
            ListDocumentViewModel variables = OpenList("Global variables");
            int count = variables.Rows.Count;
            ListDocumentView view = ListView(variables);
            view.Rows.UpdateLayout();
            Assert.That(view.Rows.ContainerFromIndex(0).Focus(), Is.True);
            Settle();
            _window.KeyPress(Key.Insert, RawInputModifiers.None, PhysicalKey.Insert, null);
            Settle();
            Assert.That(variables.Rows.Count, Is.EqualTo(count + 1));
            _window.KeyPress(Key.Delete, RawInputModifiers.None, PhysicalKey.Delete, null);
            Settle();
            Assert.That(variables.Rows.Count, Is.EqualTo(count));
        }

        // The lip sync opens as a sheet of its type, default frame and twenty frames; a frame is set
        [AvaloniaTest]
        public void TheLipSyncSheetListsTheFramesAndSetsOne()
        {
            Show();
            var sheet = (PropertySheetDocumentViewModel)Model.OpenNode(Node("Lip sync"));
            Settle();
            Assert.That(sheet.Target, Is.SameAs(Model.Project.Game.LipSync));
            for (int frame = 0; frame < 20; ++frame)
            {
                Assert.That(sheet.Grid.FindRow("Frame" + frame), Is.Not.Null, "frame " + frame);
            }
            Assert.That(sheet.Grid.FindRow("Type"), Is.Not.Null);
            Assert.That(sheet.Grid.FindRow("DefaultFrame"), Is.Not.Null);
            sheet.Grid.FindRow("Frame12").Commit("X/Y");
            Assert.That(Model.Project.Game.LipSync.CharactersPerFrame[12], Is.EqualTo("X/Y"));
            Model.Undo();
            Assert.That(Model.Project.Game.LipSync.CharactersPerFrame[12], Is.Empty);
        }
    }
}
