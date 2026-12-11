using System.Collections.Generic;
using System.ComponentModel;
using System.Linq;
using AGS.Editor.ViewModels;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Data.Converters;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.Threading;
using Avalonia.VisualTree;

namespace AGS.Editor.Views
{
    /// <summary>
    /// Whether a node's label is in rename: its ID is the window model's RenamingNodeID.
    /// </summary>
    public static class TreeRename
    {
        public static readonly IMultiValueConverter IsRenaming =
            new FuncMultiValueConverter<object, bool>(values => Renaming(values.ToList()));

        public static readonly IMultiValueConverter IsNotRenaming =
            new FuncMultiValueConverter<object, bool>(values => !Renaming(values.ToList()));

        private static bool Renaming(IReadOnlyList<object> values)
        {
            return values.Count == 2 && values[0] is string id && values[1] is string renaming && id == renaming;
        }
    }

    /// <summary>
    /// The project tree (ProjectTreeView.axaml) over the main window's TreeRoots. What a binding cannot say is
    /// here: the selected nodes go to the model (MainWindowViewModel.SelectTreeNodes); a double click or Enter opens
    /// the focused node's document (MainWindowViewModel.OpenNode); and when the tree is made again the nodes that
    /// were expanded and those selected stay so, by their IDs, without a new selection for the model. A node's context
    /// menu (right click, the menu key, Shift+F10) holds the model's entries (TreeMenu); F2 and Del run Rename and
    /// Delete while the tree, not a text box, has the focus; the rename's text box takes Enter and Escape; a node that
    /// the model asks for (TreeSelectionRequest) is shown and selected. A drag of the selected nodes drops before a row
    /// (its upper quarter), after it (its lower quarter) or into it (between, a folder or a list's node), as the model
    /// takes it (TreeDropRefusal, DropTreeNodes).
    /// </summary>
    public partial class ProjectTreeView : UserControl
    {
        // The pointer moves this far, pressed on a node, before a drag starts
        private const double DRAG_DISTANCE = 4;

        private readonly HashSet<string> _expanded = new HashSet<string>();
        private readonly HashSet<string> _selectedIDs = new HashSet<string>();
        private bool _restoring;
        private MainWindowViewModel _model;
        private PointerPressedEventArgs _pressed;
        private Point _pressedAt;
        private IReadOnlyList<ProjectTreeNode> _dragged;
        private Border _dropRow;

        public ProjectTreeView()
        {
            InitializeComponent();
            Tree.ContainerPrepared += ContainerPrepared;
            Tree.AddHandler(TreeViewItem.ExpandedEvent, (sender, e) => Remember(e, true));
            Tree.AddHandler(TreeViewItem.CollapsedEvent, (sender, e) => Remember(e, false));
            Tree.SelectionChanged += SelectionChanged;
            Tree.DoubleTapped += (sender, e) => OpenSelected();
            Tree.AddHandler(KeyDownEvent, TreeKeyDown, RoutingStrategies.Tunnel);
            Tree.AddHandler(KeyUpEvent, TreeKeyUp, RoutingStrategies.Tunnel);
            Tree.ContextRequested += TreeContextRequested;
            Tree.AddHandler(PointerPressedEvent, TreePointerPressed, RoutingStrategies.Tunnel);
            Tree.AddHandler(PointerMovedEvent, TreePointerMoved, RoutingStrategies.Tunnel);
            Tree.AddHandler(PointerReleasedEvent, (sender, e) => _pressed = null, RoutingStrategies.Tunnel);
            DragDrop.SetAllowDrop(Tree, true);
            Tree.AddHandler(DragDrop.DragOverEvent, TreeDragOver);
            Tree.AddHandler(DragDrop.DragLeaveEvent, (sender, e) => ShowDrop(null, TreeDropSide.Into));
            Tree.AddHandler(DragDrop.DropEvent, TreeDrop);
            DataContextChanged += (sender, e) => WatchModel();
        }

        private MainWindowViewModel Model
        {
            get { return DataContext as MainWindowViewModel; }
        }

        /// <summary>
        /// The node's context menu shown last, or null.
        /// </summary>
        public ContextMenu Menu { get; private set; }

        private void WatchModel()
        {
            if (_model != null)
            {
                _model.PropertyChanged -= ModelPropertyChanged;
            }
            _model = Model;
            if (_model != null)
            {
                _model.PropertyChanged += ModelPropertyChanged;
            }
        }

