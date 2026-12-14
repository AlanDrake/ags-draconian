using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.Linq;
using AGS.Types;

namespace AGS.Editor.ViewModels
{
    /// <summary>
    /// A category of a tab of the property grid, with its rows; collapsed, its rows are not listed.
    /// </summary>
    public sealed class PropertyCategoryViewModel : ViewModelBase
    {
        private readonly PropertyGridViewModel _grid;
        private bool _isExpanded;

        internal PropertyCategoryViewModel(PropertyGridViewModel grid, string name, bool inEventsTab, bool expanded,
            IReadOnlyList<PropertyRowViewModel> rows)
        {
            _grid = grid;
            Name = name;
            InEventsTab = inEventsTab;
            _isExpanded = expanded;
            Rows = rows;
        }

        public string Name { get; }

        public bool InEventsTab { get; }

        public IReadOnlyList<PropertyRowViewModel> Rows { get; }

        public bool IsExpanded
        {
            get { return _isExpanded; }
            set
            {
                if (SetField(ref _isExpanded, value))
                {
                    _grid.CategoryExpansionChanged(this);
                }
            }
        }
    }

    /// <summary>
    /// An object of the list above the property grid, with its name there (PropertyGridTitles).
    /// </summary>
    public sealed class GridObjectViewModel
    {
        public GridObjectViewModel(string name, object target)
        {
            Name = name;
            Target = target;
        }

        public string Name { get; }

        public object Target { get; }

        public override string ToString()
        {
            return Name;
        }
    }

    /// <summary>
    /// The property grid over the game and its stack, usable without a window: the objects shown (those with a path,
    /// EntityPaths.PathOf), their rows on the tabs Properties and Events, grouped by category in the order the WinForms
    /// grid shows them (categories, then rows by display name, alphabetically), the rows that the objects' state hides
    /// left out; the selected row and its description; the list of objects above the grid; and one line that says why
    /// the grid is empty. Several objects show the rows they share: a property of the same name, kind and type on the
    /// same tab of each, its value where all hold the same.
    /// </summary>
    public sealed class PropertyGridViewModel : ViewModelBase
    {
        public const string NOTHING_SELECTED = "Nothing selected";
        public const string NOTHING_SHARED = "The selected objects share no property";
        public const double DEFAULT_NAME_WIDTH = 130;
        public const double DEFAULT_NAME_SHARE = 0.5;
        public const double MIN_COLUMN_WIDTH = 60;

        private IReadOnlyList<object> _requested = Array.Empty<object>();
        private IReadOnlyList<object> _requestedObjects;
        private string _requestedWhat;
        private string _requestedLine;
        private IReadOnlyList<object> _targets = Array.Empty<object>();
        private IReadOnlyList<GridObjectViewModel> _objects = Array.Empty<GridObjectViewModel>();
        private GridObjectViewModel _selectedObject;
        private string _emptyText = NOTHING_SELECTED;
        private IReadOnlyList<PropertyCategoryViewModel> _propertyCategories = Array.Empty<PropertyCategoryViewModel>();
        private IReadOnlyList<PropertyCategoryViewModel> _eventCategories = Array.Empty<PropertyCategoryViewModel>();
        private PropertyRowViewModel _selectedRow;
        private double _nameShare = DEFAULT_NAME_SHARE;
        private double _viewWidth;
        // Kept by name over every selection and reload: the collapsed categories (tab and name) and the custom
        // properties' rows that are expanded
        private readonly HashSet<string> _collapsed = new HashSet<string>();
        private readonly HashSet<string> _expandedRows = new HashSet<string>();

        public PropertyGridViewModel(Game game, CommandStack changes)
        {
            Game = game;
            Changes = changes;
        }

        public Game Game { get; }

        /// <summary>
        /// What an event cell's button runs: the main window's model makes the function or opens it.
        /// </summary>
        public Action<PropertyRowViewModel> EventFunction { get; set; }

        /// <summary>
        /// What a commit of a row runs instead of its set when it returns true (the main window's model: a question
        /// before a setting whose follow-up the user decides on); null, or false, for the row's own set.
        /// </summary>
        public Func<PropertyRowViewModel, object, bool> CommitOverride { get; set; }

