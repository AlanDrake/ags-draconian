using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using AGS.Editor.Panes.Room;
using AGS.Types;
using Rectangle = System.Drawing.Rectangle;

namespace AGS.Editor.ViewModels
{
    /// <summary>
    /// A thing the room's picture outlines: an edge (a line across the room), an object or a character, with
    /// its layer, its item's name, its rectangle in room coordinates (where a drag shows it), and whether it is the
    /// selected item and locked.
    /// </summary>
    public sealed class RoomOutline
    {
        public RoomOutline(string layer, string itemID, string name, Rectangle bounds, bool selected = false, bool locked = false)
        {
            Layer = layer;
            ItemID = itemID;
            Name = name;
            Bounds = bounds;
            Selected = selected;
            Locked = locked;
        }

        public bool Selected { get; }

        public bool Locked { get; }

        public string Layer { get; }

        public string ItemID { get; }

        public string Name { get; }

        public Rectangle Bounds { get; }
    }

    /// <summary>
    /// A room open as a document: the room (ProjectRooms.Open), its layers and their tree (as the WinForms room pane
    /// has them, their marks from the room's design data: RoomDesignData), its images (RoomImages), the background
    /// shown, the zoom and the mask's transparency (the pane's steps, range and defaults), and what the picture draws;
    /// the room's editing is in the other parts of the class. Opening a room changes nothing of it and writes no file:
    /// an image that is missing is listed in MissingFiles and shown empty.
    /// </summary>
    public sealed partial class RoomDocumentViewModel : DocumentViewModel
    {
        // The room pane's zoom: steps of 25%, from 25% to 600%; 200% for a room up to 320 wide, else 100%
        public const int ZOOM_STEP_PERCENT = 25;
        public const int ZOOM_MIN_STEPS = 1;
        public const int ZOOM_MAX_STEPS = 600 / ZOOM_STEP_PERCENT;
        public const int DEFAULT_MASK_TRANSPARENCY = 70;
        public const int MASK_TRANSPARENCY_STEP = 5;

        private int _backgroundNumber;
        private int _zoomSteps;
        private int _maskTransparency = DEFAULT_MASK_TRANSPARENCY;
        private RoomLayerNode _selectedNode;
        private LayerNodeViewModel _selectedLayerNode;
        private IReadOnlyList<LayerNodeViewModel> _layerRoots;
        private bool _refreshing;

        public RoomDocumentViewModel(Game game, Room room)
        {
            Game = game;
            Room = room;
            Images = RoomImages.Of(game, room);
            Layers = RoomLayers.Of(room, game, Images);
            LayerTree = new RoomLayerTree(Layers);
            _layerRoots = new[] { new LayerNodeViewModel(this, LayerTree.Root) };
            _zoomSteps = (room.Width <= 320 ? 200 : 100) / ZOOM_STEP_PERCENT;
            LoadDesign();
        }

        public Game Game { get; }

        public Room Room { get; }

        public int Number
        {
            get { return Room.Number; }
        }

        public override string Id
        {
            get { return "Room" + Number; }
        }

        // A room that a command deleted is no longer in the game's list
        public override bool IsHeldBy(Game game)
        {
            return game.FindRoomByID(Number) != null;
        }

        // As the room pane's title
        public override string Title
        {
            get { return string.IsNullOrEmpty(Room.Description) ? "Room " + Number : "Room " + Number + ": " + Room.Description; }
        }

        public IReadOnlyList<RoomLayer> Layers { get; }

        public RoomLayerTree LayerTree { get; }

        /// <summary>
        /// The layer tree as its view shows it: the room's node, with the layers below it.
        /// </summary>
        public IReadOnlyList<LayerNodeViewModel> LayerRoots
        {
            get { return _layerRoots; }
        }

        /// <summary>
        /// Shows the room again after a command changed it or the game: the layers' items taken from the model
        /// (RoomLayer.FollowModel: each item keeps its state), the layer tree made again from the items' names and states, with the expanded nodes and the selected one kept by key (a node gone: its layer's), the
        /// picture and its outlines drawn again. The selection is kept, not made again: what a view selected last
        /// stays selected.
        /// </summary>
        public void Refresh()
        {
            var expanded = new HashSet<string>(AllNodes(_layerRoots).Where(node => node.IsExpanded).Select(node => node.Node.Key));
            string selected = _selectedNode?.Key;
            EndGesture();
            foreach (RoomLayer layer in Layers)
            {
                layer.FollowModel();
            }
            LayerTree.Rebuild();
            _layerRoots = new[] { new LayerNodeViewModel(this, LayerTree.Root) };
            foreach (LayerNodeViewModel node in AllNodes(_layerRoots).Where(node => expanded.Contains(node.Node.Key)))
            {
                node.IsExpanded = true;
            }
            _selectedNode = selected == null ? null : LayerTree.FindNearest(selected);
            _selectedLayerNode = _layerRoots.Select(root => root.Find(_selectedNode)).FirstOrDefault(found => found != null);
            _refreshing = true;
            try
            {
                OnPropertyChanged(nameof(LayerRoots));
            }
            finally
            {
                _refreshing = false;
            }
            OnPropertyChanged(nameof(SelectedLayerNode));
            OnPropertyChanged(nameof(Title));
            OnPropertyChanged(nameof(SelectedArea));
            BackgroundsChanged();
            ToolsChanged();
            PictureChanged?.Invoke(this, EventArgs.Empty);
        }

