using System.Collections.Generic;
using System.Linq;
using AGS.Editor.Panes.Room;

namespace AGS.Editor.ViewModels
{
    /// <summary>
    /// A node of a room's layer tree (RoomLayerTree) as its view shows it: the node's text, its children and,
    /// where the node has them, its visibility mark and its lock mark, which the tree's own rules change (one layer
    /// with a mask visible at a time, a layer shown while selected).
    /// </summary>
    public sealed class LayerNodeViewModel : ViewModelBase
    {
        private readonly RoomDocumentViewModel _document;
        private bool _isExpanded;

        public LayerNodeViewModel(RoomDocumentViewModel document, RoomLayerNode node, LayerNodeViewModel parent = null)
        {
            _document = document;
            Node = node;
            Parent = parent;
            Children = node.Children.Select(child => new LayerNodeViewModel(document, child, this)).ToList();
            // the room's node shows its layers
            _isExpanded = parent == null;
        }

        public LayerNodeViewModel Parent { get; }

        /// <summary>
        /// Whether the view shows the node's children; the nodes above a selected node are expanded.
        /// </summary>
        public bool IsExpanded
        {
            get { return _isExpanded; }
            set { SetField(ref _isExpanded, value); }
        }

        /// <summary>
        /// Expands the nodes above this one, so that the view shows it.
        /// </summary>
        public void ExpandAncestors()
        {
            for (LayerNodeViewModel above = Parent; above != null; above = above.Parent)
            {
                above.IsExpanded = true;
            }
        }

        public RoomLayerNode Node { get; }

        public string Text
        {
            get { return Node.Text; }
        }

        public IReadOnlyList<LayerNodeViewModel> Children { get; }

        public bool HasVisibleToggle
        {
            get { return Node.HasVisibleToggle; }
        }

        public bool IsVisible
        {
            get { return _document.LayerTree.IsVisible(Node); }
        }

        /// <summary>
        /// The icon key of the node's visibility mark (Views/IconImages).
        /// </summary>
        public string MarkKey
        {
            get { return IsVisible ? "LayerVisibleIcon" : "LayerHiddenIcon"; }
        }

        public string MarkTip
        {
            get { return IsVisible ? "Shown: click to hide" : "Hidden: click to show"; }
        }

        public bool HasLockToggle
        {
            get { return Node.HasLockToggle; }
        }

        public bool IsLocked
        {
            get { return _document.LayerTree.IsLocked(Node); }
        }

        /// <summary>
        /// The icon key of the node's lock mark (Views/IconImages).
        /// </summary>
        public string LockKey
        {
            get { return IsLocked ? "LayerLockedIcon" : "LayerUnlockedIcon"; }
        }

        public string LockTip
        {
            get { return IsLocked ? "Locked: click to unlock" : "Unlocked: click to lock"; }
        }

        /// <summary>
        /// Locks the node if unlocked, unlocks it if locked, as its lock mark does when clicked.
        /// </summary>
        public void ToggleLocked()
        {
            _document.SetLocked(Node, !IsLocked);
        }

        /// <summary>
        /// The view model of a node of this one's subtree, or null.
        /// </summary>
        public LayerNodeViewModel Find(RoomLayerNode node)
        {
            if (Node == node)
            {
                return this;
            }
            return Children.Select(child => child.Find(node)).FirstOrDefault(found => found != null);
        }

        /// <summary>
        /// Shows the node if hidden, hides it if shown, as its mark does when clicked.
        /// </summary>
        public void ToggleVisible()
        {
            _document.SetVisible(Node, !IsVisible);
        }

        /// <summary>
        /// Tells the view the marks of this node and of those below it again, after the tree changed them.
        /// </summary>
        public void Refresh()
        {
            OnPropertyChanged(nameof(IsVisible));
            OnPropertyChanged(nameof(MarkKey));
            OnPropertyChanged(nameof(MarkTip));
            OnPropertyChanged(nameof(IsLocked));
            OnPropertyChanged(nameof(LockKey));
            OnPropertyChanged(nameof(LockTip));
            foreach (LayerNodeViewModel child in Children)
            {
                child.Refresh();
            }
        }
    }
}
