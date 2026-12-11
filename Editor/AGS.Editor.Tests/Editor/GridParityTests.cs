using AGS.Types;
using NUnit.Framework;
using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Drawing;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text;
using System.Threading;
using System.Windows.Forms;

namespace AGS.Editor
{
    /// <summary>
    /// A set through SetPropertiesCommand and an edit in the property grid leave the same project: two
    /// copies of the sample are loaded; on the first, a real PropertyGrid on a form off the screen commits
    /// each value, then the rule functions run as the editor's handler runs them (EditRules.Check, the
    /// revert with the message, EditRules.Applied); on the second, the same value goes through a command;
    /// both are saved and their folders compared byte for byte, property by property. The sample's room 1
    /// and one of each kind of its contents are among the objects: each copy holds its room (ProjectRooms),
    /// the grid's edit marks it modified as the room pane does, and the core's save writes its data.xml.
    ///
    /// The grid commits through its own code: PropertyGridView.CommitText, which the cell's edit box
    /// calls when it loses the focus with the typed text (a cell whose text cannot be edited, a list of
    /// exclusive standard values, commits the chosen entry through PropertyGridView.CommitValue, as its
    /// drop-down list does). The text is the grid's own text for the value
    /// (GridEntry.GetPropertyTextValue, with the current culture); the command gets the invariant text.
    /// Both reach the internal members by reflection, so that no focus or typed keys are needed.
    ///
    /// The converters' lists are statics that the editor's components fill (TestProject.FillStaticState),
    /// here from the grid's copy; both copies have the same lists.
    ///
    /// A property that the object's state hides from the grid (PropertyDescription.HiddenNow: a character's
    /// MovementSpeedX while its speed is uniform) has no cell to compare with: set takes it and the sweep of
    /// ChangesAgainstFilesTests covers it, the grid cannot, and these tests leave it out.
    /// </summary>
    [TestFixture]
    [Apartment(ApartmentState.STA)]
    public class GridParityTests
    {
        private string _oldDirectory;
        private CultureInfo _oldCulture;
        private string _testDir;
        private TestProject _grid;
        private TestProject _command;
        private Form _form;
        private PropertyGrid _propertyGrid;
        private readonly List<PropertyValueChangedEventArgs> _changed = new List<PropertyValueChangedEventArgs>();

        private static readonly Type GridEntryType =
            typeof(PropertyGrid).Assembly.GetType("System.Windows.Forms.PropertyGridInternal.GridEntry");
        private const BindingFlags Internal = BindingFlags.Instance | BindingFlags.NonPublic | BindingFlags.Public;

        [SetUp]
        public void SetUp()
        {
            _oldDirectory = Directory.GetCurrentDirectory();
            _oldCulture = Thread.CurrentThread.CurrentCulture;
            _testDir = Path.Combine(Path.GetTempPath(), "ags-grid-test-" + Path.GetRandomFileName());
            _command = TestProject.Load(Path.Combine(_testDir, "Command"));
            _grid = TestProject.Load(Path.Combine(_testDir, "Grid"));
            _grid.FillStaticState();
            // Each copy holds its room, read from its own folder: a path resolves without the current directory
            _command.Room(1);
            _grid.Room(1);

            _form = new Form();
            _form.ShowInTaskbar = false;
            _form.StartPosition = FormStartPosition.Manual;
            _form.Location = new Point(-3000, -3000);
            _propertyGrid = new PropertyGrid { Dock = DockStyle.Fill };
            _propertyGrid.PropertyValueChanged += (s, e) => _changed.Add(e);
            _form.Controls.Add(_propertyGrid);
            _form.Show();
            Application.DoEvents();
        }

        [TearDown]
        public void TearDown()
        {
            _form.Dispose();
            Thread.CurrentThread.CurrentCulture = _oldCulture;
            Directory.SetCurrentDirectory(_oldDirectory);
            Directory.Delete(_testDir, true);
            ProjectSamples.ResetSharedState();
        }

        // One object of each type: the singletons, the first element of each list, every control type
        // of the sample's GUIs, a loop and a frame; by ID, since a set may change a script name
        private List<string> RepresentativePaths()
        {
            var paths = new List<string>();
            var typesSeen = new HashSet<string>();
            foreach (KeyValuePair<string, object> entry in _grid.AllObjects(byID: true))
            {
                if (typesSeen.Add(entry.Value.GetType().Name))
                {
                    paths.Add(entry.Key);
                }
            }
            return paths;
        }

        private GridItem FindGridItem(string propertyName)
        {
            GridItem root = _propertyGrid.SelectedGridItem;
            while (root.Parent != null)
            {
                root = root.Parent;
            }
            // A top-level property is in a category, or under the root when the grid is not categorized
            IEnumerable<GridItem> topLevel = root.GridItems.Cast<GridItem>()
                .SelectMany(c => c.GridItemType == GridItemType.Category ? c.GridItems.Cast<GridItem>() : new[] { c });
            return topLevel.Single(i => i.PropertyDescriptor != null && i.PropertyDescriptor.Name == propertyName);
        }

        private Control GridView()
        {
            return _propertyGrid.Controls.Cast<Control>().First(c => c.GetType().Name == "PropertyGridView");
        }

        // Selects the property's cell, as a click on it does
        private GridItem SelectInTheGrid(string propertyName)
        {
            _propertyGrid.Refresh();
            GridItem item = FindGridItem(propertyName);
            _propertyGrid.SelectedGridItem = item;
            return item;
        }

        private static bool IsTextEditable(GridItem item)
        {
            return (bool)GridEntryType.GetProperty("IsTextEditable", Internal).GetValue(item, null);
        }

        private static bool TextGivesTheValue(GridItem item, string text, object value)
        {
            try
            {
                return Equals(GridEntryType.GetMethod("ConvertTextToValue", Internal).Invoke(item, new object[] { text }), value);
            }
            catch (TargetInvocationException)
            {
                return false;
            }
        }