        /// <summary>
        /// Whether a property of an object that the core's set refuses is still edited in this grid, its commit taken by
        /// CommitOverride (the main window's model: a room's mask resolution, its own command); null for none.
        /// </summary>
        public Func<object, string, bool> TakesRefused { get; set; }

        public CommandStack Changes { get; }

        /// <summary>
        /// Whether the view shows the list of objects above the grid; a sheet's grid has none.
        /// </summary>
        public bool ShowsObjectList { get; set; } = true;

        /// <summary>
        /// The objects shown, each with a path.
        /// </summary>
        public IReadOnlyList<object> Targets
        {
            get { return _targets; }
        }

        /// <summary>
        /// The list above the grid: for a room document the room and the items of its layers, for a selection in the
        /// project tree what is selected.
        /// </summary>
        public IReadOnlyList<GridObjectViewModel> Objects
        {
            get { return _objects; }
            private set { SetField(ref _objects, value); }
        }

        /// <summary>
        /// The object of the list that is shown alone, or null; choosing one shows it.
        /// </summary>
        public GridObjectViewModel SelectedObject
        {
            get { return _selectedObject; }
            set
            {
                if (value != null && value != _selectedObject && _objects.Contains(value))
                {
                    Select(new[] { value.Target }, _requestedObjects ?? _targets);
                }
            }
        }

        /// <summary>
        /// Why the grid shows no row, in one line; null when it shows rows.
        /// </summary>
        public string EmptyText
        {
            get { return _emptyText; }
            private set
            {
                if (SetField(ref _emptyText, value))
                {
                    OnPropertyChanged(nameof(IsEmpty));
                    OnPropertyChanged(nameof(HasRows));
                }
            }
        }

        public bool IsEmpty
        {
            get { return _emptyText != null; }
        }

        public bool HasRows
        {
            get { return _emptyText == null; }
        }

        public IReadOnlyList<PropertyCategoryViewModel> PropertyCategories
        {
            get { return _propertyCategories; }
        }

        public IReadOnlyList<PropertyCategoryViewModel> EventCategories
        {
            get { return _eventCategories; }
        }

        /// <summary>
        /// Whether the Events tab is there: some row is in it.
        /// </summary>
        public bool HasEvents
        {
            get { return _eventCategories.Count > 0; }
        }

        /// <summary>
        /// The tab Properties as its list shows it: each category followed by its rows where it is expanded, and the
        /// rows of an expanded custom properties' row below it.
        /// </summary>
        public ObservableCollection<object> PropertyItems { get; } = new ObservableCollection<object>();

        public ObservableCollection<object> EventItems { get; } = new ObservableCollection<object>();

        /// <summary>
        /// Raised before the lists are made again, and after it with whether the same objects are shown, so that a view
        /// can keep its scroll offset.
        /// </summary>
        public event EventHandler ItemsRebuilding;

        public event EventHandler<bool> ItemsRebuilt;

        /// <summary>
        /// Every row of both tabs, the custom properties' rows after their owner's.
        /// </summary>
        public IEnumerable<PropertyRowViewModel> Rows
        {
            get
            {
                return _propertyCategories.Concat(_eventCategories).SelectMany(category => category.Rows)
                    .SelectMany(row => new[] { row }.Concat(row.Children));
            }
        }

        public PropertyRowViewModel SelectedRow
        {
            get { return _selectedRow; }
            set
            {
                if (SetField(ref _selectedRow, value))
                {
                    OnPropertyChanged(nameof(SelectedItem));
                    OnPropertyChanged(nameof(DescriptionTitle));
                    OnPropertyChanged(nameof(DescriptionText));
                }
            }
        }

        /// <summary>
        /// The item selected in a tab's list: a row, or a category, which selects no row.
        /// </summary>
        public object SelectedItem
        {
            get { return _selectedRow; }
            set
            {
                if (value is PropertyRowViewModel row)
                {
                    SelectedRow = row;
                }
            }
        }