        private static IEnumerable<LayerNodeViewModel> AllNodes(IEnumerable<LayerNodeViewModel> nodes)
        {
            return nodes.SelectMany(node => new[] { node }.Concat(AllNodes(node.Children)));
        }

        /// <summary>
        /// The room's images, which the commands change (RoomImages: one object per held room).
        /// </summary>
        public RoomImages Images { get; }

        /// <summary>
        /// The room's images that are neither on disk nor held by a command, shown empty.
        /// </summary>
        public IReadOnlyList<string> MissingFiles
        {
            get
            {
                var missing = new List<string>();
                for (int i = 0; i < Room.BackgroundCount; ++i)
                {
                    if (Images.BackgroundBytes(i) == null && !File.Exists(Room.GetBackgroundFileName(i)))
                    {
                        missing.Add(Room.GetBackgroundFileName(i));
                    }
                }
                missing.AddRange(RoomImages.MaskTypes.Where(mask => !Images.MaskChanged(mask) && !File.Exists(Room.GetMaskFileName(mask)))
                    .Select(mask => Room.GetMaskFileName(mask)));
                return missing;
            }
        }

        public bool HasMissingFiles
        {
            get { return MissingFiles.Count > 0; }
        }

        public string MissingText
        {
            get { return HasMissingFiles ? "Not found, shown empty: " + string.Join(", ", MissingFiles) : string.Empty; }
        }

        /// <summary>
        /// Raised when what the picture draws changed: the background, the zoom, the transparency, a layer or an
        /// item shown or hidden, the selected area.
        /// </summary>
        public event EventHandler PictureChanged;

        public int BackgroundNumber
        {
            get { return _backgroundNumber; }
            set
            {
                if (SetField(ref _backgroundNumber, Math.Clamp(value, 0, Math.Max(0, Room.BackgroundCount - 1))))
                {
                    OnPropertyChanged(nameof(CanDeleteBackground));
                    PictureChanged?.Invoke(this, EventArgs.Empty);
                }
            }
        }

        public int ZoomSteps
        {
            get { return _zoomSteps; }
            set
            {
                if (SetField(ref _zoomSteps, Math.Clamp(value, ZOOM_MIN_STEPS, ZOOM_MAX_STEPS)))
                {
                    OnPropertyChanged(nameof(Scale));
                    OnPropertyChanged(nameof(ZoomText));
                    PictureChanged?.Invoke(this, EventArgs.Empty);
                }
            }
        }

        /// <summary>
        /// Picture pixels per room pixel.
        /// </summary>
        public double Scale
        {
            get { return _zoomSteps * ZOOM_STEP_PERCENT / 100.0; }
        }

        public string ZoomText
        {
            get { return _zoomSteps * ZOOM_STEP_PERCENT + "%"; }
        }

        /// <summary>
        /// The transparency the shown mask is drawn with, 0 to 100 (RoomMaskColors.Alpha).
        /// </summary>
        public int MaskTransparency
        {
            get { return _maskTransparency; }
            set
            {
                if (SetField(ref _maskTransparency, Math.Clamp(value, 0, 100)))
                {
                    PictureChanged?.Invoke(this, EventArgs.Empty);
                }
            }
        }

        /// <summary>
        /// The node selected in the layer tree. Selecting it shows its layer while it stays selected, by the
        /// tree's own rule (RoomLayerTree.ShowForSelection), as the room pane does.
        /// </summary>
        public RoomLayerNode SelectedNode
        {
            get { return _selectedNode; }
            set
            {
                if (!SetField(ref _selectedNode, value))
                {
                    return;
                }
                if (value != null)
                {
                    LayerTree.ShowForSelection(value);
                }
                if (_selectedLayerNode?.Node != value)
                {
                    _selectedLayerNode = LayerRoots.Select(root => root.Find(value)).FirstOrDefault(found => found != null);
                    OnPropertyChanged(nameof(SelectedLayerNode));
                }
                _selectedLayerNode?.ExpandAncestors();
                ToolsChanged();
                VisibilityChanged();
            }
        }