        // The text a user types into the cell for the value: the text the grid shows for it; where that
        // text does not convert back to the value (a font size shows "N/A" for a bitmap font), the
        // number in the current culture; null when neither gives the value (a color number whose alpha
        // is 0 shows "0"), which only the color dialog reaches. A cell whose text cannot be edited
        // takes the value from its list.
        private static string TypedText(GridItem item, object value, ISet<string> typedTexts)
        {
            if (!IsTextEditable(item))
            {
                return null;
            }
            string shown = (string)GridEntryType.GetMethod("GetPropertyTextValue", Internal, null, new[] { typeof(object) }, null)
                .Invoke(item, new[] { value });
            if (TextGivesTheValue(item, shown, value))
            {
                return shown;
            }
            string typed = Convert.ToString(value, CultureInfo.CurrentCulture);
            if (TextGivesTheValue(item, typed, value))
            {
                typedTexts.Add(item.PropertyDescriptor.ComponentType.Name + "." + item.PropertyDescriptor.Name + " \"" + shown + "\"");
                return typed;
            }
            return null;
        }

        // Commits the text (or, for a list, the value) as the edit box or the drop-down list does
        private void CommitInTheGrid(GridItem item, string text, object value)
        {
            Control view = GridView();
            bool committed;
            if (IsTextEditable(item))
            {
                committed = (bool)view.GetType().GetMethod("CommitText", Internal, null, new[] { typeof(string) }, null)
                    .Invoke(view, new object[] { text });
            }
            else
            {
                committed = (bool)view.GetType().GetMethod("CommitValue", Internal, null, new[] { typeof(object) }, null)
                    .Invoke(view, new[] { value });
            }
            Assert.That(committed, Is.True, item.Label + ": the grid committed " + (text ?? value));
        }

        // What the editor does with the model after the grid wrote the value: the main window's check of
        // the rules (GridEdits), then a component's PropertyChanged, and for a room or one of its contents
        // the room pane's, which marks the room modified (RoomSettingsEditor.OnPropertyChanged); after a
        // setting, the settings component's (OnGameSettingsChanged: GameStatics.Fill, the color mode that a
        // new color depth changes)
        private static string RunTheHandler(Game game, object target, GridItem item, object oldValue)
        {
            string message = GridEdits.TakeBackRefused(game, new[] { target }, item, oldValue);
            if (message == null)
            {
                EditRules.Applied(game, target, item.PropertyDescriptor.Name, oldValue);
                Room room = ProjectRooms.RoomOf(target);
                if (room != null)
                {
                    room.Modified = true;
                }
                if (target is Settings)
                {
                    GameStatics.Fill(game);
                }
            }
            return message;
        }

        private static KeyValuePair<string, object>[] One(string name, object value)
        {
            return new[] { new KeyValuePair<string, object>(name, value) };
        }

        [TestCase("en-US")]
        [TestCase("it-IT")]
        public void EverySettablePropertyLeavesTheSameProjectThroughTheGridAndTheCommand(string culture)
        {
            Thread.CurrentThread.CurrentCulture = new CultureInfo(culture);
            var failures = new List<string>();
            var textsDiffer = new SortedSet<string>();
            var typedTexts = new SortedSet<string>();
            var stack = new CommandStack();
            int properties = 0;
            List<string> paths = RepresentativePaths();
            foreach (string path in paths)
            {
                object gridTarget = EntityPaths.Resolve(_grid.Game, path);
                object commandTarget = EntityPaths.Resolve(_command.Game, path);
                _propertyGrid.SelectedObject = gridTarget;
                Application.DoEvents();
                foreach (PropertyDescription property in PropertyAccess.Describe(commandTarget).Where(p => p.Settable && !p.InEventsTab).ToArray())
                {
                    string name = gridTarget.GetType().Name + "." + property.Name;
                    if (!PropertyAccess.Describe(commandTarget).Any(p => p.Name == property.Name && p.Settable && !p.HiddenNow))
                    {
                        continue; // hidden by the state, at the start or after an earlier change of the same object, on both copies
                    }
                    PropertyDescriptor descriptor = PropertyAccess.Find(commandTarget, property.Name);
                    GridItem item = SelectInTheGrid(property.Name);
                    SetPropertiesCommand command = null;
                    string gridText = null;
                    // Each copy's own folder is the current directory of its edit: a dialog's rename moves its files
                    _command.Enter();
                    foreach (object candidate in SweepValues.Candidates(commandTarget, property))
                    {
                        try
                        {
                            object value = PropertyAccess.Convert(commandTarget, descriptor, candidate);
                            gridText = TypedText(item, value, typedTexts);
                            if (gridText == null && IsTextEditable(item))
                            {
                                continue;
                            }
                            // What a request gives: the value as Get gives it
                            object request = PropertyAccess.Plain(commandTarget, descriptor, value);
                            command = SetPropertiesCommand.Create(_command.Game, path, One(property.Name, request));
                            if (command != null)
                            {
                                stack.Execute(command);
                                break;
                            }
                        }
                        catch (AGSEditorException)
                        {
                            command = null;
                        }
                    }
                    if (command == null)
                    {
                        if (!SweepValues.NoOtherValue.ContainsKey(name))
                        {
                            failures.Add(path + " " + property.Name + ": no value taken");
                        }
                        continue;
                    }
                    properties++;
                    object newValue = command.Changes[0].NewValue;
                    object oldValue = PropertyAccess.Find(gridTarget, property.Name).GetValue(gridTarget);

                    _changed.Clear();
                    CommitInTheGrid(item, gridText, newValue);
                    if (_changed.Count != 1 || !Equals(_changed[0].OldValue, oldValue))
                    {
                        failures.Add(path + " " + property.Name + ": PropertyValueChanged " + _changed.Count + " times, old value " +
                            (_changed.Count > 0 ? _changed[0].OldValue : null) + " for " + oldValue);
                    }
                    _grid.Enter();
                    RunTheHandler(_grid.Game, gridTarget, item, oldValue);
                    if (gridText != null && gridText != PropertyAccess.ToText(commandTarget, descriptor, newValue))
                    {
                        textsDiffer.Add(name + " \"" + gridText + "\"");
                    }

                    Assert.That(_grid.Save(null), Is.True);
                    Assert.That(_command.Save(stack), Is.True);
                    List<string> different = TestProject.DifferentFiles(_grid.Files(), _command.Files());
                    if (different.Count > 0)
                    {
                        // The copies are no longer alike: the properties after this one would differ too
                        failures.Add(path + " " + command.Description + ": the files differ: " + string.Join(", ", different));
                        Assert.Fail(string.Join(Environment.NewLine, failures));
                    }
                }
            }

            string report = "objects " + paths.Count + ", properties " + properties + "; the grid's text differs from the invariant one for: " +
                string.Join(", ", textsDiffer) + "; the grid shows a text that does not convert back, the value is typed: " +
                string.Join(", ", typedTexts);
            TestContext.Progress.WriteLine(report);
            Assert.That(failures, Is.Empty, report);
            Assert.That(paths.Count, Is.GreaterThan(20));
            // The room of the sample and one of each of its kinds of contents, held by each copy
            Assert.That(paths, Does.Contain("Rooms/1").And.Contain("Rooms/1/Objects/0").And.Contain("Rooms/1/Hotspots/0")
                .And.Contain("Rooms/1/Regions/0").And.Contain("Rooms/1/WalkableAreas/0").And.Contain("Rooms/1/WalkBehinds/0"));
        }

