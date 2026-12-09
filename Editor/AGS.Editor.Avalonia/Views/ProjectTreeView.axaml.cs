using System.Collections.Generic;
using AGS.Editor.ViewModels;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Interactivity;

namespace AGS.Editor.Views
{
    /// <summary>
    /// The project tree (ProjectTreeView.axaml) over the main window's TreeRoots. What a binding cannot say is
    /// here: a double click or Enter opens the selected node's document (MainWindowViewModel.OpenNode), and when
    /// the tree is made again the nodes that were expanded and the one selected stay so, by their IDs.
    /// </summary>
    public partial class ProjectTreeView : UserControl
    {
        private readonly HashSet<string> _expanded = new HashSet<string>();
        private string _selectedID;

        public ProjectTreeView()
        {
            InitializeComponent();
            Tree.ContainerPrepared += ContainerPrepared;
            Tree.AddHandler(TreeViewItem.ExpandedEvent, (sender, e) => Remember(e, true));
            Tree.AddHandler(TreeViewItem.CollapsedEvent, (sender, e) => Remember(e, false));
            Tree.SelectionChanged += (sender, e) =>
            {
                if (Tree.SelectedItem is ProjectTreeNode node)
                {
                    _selectedID = node.ID;
                }
            };
            Tree.DoubleTapped += (sender, e) => OpenSelected();
            Tree.AddHandler(KeyDownEvent, TreeKeyDown, RoutingStrategies.Tunnel);
        }

        /// <summary>
        /// Opens the selected node's document, as a double click or Enter does; returns it, or null.
        /// </summary>
        public DocumentViewModel OpenSelected()
        {
            return (DataContext as MainWindowViewModel)?.OpenNode(Tree.SelectedItem as ProjectTreeNode);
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
                if (node.ID == _selectedID && Tree.SelectedItem != node)
                {
                    Tree.SelectedItem = node;
                }
            }
        }
    }
}
