using System;
using System.Collections.Generic;
using System.Collections.Specialized;
using System.ComponentModel;
using System.Linq;
using AGS.Editor.ViewModels;
using Avalonia.Controls;
using Avalonia.Controls.Templates;
using Dock.Avalonia.Controls;
using Dock.Avalonia.Themes.Fluent;
using Dock.Model.Controls;
using Dock.Model.Core;
using Dock.Model.Core.Events;
using Dock.Model.Mvvm.Controls;

namespace AGS.Editor.Docking
{
    /// <summary>
    /// The one class of the program that names the docking package's types (decision 12): it lays the main
    /// window's tools (the project tree with the property grid below it, at the right as in the WinForms editor, and
    /// the output panel below the documents) around one document area, and
    /// mirrors MainWindowViewModel.Documents and ActiveDocument into that area's tabs, and the active tab and a
    /// closed tab back into them. The list is the truth: should the package fail the program, a fixed layout of
    /// splitters and a tab control can take this class's place.
    /// </summary>
    public sealed class DockBridge
    {
        private const double TOOLS_PROPORTION = 0.25;
        private const double OUTPUT_PROPORTION = 0.25;

        private sealed class ViewTool : Tool
        {
            public Control View;
        }

        private sealed class ViewDocument : Document
        {
            public DocumentViewModel Model;
            public Control View;
        }

        private sealed class LayoutFactory : Dock.Model.Mvvm.Factory
        {
        }

        private readonly MainWindowViewModel _model;
        private readonly Func<DocumentViewModel, Control> _makeView;
        private readonly LayoutFactory _factory = new LayoutFactory();
        private readonly DocumentDock _documents;
        private readonly ToolDock _outputDock;
        private readonly ViewTool _output;
        private readonly Dictionary<DocumentViewModel, ViewDocument> _tabs = new Dictionary<DocumentViewModel, ViewDocument>();
        private bool _mirroring;

        /// <summary>
        /// projectTree: the project tree's view; properties: the property grid's view; output: the output panel's view;
        /// makeView: the view of a document.
        /// </summary>
        public DockBridge(MainWindowViewModel model, Control projectTree, Control properties, Control output,
            Func<DocumentViewModel, Control> makeView)
        {
            _model = model;
            _makeView = makeView;

            var project = new ViewTool { Id = "Project", Title = "Project", View = projectTree, CanClose = false };
            var projectDock = new ToolDock
            {
                Id = "ProjectTools", Proportion = 0.5, Alignment = Alignment.Right,
                VisibleDockables = _factory.CreateList<IDockable>(project), ActiveDockable = project,
            };
            var grid = new ViewTool { Id = "Properties", Title = "Properties", View = properties, CanClose = false };
            var gridDock = new ToolDock
            {
                Id = "PropertyTools", Proportion = 0.5, Alignment = Alignment.Right,
                VisibleDockables = _factory.CreateList<IDockable>(grid), ActiveDockable = grid,
            };
            var tools = new ProportionalDock
            {
                Id = "Tools", Proportion = TOOLS_PROPORTION, Orientation = Orientation.Vertical,
                VisibleDockables = _factory.CreateList<IDockable>(projectDock, new ProportionalDockSplitter(), gridDock),
            };
            // the document area stays when it holds no document (an empty dock would be collapsed out of the layout)
            _documents = new DocumentDock
            {
                Id = "Documents", CanCreateDocument = false, IsCollapsable = false, Proportion = 1 - OUTPUT_PROPORTION,
                VisibleDockables = _factory.CreateList<IDockable>(),
            };
            _output = new ViewTool { Id = "Output", Title = "Output", View = output, CanClose = false };
            _outputDock = new ToolDock
            {
                Id = "OutputTools", Proportion = OUTPUT_PROPORTION, Alignment = Alignment.Bottom,
                VisibleDockables = _factory.CreateList<IDockable>(_output), ActiveDockable = _output,
            };
            var documentsColumn = new ProportionalDock
            {
                Id = "DocumentsColumn", Proportion = 1 - TOOLS_PROPORTION, Orientation = Orientation.Vertical,
                VisibleDockables = _factory.CreateList<IDockable>(_documents, new ProportionalDockSplitter(), _outputDock),
            };
            var main = new ProportionalDock
            {
                Orientation = Orientation.Horizontal,
                VisibleDockables = _factory.CreateList<IDockable>(documentsColumn, new ProportionalDockSplitter(), tools),
            };
            IRootDock root = _factory.CreateRootDock();
            root.VisibleDockables = _factory.CreateList<IDockable>(main);
            root.DefaultDockable = main;
            root.ActiveDockable = main;
            _factory.InitLayout(root);

            Control = new DockControl { Layout = root };
            Control.Styles.Add(new DockFluentTheme());
            Control.DataTemplates.Add(new FuncDataTemplate<ViewTool>((tool, scope) => tool?.View));
            Control.DataTemplates.Add(new FuncDataTemplate<ViewDocument>((document, scope) => document?.View));

            _factory.ActiveDockableChanged += FactoryActiveDockableChanged;
            _factory.DockableClosed += FactoryDockableClosed;
            _model.Documents.CollectionChanged += DocumentsChanged;
            _model.PropertyChanged += ModelPropertyChanged;
            if (_model.Output != null)
            {
                _model.Output.ShowRequested += (sender, e) => ShowOutput();
            }
            foreach (DocumentViewModel document in _model.Documents)
            {
                AddTab(document);
            }
            ShowActive();
        }