        // Shows the grid's Events tab, as its toolbar button does (PropertiesPanel.SelectTabInPropertyGrid); false
        // when the selected object has none
        private bool SelectEventsTab()
        {
            int index = 0;
            foreach (System.Windows.Forms.Design.PropertyTab tab in _propertyGrid.PropertyTabs)
            {
                if (tab.TabName == "Events")
                {
                    if (tab != _propertyGrid.SelectedTab)
                    {
                        Hacks.SetSelectedTabInPropertyGrid(_propertyGrid, index);
                    }
                    Application.DoEvents();
                    return true;
                }
                index++;
            }
            return false;
        }

        // Commits the value in the grid's cell of the property and through a command, with the handler's rules
        // on the grid's side, saves both copies and compares their folders; false, with the failure, when the
        // value was not taken or the folders differ
        private bool CompareOneEdit(string path, object gridTarget, PropertyDescription property, object value, CommandStack stack,
            List<string> failures)
        {
            object commandTarget = EntityPaths.Resolve(_command.Game, path);
            GridItem item = SelectInTheGrid(property.Name);
            object oldValue = PropertyAccess.Find(gridTarget, property.Name).GetValue(gridTarget);
            SetPropertiesCommand command;
            _command.Enter();
            try
            {
                command = SetPropertiesCommand.Create(_command.Game, path, One(property.Name, value));
            }
            catch (AGSEditorException ex)
            {
                failures.Add(path + " " + property.Name + " " + value + ": refused: " + ex.Message);
                return false;
            }
            if (command != null)
            {
                try
                {
                    stack.Execute(command);
                }
                catch (NothingChangedException)
                {
                }
            }

            _changed.Clear();
            object gridValue = PropertyAccess.Convert(commandTarget, PropertyAccess.Find(commandTarget, property.Name), value);
            CommitInTheGrid(item, IsTextEditable(item) ? (string)gridValue : null, gridValue);
            if (_changed.Count != 1 || !Equals(_changed[0].OldValue, oldValue))
            {
                failures.Add(path + " " + property.Name + ": PropertyValueChanged " + _changed.Count + " times, old value " +
                    (_changed.Count > 0 ? _changed[0].OldValue : null) + " for " + oldValue);
            }
            _grid.Enter();
            RunTheHandler(_grid.Game, gridTarget, item, oldValue);

            Assert.That(_grid.Save(null), Is.True);
            Assert.That(_command.Save(stack), Is.True);
            List<string> different = TestProject.DifferentFiles(_grid.Files(), _command.Files());
            if (different.Count > 0)
            {
                failures.Add(path + " " + property.Name + " " + value + ": the files differ: " + string.Join(", ", different));
                return false;
            }
            return true;
        }

        // Every row of the Events tab of one object of each kind, in a real grid switched to that tab: a function's
        // name typed into an event's cell and the same name through set leave the same project, and so does the
        // cell cleared and the empty text through set (a cursor event's entry goes on both sides); the module's
        // row is chosen from its list
        [TestCase("en-US")]
        [TestCase("it-IT")]
        public void EveryRowOfTheEventsTabLeavesTheSameProjectThroughTheGridAndTheCommand(string culture)
        {
            Thread.CurrentThread.CurrentCulture = new CultureInfo(culture);
            var failures = new List<string>();
            var stack = new CommandStack();
            var kinds = new SortedSet<string>();
            int edits = 0;
            foreach (string path in RepresentativePaths())
            {
                object gridTarget = EntityPaths.Resolve(_grid.Game, path);
                PropertyDescription[] rows = PropertyAccess.Describe(gridTarget).Where(p => p.InEventsTab).ToArray();
                if (rows.Length == 0)
                {
                    continue;
                }
                _propertyGrid.SelectedObject = gridTarget;
                Application.DoEvents();
                Assert.That(SelectEventsTab(), Is.True, path + ": the grid has an Events tab");
                kinds.Add(gridTarget.GetType().Name);
                foreach (PropertyDescription row in rows)
                {
                    object[] values = row.Kind == PropertyAccess.KIND_EVENT ?
                        new object[] { "Handler" + edits, string.Empty } :
                        new object[] { row.StandardValues.First(v => v != (string)PropertyAccess.Get(gridTarget, row.Name)) };
                    foreach (object value in values)
                    {
                        if (!CompareOneEdit(path, gridTarget, row, value, stack, failures))
                        {
                            Assert.Fail(string.Join(Environment.NewLine, failures));
                        }
                        edits++;
                    }
                }
            }

            Assert.That(failures, Is.Empty);
            Assert.That(kinds, Is.EquivalentTo(new[] { "Character", "InventoryItem", "NormalGUI", "TextWindowGUI", "GUIButton", "GUIListBox",
                "GUISlider", "GUITextBox", "Room", "RoomObject", "RoomHotspot", "RoomRegion" }));
            Assert.That(edits, Is.GreaterThan(40));
            Assert.That(_command.Game.Characters.SelectMany(c => c.Interactions.ScriptFunctionNames.Values), Does.Not.Contain(string.Empty));
        }

