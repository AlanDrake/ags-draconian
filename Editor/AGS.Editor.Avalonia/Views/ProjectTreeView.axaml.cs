using System.Collections.Generic;
using System.Linq;
using AGS.Editor.ViewModels;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Interactivity;

namespace AGS.Editor.Views
{
    /// <summary>
    /// The project tree (ProjectTreeView.axaml) over the main window's TreeRoots. What a binding cannot say is
    /// here: the selected nodes go to the model (MainWindowViewModel.SelectTreeNodes); a double click or Enter opens
    /// the focused node's document (MainWindowViewModel.OpenNode); and when the tree is made again the nodes that
    /// were expanded and those selected stay so, by their IDs, without a new selection for the model.
    /// </summary>
    public partial class ProjectTreeView : UserControl
    {
        private readonly HashSet<string> _expanded = new HashSet<string>();
        private readonly HashSet<string> _selectedIDs = new HashSet<string>();
        private bool _restoring;

        public ProjectTreeView()
        {
            InitializeComponent();
            Tree.ContainerPrepared += ContainerPrepared;
            Tree.AddHandler(TreeViewItem.ExpandedEvent, (sender, e) => Remember(e, true));
            Tree.AddHandler(TreeViewItem.CollapsedEvent, (sender, e) => Remember(e, false));
            Tree.SelectionChanged += SelectionChanged;
            Tree.DoubleTapped += (sender, e) => OpenSelected();
            Tree.AddHandler(KeyDownEvent, TreeKeyDown, RoutingStrategies.Tunnel);
        }

        /// <summary>
        /// Opens the focused node's document (the selected one where none has the focus), as a double click or Enter
        /// does; returns it, or null.
        /// </summary>
        public DocumentViewModel OpenSelected()
        {
            var focused = TopLevel.GetTopLevel(this)?.FocusManager?.GetFocusedElement() as TreeViewItem;
            var node = focused?.DataContext as ProjectTreeNode;
            if (node == null || !Tree.SelectedItems.Contains(node))
            {
                node = Tree.SelectedItem as ProjectTreeNode;
            }
            return (DataContext as MainWindowViewModel)?.OpenNode(node);
        }

        private void SelectionChanged(object sender, SelectionChangedEventArgs e)
        {
            if (_restoring)
            {
                return;
            }
            // The tree made again keeps the old nodes selected, or lets them go: the selection comes back by ID as the
            // new nodes are shown (ContainerPrepared), and the model keeps what it shows
            List<ProjectTreeNode> selected = Tree.SelectedItems.OfType<ProjectTreeNode>().Where(IsCurrent).ToList();
            if (selected.Count == 0 && e.RemovedItems.OfType<ProjectTreeNode>().Any(node => !IsCurrent(node)))
            {
                return;
            }
            _selectedIDs.Clear();
            _selectedIDs.UnionWith(selected.Select(node => node.ID));
            (DataContext as MainWindowViewModel)?.SelectTreeNodes(selected);
        }

        // The node is one of the tree's present nodes, not of a tree made before
        private bool IsCurrent(ProjectTreeNode node)
        {
            var model = DataContext as MainWindowViewModel;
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
            if (e.Key == Key.Enter && OpenSelected() != null)
            {
                e.Handled = true;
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