        // A node to show and select, a rename to begin: once the tree made again has its containers
        private void ModelPropertyChanged(object sender, PropertyChangedEventArgs e)
        {
            if (e.PropertyName == nameof(MainWindowViewModel.TreeSelectionRequest) && _model.TreeSelectionRequest != null)
            {
                string id = _model.TreeSelectionRequest;
                Dispatcher.UIThread.Post(() => ShowAndSelect(id));
            }
            else if (e.PropertyName == nameof(MainWindowViewModel.RenamingNodeID) && _model.RenamingNodeID != null)
            {
                string id = _model.RenamingNodeID;
                Dispatcher.UIThread.Post(() => FocusRenameBox(id));
            }
        }

        // The node's container, its folders expanded on the way; null when the tree has no such node
        private TreeViewItem ContainerOf(string id)
        {
            List<ProjectTreeNode> chain = Chain(_model.TreeRoots, id);
            if (chain == null)
            {
                return null;
            }
            ItemsControl parent = Tree;
            TreeViewItem item = null;
            foreach (ProjectTreeNode node in chain)
            {
                parent.UpdateLayout();
                item = parent.ContainerFromItem(node) as TreeViewItem;
                if (item == null)
                {
                    return null;
                }
                if (node != chain[chain.Count - 1])
                {
                    item.IsExpanded = true;
                    _expanded.Add(node.ID);
                }
                parent = item;
            }
            return item;
        }

        // The nodes from a root down to the node of the ID, or null
        private static List<ProjectTreeNode> Chain(IEnumerable<ProjectTreeNode> nodes, string id)
        {
            foreach (ProjectTreeNode node in nodes)
            {
                if (node.ID == id)
                {
                    return new List<ProjectTreeNode> { node };
                }
                List<ProjectTreeNode> below = Chain(node.Children, id);
                if (below != null)
                {
                    below.Insert(0, node);
                    return below;
                }
            }
            return null;
        }

        private void ShowAndSelect(string id)
        {
            TreeViewItem item = ContainerOf(id);
            if (item?.DataContext is ProjectTreeNode node)
            {
                Tree.SelectedItems.Clear();
                Tree.SelectedItems.Add(node);
                item.BringIntoView();
            }
        }

        private void FocusRenameBox(string id)
        {
            TreeViewItem item = ContainerOf(id);
            TextBox box = item?.GetVisualDescendants().OfType<TextBox>().FirstOrDefault(b => b.Name == "RenameBox");
            if (box != null)
            {
                box.Focus();
                box.SelectAll();
            }
        }

        /// <summary>
        /// Opens the focused node's document (the selected one where none has the focus), as a double click or Enter
        /// does; returns it, or null.
        /// </summary>
        public DocumentViewModel OpenSelected()
        {
            ProjectTreeNode node = FocusedNode();
            return Model?.OpenNode(node);
        }

        // The focused node where it is selected, else the selected one
        private ProjectTreeNode FocusedNode()
        {
            var focused = TopLevel.GetTopLevel(this)?.FocusManager?.GetFocusedElement() as TreeViewItem;
            var node = focused?.DataContext as ProjectTreeNode;
            if (node == null || !Tree.SelectedItems.Contains(node))
            {
                node = Tree.SelectedItem as ProjectTreeNode;
            }
            return node;
        }

        private List<ProjectTreeNode> SelectedNodes()
        {
            return Tree.SelectedItems.OfType<ProjectTreeNode>().Where(IsCurrent).ToList();
        }

        private void SelectionChanged(object sender, SelectionChangedEventArgs e)
        {
            if (_restoring)
            {
                return;
            }
            // The tree made again keeps the old nodes selected, or lets them go: the selection comes back by ID as the
            // new nodes are shown (ContainerPrepared), and the model keeps what it shows
            List<ProjectTreeNode> selected = SelectedNodes();
            if (selected.Count == 0 && e.RemovedItems.OfType<ProjectTreeNode>().Any(node => !IsCurrent(node)))
            {
                return;
            }
            _selectedIDs.Clear();
            _selectedIDs.UnionWith(selected.Select(node => node.ID));
            Model?.SelectTreeNodes(selected);
        }

        // The node is one of the tree's present nodes, not of a tree made before
        private bool IsCurrent(ProjectTreeNode node)
        {
            var model = Model;
            return model != null && Find(model.TreeRoots, node.ID) == node;
        }

