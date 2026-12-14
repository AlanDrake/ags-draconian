using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Globalization;
using System.Linq;
using AGS.Types;

namespace AGS.Editor.ViewModels
{
    /// <summary>
    /// What a row's cell is, which chooses its template (Views/PropertyGridView.axaml).
    /// </summary>
    public enum CellKind
    {
        Text,
        Number,
        Check,
        Choice,
        Color,
        MultiLine,
        File,
        Child,
        ReadOnly,
        Event,
        Date,
        BuildTargets,
    }

    /// <summary>
    /// A target of a build targets' cell: its name, whether the value names it, whether this program can build it (one
    /// that it cannot is listed and marked so), and whether it may be unchecked (the data file is always built).
    /// </summary>
    public sealed class BuildTargetChoice
    {
        private readonly PropertyRowViewModel _row;

        internal BuildTargetChoice(PropertyRowViewModel row, string name, bool isChecked, bool available, bool fixedOn)
        {
            _row = row;
            Name = name;
            IsAvailable = available;
            CanChange = !fixedOn;
            _isChecked = isChecked;
        }

        private bool _isChecked;

        public string Name { get; }

        public bool IsAvailable { get; }

        public bool CanChange { get; }

        /// <summary>
        /// The name, marked when this program cannot build the target.
        /// </summary>
        public string Label
        {
            get { return IsAvailable ? Name : Name + " (cannot be built here)"; }
        }

        /// <summary>
        /// Whether the value names the target; a change commits the row's new list.
        /// </summary>
        public bool IsChecked
        {
            get { return _isChecked; }
            set
            {
                if (_isChecked != value && CanChange)
                {
                    _isChecked = value;
                    _row.CommitTargets();
                }
            }
        }
    }

    /// <summary>
    /// A row of the property grid: a property that every shown object has (PropertyAccess.Describe), its value as the
    /// cell shows it when every object holds the same, its cell's kind, and for an object's custom properties the rows
    /// of its child object. Commit is the one way a cell writes: a command on the stack, one for each object, together
    /// one step.
    /// </summary>
    public sealed class PropertyRowViewModel : ViewModelBase
    {
        private readonly IReadOnlyList<object> _targets;
        private string _editText;
        private string _error;
        private bool _isExpanded;
        private bool _updating;

        internal PropertyRowViewModel(PropertyGridViewModel grid, IReadOnlyList<object> targets,
            IReadOnlyList<PropertyDescription> descriptions, int depth)
        {
            Grid = grid;
            _targets = targets;
            PropertyDescription first = descriptions[0];
            Name = first.Name;
            DisplayName = first.DisplayName;
            Category = string.IsNullOrEmpty(first.Category) ? "Misc" : first.Category;
            Description = first.Description ?? string.Empty;
            InEventsTab = first.InEventsTab;
            Depth = depth;
            Refusal = descriptions.Select(d => d.Refusal).FirstOrDefault(refusal => refusal != null);
            Choices = descriptions.Skip(1).Aggregate((IEnumerable<string>)(first.StandardValues ?? Array.Empty<string>()),
                (shared, d) => shared.Intersect(d.StandardValues ?? Array.Empty<string>())).ToList();
            if (first.Kind == PropertyAccess.KIND_CHILD && targets.Count == 1)
            {
                Kind = CellKind.Child;
                Children = ChildRows(grid, targets[0], depth + 1);
            }
            else
            {
                // a refused property that the grid's override takes is edited all the same
                bool taken = Refusal != null && targets.Count == 1 && grid.TakesRefused != null && grid.TakesRefused(targets[0], Name);
                Kind = (Refusal != null && !taken) || first.Kind == PropertyAccess.KIND_CHILD ? CellKind.ReadOnly : CellKindOf(first);
                Children = Array.Empty<PropertyRowViewModel>();
            }
            if (first.Event != null && !string.IsNullOrEmpty(first.Event.DefaultName))
            {
                EventTip = "The function's default name: " + first.Event.DefaultName;
            }
            // An event of one object: the cell's button makes the function or opens it
            // (MainWindowViewModel.MakeOrOpenEventFunction)
            if (Kind == CellKind.Text && first.Kind == PropertyAccess.KIND_EVENT && first.Event != null && targets.Count == 1)
            {
                Kind = CellKind.Event;
                Event = first.Event;
                EventTip = (EventTip != null ? EventTip + ". " : string.Empty) +
                    "The button makes the function and links it, or opens it; Undo takes the link back, the function's text stays";
            }

            List<string> values = targets.Select(target => Text(PropertyAccess.Get(target, Name))).Distinct().ToList();
            Value = values.Count == 1 ? values[0] : string.Empty;
            HasCommonValue = values.Count == 1;
            if (Kind == CellKind.Color && HasCommonValue)
            {
                PropertyDescriptor descriptor = PropertyAccess.Find(targets[0], Name);
                object number = PropertyAccess.ValueOf(targets[0], descriptor);
                if (number is int && AGSColor.ColorMapper != null)
                {
                    SwatchArgb = AGSColor.ColorMapper.MapAgsColorNumberToRgbColor((int)number).ToArgb();
                }
            }
            _editText = Value;
        }

