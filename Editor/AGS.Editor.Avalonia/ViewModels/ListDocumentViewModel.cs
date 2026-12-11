using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Threading.Tasks;
using AGS.Types;

namespace AGS.Editor.ViewModels
{
    /// <summary>
    /// A row of a list document: the element and its columns' values as text.
    /// </summary>
    public sealed class ListRowViewModel
    {
        public ListRowViewModel(object item, IReadOnlyList<string> cells)
        {
            Item = item;
            Cells = cells;
        }

        public object Item { get; }

        public IReadOnlyList<string> Cells { get; }
    }

    /// <summary>
    /// One list of EntityPaths shown as a document, as the WinForms editor's panes of the global variables, the text
    /// parser and the custom property schema list them: a row of each element (EntityPaths.Children), with columns of
    /// its properties' values as text (PropertyAccess.Get), read-only here. The selected rows are the property grid's
    /// objects (the window's model shows them), so a value is edited there, an undo step each. New makes an element
    /// (ListChangeCommand.Create) and selects it; Delete takes the selected rows out, one command, without a question;
    /// the text parser's list adds a synonym of the selected word (EntityPaths.NewSynonym, ListChangeCommand.Insert)
    /// and finds a word. After every command the rows are read again (Refresh) and the selection stays by object.
    /// What differs between the lists is a row of Kinds.
    /// </summary>
    public sealed class ListDocumentViewModel : DocumentViewModel
    {
        public const string FIND_WORD = "Find word:";

        // What is particular to a list: the object of its tree node, its path, its columns, whether its rows go by
        // word group, whether it has the text parser's commands
        private sealed class ListKind
        {
            public Func<Game, object> NodeItem;
            public string ListPath;
            public string[] Columns;
            public bool ByWordGroup;
            public bool ParserCommands;
        }

        private static readonly ListKind[] Kinds =
        {
            new ListKind
            {
                NodeItem = game => game.GlobalVariables, ListPath = "GlobalVariables",
                Columns = new[] { nameof(GlobalVariable.Name), nameof(GlobalVariable.Type), nameof(GlobalVariable.DefaultValue) },
            },
            new ListKind
            {
                NodeItem = game => game.TextParser, ListPath = "TextParser",
                Columns = new[] { nameof(TextParserWord.WordGroup), nameof(TextParserWord.Word), nameof(TextParserWord.Type) },
                ByWordGroup = true, ParserCommands = true,
            },
            new ListKind
            {
                NodeItem = game => game.PropertySchema, ListPath = "PropertySchema",
                Columns = new[]
                {
                    nameof(CustomPropertySchemaItem.Name), nameof(CustomPropertySchemaItem.Type), nameof(CustomPropertySchemaItem.Description),
                    nameof(CustomPropertySchemaItem.DefaultValue),
                },
            },
        };

        private readonly Game _game;
        private readonly ListKind _kind;
        private readonly Func<Func<IProjectCommand>, IProjectCommand> _run;
        private readonly Func<IUserDialogs> _dialogs;
        private IReadOnlyList<ListRowViewModel> _rows = Array.Empty<ListRowViewModel>();
        private IReadOnlyList<object> _selected = Array.Empty<object>();

        /// <summary>
        /// run: runs a command made by its argument on the stack, a refusal told (MainWindowViewModel's); dialogs: where
        /// a question goes.
        /// </summary>
        public ListDocumentViewModel(Game game, ProjectTreeNode node, Func<Func<IProjectCommand>, IProjectCommand> run,
            Func<IUserDialogs> dialogs)
        {
            _game = game;
            _kind = KindOf(game, node.Item);
            _run = run;
            _dialogs = dialogs;
            Id = node.ID;
            Title = node.Label;
            NewCommand = new StackCommand(() => New(), () => true);
            DeleteCommand = new StackCommand(() => Delete(), () => _selected.Count > 0);
            AddSynonymCommand = new StackCommand(() => AddSynonym(), () => HasParserCommands && _selected.Count == 1);
            FindWordCommand = new StackCommand(() => _ = FindWord(), () => HasParserCommands);
            Refresh();
        }

        private static ListKind KindOf(Game game, object item)
        {
            return item == null ? null : Kinds.FirstOrDefault(kind => kind.NodeItem(game) == item);
        }

        /// <summary>
        /// Whether the object of a tree node opens as a list document.
        /// </summary>
        public static bool IsList(Game game, object item)
        {
            return KindOf(game, item) != null;
        }

        public override string Id { get; }

        public override string Title { get; }

        /// <summary>
        /// The list's path (EntityPaths).
        /// </summary>
        public string ListPath
        {
            get { return _kind.ListPath; }
        }

        /// <summary>
        /// The columns' headers: the properties they show.
        /// </summary>
        public IReadOnlyList<string> Columns
        {
            get { return _kind.Columns; }
        }

        public IReadOnlyList<ListRowViewModel> Rows
        {
            get { return _rows; }
            private set { SetField(ref _rows, value); }
        }

        /// <summary>
        /// The text parser's Add synonym and Find word.
        /// </summary>
        public bool HasParserCommands
        {
            get { return _kind.ParserCommands; }
        }

        public StackCommand NewCommand { get; }

        public StackCommand DeleteCommand { get; }