        // The custom property's value through set and the same value committed in the cell (a text, or a
        // Boolean's entry from its list), then both copies saved and their folders compared; the cell is the
        // selected grid item. False with the failure when the files differ
        private bool CompareCustomProperty(string ownerPath, object gridOwner, GridItem cell, CommandStack stack, List<string> failures,
            Action gridHandler)
        {
            string path = ownerPath + "/Properties";
            object commandProperties = EntityPaths.Resolve(_command.Game, path);
            string name = cell.PropertyDescriptor.Name;
            PropertyDescription property = PropertyAccess.Describe(commandProperties).Single(p => p.Name == name);
            object value = PropertyAccess.Convert(commandProperties, PropertyAccess.Find(commandProperties, name),
                SweepValues.Candidates(commandProperties, property).First());
            stack.Execute(SetPropertiesCommand.Create(_command.Game, path, One(name, PropertyAccess.Plain(commandProperties,
                PropertyAccess.Find(commandProperties, name), value))));

            _changed.Clear();
            CommitInTheGrid(cell, IsTextEditable(cell) ? GridText(cell, value) : null, value);
            if (_changed.Count != 1)
            {
                failures.Add(path + " " + name + ": PropertyValueChanged " + _changed.Count + " times");
            }
            gridHandler();

            Assert.That(_grid.Save(null), Is.True);
            Assert.That(_command.Save(stack), Is.True);
            List<string> different = TestProject.DifferentFiles(_grid.Files(), _command.Files());
            if (different.Count > 0)
            {
                failures.Add(path + " " + name + " " + value + ": the files differ: " + string.Join(", ", different));
                return false;
            }
            return true;
        }

        // The main grid expands the custom properties of a character, an inventory item, a room and its objects and
        // hotspots ([AutoExpand]): a sub-row committed in the grid, with the editor's handlers (GridEdits skips a
        // sub-row; the room pane marks its room modified), and the same value through set leave the same project
        [TestCase("en-US")]
        [TestCase("it-IT")]
        public void ACustomPropertyInTheSubRowOfItsOwnerLeavesTheSameProjectAsSet(string culture)
        {
            Thread.CurrentThread.CurrentCulture = new CultureInfo(culture);
            var failures = new List<string>();
            var stack = new CommandStack();
            int compared = 0;
            foreach (string ownerPath in new[] { "Characters/cOne", "InventoryItems/iDummy1", "Rooms/1", "Rooms/1/Objects/oDoor", "Rooms/1/Hotspots/hWindow" })
            {
                object gridOwner = EntityPaths.Resolve(_grid.Game, ownerPath);
                _propertyGrid.SelectedObject = gridOwner;
                Application.DoEvents();
                foreach (string name in new[] { "Weight", "Fragile", "Comment" })
                {
                    _propertyGrid.Refresh();
                    GridItem properties = FindGridItem("Properties");
                    properties.Expanded = true;
                    GridItem cell = properties.GridItems.Cast<GridItem>().Single(i => i.PropertyDescriptor.Name == name);
                    _propertyGrid.SelectedGridItem = cell;
                    object oldValue = cell.PropertyDescriptor.GetValue(cell.Parent.Value);
                    if (!CompareCustomProperty(ownerPath, gridOwner, cell, stack, failures, () => RunTheHandler(_grid.Game, gridOwner, cell, oldValue)))
                    {
                        Assert.Fail(string.Join(Environment.NewLine, failures));
                    }
                    compared++;
                }
            }
            Assert.That(failures, Is.Empty);
            Assert.That(compared, Is.EqualTo(15));
        }

        // The other owners open the dialog of custom properties (CustomPropertiesEditor), a grid of their own over a
        // CustomPropertyBag; a room's region marks its room modified when the dialog closes (ItemModified). A value
        // committed there and the same value through set leave the same project
        [TestCase("Dialogs/dDialog1")]
        [TestCase("Rooms/1/Regions/1")]
        public void ACustomPropertyInTheDialogOfCustomPropertiesLeavesTheSameProjectAsSet(string ownerPath)
        {
            // The sample's schema applies to no region: an item for every owner, in both copies
            foreach (TestProject project in new[] { _command, _grid })
            {
                project.Game.PropertySchema.PropertyDefinitions.Add(new CustomPropertySchemaItem
                {
                    Name = "Lit", Description = "Lit", Type = CustomPropertyType.Boolean, DefaultValue = string.Empty,
                    AppliesTo = CustomPropertyAppliesTo.Everything,
                });
                Assert.That(project.Save(null), Is.True);
            }
            var failures = new List<string>();
            var stack = new CommandStack();
            object gridOwner = EntityPaths.Resolve(_grid.Game, ownerPath);
            var properties = (CustomProperties)EntityPaths.Resolve(_grid.Game, ownerPath + "/Properties");
            Type bagType = typeof(GridEdits).Assembly.GetType("AGS.Editor.CustomPropertyBag");
            object bag = Activator.CreateInstance(bagType, BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic, null,
                new object[] { _grid.Game.PropertySchema, properties, properties.AppliesTo }, null);
            _propertyGrid.SelectedObject = bag;
            Application.DoEvents();

            string[] names = PropertyAccess.Describe(properties).Select(p => p.Name).ToArray();
            Assert.That(names, Does.Contain("Lit"));
            foreach (string name in names)
            {
                GridItem cell = SelectInTheGrid(name);
                Assert.That(CompareCustomProperty(ownerPath, gridOwner, cell, stack, failures, () =>
                {
                    var change = gridOwner as IChangeNotification;
                    if (change != null)
                    {
                        change.ItemModified();
                    }
                }), Is.True, string.Join(Environment.NewLine, failures));
            }
        }

        private static string GridText(GridItem item, object value)
        {
            return (string)GridEntryType.GetMethod("GetPropertyTextValue", Internal, null, new[] { typeof(object) }, null)
                .Invoke(item, new[] { value });
        }