        /// <summary>
        /// The cell's kind of a property: from its kind (PropertyAccess.KindOf) first, then a check box for a
        /// Boolean, then a list of its standard values, then its type.
        /// </summary>
        public static CellKind CellKindOf(PropertyDescription description)
        {
            switch (description.Kind)
            {
                case PropertyAccess.KIND_COLOR:
                    return CellKind.Color;
                case PropertyAccess.KIND_SPRITE:
                case PropertyAccess.KIND_VIEW:
                case PropertyAccess.KIND_FONT_SIZE:
                    return CellKind.Number;
                case PropertyAccess.KIND_LIST:
                    return CellKind.Choice;
                case PropertyAccess.KIND_TEXT:
                    return CellKind.MultiLine;
                case PropertyAccess.KIND_FILE:
                    return CellKind.File;
                case PropertyAccess.KIND_CHILD:
                    return CellKind.Child;
                case PropertyAccess.KIND_DATE:
                    return CellKind.Date;
                case PropertyAccess.KIND_BUILD_TARGETS:
                    return CellKind.BuildTargets;
                case PropertyAccess.KIND_EVENT:
                case PropertyAccess.KIND_FUNCTION:
                case PropertyAccess.KIND_RESOLUTION:
                    return CellKind.Text;
            }
            if (description.TypeName == nameof(Boolean))
            {
                return CellKind.Check;
            }
            if (description.StandardValues != null)
            {
                return CellKind.Choice;
            }
            switch (description.TypeName)
            {
                case nameof(Byte):
                case nameof(Int16):
                case nameof(Int32):
                case nameof(Int64):
                case nameof(Single):
                case nameof(Double):
                case nameof(Decimal):
                    return CellKind.Number;
                default:
                    return CellKind.Text;
            }
        }

        // The rows of the object's custom properties, which commit to the child object
        private static IReadOnlyList<PropertyRowViewModel> ChildRows(PropertyGridViewModel grid, object owner, int depth)
        {
            string path = EntityPaths.PathOf(grid.Game, owner);
            if (path == null)
            {
                return Array.Empty<PropertyRowViewModel>();
            }
            object properties = EntityPaths.Resolve(grid.Game, path + "/" + PropertyAccess.CUSTOM_PROPERTIES);
            var targets = new[] { properties };
            return PropertyAccess.Describe(properties).Where(d => !d.HiddenNow)
                .OrderBy(d => d.DisplayName, StringComparer.InvariantCulture)
                .Select(d => new PropertyRowViewModel(grid, targets, new[] { d }, depth)).ToList();
        }

        private static string Text(object value)
        {
            return value == null ? string.Empty : Convert.ToString(value, CultureInfo.InvariantCulture);
        }

        public PropertyGridViewModel Grid { get; }

        /// <summary>
        /// The object of the row when it shows one; null for several.
        /// </summary>
        public object Target
        {
            get { return _targets.Count == 1 ? _targets[0] : null; }
        }

        /// <summary>
        /// What an event's row needs of its handler (the default name, the script, the parameters); null for another row.
        /// </summary>
        public EventDescription Event { get; }

        /// <summary>
        /// The event cell's button: the grid's EventFunction.
        /// </summary>
        public void MakeOrOpenFunction()
        {
            Grid.EventFunction?.Invoke(this);
        }

        /// <summary>
        /// The property's name for get and set; an event's row has the event's name.
        /// </summary>
        public string Name { get; }

        public string DisplayName { get; }

        public string Category { get; }

        public string Description { get; }

        public bool InEventsTab { get; }

        /// <summary>
        /// 0 for a row of an object, 1 for a row of its custom properties.
        /// </summary>
        public int Depth { get; }

        public double Indent
        {
            get { return Depth * 16; }
        }

        public CellKind Kind { get; }

        public bool IsReadOnly
        {
            get { return Kind == CellKind.ReadOnly; }
        }