        public string DescriptionTitle
        {
            get { return _selectedRow?.DisplayName ?? string.Empty; }
        }

        /// <summary>
        /// The selected row's description, its refusal and its error below it.
        /// </summary>
        public string DescriptionText
        {
            get
            {
                if (_selectedRow == null)
                {
                    return string.Empty;
                }
                var parts = new List<string> { _selectedRow.Description };
                if (_selectedRow.Refusal != null)
                {
                    parts.Add("Not changed here: " + _selectedRow.Refusal + ".");
                }
                if (_selectedRow.EventTip != null)
                {
                    parts.Add(_selectedRow.EventTip + ".");
                }
                if (_selectedRow.Error != null)
                {
                    parts.Add(_selectedRow.Error);
                }
                return string.Join(Environment.NewLine, parts.Where(part => part.Length > 0));
            }
        }

        /// <summary>
        /// The names' column's share of the rows' width, as the WinForms grid has it: half at first; the splitter
        /// changes it, and a resize keeps it.
        /// </summary>
        public double NameShare
        {
            get { return _nameShare; }
            set
            {
                if (SetField(ref _nameShare, Math.Max(0, Math.Min(1, value))))
                {
                    OnPropertyChanged(nameof(NameWidth));
                }
            }
        }

        /// <summary>
        /// The width of the rows' area, which the view tells; 0 before it does.
        /// </summary>
        public double ViewWidth
        {
            get { return _viewWidth; }
            set
            {
                if (SetField(ref _viewWidth, Math.Max(0, value)))
                {
                    OnPropertyChanged(nameof(NameWidth));
                }
            }
        }

        /// <summary>
        /// The width of the names' column: its share of the rows' width, each column at least MIN_COLUMN_WIDTH where
        /// the width allows; DEFAULT_NAME_WIDTH before the view told its width.
        /// </summary>
        public double NameWidth
        {
            get { return _viewWidth > 0 ? ClampedName(_nameShare * _viewWidth) : DEFAULT_NAME_WIDTH; }
        }

        private double ClampedName(double width)
        {
            return _viewWidth >= 2 * MIN_COLUMN_WIDTH ? Math.Max(MIN_COLUMN_WIDTH, Math.Min(_viewWidth - MIN_COLUMN_WIDTH, width)) :
                Math.Max(0, Math.Min(_viewWidth, width));
        }

        /// <summary>
        /// The splitter moved by delta pixels: the share becomes that of the new position, held as NameWidth holds it.
        /// </summary>
        public void MoveSplitter(double delta)
        {
            if (_viewWidth > 0)
            {
                NameShare = ClampedName(NameWidth + delta) / _viewWidth;
            }
        }

        /// <summary>
        /// Shows the objects. An object without a path is not shown: when none has one, the grid is empty and its
        /// line says what has no properties here (what, else the object's name). objects: the list above the grid, each
        /// with a path, which is not looked up again; those of targets when null.
        /// </summary>
        public void Select(IReadOnlyList<object> targets, IReadOnlyList<object> objects = null, string what = null)
        {
            _requested = targets ?? Array.Empty<object>();
            _requestedObjects = objects;
            _requestedWhat = what;
            _requestedLine = null;
            Build();
        }

        /// <summary>
        /// Shows no object, with the line that says why.
        /// </summary>
        public void ShowNothing(string line)
        {
            _requested = Array.Empty<object>();
            _requestedObjects = null;
            _requestedWhat = null;
            _requestedLine = line;
            Build();
        }

        /// <summary>
        /// Describes the objects again, after a change. When the same objects list the same rows (names and cells'
        /// kinds, in the same categories and order), the rows stay the same objects and take the new values, and the
        /// lists are not touched; otherwise they are made again, the selected row and the collapsed categories kept
        /// by name.
        /// </summary>
        public void Reload()
        {
            Build();
        }

        /// <summary>
        /// The row of the property on either tab, the custom properties' rows included; null when the grid lists none.
        /// </summary>
        public PropertyRowViewModel FindRow(string name, bool customProperty = false)
        {
            return Rows.FirstOrDefault(row => row.Name == name && (row.Depth > 0) == customProperty);
        }