        public StackCommand AddSynonymCommand { get; }

        public StackCommand FindWordCommand { get; }

        /// <summary>
        /// The elements of the selected rows, in the rows' order.
        /// </summary>
        public IReadOnlyList<object> SelectedItems
        {
            get { return _selected; }
        }

        /// <summary>
        /// The selection changed: the window's model shows it in the grid, the view selects its rows.
        /// </summary>
        public event EventHandler SelectionChanged;

        /// <summary>
        /// Selects the rows of the elements (those of the list; the others are left out).
        /// </summary>
        public void Select(IEnumerable<object> items)
        {
            var wanted = new HashSet<object>(items ?? Enumerable.Empty<object>());
            IReadOnlyList<object> selected = _rows.Select(row => row.Item).Where(wanted.Contains).ToList();
            if (selected.SequenceEqual(_selected))
            {
                return;
            }
            _selected = selected;
            DeleteCommand.Refresh();
            AddSynonymCommand.Refresh();
            SelectionChanged?.Invoke(this, EventArgs.Empty);
        }

        /// <summary>
        /// Reads the rows again (after a command); the selection keeps the elements still there.
        /// </summary>
        public void Refresh()
        {
            var items = new List<object>();
            for (int offset = 0; ; )
            {
                EntityChildren children = EntityPaths.Children(_game, _kind.ListPath, offset, int.MaxValue);
                // these lists have no folders: each entry is an element
                items.AddRange(children.Entries.Select(entry => EntityPaths.Resolve(_game, entry.Path)));
                offset += children.Entries.Count;
                if (children.Entries.Count == 0 || offset >= children.Total)
                {
                    break;
                }
            }
            if (_kind.ByWordGroup)
            {
                // OrderBy is stable: the words of a group keep the list's order
                items = items.OrderBy(item => ((TextParserWord)item).WordGroup).ToList();
            }
            Rows = items.Select(item => new ListRowViewModel(item, _kind.Columns.Select(column => Text(PropertyAccess.Get(item, column))).ToList()))
                .ToList();
            IReadOnlyList<object> before = _selected;
            var present = new HashSet<object>(items);
            _selected = before.Where(present.Contains).ToList();
            if (_selected.Count != before.Count)
            {
                DeleteCommand.Refresh();
                AddSynonymCommand.Refresh();
                SelectionChanged?.Invoke(this, EventArgs.Empty);
            }
        }

        private static string Text(object value)
        {
            return value == null ? string.Empty : Convert.ToString(value, CultureInfo.InvariantCulture);
        }

        // The command made by make, run; the elements it put in selected
        private bool RunAndSelect(Func<IProjectCommand> make)
        {
            var command = _run(make) as ListChangeCommand;
            if (command == null)
            {
                return false;
            }
            Select(command.Items);
            return true;
        }

        /// <summary>
        /// A new element of the list with its defaults (New, Insert), selected. Returns whether it was made.
        /// </summary>
        public bool New()
        {
            return RunAndSelect(() => ListChangeCommand.Create(_game, _kind.ListPath, null, null,
                new List<IList<KeyValuePair<string, object>>> { new List<KeyValuePair<string, object>>() }));
        }

        /// <summary>
        /// Deletes the selected elements (Delete, Del): one command, no question; a refusal is a message and nothing is
        /// deleted. Returns whether they were.
        /// </summary>
        public bool Delete()
        {
            IReadOnlyList<object> selected = _selected;
            if (selected.Count == 0)
            {
                return false;
            }
            return _run(() =>
            {
                List<IProjectCommand> deletes = selected.Select(item => (IProjectCommand)ListChangeCommand.Delete(_game,
                    EntityPaths.PathOf(_game, item))).ToList();
                return deletes.Count == 1 ? deletes[0] : new CommandGroup("Delete " + deletes.Count + " elements of " + _kind.ListPath, deletes);
            }) != null;
        }

        /// <summary>
        /// The text parser's Add synonym: a word of the selected word's group and type, with no text, selected.
        /// </summary>
        public bool AddSynonym()
        {
            if (!HasParserCommands || _selected.Count != 1)
            {
                return false;
            }
            var word = (TextParserWord)_selected[0];
            return RunAndSelect(() => ListChangeCommand.Insert(_game, _kind.ListPath, new object[] { EntityPaths.NewSynonym(word) }, null));
        }

        /// <summary>
        /// The text parser's Find word: asks for a word and selects the first row of that word (its case ignored), or
        /// says that there is none. Returns the word found, or null.
        /// </summary>
        public async Task<TextParserWord> FindWord()
        {
            IUserDialogs dialogs = _dialogs();
            if (!HasParserCommands || dialogs == null)
            {
                return null;
            }
            string text = await dialogs.Prompt(FIND_WORD, string.Empty);
            if (string.IsNullOrEmpty(text))
            {
                return null;
            }
            TextParserWord found = _rows.Select(row => (TextParserWord)row.Item)
                .FirstOrDefault(word => string.Equals(word.Word, text, StringComparison.OrdinalIgnoreCase));
            if (found == null)
            {
                await dialogs.ShowMessage("The word '" + text + "' is not in the list.");
                return null;
            }
            Select(new[] { found });
            return found;
        }
    }
}