        /// <summary>
        /// Why a set does not take the property, for every shown object that refuses it; null when each takes it.
        /// </summary>
        public string Refusal { get; private set; }

        /// <summary>
        /// The value as the cell shows it (PropertyAccess.Get, invariant text); empty when the objects differ.
        /// </summary>
        public string Value { get; private set; }

        public bool HasCommonValue { get; private set; }

        /// <summary>
        /// The standard values that every shown object has.
        /// </summary>
        public IReadOnlyList<string> Choices { get; private set; }

        /// <summary>
        /// The color a color cell's swatch shows, as ARGB; null without one.
        /// </summary>
        public int? SwatchArgb { get; private set; }

        public string EventTip { get; private set; }

        /// <summary>
        /// What the row's name and its cell say when pointed at: the refusal of a read-only row, an event's default
        /// name, else the description.
        /// </summary>
        public string Tip
        {
            get { return Refusal ?? EventTip ?? (Description.Length > 0 ? Description : null); }
        }

        /// <summary>
        /// The text in a text cell, which Commit writes; Escape puts the value back (ResetEdit).
        /// </summary>
        public string EditText
        {
            get { return _editText; }
            set { SetField(ref _editText, value); }
        }

        /// <summary>
        /// A check box's state: null when the objects differ; setting it commits.
        /// </summary>
        public bool? CheckValue
        {
            get
            {
                bool value;
                return HasCommonValue && bool.TryParse(Value, out value) ? value : (bool?)null;
            }
            set
            {
                if (!_updating && value.HasValue && value != CheckValue)
                {
                    Commit(value.Value);
                }
            }
        }

        /// <summary>
        /// A date cell's date (the day; the time of the value is kept): null when the objects differ; setting another day
        /// commits it, in ISO 8601 as get gives a date.
        /// </summary>
        public DateTime? DateValue
        {
            get
            {
                DateTime value;
                return HasCommonValue && DateTime.TryParse(Value, CultureInfo.InvariantCulture, DateTimeStyles.RoundtripKind, out value) ?
                    value : (DateTime?)null;
            }
            set
            {
                if (_updating || !value.HasValue)
                {
                    return;
                }
                DateTime? current = DateValue;
                DateTime day = value.Value.Date;
                if (current.HasValue && current.Value.Date == day)
                {
                    return;
                }
                TimeSpan time = current.HasValue ? current.Value.TimeOfDay : TimeSpan.Zero;
                Commit(day.Add(time).ToString("o", CultureInfo.InvariantCulture));
            }
        }

        /// <summary>
        /// A build targets' cell's targets: the data file first, then the targets that this program knows
        /// (BuildTargetsInfo's registered ones) and those the value names, each checked where the value names it.
        /// </summary>
        public IReadOnlyList<BuildTargetChoice> TargetChoices
        {
            get
            {
                if (Kind != CellKind.BuildTargets)
                {
                    return Array.Empty<BuildTargetChoice>();
                }
                IReadOnlyList<string> named = EditRules.TargetNames(Value);
                var available = new HashSet<string>(BuildTargetsInfo.GetAvailableBuildTargetNames());
                var names = new List<string> { BuildTargetsInfo.DATAFILE_TARGET_NAME };
                names.AddRange(BuildTargetsInfo.GetRegisteredBuildTargetNames(true).Concat(named)
                    .Where(name => name != BuildTargetsInfo.DATAFILE_TARGET_NAME).Distinct().OrderBy(name => name, StringComparer.Ordinal));
                return names.Select(name => name == BuildTargetsInfo.DATAFILE_TARGET_NAME ?
                    new BuildTargetChoice(this, name, true, true, true) :
                    new BuildTargetChoice(this, name, named.Contains(name), available.Contains(name), false)).ToList();
            }
        }

        private IReadOnlyList<BuildTargetChoice> _shownTargets;

        /// <summary>
        /// The targets the cell shows, made again when the value changes.
        /// </summary>
        public IReadOnlyList<BuildTargetChoice> ShownTargets
        {
            get { return _shownTargets ?? (_shownTargets = TargetChoices); }
        }

        // A target checked or unchecked: the list of the checked ones, the data file left to the setter
        internal void CommitTargets()
        {
            Commit(string.Join(", ", ShownTargets.Where(choice => choice.IsChecked && choice.CanChange).Select(choice => choice.Name)));
        }