        // get gives what the grid's cell shows (in the invariant culture), except where the grid's own
        // text does not read back as the value, where it gives the value itself; a set of what get gave
        // changes nothing
        [Test]
        public void GetGivesTheGridsTextAndASetOfItChangesNothing()
        {
            Thread.CurrentThread.CurrentCulture = CultureInfo.InvariantCulture;
            var failures = new List<string>();
            var plain = new SortedSet<string>();
            var dates = new SortedSet<string>();
            var nulls = new SortedSet<string>();
            int compared = 0;
            foreach (string path in RepresentativePaths())
            {
                object target = EntityPaths.Resolve(_grid.Game, path);
                _propertyGrid.SelectedObject = target;
                Application.DoEvents();
                foreach (PropertyDescription property in PropertyAccess.Describe(target).Where(p => !p.HiddenNow && !p.InEventsTab))
                {
                    string name = target.GetType().Name + "." + property.Name;
                    GridItem item = SelectInTheGrid(property.Name);
                    object value = PropertyAccess.Find(target, property.Name).GetValue(target);
                    string gridText = GridText(item, value);
                    object got = PropertyAccess.Get(target, property.Name);
                    if (got == null && property.TypeName == "String")
                    {
                        nulls.Add(name);
                    }
                    string gotText = got as string ?? Convert.ToString(got, CultureInfo.InvariantCulture) ?? string.Empty;
                    compared++;
                    if (value is DateTime)
                    {
                        // A date is ISO 8601, the grid's text is month first
                        if (gotText != ((DateTime)value).ToString("o", CultureInfo.InvariantCulture))
                        {
                            failures.Add(name + ": get " + gotText + " is not the date's ISO 8601 text");
                        }
                        dates.Add(name);
                    }
                    else if (gotText != gridText)
                    {
                        if (Equals(got, value) && !TextGivesTheValue(item, gridText, value))
                        {
                            plain.Add(name + " \"" + gridText + "\"");
                        }
                        else
                        {
                            failures.Add(name + ": get " + gotText + ", the grid " + gridText);
                        }
                    }
                    if (property.Settable)
                    {
                        try
                        {
                            if (SetPropertiesCommand.Create(_grid.Game, path, One(property.Name, got)) != null)
                            {
                                failures.Add(name + ": a set of " + gotText + " is a change");
                            }
                        }
                        catch (AGSEditorException ex)
                        {
                            failures.Add(name + ": a set of " + gotText + " is refused: " + ex.Message);
                        }
                    }
                }
            }

            string report = compared + " properties; the grid's text does not read back, get gives the value: " + string.Join(", ", plain) +
                "; dates in ISO 8601: " + string.Join(", ", dates);
            Assert.That(dates, Does.Contain("Settings.ReleaseDate"));
            Assert.That(nulls, Does.Contain("Settings.DialogScriptSayFunction"), "a text never set: get gives null, and a set of it changes nothing");
            TestContext.Progress.WriteLine(report);
            Assert.That(failures, Is.Empty, report);
            Assert.That(compared, Is.GreaterThan(300));
        }

        // A number sent to an int property with its own converter is read as its digits typed into the
        // cell would be (the window run of cut 5: SpeechColor 12345). An enum's cell takes no typed text,
        // and a set refuses a number for it; a list's cell neither, and a set takes its key
        [Test]
        public void ANumberThroughSetLeavesTheProjectThatItsDigitsTypedIntoTheGridLeave()
        {
            Thread.CurrentThread.CurrentCulture = CultureInfo.InvariantCulture;
            var failures = new List<string>();
            var typed = new SortedSet<string>();
            var stack = new CommandStack();
            foreach (string path in RepresentativePaths())
            {
                object gridTarget = EntityPaths.Resolve(_grid.Game, path);
                object commandTarget = EntityPaths.Resolve(_command.Game, path);
                _propertyGrid.SelectedObject = gridTarget;
                Application.DoEvents();
                foreach (PropertyDescription property in PropertyAccess.Describe(commandTarget).Where(p => p.Settable && !p.InEventsTab).ToArray())
                {
                    string name = gridTarget.GetType().Name + "." + property.Name;
                    if (!PropertyAccess.Describe(commandTarget).Any(p => p.Name == property.Name && !p.HiddenNow))
                    {
                        continue; // no cell while the state hides it
                    }
                    PropertyDescriptor descriptor = PropertyAccess.Find(commandTarget, property.Name);
                    Type type = descriptor.PropertyType;
                    bool ownConverter = descriptor.Converter.GetType() != TypeDescriptor.GetConverter(type).GetType();
                    if (!ownConverter || !(type == typeof(int) || type.IsEnum))
                    {
                        continue;
                    }
                    GridItem item = SelectInTheGrid(property.Name);
                    if (type.IsEnum)
                    {
                        if (IsTextEditable(item))
                        {
                            failures.Add(name + ": an enum's cell takes typed text");
                        }
                        try
                        {
                            SetPropertiesCommand.Create(_command.Game, path, One(property.Name, 1));
                            failures.Add(name + ": a set takes a number for an enum");
                        }
                        catch (AGSEditorException)
                        {
                            // Refused, as the cell takes no digits
                        }
                        continue;
                    }
                    if (!IsTextEditable(item))
                    {
                        continue; // a list: its entries only
                    }
                    int number = descriptor.Converter is CustomColorConverter ? 12345 : (int)descriptor.GetValue(commandTarget) + 1;
                    string digits = number.ToString(CultureInfo.InvariantCulture);
                    try
                    {
                        // What the cell's commit does with the text, without the message box of a failure
                        GridEntryType.GetMethod("ConvertTextToValue", Internal).Invoke(item, new object[] { digits });
                    }
                    catch (TargetInvocationException ex)
                    {
                        failures.Add(name + ": the grid does not take " + digits + ": " + ex.InnerException.Message);
                        continue;
                    }
                    object oldValue = descriptor.GetValue(gridTarget);
                    try
                    {
                        SetPropertiesCommand command = SetPropertiesCommand.Create(_command.Game, path, One(property.Name, number));
                        if (command != null)
                        {
                            stack.Execute(command);
                        }
                    }
                    catch (AGSEditorException ex)
                    {
                        failures.Add(name + ": a set of " + number + " is refused: " + ex.Message);
                        continue;
                    }
                    CommitInTheGrid(item, digits, null);
                    RunTheHandler(_grid.Game, gridTarget, item, oldValue);
                    typed.Add(name + " " + digits);

                    Assert.That(_grid.Save(null), Is.True);
                    Assert.That(_command.Save(stack), Is.True);
                    List<string> different = TestProject.DifferentFiles(_grid.Files(), _command.Files());
                    if (different.Count > 0)
                    {
                        failures.Add(name + " " + digits + ": the files differ: " + string.Join(", ", different));
                        Assert.Fail(string.Join(Environment.NewLine, failures));
                    }
                }
            }

            string report = "typed: " + string.Join(", ", typed);
            TestContext.Progress.WriteLine(report);
            Assert.That(failures, Is.Empty, report);
            Assert.That(typed.Any(t => t.StartsWith("Character.SpeechColor 12345")), Is.True, report);
        }

