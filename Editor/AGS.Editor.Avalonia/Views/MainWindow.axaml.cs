using System;
using AGS.Editor.Docking;
using AGS.Editor.ViewModels;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Interactivity;

namespace AGS.Editor.Views
{
    public partial class MainWindow : Window
    {
        public MainWindow()
        {
            InitializeComponent();
            AddHandler(KeyDownEvent, MenuKeyDown, RoutingStrategies.Bubble);
            // a script changed on disk is read again when the user comes back to the window
            Activated += (sender, e) => (DataContext as MainWindowViewModel)?.RefreshFromDisk();
        }

        // Ctrl+Z and Ctrl+Y undo and redo the project's commands, but in a text box, whose own undo they are; Ctrl+S
        // saves
        private void MenuKeyDown(object sender, KeyEventArgs e)
        {
            var model = DataContext as MainWindowViewModel;
            // nothing while a build runs (its progress view is up and the content disabled)
            if (e.Handled || model == null || model.IsBuilding || e.KeyModifiers != KeyModifiers.Control)
            {
                return;
            }
            object focused = FocusManager?.GetFocusedElement();
            bool inText = focused is TextBox || focused is AvaloniaEdit.Editing.TextArea;
            StackCommand command = e.Key == Key.S ? model.SaveCommand : inText ? null :
                e.Key == Key.Z ? model.UndoCommand : e.Key == Key.Y ? model.RedoCommand : null;
            if (command != null)
            {
                command.Execute(null);
                e.Handled = true;
            }
        }

        /// <summary>
        /// The project tree's view, with a project.
        /// </summary>
        public ProjectTreeView ProjectTree { get; private set; }

        /// <summary>
        /// The property grid's view, with a project.
        /// </summary>
        public PropertyGridView Properties { get; private set; }

        /// <summary>
        /// The output panel's view, with a project.
        /// </summary>
        public OutputView Output { get; private set; }

        /// <summary>
        /// The docking of the tools and documents, with a project.
        /// </summary>
        public DockBridge Docking { get; private set; }

        // With a project: the project tree, the property grid, the output panel and the document area; the messages
        // go to dialogs over this window unless the model has its own
        protected override void OnDataContextChanged(EventArgs e)
        {
            base.OnDataContextChanged(e);
            var model = DataContext as MainWindowViewModel;
            if (model != null && model.Dialogs == null)
            {
                model.Dialogs = new WindowDialogs(this);
            }
            model?.StartRequested();
            if (model == null || model.Project == null)
            {
                ProjectTree = null;
                Properties = null;
                Output = null;
                Docking = null;
                DockHost.Content = null;
                return;
            }
            ProjectTree = new ProjectTreeView { DataContext = model };
            Properties = new PropertyGridView { DataContext = model.Properties };
            Output = new OutputView { DataContext = model.Output };
            Docking = new DockBridge(model, ProjectTree, Properties, Output, MakeDocumentView);
            DockHost.Content = Docking.Control;
        }

        private void ExitClick(object sender, RoutedEventArgs e)
        {
            Close();
        }

        private static Control MakeDocumentView(DocumentViewModel document)
        {
            if (document is PropertySheetDocumentViewModel sheet)
            {
                return new PropertyGridView { DataContext = sheet.Grid };
            }
            if (document is ScriptDocumentViewModel)
            {
                return new ScriptDocumentView { DataContext = document };
            }
            if (document is ListDocumentViewModel)
            {
                return new ListDocumentView { DataContext = document };
            }
            if (document is DialogDocumentViewModel)
            {
                return new DialogDocumentView { DataContext = document };
            }
            return new RoomDocumentView { DataContext = document };
        }

        // A close with changes not saved asks first (MainWindowViewModel.CanClose): the close waits for the answer
        protected override async void OnClosing(WindowClosingEventArgs e)
        {
            base.OnClosing(e);
            var model = DataContext as MainWindowViewModel;
            if (_closeAnswered || e.Cancel || model == null)
            {
                return;
            }
            System.Threading.Tasks.Task<bool> canClose = model.CanClose();
            if (canClose.IsCompleted)
            {
                // answered at once (nothing unsaved, or a test's dialogs): no second close
                e.Cancel = !canClose.Result;
                return;
            }
            e.Cancel = true;
            if (await canClose)
            {
                _closeAnswered = true;
                Close();
            }
        }

        private bool _closeAnswered;

        // The window's contents own the open project, whose lock goes with the window
        protected override void OnClosed(EventArgs e)
        {
            base.OnClosed(e);
            (DataContext as IDisposable)?.Dispose();
        }
    }
}
