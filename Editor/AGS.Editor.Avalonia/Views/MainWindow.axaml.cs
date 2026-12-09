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
        }

        // Ctrl+Z and Ctrl+Y undo and redo the project's commands, but in a text box, whose own undo they are
        private void MenuKeyDown(object sender, KeyEventArgs e)
        {
            var model = DataContext as MainWindowViewModel;
            if (e.Handled || model == null || e.KeyModifiers != KeyModifiers.Control || FocusManager?.GetFocusedElement() is TextBox)
            {
                return;
            }
            StackCommand command = e.Key == Key.Z ? model.UndoCommand : e.Key == Key.Y ? model.RedoCommand : null;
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
        /// The docking of the tools and documents, with a project.
        /// </summary>
        public DockBridge Docking { get; private set; }

        // With a project: the project tree, the property grid and the document area; the messages go to dialogs
        // over this window unless the model has its own
        protected override void OnDataContextChanged(EventArgs e)
        {
            base.OnDataContextChanged(e);
            var model = DataContext as MainWindowViewModel;
            if (model != null && model.Dialogs == null)
            {
                model.Dialogs = new WindowDialogs(this);
            }
            if (model == null || model.Project == null)
            {
                ProjectTree = null;
                Properties = null;
                Docking = null;
                DockHost.Content = null;
                return;
            }
            ProjectTree = new ProjectTreeView { DataContext = model };
            Properties = new PropertyGridView { DataContext = model.Properties };
            Docking = new DockBridge(model, ProjectTree, Properties, MakeDocumentView);
            DockHost.Content = Docking.Control;
        }

        private void ExitClick(object sender, RoutedEventArgs e)
        {
            Close();
        }

        private static Control MakeDocumentView(DocumentViewModel document)
        {
            return new RoomDocumentView { DataContext = document };
        }

        // The window's contents own the open project, whose lock goes with the window
        protected override void OnClosed(EventArgs e)
        {
            base.OnClosed(e);
            (DataContext as IDisposable)?.Dispose();
        }
    }
}