        /// <summary>
        /// The control that shows the layout.
        /// </summary>
        public Control Control { get; }

        /// <summary>
        /// The titles of the document area's tabs, in their order.
        /// </summary>
        public IReadOnlyList<string> TabTitles
        {
            get { return (_documents.VisibleDockables ?? new List<IDockable>()).Select(tab => tab.Title).ToList(); }
        }

        /// <summary>
        /// The title of the document area's active tab, or null.
        /// </summary>
        public string ActiveTabTitle
        {
            get { return _documents.ActiveDockable?.Title; }
        }

        /// <summary>
        /// The output panel's tool is in the layout and the active one of its dock.
        /// </summary>
        public bool OutputShown
        {
            get
            {
                return _outputDock.VisibleDockables != null && _outputDock.VisibleDockables.Contains(_output) &&
                    _outputDock.ActiveDockable == _output;
            }
        }

        // A build ended with messages: the output panel comes to the front of its dock
        private void ShowOutput()
        {
            if (_output.Owner is IDock)
            {
                _factory.SetActiveDockable(_output);
            }
        }

        /// <summary>
        /// Closes the document's tab, as its close button does.
        /// </summary>
        public void CloseTab(DocumentViewModel document)
        {
            ViewDocument tab;
            if (_tabs.TryGetValue(document, out tab))
            {
                _factory.CloseDockable(tab);
            }
        }

        private void AddTab(DocumentViewModel document)
        {
            var tab = new ViewDocument { Id = document.Id, Title = document.Title, Model = document, View = _makeView(document), CanClose = true };
            _tabs.Add(document, tab);
            _factory.AddDockable(_documents, tab);
            // the tab's title follows the document's (a room's description changed by a command)
            document.PropertyChanged += (sender, e) =>
            {
                if (e.PropertyName == nameof(DocumentViewModel.Title))
                {
                    tab.Title = document.Title;
                }
            };
        }

        private void DocumentsChanged(object sender, NotifyCollectionChangedEventArgs e)
        {
            if (_mirroring)
            {
                return;
            }
            _mirroring = true;
            try
            {
                foreach (DocumentViewModel gone in _tabs.Keys.Where(document => !_model.Documents.Contains(document)).ToList())
                {
                    ViewDocument tab = _tabs[gone];
                    _tabs.Remove(gone);
                    if (tab.Owner is IDock owner && owner.VisibleDockables != null && owner.VisibleDockables.Contains(tab))
                    {
                        _factory.RemoveDockable(tab, true);
                    }
                }
                foreach (DocumentViewModel added in _model.Documents.Where(document => !_tabs.ContainsKey(document)).ToList())
                {
                    AddTab(added);
                }
            }
            finally
            {
                _mirroring = false;
            }
        }

        private void ModelPropertyChanged(object sender, PropertyChangedEventArgs e)
        {
            if (e.PropertyName == nameof(MainWindowViewModel.ActiveDocument) && !_mirroring)
            {
                ShowActive();
            }
        }

        private void ShowActive()
        {
            ViewDocument tab;
            if (_model.ActiveDocument == null || !_tabs.TryGetValue(_model.ActiveDocument, out tab))
            {
                return;
            }
            _mirroring = true;
            try
            {
                _factory.SetActiveDockable(tab);
                if (tab.Owner is IDock owner)
                {
                    _factory.SetFocusedDockable(owner, tab);
                }
            }
            finally
            {
                _mirroring = false;
            }
        }

        private void FactoryActiveDockableChanged(object sender, ActiveDockableChangedEventArgs e)
        {
            if (!_mirroring && e.Dockable is ViewDocument tab && _model.Documents.Contains(tab.Model))
            {
                _mirroring = true;
                try
                {
                    _model.ActiveDocument = tab.Model;
                }
                finally
                {
                    _mirroring = false;
                }
            }
        }

        private void FactoryDockableClosed(object sender, DockableClosedEventArgs e)
        {
            if (e.Dockable is ViewDocument tab && _tabs.Remove(tab.Model))
            {
                _model.CloseDocument(tab.Model);
            }
        }
    }
}
