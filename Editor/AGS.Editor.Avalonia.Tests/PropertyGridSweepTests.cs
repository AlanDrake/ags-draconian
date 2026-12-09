using System;
using System.Globalization;
using System.IO;
using System.Linq;
using AGS.Editor.ViewModels;
using AGS.Types;
using NUnit.Framework;

namespace AGS.Editor
{
    /// <summary>
    /// The slice's proof: the sweep of every settable property (PropertySweep, ChangesAgainstFilesTests' body) written
    /// through the property grid, as its cells write (PropertyGridViewModel without a window): the object selected,
    /// its row found, the value set as the cell's view sets it, which commits. A property that the object's state hides
    /// is reached as a user reaches it: a check box or a choice of the object changed first, until the row is listed.
    /// The grid's sweep must reach what the commands' sweep reaches, the same objects and properties.
    /// </summary>
    [TestFixture]
    public class PropertyGridSweepTests
    {
        private string _oldDirectory;
        private string _testDir;

        [SetUp]
        public void SetUp()
        {
            _oldDirectory = Directory.GetCurrentDirectory();
            _testDir = Path.Combine(Path.GetTempPath(), "ags-grid-sweep-" + Path.GetRandomFileName());
        }

        [TearDown]
        public void TearDown()
        {
            Directory.SetCurrentDirectory(_oldDirectory);
            Directory.Delete(_testDir, true);
            ProjectSamples.ResetSharedState();
        }

        // The row of the property as the grid lists it for the selected object; a custom property's below its owner's
        private static PropertyRowViewModel RowOf(PropertyGridViewModel grid, PropertyDescription property, bool customProperty)
        {
            return grid.FindRow(property.Name, customProperty);
        }

        private static void UndoTo(CommandStack stack, int count)
        {
            while (stack.Done.Count > count)
            {
                stack.Undo();
            }
        }

        // What the cell's view does with a value: a check box is clicked, a choice chosen, a text typed and Enter pressed
        private static void SetAsTheCellWould(PropertyRowViewModel row, object value)
        {
            string text = value as string ?? Convert.ToString(value, CultureInfo.InvariantCulture);
            switch (row.Kind)
            {
                case CellKind.Check:
                    row.CheckValue = value is bool flag ? flag : bool.Parse(text);
                    break;
                case CellKind.Choice:
                    if (!row.Choices.Contains(text))
                    {
                        throw new AGSEditorException("the grid's list of " + row.Name + " does not offer " + text);
                    }
                    row.ChoiceValue = text;
                    break;
                case CellKind.ReadOnly:
                case CellKind.Child:
                    throw new AGSEditorException("the grid's row " + row.Name + " takes no value: " + row.Refusal);
                default:
                    row.EditText = text;
                    row.CommitEdit();
                    break;
            }
        }

        // A row that the object's state hides, listed after a check box or a choice of the object was changed as a user
        // changes it: the first change that lists it stays on the stack; null when none does
        private static PropertyRowViewModel Reveal(PropertyGridViewModel grid, CommandStack stack, PropertyDescription property)
        {
            var switches = grid.Rows.Where(row => row.Depth == 0 && !row.InEventsTab && (row.Kind == CellKind.Check || row.Kind == CellKind.Choice))
                .OrderBy(row => row.Kind == CellKind.Check ? 0 : 1).ToList();
            foreach (PropertyRowViewModel row in switches)
            {
                object[] others = row.Kind == CellKind.Check ? new object[] { !(row.CheckValue ?? false) } :
                    row.Choices.Where(choice => choice != row.Value).Cast<object>().ToArray();
                foreach (object other in others)
                {
                    int before = stack.Done.Count;
                    SetAsTheCellWould(row, other);
                    if (stack.Done.Count == before)
                    {
                        continue;
                    }
                    grid.Reload();
                    PropertyRowViewModel found = RowOf(grid, property, false);
                    if (found != null)
                    {
                        return found;
                    }
                    UndoTo(stack, before);
                    grid.Reload();
                }
            }
            return null;
        }

        private static void WriteThroughTheGrid(TestProject project, CommandStack stack, string path, object target, PropertyDescription property,
            object value)
        {
            object owner = EntityPaths.PropertiesOwner(project.Game, path);
            var grid = new PropertyGridViewModel(project.Game, stack);
            grid.Select(new[] { owner ?? target });
            int before = stack.Done.Count;
            PropertyRowViewModel row = RowOf(grid, property, owner != null) ?? (owner == null ? Reveal(grid, stack, property) : null);
            if (row == null)
            {
                throw new AGSEditorException("the grid lists no row " + property.Name);
            }
            int revealed = stack.Done.Count;
            try
            {
                SetAsTheCellWould(row, value);
            }
            catch (AGSEditorException)
            {
                UndoTo(stack, before);
                throw;
            }
            if (row.Error != null)
            {
                string error = row.Error;
                UndoTo(stack, before);
                throw new AGSEditorException(error);
            }
            if (stack.Done.Count == revealed)
            {
                // the value was the property's own
                UndoTo(stack, before);
            }
        }

        private PropertySweep.Result Sweep(string name, SweepWrite write)
        {
            TestProject project = TestProject.Load(Path.Combine(_testDir, name));
            PropertySweep.Result result = PropertySweep.Run(project, write);
            ProjectSamples.ResetSharedState();
            return result;
        }

        [Test]
        public void TheGridReachesEveryPropertyThatTheCommandsReach()
        {
            PropertySweep.Result byCommand = Sweep("Commands", PropertySweep.ByCommand);
            PropertySweep.Result byGrid = Sweep("Grid", WriteThroughTheGrid);

            TestContext.Progress.WriteLine("the commands: " + byCommand.Counts);
            TestContext.Progress.WriteLine("the grid:     " + byGrid.Counts);
            PropertySweep.AssertComplete(byGrid);
            Assert.That(byGrid.Counts, Is.EqualTo(byCommand.Counts));
            Assert.That(byGrid.SweptPaths, Is.EqualTo(byCommand.SweptPaths));
            Assert.That(byGrid.Hidden, Is.EqualTo(byCommand.Hidden));
            Assert.That(byGrid.EventsTab, Is.EqualTo(byCommand.EventsTab));
            Assert.That(byGrid.Custom, Is.EqualTo(byCommand.Custom));
        }
    }
}