        private bool HasPath(object target)
        {
            return target != null && EntityPaths.PathOf(Game, target) != null;
        }

        private void Build()
        {
            PropertyRowViewModel oldRow = _selectedRow;
            List<object> targets = _requested.Where(HasPath).ToList();
            bool sameTargets = targets.SequenceEqual(_targets);
            _targets = targets;
            OnPropertyChanged(nameof(Targets));
            // a caller's list holds objects with a path (a room document's): only the targets are looked up
            List<GridObjectViewModel> objects = (_requestedObjects ?? targets).Distinct()
                .Select(target => new GridObjectViewModel(PropertyGridTitles.Of(Game, target), target)).ToList();
            if (!objects.Select(o => o.Target).SequenceEqual(_objects.Select(o => o.Target)) ||
                !objects.Select(o => o.Name).SequenceEqual(_objects.Select(o => o.Name)))
            {
                Objects = objects;
            }
            GridObjectViewModel selectedObject = targets.Count == 1 ? _objects.FirstOrDefault(o => o.Target == targets[0]) : null;
            if (selectedObject != _selectedObject)
            {
                _selectedObject = selectedObject;
                OnPropertyChanged(nameof(SelectedObject));
            }

            var rows = new List<PropertyRowViewModel>();
            string empty = null;
            if (_requestedLine != null)
            {
                empty = _requestedLine;
            }
            else if (targets.Count == 0)
            {
                object named = _requested.FirstOrDefault(target => target != null);
                empty = _requested.Count == 0 ? NOTHING_SELECTED :
                    (_requestedWhat ?? (named != null ? PropertyGridTitles.Of(Game, named) : "The selection")) + " has no properties here";
            }
            else
            {
                try
                {
                    rows = SharedRows(targets);
                    if (rows.Count == 0)
                    {
                        empty = targets.Count > 1 ? NOTHING_SHARED : PropertyGridTitles.Of(Game, targets[0]) + " has no properties here";
                    }
                }
                catch (AGSEditorException ex)
                {
                    empty = ex.Message;
                }
            }

            IReadOnlyList<PropertyCategoryViewModel> propertyCategories = Categories(rows.Where(row => !row.InEventsTab), false);
            IReadOnlyList<PropertyCategoryViewModel> eventCategories = Categories(rows.Where(row => row.InEventsTab), true);
            if (sameTargets && empty == null && _emptyText == null && Shape(propertyCategories) == Shape(_propertyCategories) &&
                Shape(eventCategories) == Shape(_eventCategories))
            {
                // The same rows: they take the new values, and the lists stay as the views show them
                List<PropertyRowViewModel> kept = _propertyCategories.Concat(_eventCategories).SelectMany(c => c.Rows).ToList();
                List<PropertyRowViewModel> fresh = propertyCategories.Concat(eventCategories).SelectMany(c => c.Rows).ToList();
                for (int i = 0; i < kept.Count; ++i)
                {
                    kept[i].UpdateFrom(fresh[i]);
                }
                OnPropertyChanged(nameof(DescriptionText));
                return;
            }
            ItemsRebuilding?.Invoke(this, EventArgs.Empty);
            _propertyCategories = propertyCategories;
            _eventCategories = eventCategories;
            foreach (PropertyRowViewModel row in rows.Where(row => _expandedRows.Contains(RowKey(row))))
            {
                row.IsExpanded = true;
            }
            OnPropertyChanged(nameof(PropertyCategories));
            OnPropertyChanged(nameof(EventCategories));
            OnPropertyChanged(nameof(HasEvents));
            EmptyText = empty;
            Fill(PropertyItems, _propertyCategories);
            Fill(EventItems, _eventCategories);
            SelectedRow = oldRow == null ? null :
                Rows.FirstOrDefault(row => row.Name == oldRow.Name && row.InEventsTab == oldRow.InEventsTab && row.Depth == oldRow.Depth);
            // a reload gives a new row of the same name: its description is told again
            OnPropertyChanged(nameof(SelectedItem));
            OnPropertyChanged(nameof(DescriptionTitle));
            OnPropertyChanged(nameof(DescriptionText));
            ItemsRebuilt?.Invoke(this, sameTargets && targets.Count > 0);
        }