        private static ProjectTreeNode Find(IEnumerable<ProjectTreeNode> nodes, string id)
        {
            foreach (ProjectTreeNode node in nodes)
            {
                ProjectTreeNode found = node.ID == id ? node : Find(node.Children, id);
                if (found != null)
                {
                    return found;
                }
            }
            return null;
        }

        private void TreeKeyDown(object sender, KeyEventArgs e)
        {
            MainWindowViewModel model = Model;
            if (model == null)
            {
                return;
            }
            // The rename's text box: Enter runs it, Escape leaves it; the other keys are the box's
            if (e.Source is TextBox)
            {
                if (e.Key == Key.Enter && model.RenamingNodeID != null)
                {
                    model.CommitRename();
                    e.Handled = true;
                }
                else if (e.Key == Key.Escape && model.RenamingNodeID != null)
                {
                    model.CancelRename();
                    Tree.Focus();
                    e.Handled = true;
                }
                return;
            }
            if (e.Key == Key.Enter && OpenSelected() != null)
            {
                e.Handled = true;
            }
            else if (e.Key == Key.F2 && model.BeginRename(FocusedNode()))
            {
                e.Handled = true;
            }
            else if (e.Key == Key.Delete && model.DeleteTreeNodes(SelectedNodes()))
            {
                e.Handled = true;
            }
        }

        // The menu key and Shift+F10 show the focused node's menu, whatever keys the platform's settings name for it
        private void TreeKeyUp(object sender, KeyEventArgs e)
        {
            bool menuKey = e.Key == Key.Apps && e.KeyModifiers == KeyModifiers.None || e.Key == Key.F10 && e.KeyModifiers == KeyModifiers.Shift;
            if (menuKey && !(e.Source is TextBox))
            {
                (e.Source as Control ?? Tree).RaiseEvent(new ContextRequestedEventArgs());
                e.Handled = true;
            }
        }

        // A node's context menu: the node under the pointer (or focused, for the menu key), selected first where it was not
        private void TreeContextRequested(object sender, ContextRequestedEventArgs e)
        {
            MainWindowViewModel model = Model;
            TreeViewItem container = (e.Source as Visual)?.FindAncestorOfType<TreeViewItem>(true);
            ProjectTreeNode node = container?.DataContext as ProjectTreeNode ?? FocusedNode();
            if (model == null || node == null)
            {
                return;
            }
            if (!Tree.SelectedItems.Contains(node))
            {
                Tree.SelectedItems.Clear();
                Tree.SelectedItems.Add(node);
            }
            IReadOnlyList<TreeMenuEntry> entries = model.TreeMenu(node, SelectedNodes());
            e.Handled = true;
            if (entries.Count == 0)
            {
                return;
            }
            var menu = new ContextMenu();
            foreach (TreeMenuEntry entry in entries)
            {
                if (entry.IsSeparator)
                {
                    menu.Items.Add(new Separator());
                    continue;
                }
                var item = new MenuItem { Header = entry.Header, InputGesture = entry.Gesture != null ? KeyGesture.Parse(entry.Gesture) : null };
                item.Click += (s, args) => entry.Run();
                menu.Items.Add(item);
            }
            Menu = menu;
            // placed at the node's row, which has the focus again when the menu closes
            menu.Open((Control)container ?? Tree);
        }

        // --- drag and drop ---

        private void TreePointerPressed(object sender, PointerPressedEventArgs e)
        {
            _pressed = e.GetCurrentPoint(Tree).Properties.IsLeftButtonPressed && NodeAt(e.Source) != null ? e : null;
            _pressedAt = e.GetPosition(Tree);
        }

        private async void TreePointerMoved(object sender, PointerEventArgs e)
        {
            PointerPressedEventArgs pressed = _pressed;
            if (pressed == null || Model == null || Model.RenamingNodeID != null)
            {
                return;
            }
            Point now = e.GetPosition(Tree);
            if (System.Math.Abs(now.X - _pressedAt.X) < DRAG_DISTANCE && System.Math.Abs(now.Y - _pressedAt.Y) < DRAG_DISTANCE)
            {
                return;
            }
            _pressed = null;
            ProjectTreeNode node = NodeAt(pressed.Source);
            List<ProjectTreeNode> selected = SelectedNodes();
            _dragged = selected.Contains(node) ? selected : new List<ProjectTreeNode> { node };
            var data = new DataTransfer();
            data.Add(DataTransferItem.CreateText(string.Join("\n", _dragged.Select(n => n.Label))));
            try
            {
                await DragDrop.DoDragDropAsync(pressed, data, DragDropEffects.Move);
            }
            finally
            {
                _dragged = null;
                ShowDrop(null, TreeDropSide.Into);
            }
        }