        /// <summary>
        /// The view model of the selected layer tree node, which the tree's view binds; setting it selects its node.
        /// </summary>
        public LayerNodeViewModel SelectedLayerNode
        {
            get { return _selectedLayerNode; }
            set
            {
                // the view's tree lets its selection go while Refresh gives it new nodes
                if (!_refreshing && SetField(ref _selectedLayerNode, value))
                {
                    SelectedNode = value?.Node;
                }
            }
        }

        // After the tree showed or hid a layer or an item: the marks, the selected area and the picture
        private void VisibilityChanged()
        {
            foreach (LayerNodeViewModel root in LayerRoots)
            {
                root.Refresh();
            }
            OnPropertyChanged(nameof(SelectedArea));
            PictureChanged?.Invoke(this, EventArgs.Empty);
        }

        /// <summary>
        /// The area drawn bright in the shown mask: the selected item of that mask's layer, else none (0).
        /// </summary>
        public int SelectedArea
        {
            get
            {
                RoomLayerNode node = _selectedNode;
                if (node == null || node.Kind != RoomLayerNodeKind.Item || node.Layer.MaskToDraw == RoomAreaMaskType.None ||
                    node.Layer.MaskToDraw != ShownMask)
                {
                    return 0;
                }
                return (int)((RoomLayer)node.Layer).Items[node.ItemID];
            }
        }

        /// <summary>
        /// The mask drawn over the background: that of the visible layer with a mask (the tree keeps at most
        /// one), else none.
        /// </summary>
        public RoomAreaMaskType ShownMask
        {
            get
            {
                RoomLayer shown = Layers.FirstOrDefault(layer => layer.MaskToDraw != RoomAreaMaskType.None && layer.Visible);
                return shown != null ? shown.MaskToDraw : RoomAreaMaskType.None;
            }
        }

        /// <summary>
        /// Shows or hides a layer or an item, as its mark in the tree does; returns whether anything changed.
        /// </summary>
        public bool SetVisible(RoomLayerNode node, bool visible)
        {
            if (!LayerTree.SetVisible(node, visible))
            {
                return false;
            }
            VisibilityChanged();
            return true;
        }

        /// <summary>
        /// Locks or unlocks a layer or an item, as its lock mark in the tree does; returns whether anything changed.
        /// </summary>
        public bool SetLocked(RoomLayerNode node, bool locked)
        {
            if (!LayerTree.SetLocked(node, locked))
            {
                return false;
            }
            VisibilityChanged();
            return true;
        }

        /// <summary>
        /// What the picture outlines over the background and the mask: the edges, objects and characters whose
        /// layer and item are visible, the objects and characters with the sizes of the project's sprites; a thing
        /// or an edge being dragged where the pointer has it.
        /// </summary>
        public IReadOnlyList<RoomOutline> Outlines()
        {
            var outlines = new List<RoomOutline>();
            foreach (RoomLayer layer in Layers.Where(layer => layer.MaskToDraw == RoomAreaMaskType.None && layer.Visible))
            {
                foreach (KeyValuePair<string, object> item in layer.Items)
                {
                    if (!layer.DesignItems[item.Key].Visible)
                    {
                        continue;
                    }
                    Rectangle bounds;
                    if (item.Value is RoomObject obj)
                    {
                        bounds = RoomItemBounds.Of(Game, obj);
                        bounds.Offset(DragOffset(obj, obj.StartX, obj.StartY));
                    }
                    else if (item.Value is Character character)
                    {
                        bounds = RoomItemBounds.Of(Game, character);
                        bounds.Offset(DragOffset(character, character.StartX, character.StartY));
                    }
                    else
                    {
                        bounds = EdgeBounds((string)item.Value);
                    }
                    bool selected = _selectedNode != null && _selectedNode.Layer == layer && _selectedNode.ItemID == item.Key;
                    outlines.Add(new RoomOutline(layer.Name, item.Key, layer.GetItemName(item.Key), bounds, selected,
                        layer.DesignItems[item.Key].Locked));
                }
            }
            return outlines;
        }

        // An edge as a line one pixel wide across the room, at the place a drag gives it
        private Rectangle EdgeBounds(string edge)
        {
            switch (edge)
            {
                case RoomThings.LEFT:
                    return new Rectangle(EdgeAt(edge, Room.LeftEdgeX), 0, 1, Room.Height);
                case RoomThings.RIGHT:
                    return new Rectangle(EdgeAt(edge, Room.RightEdgeX), 0, 1, Room.Height);
                case RoomThings.TOP:
                    return new Rectangle(0, EdgeAt(edge, Room.TopEdgeY), Room.Width, 1);
                default:
                    return new Rectangle(0, EdgeAt(edge, Room.BottomEdgeY), Room.Width, 1);
            }
        }
    }
}