        // A view or a sprite that the game has is taken on both sides; one that it does not have is written
        // by the grid and taken back by the editor's check, and refused by the command
        [TestCase("Characters/cOne", "NormalView", 999, "There is no view 999.")]
        [TestCase("InventoryItems/iInvItemOne", "Image", 4711, "There is no sprite 4711.")]
        public void AViewOrASpriteNumberIsCheckedOnBothSides(string path, string property, int missing, string message)
        {
            object gridTarget = EntityPaths.Resolve(_grid.Game, path);
            PropertyDescriptor descriptor = PropertyAccess.Find(gridTarget, property);
            int old = (int)descriptor.GetValue(gridTarget);
            int existing = property == "NormalView" ?
                _grid.Game.ViewFlatList.Select(v => v.ID).First(id => id != old) :
                _grid.Game.RootSpriteFolder.GetAllSpritesFromAllSubFolders().Select(s => s.Number).First(n => n != old && n != 0);
            _propertyGrid.SelectedObject = gridTarget;
            Application.DoEvents();

            GridItem item = SelectInTheGrid(property);
            CommitInTheGrid(item, missing.ToString(CultureInfo.CurrentCulture), null);
            Assert.That(descriptor.GetValue(gridTarget), Is.EqualTo(missing), "the grid wrote it");
            Assert.That(RunTheHandler(_grid.Game, gridTarget, item, old), Is.EqualTo(message));
            Assert.That(descriptor.GetValue(gridTarget), Is.EqualTo(old), "taken back");
            Assert.That(Assert.Throws<AGSEditorException>(() => new CommandStack().Execute(
                SetPropertiesCommand.Create(_command.Game, path, One(property, missing)))).Message, Does.Contain(message));

            item = SelectInTheGrid(property);
            CommitInTheGrid(item, existing.ToString(CultureInfo.CurrentCulture), null);
            Assert.That(RunTheHandler(_grid.Game, gridTarget, item, old), Is.Null);
            var stack = new CommandStack();
            stack.Execute(SetPropertiesCommand.Create(_command.Game, path, One(property, existing)));
            Assert.That(_grid.Save(null), Is.True);
            Assert.That(_command.Save(stack), Is.True);
            Assert.That(TestProject.DifferentFiles(_grid.Files(), _command.Files()), Is.Empty);
        }

        // A sprite of the game whose size is not the button's
        private static Sprite SpriteOfAnotherSize(Game game, GUIButton button)
        {
            return game.RootSpriteFolder.GetAllSpritesFromAllSubFolders()
                .First(s => s.Number > 0 && s.Number != button.Image && s.Width > 0 && s.Height > 0 &&
                    (s.Width != button.Width || s.Height != button.Height));
        }

        // A button's image through the grid with the GUI editor's handler (its rule, EditRules.Applied, for the
        // selected button) and through set: the button takes the sprite's size on both sides
        [Test]
        public void AButtonsImageGivesItsSizeThroughTheGridAndTheCommand()
        {
            GUIButton gridButton = _grid.Game.GUIs.SelectMany(g => g.Controls).OfType<GUIButton>().First();
            string path = "GUIs/" + gridButton.Parent.ID + "/Controls/" + gridButton.ID;
            Sprite sprite = SpriteOfAnotherSize(_grid.Game, gridButton);
            int old = gridButton.Image;
            _propertyGrid.SelectedObject = gridButton;
            Application.DoEvents();

            GridItem item = SelectInTheGrid("Image");
            CommitInTheGrid(item, sprite.Number.ToString(CultureInfo.CurrentCulture), null);
            Assert.That(RunTheHandler(_grid.Game, gridButton, item, old), Is.Null);
            var stack = new CommandStack();
            stack.Execute(SetPropertiesCommand.Create(_command.Game, path, One("Image", sprite.Number)));

            Assert.That(new[] { gridButton.Width, gridButton.Height }, Is.EqualTo(new[] { sprite.Width, sprite.Height }));
            Assert.That(_grid.Save(null), Is.True);
            Assert.That(_command.Save(stack), Is.True);
            Assert.That(TestProject.DifferentFiles(_grid.Files(), _command.Files()), Is.Empty);
        }

        // Several buttons selected in the grid: with the same old image the grid gives it as the old value,
        // and the handler's rule gives each button the new image's size; with images that differed it gives
        // none, and no button is resized (the handler's code before the rule threw on that null)
        [TestCase(true)]
        [TestCase(false)]
        public void SeveralButtonsTakeTheSizeOnlyWhenTheGridGivesTheOldImage(bool sameImage)
        {
            // The sample has one button; the second is the grid's only
            GUIButton[] buttons = { _grid.Game.GUIs.SelectMany(g => g.Controls).OfType<GUIButton>().First(), new GUIButton(0, 0, 10, 10) };
            Sprite sprite = SpriteOfAnotherSize(_grid.Game, buttons[0]);
            int other = _grid.Game.RootSpriteFolder.GetAllSpritesFromAllSubFolders()
                .Select(s => s.Number).First(n => n > 0 && n != sprite.Number);
            buttons[0].Image = other;
            buttons[1].Image = sameImage ? other : 0;
            int[] sizes = buttons.SelectMany(b => new[] { b.Width, b.Height }).ToArray();
            _propertyGrid.SelectedObjects = buttons;
            Application.DoEvents();
            _changed.Clear();

            GridItem item = SelectInTheGrid("Image");
            CommitInTheGrid(item, sprite.Number.ToString(CultureInfo.CurrentCulture), null);
            Assert.That(_changed.Count, Is.EqualTo(1));
            object oldValue = _changed[0].OldValue;
            Assert.That(oldValue, sameImage ? (NUnit.Framework.Constraints.IResolveConstraint)Is.EqualTo(other) : Is.Null);
            Assert.That(GridEdits.TakeBackRefused(_grid.Game, buttons, item, oldValue), Is.Null);
            foreach (GUIButton button in buttons)
            {
                EditRules.Applied(_grid.Game, button, "Image", oldValue);
            }

            Assert.That(buttons.Select(b => b.Image), Is.All.EqualTo(sprite.Number));
            Assert.That(buttons.SelectMany(b => new[] { b.Width, b.Height }),
                Is.EqualTo(sameImage ? new[] { sprite.Width, sprite.Height, sprite.Width, sprite.Height } : sizes));
        }

