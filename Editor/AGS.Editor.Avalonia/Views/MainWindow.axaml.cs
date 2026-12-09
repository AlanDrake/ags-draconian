using System;
using AGS.Editor.Docking;
using AGS.Editor.ViewModels;
using Avalonia.Controls;

namespace AGS.Editor.Views
{
    public partial class MainWindow : Window
    {
        public MainWindow()
        {
            InitializeComponent();
        }

        /// <summary>
        /// The project tree's view, with a project.
        /// </summary>
        public ProjectTreeView ProjectTree { get; private set; }

        /// <summary>
        /// The docking of the tools and documents, with a project.
        /// </summary>
        public DockBridge Docking { get; private set; }

        // With a project: the project tree and the document area
        protected override void OnDataContextChanged(EventArgs e)
        {
            base.OnDataContextChanged(e);
            var model = DataContext as MainWindowViewModel;
            if (model == null || model.Project == null)
            {
                ProjectTree = null;
                Docking = null;
                DockHost.Content = null;
                return;
            }
            ProjectTree = new ProjectTreeView { DataContext = model };
            Docking = new DockBridge(model, ProjectTree, MakeDocumentView);
            DockHost.Content = Docking.Control;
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