        // The categories' names and their rows' shapes, in order
        private static string Shape(IReadOnlyList<PropertyCategoryViewModel> categories)
        {
            return string.Join(";", categories.Select(c => c.Name + ":" + string.Join("|", c.Rows.Select(row => row.Shape))));
        }

        // The rows that every object has, of a property that no object's state hides, from the first object's
        private List<PropertyRowViewModel> SharedRows(List<object> targets)
        {
            List<IReadOnlyList<PropertyDescription>> described = targets.Select(PropertyAccess.Describe).ToList();
            var rows = new List<PropertyRowViewModel>();
            foreach (PropertyDescription first in described[0].Where(d => !d.HiddenNow))
            {
                var same = new List<PropertyDescription> { first };
                foreach (IReadOnlyList<PropertyDescription> other in described.Skip(1))
                {
                    PropertyDescription match = other.FirstOrDefault(d => d.Name == first.Name && d.Kind == first.Kind &&
                        d.TypeName == first.TypeName && d.InEventsTab == first.InEventsTab);
                    if (match == null || match.HiddenNow)
                    {
                        same = null;
                        break;
                    }
                    same.Add(match);
                }
                if (same != null)
                {
                    rows.Add(new PropertyRowViewModel(this, targets, same, 0));
                }
            }
            return rows;
        }

        private IReadOnlyList<PropertyCategoryViewModel> Categories(IEnumerable<PropertyRowViewModel> rows, bool eventsTab)
        {
            return rows.GroupBy(row => row.Category)
                .OrderBy(group => group.Key, StringComparer.InvariantCulture)
                .Select(group => new PropertyCategoryViewModel(this, group.Key, eventsTab, !_collapsed.Contains(CategoryKey(eventsTab, group.Key)),
                    group.OrderBy(row => row.DisplayName, StringComparer.InvariantCulture).ToList()))
                .ToList();
        }

        private static string CategoryKey(bool eventsTab, string name)
        {
            return (eventsTab ? "Events/" : "Properties/") + name;
        }

        private static string RowKey(PropertyRowViewModel row)
        {
            return (row.InEventsTab ? "Events/" : "Properties/") + row.Name;
        }

        private static void Fill(ObservableCollection<object> items, IReadOnlyList<PropertyCategoryViewModel> categories)
        {
            items.Clear();
            foreach (PropertyCategoryViewModel category in categories)
            {
                items.Add(category);
                if (!category.IsExpanded)
                {
                    continue;
                }
                foreach (PropertyRowViewModel row in category.Rows)
                {
                    items.Add(row);
                    if (row.IsExpanded)
                    {
                        foreach (PropertyRowViewModel child in row.Children)
                        {
                            items.Add(child);
                        }
                    }
                }
            }
        }

        internal void CategoryExpansionChanged(PropertyCategoryViewModel category)
        {
            string key = CategoryKey(category.InEventsTab, category.Name);
            if (category.IsExpanded)
            {
                _collapsed.Remove(key);
            }
            else
            {
                _collapsed.Add(key);
            }
            Fill(category.InEventsTab ? EventItems : PropertyItems, category.InEventsTab ? _eventCategories : _propertyCategories);
        }

        internal void RowExpansionChanged(PropertyRowViewModel row)
        {
            if (row.IsExpanded)
            {
                _expandedRows.Add(RowKey(row));
            }
            else
            {
                _expandedRows.Remove(RowKey(row));
            }
            Fill(row.InEventsTab ? EventItems : PropertyItems, row.InEventsTab ? _eventCategories : _propertyCategories);
        }

        internal void RowErrorChanged(PropertyRowViewModel row)
        {
            if (row == _selectedRow)
            {
                OnPropertyChanged(nameof(DescriptionText));
            }
        }
    }
}