        // The empty text typed into the cell of a text never set (shown empty) is a change: the grid writes
        // it, and a file holds a text never set (IsNull="True") apart from the empty one; a set of the empty
        // text is the same change. The grid cannot write null; a set takes it to put a text back to never
        // set, and there the two differ on purpose (SetPropertiesCommandTests)
        [Test]
        public void TheEmptyTextOnATextNeverSetIsAChangeOnBothSides()
        {
            Settings gridSettings = _grid.Game.Settings;
            Assert.That(gridSettings.DialogScriptSayFunction, Is.Null);
            _propertyGrid.SelectedObject = gridSettings;
            Application.DoEvents();
            _changed.Clear();

            GridItem item = SelectInTheGrid("DialogScriptSayFunction");
            CommitInTheGrid(item, string.Empty, null);
            Assert.That(_changed.Count, Is.EqualTo(1));
            Assert.That(gridSettings.DialogScriptSayFunction, Is.EqualTo(string.Empty));
            var stack = new CommandStack();
            stack.Execute(SetPropertiesCommand.Create(_command.Game, "Settings", One("DialogScriptSayFunction", string.Empty)));

            Assert.That(_command.Game.Settings.DialogScriptSayFunction, Is.EqualTo(string.Empty));
            Assert.That(_grid.Save(null), Is.True);
            Assert.That(_command.Save(null), Is.True);
            Assert.That(TestProject.DifferentFiles(_grid.Files(), _command.Files()), Is.Empty);
        }

        // -1 where the setter makes it 0 (a character's view): the grid sees 0, which is none, and so does
        // set, which reports 0; both copies hold 0
        [Test]
        public void ANegativeViewThatTheSetterMakesNoneIsNoneOnBothSides()
        {
            object gridTarget = EntityPaths.Resolve(_grid.Game, "Characters/cOne");
            Assert.That(((Character)gridTarget).NormalView, Is.Not.EqualTo(0));
            int old = ((Character)gridTarget).NormalView;
            _propertyGrid.SelectedObject = gridTarget;
            Application.DoEvents();

            GridItem item = SelectInTheGrid("NormalView");
            CommitInTheGrid(item, "-1", null);
            Assert.That(RunTheHandler(_grid.Game, gridTarget, item, old), Is.Null);
            Assert.That(((Character)gridTarget).NormalView, Is.EqualTo(0));
            var stack = new CommandStack();
            SetPropertiesCommand command = SetPropertiesCommand.Create(_command.Game, "Characters/cOne", One("NormalView", -1));
            stack.Execute(command);

            Assert.That(command.Changes[0].NewValue, Is.EqualTo(0));
            Assert.That(_grid.Save(null), Is.True);
            Assert.That(_command.Save(stack), Is.True);
            Assert.That(TestProject.DifferentFiles(_grid.Files(), _command.Files()), Is.Empty);
        }

        // -1 where the setter takes anything (the settings' dialog bullet sprite): refused on both sides,
        // and both copies stay as they were
        [Test]
        public void ANegativeSpriteThatTheSetterKeepsIsRefusedOnBothSides()
        {
            Settings gridSettings = _grid.Game.Settings;
            int old = gridSettings.DialogOptionsBullet;
            _propertyGrid.SelectedObject = gridSettings;
            Application.DoEvents();

            GridItem item = SelectInTheGrid("DialogOptionsBullet");
            CommitInTheGrid(item, "-1", null);
            Assert.That(gridSettings.DialogOptionsBullet, Is.EqualTo(-1), "the grid wrote it");
            Assert.That(RunTheHandler(_grid.Game, gridSettings, item, old), Is.EqualTo("There is no sprite -1."));
            Assert.That(gridSettings.DialogOptionsBullet, Is.EqualTo(old));
            var stack = new CommandStack();
            Assert.That(Assert.Throws<AGSEditorException>(() => stack.Execute(
                SetPropertiesCommand.Create(_command.Game, "Settings", One("DialogOptionsBullet", -1)))).Message,
                Does.Contain("There is no sprite -1."));

            Assert.That(_command.Game.Settings.DialogOptionsBullet, Is.EqualTo(old));
            Assert.That(stack.CanUndo, Is.False);
            Assert.That(_grid.Save(null), Is.True);
            Assert.That(_command.Save(null), Is.True);
            Assert.That(TestProject.DifferentFiles(_grid.Files(), _command.Files()), Is.Empty);
        }

        // A color's text that is none of its forms: the grid's conversion refuses it (the grid shows its own
        // box and keeps the value), and so does the command; both copies stay as they were
        [Test]
        public void AnUnreadableColorLeavesBothProjectsAsTheyWere()
        {
            object gridTarget = EntityPaths.Resolve(_grid.Game, "Characters/cOne");
            _propertyGrid.SelectedObject = gridTarget;
            Application.DoEvents();
            GridItem item = SelectInTheGrid("SpeechColor");

            foreach (string text in new[] { "300; 0; 0", "red" })
            {
                var thrown = Assert.Throws<TargetInvocationException>(() =>
                    GridEntryType.GetMethod("ConvertTextToValue", Internal).Invoke(item, new object[] { text }));
                Assert.That(thrown.InnerException, Is.Not.Null, text);
                Assert.Throws<AGSEditorException>(() => SetPropertiesCommand.Create(_command.Game, "Characters/cOne", One("SpeechColor", text)));
            }
            Assert.That(_grid.Save(null), Is.True);
            Assert.That(_command.Save(null), Is.True);
            Assert.That(TestProject.DifferentFiles(_grid.Files(), _command.Files()), Is.Empty);
        }

