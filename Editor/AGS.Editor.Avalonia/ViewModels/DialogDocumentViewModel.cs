using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Linq;
using AGS.Types;

namespace AGS.Editor.ViewModels
{
    /// <summary>
    /// An option of a dialog document: its number, and its text, Show and Say edited in place through the rows that the
    /// property grid has (PropertyRowViewModel: a commit is a command, a refusal the row's Error).
    /// </summary>
    public sealed class DialogOptionRowViewModel
    {
        internal DialogOptionRowViewModel(PropertyGridViewModel host, DialogOption option)
        {
            Option = option;
            var targets = new object[] { option };
            IReadOnlyList<PropertyDescription> descriptions = PropertyAccess.Describe(option);
            PropertyRowViewModel Row(string name)
            {
                return new PropertyRowViewModel(host, targets, new[] { descriptions.First(d => d.Name == name) }, 0);
            }
            Text = Row(nameof(DialogOption.Text));
            Show = Row(nameof(DialogOption.Show));
            Say = Row(nameof(DialogOption.Say));
        }

        public DialogOption Option { get; }

        public int Number
        {
            get { return Option.ID; }
        }

        public PropertyRowViewModel Text { get; }

        public PropertyRowViewModel Show { get; }

        public PropertyRowViewModel Say { get; }

        // The values after a command, the text being typed given up
        internal void UpdateFrom(DialogOptionRowViewModel fresh)
        {
            Text.UpdateFrom(fresh.Text);
            Show.UpdateFrom(fresh.Show);
            Say.UpdateFrom(fresh.Say);
        }
    }

    /// <summary>
    /// A dialog open as a document, in the two parts of the WinForms dialog pane (DialogEditor): its options, each with
    /// its number and, edited in place, its text, Show and Say; and its script in the script pane's editor (the script
    /// part, a ScriptDocumentViewModel over the dialog's script, with the document's own undo). New option makes an
    /// option (ListChangeCommand.Create), then puts its entry point (@N, return) at the end of the script part's text
    /// when the text has none, an edit of the script part's own history: the undo of the option leaves the text, as the
    /// WinForms pane's delete leaves it. Delete last option takes the last out (ListChangeCommand.Delete; the dialog's
    /// row refuses another). The script part's text goes into the dialog's script where a script document's goes into
    /// its script (the window's model: a save, a build, a refresh, a close).
    /// </summary>
    public sealed class DialogDocumentViewModel : DocumentViewModel, IDisposable
    {
        public const string ID_PREFIX = "Dialog:";

        private readonly Func<Func<IProjectCommand>, IProjectCommand> _run;
        private readonly PropertyGridViewModel _host;
        private IReadOnlyList<DialogOptionRowViewModel> _options = Array.Empty<DialogOptionRowViewModel>();
        private bool _scriptFocused;

        /// <summary>
        /// run: runs a command made by its argument on the stack, a refusal told (MainWindowViewModel's).
        /// </summary>
        public DialogDocumentViewModel(Game game, CommandStack changes, ScriptHeaders headers, Dialog dialog,
            Func<Func<IProjectCommand>, IProjectCommand> run)
        {
            Game = game;
            Dialog = dialog;
            _run = run;
            Id = ID_PREFIX + dialog.ID;
            _host = new PropertyGridViewModel(game, changes);
            ScriptPart = new ScriptDocumentViewModel(game, headers, dialog.Script, null);
            ScriptPart.PropertyChanged += (sender, e) =>
            {
                if (e.PropertyName == nameof(ScriptDocumentViewModel.Title))
                {
                    OnPropertyChanged(nameof(Title));
                }
            };
            NewOptionCommand = new StackCommand(() => NewOption(), () => true);
            DeleteLastOptionCommand = new StackCommand(() => DeleteLastOption(), () => Dialog.Options.Count > 0);
            Refresh();
        }

        public Game Game { get; }

        public Dialog Dialog { get; }

        public override string Id { get; }

        /// <summary>
        /// The dialog's name as the WinForms pane's tab has it, marked while its script is not saved.
        /// </summary>
        public override string Title
        {
            get { return Dialog.WindowTitle + (ScriptPart.IsUnsaved ? " *" : string.Empty); }
        }

        public override bool IsHeldBy(Game game)
        {
            return game.Dialogs.Contains(Dialog);
        }

        /// <summary>
        /// The dialog's script in the script pane's editor.
        /// </summary>
        public ScriptDocumentViewModel ScriptPart { get; }

        /// <summary>
        /// The script part has the focus (the view tells): the Edit menu's Undo and the Script menu act on it, else on the
        /// project's commands.
        /// </summary>
        public bool ScriptFocused
        {
            get { return _scriptFocused; }
            set { SetField(ref _scriptFocused, value); }
        }

        public IReadOnlyList<DialogOptionRowViewModel> Options
        {
            get { return _options; }
            private set { SetField(ref _options, value); }
        }

        public StackCommand NewOptionCommand { get; }

        public StackCommand DeleteLastOptionCommand { get; }

        private string OptionsPath
        {
            get { return EntityPaths.PathOf(Game, Dialog) + "/Options"; }
        }

        /// <summary>
        /// Reads the options again (after a command): the rows of the same options take their values, others are made.
        /// </summary>
        public void Refresh()
        {
            List<DialogOptionRowViewModel> fresh = Dialog.Options.Select(option => new DialogOptionRowViewModel(_host, option)).ToList();
            if (fresh.Select(row => row.Option).SequenceEqual(_options.Select(row => row.Option)))
            {
                for (int i = 0; i < fresh.Count; ++i)
                {
                    _options[i].UpdateFrom(fresh[i]);
                }
            }
            else
            {
                Options = fresh;
            }
            DeleteLastOptionCommand.Refresh();
            OnPropertyChanged(nameof(Title));
        }

        /// <summary>
        /// New option: an option numbered after the last (ListChangeCommand.Create), then its entry point at the end of
        /// the script part's text when the text has none (DialogEditor.btnNewOption_Click). Returns the option, or null.
        /// </summary>
        public DialogOption NewOption()
        {
            var command = _run(() => ListChangeCommand.Create(Game, OptionsPath, null, null,
                new List<IList<KeyValuePair<string, object>>> { new List<KeyValuePair<string, object>>() })) as ListChangeCommand;
            var option = command?.Items.FirstOrDefault() as DialogOption;
            if (option == null)
            {
                return null;
            }
            string text = ScriptPart.Document.Text;
            if (!text.Contains(Environment.NewLine + "@" + option.ID))
            {
                string entry = (text.EndsWith(Environment.NewLine, StringComparison.Ordinal) ? string.Empty : Environment.NewLine) +
                    "@" + option.ID + Environment.NewLine + "return" + Environment.NewLine;
                ScriptPart.Document.Insert(text.Length, entry);
            }
            return option;
        }

        /// <summary>
        /// Delete last option (ListChangeCommand.Delete), without a question; its entry point stays in the script.
        /// </summary>
        public bool DeleteLastOption()
        {
            DialogOption last = Dialog.Options.LastOrDefault();
            if (last == null)
            {
                return false;
            }
            return _run(() => ListChangeCommand.Delete(Game, EntityPaths.PathOf(Game, last))) != null;
        }

        public void Dispose()
        {
            ScriptPart.Dispose();
        }
    }
}