        private static ProjectTreeNode NodeAt(object source)
        {
            return (source as Visual)?.FindAncestorOfType<TreeViewItem>(true)?.DataContext as ProjectTreeNode;
        }

        // The node under the pointer and the side of its row the pointer is on: its upper quarter before, its lower
        // quarter after, between into (before or after for an element, which holds nothing)
        private (ProjectTreeNode Node, TreeDropSide Side, Border Row) DropPlace(DragEventArgs e)
        {
            var item = (e.Source as Visual)?.FindAncestorOfType<TreeViewItem>(true);
            Border row = item?.GetVisualDescendants().OfType<Border>().FirstOrDefault(b => b.Name == "Row");
            if (row == null || !(item.DataContext is ProjectTreeNode node))
            {
                return (null, TreeDropSide.Into, null);
            }
            double y = e.GetPosition(row).Y;
            double height = System.Math.Max(1, row.Bounds.Height);
            TreeDropSide side = y < height / 4 ? TreeDropSide.Before : y > height * 3 / 4 ? TreeDropSide.After :
                node.Item is AGS.Types.IProjectFolder ? TreeDropSide.Into : y < height / 2 ? TreeDropSide.Before : TreeDropSide.After;
            return (node, side, row);
        }

        private void TreeDragOver(object sender, DragEventArgs e)
        {
            var (node, side, row) = DropPlace(e);
            bool taken = _dragged != null && node != null && Model?.TreeDropRefusal(_dragged, node, side) == null;
            e.DragEffects = taken ? DragDropEffects.Move : DragDropEffects.None;
            ShowDrop(taken ? row : null, side);
            e.Handled = true;
        }

        private void TreeDrop(object sender, DragEventArgs e)
        {
            var (node, side, row) = DropPlace(e);
            IReadOnlyList<ProjectTreeNode> dragged = _dragged;
            ShowDrop(null, side);
            if (dragged != null && node != null)
            {
                Model?.DropTreeNodes(dragged, node, side);
            }
            e.Handled = true;
        }

        // The line or the highlight of where a drag would drop; none for null
        private void ShowDrop(Border row, TreeDropSide side)
        {
            if (_dropRow != null)
            {
                _dropRow.Classes.Remove("dropBefore");
                _dropRow.Classes.Remove("dropAfter");
                _dropRow.Classes.Remove("dropInto");
            }
            _dropRow = row;
            if (row != null)
            {
                row.Classes.Add(side == TreeDropSide.Before ? "dropBefore" : side == TreeDropSide.After ? "dropAfter" : "dropInto");
            }
        }

        private void Remember(RoutedEventArgs e, bool expanded)
        {
            if ((e.Source as TreeViewItem)?.DataContext is ProjectTreeNode node)
            {
                if (expanded)
                {
                    _expanded.Add(node.ID);
                }
                else
                {
                    _expanded.Remove(node.ID);
                }
            }
        }

        // A node's container of a new tree gets the expansion and the selection its ID had before
        private void ContainerPrepared(object sender, ContainerPreparedEventArgs e)
        {
            var item = e.Container as TreeViewItem;
            if (item == null)
            {
                return;
            }
            item.ContainerPrepared -= ContainerPrepared;
            item.ContainerPrepared += ContainerPrepared;
            if (item.DataContext is ProjectTreeNode node)
            {
                if (_expanded.Contains(node.ID))
                {
                    item.IsExpanded = true;
                }
                if (_selectedIDs.Contains(node.ID) && !Tree.SelectedItems.Contains(node))
                {
                    _restoring = true;
                    try
                    {
                        foreach (ProjectTreeNode old in Tree.SelectedItems.OfType<ProjectTreeNode>().Where(n => !IsCurrent(n)).ToList())
                        {
                            Tree.SelectedItems.Remove(old);
                        }
                        Tree.SelectedItems.Add(node);
                    }
                    finally
                    {
                        _restoring = false;
                    }
                }
            }
        }
    }
}