        // The grid writes the name, the handler's check reverts it; the command refuses it
        [Test]
        public void ADuplicateScriptNameLeavesBothProjectsAsTheyWere()
        {
            Assert.That(TestProject.DifferentFiles(_grid.Files(), _command.Files()), Is.Empty, "the two copies after their first save");
            Character gridCharacter = (Character)EntityPaths.Resolve(_grid.Game, "Characters/cOne");
            _propertyGrid.SelectedObject = gridCharacter;
            Application.DoEvents();

            GridItem item = SelectInTheGrid("ScriptName");
            CommitInTheGrid(item, "cZero", null);
            Assert.That(gridCharacter.ScriptName, Is.EqualTo("cZero"), "the grid wrote it");
            Assert.That(RunTheHandler(_grid.Game, gridCharacter, item, "cOne"), Is.EqualTo(EditRules.SCRIPT_NAME_USED));
            string message = Assert.Throws<AGSEditorException>(() =>
                SetPropertiesCommand.Create(_command.Game, "Characters/cOne", One("ScriptName", "cZero"))).Message;

            Assert.That(gridCharacter.ScriptName, Is.EqualTo("cOne"));
            Assert.That(message, Does.Contain(EditRules.SCRIPT_NAME_USED));
            Assert.That(_grid.Save(null), Is.True);
            Assert.That(_command.Save(null), Is.True);
            Assert.That(TestProject.DifferentFiles(_grid.Files(), _command.Files()), Is.Empty);
            Assert.That(_grid.AllFilesCurrent(), Is.True);
        }

        // A dialog's rename, which moves its files at once: the grid's edit with the dialog component's rule
        // (EditRules.Applied, the reference and the files) and set leave the same folders, before a save and after
        // it; a name whose file is on disk is refused on both sides (the grid's after its write, the old name put back)
        // before any file moves
        [Test]
        public void ADialogsRenameMovesTheSameFilesThroughTheGridAndTheCommand()
        {
            foreach (TestProject project in new[] { _grid, _command })
            {
                project.Enter();
                File.WriteAllText(project.Game.Dialogs[0].ScriptFileName, "// dDialog1\r\n");
                File.WriteAllText(@"Dialogs\dTaken.xml", "<Dialog />");
            }
            Dialog gridDialog = (Dialog)EntityPaths.Resolve(_grid.Game, "Dialogs/0");
            _propertyGrid.SelectedObject = gridDialog;
            Application.DoEvents();

            _grid.Enter();
            GridItem item = SelectInTheGrid("ScriptName");
            CommitInTheGrid(item, "dTaken", null);
            Assert.That(gridDialog.ScriptName, Is.EqualTo("dTaken"), "the grid wrote it");
            Assert.That(RunTheHandler(_grid.Game, gridDialog, item, "dDialog1"), Does.Contain(@"Dialogs\dTaken.xml"));
            Assert.That(gridDialog.ScriptName, Is.EqualTo("dDialog1"));
            _command.Enter();
            Assert.That(Assert.Throws<AGSEditorException>(() => SetPropertiesCommand.Create(_command.Game, "Dialogs/0", One("ScriptName", "dTaken"))).Message,
                Does.Contain(@"Dialogs\dTaken.xml"));
            Assert.That(TestProject.DifferentFiles(_grid.Files(), _command.Files()), Is.Empty);
            Assert.That(File.Exists(Path.Combine(_grid.Directory, @"Dialogs\dDialog1.dasc")), Is.True);

            var stack = new CommandStack();
            _grid.Enter();
            item = SelectInTheGrid("ScriptName");
            CommitInTheGrid(item, "dRenamed", null);
            Assert.That(RunTheHandler(_grid.Game, gridDialog, item, "dDialog1"), Is.Null);
            _command.Enter();
            stack.Execute(SetPropertiesCommand.Create(_command.Game, "Dialogs/0", One("ScriptName", "dRenamed")));

            Assert.That(File.Exists(Path.Combine(_grid.Directory, @"Dialogs\dRenamed.dasc")), Is.True);
            Assert.That(TestProject.DifferentFiles(_grid.Files(), _command.Files()), Is.Empty, "the files moved at once, before a save");
            Assert.That(_grid.Save(null), Is.True);
            Assert.That(_command.Save(stack), Is.True);
            Assert.That(TestProject.DifferentFiles(_grid.Files(), _command.Files()), Is.Empty);
        }

        // A room object's or hotspot's name that the room or the game uses: the grid writes it and the rule
        // takes it back at the edit (the save of the room refused it before), the command refuses it
        [TestCase("Rooms/1/Objects/oKey", "oKey", "oDoor")]
        [TestCase("Rooms/1/Hotspots/hFloor", "hFloor", "hWindow")]
        [TestCase("Rooms/1/Hotspots/hFloor", "hFloor", "cOne")]
        public void ADuplicateNameInARoomLeavesBothProjectsAsTheyWere(string path, string name, string used)
        {
            _grid.Enter();
            object gridTarget = EntityPaths.Resolve(_grid.Game, path);
            _propertyGrid.SelectedObject = gridTarget;
            Application.DoEvents();

            GridItem item = SelectInTheGrid("ScriptName");
            CommitInTheGrid(item, used, null);
            Assert.That(RunTheHandler(_grid.Game, gridTarget, item, name), Is.EqualTo(EditRules.SCRIPT_NAME_USED));
            _command.Enter();
            Assert.That(Assert.Throws<AGSEditorException>(() => SetPropertiesCommand.Create(_command.Game, path, One("ScriptName", used))).Message,
                Does.Contain(EditRules.SCRIPT_NAME_USED));

            Assert.That(PropertyAccess.Get(gridTarget, "ScriptName"), Is.EqualTo(name));
            Assert.That(_grid.Save(null), Is.True);
            Assert.That(_command.Save(null), Is.True);
            Assert.That(TestProject.DifferentFiles(_grid.Files(), _command.Files()), Is.Empty);
            Assert.That(_grid.AllFilesCurrent(), Is.True);
        }
    }
}