        /// <summary>
        /// The choice shown; choosing another commits it.
        /// </summary>
        public string ChoiceValue
        {
            get { return HasCommonValue ? Value : null; }
            set
            {
                if (!_updating && value != null && value != ChoiceValue)
                {
                    Commit(value);
                }
            }
        }

        /// <summary>
        /// Why the last value the cell wrote was refused; null when it was taken.
        /// </summary>
        public string Error
        {
            get { return _error; }
            private set
            {
                if (SetField(ref _error, value))
                {
                    OnPropertyChanged(nameof(HasError));
                    Grid.RowErrorChanged(this);
                }
            }
        }

        public bool HasError
        {
            get { return _error != null; }
        }

        public IReadOnlyList<PropertyRowViewModel> Children { get; }

        /// <summary>
        /// What makes the row this row in a reload: its name, its cell's kind and those of its child rows.
        /// </summary>
        internal string Shape
        {
            get { return Name + "#" + Kind + "(" + string.Join(",", Children.Select(child => child.Shape)) + ")"; }
        }

        /// <summary>
        /// Takes what a row of the same shape described after a change holds: the value and the text in the cell, the
        /// choices, the refusal, the swatch, the tip; the error goes. The views are told of each.
        /// </summary>
        internal void UpdateFrom(PropertyRowViewModel fresh)
        {
            // A list whose items change lets its selection go and writes that back: no commit comes of it
            _updating = true;
            try
            {
                Value = fresh.Value;
                HasCommonValue = fresh.HasCommonValue;
                if (!Choices.SequenceEqual(fresh.Choices))
                {
                    Choices = fresh.Choices;
                    OnPropertyChanged(nameof(Choices));
                }
                Refusal = fresh.Refusal;
                SwatchArgb = fresh.SwatchArgb;
                EventTip = fresh.EventTip;
                _editText = Value;
                _error = null;
            }
            finally
            {
                _updating = false;
            }
            _shownTargets = null;
            foreach (string name in new[] { nameof(Value), nameof(HasCommonValue), nameof(Refusal), nameof(SwatchArgb), nameof(EventTip),
                nameof(Tip), nameof(EditText), nameof(CheckValue), nameof(ChoiceValue), nameof(Error), nameof(HasError), nameof(DateValue),
                nameof(ShownTargets) })
            {
                OnPropertyChanged(name);
            }
            for (int i = 0; i < Children.Count; ++i)
            {
                Children[i].UpdateFrom(fresh.Children[i]);
            }
        }

        public bool HasChildren
        {
            get { return Kind == CellKind.Child; }
        }

        /// <summary>
        /// Whether the rows of the custom properties are shown below this one.
        /// </summary>
        public bool IsExpanded
        {
            get { return _isExpanded; }
            set
            {
                if (SetField(ref _isExpanded, value && HasChildren))
                {
                    Grid.RowExpansionChanged(this);
                }
            }
        }

        /// <summary>
        /// Writes the value into every shown object, as a SetPropertiesCommand each, one step on the stack, unless the
        /// grid's CommitOverride takes the commit (CommitNow then does the set). A value that every object has already
        /// changes nothing; a refusal is kept in Error, and the cell keeps what was typed.
        /// </summary>
        public void Commit(object value)
        {
            if (Grid.CommitOverride != null && Grid.CommitOverride(this, value))
            {
                return;
            }
            CommitNow(value);
        }

        /// <summary>
        /// The set of Commit, without the grid's CommitOverride.
        /// </summary>
        public void CommitNow(object value)
        {
            try
            {
                var values = new[] { new KeyValuePair<string, object>(Name, value) };
                List<IProjectCommand> sets = _targets.Select(target => (IProjectCommand)SetPropertiesCommand.Create(Grid.Game,
                    EntityPaths.PathOf(Grid.Game, target), values)).Where(command => command != null).ToList();
                if (sets.Count > 0)
                {
                    Grid.Changes.Execute(sets.Count == 1 ? sets[0] : new CommandGroup("Set " + Name + " of " + sets.Count + " objects", sets));
                }
                Error = null;
            }
            catch (NothingChangedException)
            {
                Error = null;
            }
            catch (AGSEditorException ex)
            {
                Error = ex.Message;
            }
        }

        /// <summary>
        /// Commits the text of a text cell when it differs from the value.
        /// </summary>
        public void CommitEdit()
        {
            if (_editText != Value || HasError)
            {
                Commit(_editText ?? string.Empty);
            }
        }

        /// <summary>
        /// Puts the value back into the cell, as Escape does.
        /// </summary>
        public void ResetEdit()
        {
            EditText = Value;
            Error = null;
        }
    }
}
