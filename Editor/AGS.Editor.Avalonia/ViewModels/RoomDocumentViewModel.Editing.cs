using System;
using System.Collections.Generic;
using System.Linq;
using System.Threading.Tasks;
using AGS.Editor.Panes.Room;
using AGS.Types;
using Avalonia.Input;
using Point = System.Drawing.Point;
using Size = System.Drawing.Size;

namespace AGS.Editor.ViewModels
{
    /// <summary>
    /// The room's editing, from the picture's pointer and keys in room coordinates (PointerPressed, PointerMoved,
    /// PointerReleased, KeyPressed; MenuAt for the right button's menu): on an area layer the tools (MaskStroke) and a
    /// walk-behind's baseline, on the objects' and characters' layers the selection, the drag and the arrow keys, on the
    /// edges' layer an edge's drag and the arrow keys. During a gesture the document holds what the picture shows of it
    /// and writes nothing; its release gives one command, run on the stack through RunCommand (the window's), after
    /// which the window refreshes the document; Escape cancels it. A refusal is the status line.
    /// </summary>
    public sealed partial class RoomDocumentViewModel
    {
        public const string PLACE_NEW_OBJECT = "Place new object here";
        public const string DELETE_OBJECT = "Delete";
        public const string COPY_OBJECT_COORDINATES = "Copy object coordinates";
        public const string COPY_CHARACTER_COORDINATES = "Copy character coordinates";
        public const string COPY_MOUSE_COORDINATES = "Copy mouse coordinates";

        private enum Gesture
        {
            None,
            Stroke,
            Thing,
            Edge,
            Baseline,
        }

        private Gesture _gesture;
        private MaskStroke _stroke;
        private object _dragged;
        private Point _dragOffset;
        private Point _draggedTo;
        private string _draggedEdge;
        private int _draggedEdgeTo;
        private int _draggedArea;
        private int _baselineTo;
        private string _lastEdge;
        private string _status;
        private string _pointerText = "?";
        private AreaDrawMode _tool = AreaDrawMode.Select;
        private bool _greyOut = true;

        /// <summary>
        /// Runs a command on the project's stack (the window's model sets it); throws an AGSEditorException when the
        /// command refuses.
        /// </summary>
        public Action<IProjectCommand> RunCommand { get; set; }

        /// <summary>
        /// The window's dialogs, for the files of an import or an export and for the clipboard; null in a test that has none.
        /// </summary>
        public Func<IUserDialogs> DialogsOf { get; set; }

        /// <summary>
        /// The status line: why the last gesture or command was refused, or what it did; empty without one.
        /// </summary>
        public string StatusText
        {
            get { return _status ?? string.Empty; }
            private set { SetField(ref _status, value); }
        }

        /// <summary>
        /// The room point under the pointer, "x, y", or "?" outside the room.
        /// </summary>
        public string PointerText
        {
            get { return _pointerText; }
            private set { SetField(ref _pointerText, value); }
        }

        /// <summary>
        /// The layer of the selected node, or null.
        /// </summary>
        public RoomLayer SelectedLayer
        {
            get { return SelectedNode?.Layer as RoomLayer; }
        }

        /// <summary>
        /// An area layer is selected: the tool bar is shown.
        /// </summary>
        public bool IsAreaLayerSelected
        {
            get { return SelectedLayer != null && SelectedLayer.MaskToDraw != RoomAreaMaskType.None; }
        }

        /// <summary>
        /// The area tool, for the document: Select picks the area under the pointer, the others draw (MaskStroke).
        /// </summary>
        public AreaDrawMode Tool
        {
            get { return _tool; }
            set
            {
                if (SetField(ref _tool, value))
                {
                    ToolsChanged();
                }
            }
        }

        public bool IsSelectTool
        {
            get { return _tool == AreaDrawMode.Select; }
            set { SetToolIf(value, AreaDrawMode.Select); }
        }

        public bool IsLineTool
        {
            get { return _tool == AreaDrawMode.Line; }
            set { SetToolIf(value, AreaDrawMode.Line); }
        }

        public bool IsFreehandTool
        {
            get { return _tool == AreaDrawMode.Freehand; }
            set { SetToolIf(value, AreaDrawMode.Freehand); }
        }

        public bool IsRectangleTool
        {
            get { return _tool == AreaDrawMode.Rectangle; }
            set { SetToolIf(value, AreaDrawMode.Rectangle); }
        }

        public bool IsFillTool
        {
            get { return _tool == AreaDrawMode.Fill; }
            set { SetToolIf(value, AreaDrawMode.Fill); }
        }

        private void SetToolIf(bool chosen, AreaDrawMode tool)
        {
            if (chosen)
            {
                Tool = tool;
            }
            else
            {
                // a toggle that the user unchecks stays checked: one tool is always current
                ToolsChanged();
            }
        }

        /// <summary>
        /// The areas of the shown mask other than the selected one are drawn gray (RoomMaskColors); else in the mask's
        /// own colors.
        /// </summary>
        public bool GreyOut
        {
            get { return _greyOut; }
            set
            {
                if (SetField(ref _greyOut, value))
                {
                    PictureChanged?.Invoke(this, EventArgs.Empty);
                }
            }
        }

        private void ToolsChanged()
        {
            OnPropertyChanged(nameof(IsAreaLayerSelected));
            OnPropertyChanged(nameof(Tool));
            OnPropertyChanged(nameof(IsSelectTool));
            OnPropertyChanged(nameof(IsLineTool));
            OnPropertyChanged(nameof(IsFreehandTool));
            OnPropertyChanged(nameof(IsRectangleTool));
            OnPropertyChanged(nameof(IsFillTool));
        }

        /// <summary>
        /// A line's or a rectangle's preview while it is drawn: the tool and its two room points; null otherwise.
        /// </summary>
        public Tuple<AreaDrawMode, Point, Point> StrokePreview
        {
            get
            {
                return _gesture == Gesture.Stroke && (_stroke.Tool == AreaDrawMode.Line || _stroke.Tool == AreaDrawMode.Rectangle)
                    ? Tuple.Create(_stroke.Tool, _stroke.From, _stroke.To) : null;
            }
        }

        /// <summary>
        /// The baseline drawn across the room, the room's y: the selected walk-behind area's, while the walk-behinds are
        /// the shown mask (where a drag has it); null otherwise.
        /// </summary>
        public int? ShownBaseline
        {
            get
            {
                if (_gesture == Gesture.Baseline)
                {
                    return _baselineTo;
                }
                int area = SelectedArea;
                return ShownMask == RoomAreaMaskType.WalkBehinds && area > 0 ? Room.WalkBehinds[area].Baseline : (int?)null;
            }
        }

        /// <summary>
        /// The hotspots' walk-to points while the hotspots are the shown mask: each set one (both coordinates above 0, as
        /// the pane draws them) with its hotspot's number.
        /// </summary>
        public IReadOnlyList<KeyValuePair<int, Point>> WalkToPoints
        {
            get
            {
                if (ShownMask != RoomAreaMaskType.Hotspots)
                {
                    return new KeyValuePair<int, Point>[0];
                }
                return Room.Hotspots.Where(h => h.ID > 0 && h.WalkToPoint.X > 0 && h.WalkToPoint.Y > 0)
                    .Select(h => new KeyValuePair<int, Point>(h.ID, h.WalkToPoint)).ToList();
            }
        }

        // The area of the selected item of the layer, else 1: what the left button draws with
        private int DrawingArea(RoomLayer layer)
        {
            RoomLayerNode node = SelectedNode;
            if (node != null && node.Layer == layer && node.Kind == RoomLayerNodeKind.Item)
            {
                return (int)layer.Items[node.ItemID];
            }
            return 1;
        }

        // The selected item's object of the layer (a RoomObject, a Character, an edge's name), or null
        private object SelectedItemOf(RoomLayer layer)
        {
            RoomLayerNode node = SelectedNode;
            object item;
            return node != null && node.Layer == layer && node.Kind == RoomLayerNodeKind.Item && layer.Items.TryGetValue(node.ItemID, out item)
                ? item : null;
        }

        private Size SpriteSize(int number)
        {
            return RoomItemBounds.SpriteSize(Game, number);
        }

        private void SelectItem(RoomLayer layer, string itemID)
        {
            RoomLayerNode node = itemID != null ? LayerTree.FindItem(layer, itemID) : LayerTree.Find(layer.Name);
            if (node != null)
            {
                SelectedNode = node;
            }
        }

        /// <summary>
        /// A button pressed on the picture at the room point: the selected layer's gesture begins, or is refused (the
        /// status line). The middle button is the picture's (it pans).
        /// </summary>
        public void PointerPressed(Point at, MouseButton button, KeyModifiers modifiers)
        {
            StatusText = null;
            RoomLayer layer = SelectedLayer;
            if (_gesture != Gesture.None || layer == null || button == MouseButton.Middle)
            {
                return;
            }
            if (layer.Locked)
            {
                StatusText = layer.DisplayName + " are locked.";
                return;
            }
            if (layer.MaskToDraw != RoomAreaMaskType.None)
            {
                AreaPressed(layer, at, button, modifiers);
            }
            else if (layer.Name == "Edges")
            {
                EdgePressed(layer, at, button);
            }
            else
            {
                ThingPressed(layer, at, button);
            }
            PictureChanged?.Invoke(this, EventArgs.Empty);
        }

        private void AreaPressed(RoomLayer layer, Point at, MouseButton button, KeyModifiers modifiers)
        {
            int selected = DrawingArea(layer);
            // A walk-behind's baseline is taken before the tool
            if (button == MouseButton.Left && layer.MaskToDraw == RoomAreaMaskType.WalkBehinds && SelectedItemOf(layer) != null &&
                RoomThings.IsOnBaseline(Room, selected, at, 1))
            {
                string refusal = RoomThings.ItemRefusal(layer, RoomLayers.ItemID(selected));
                if (refusal != null)
                {
                    StatusText = refusal;
                    return;
                }
                _gesture = Gesture.Baseline;
                _draggedArea = selected;
                _baselineTo = RoomThings.BaselineWithinLimits(Room, at.Y);
                return;
            }
            if (_tool == AreaDrawMode.Select || modifiers.HasFlag(KeyModifiers.Control))
            {
                if (button == MouseButton.Left)
                {
                    SelectItem(layer, RoomLayers.ItemID(Images.AreaAt(layer.MaskToDraw, at)));
                }
                return;
            }
            int area = button == MouseButton.Right ? 0 : selected;
            // The selected area's lock refuses an erase too, as the pane's does
            string locked = MaskStroke.Refusal(Images, layer, selected);
            if (locked != null)
            {
                StatusText = locked;
                return;
            }
            try
            {
                _stroke = MaskStroke.Begin(Game, Images, layer, _tool, area, at);
                _gesture = Gesture.Stroke;
            }
            catch (AGSEditorException ex)
            {
                StatusText = ex.Message;
            }
        }

        private void ThingPressed(RoomLayer layer, Point at, MouseButton button)
        {
            object thing = layer.Name == "Objects" ? (object)RoomThings.ObjectAt(Room, layer, at, SpriteSize) :
                RoomThings.CharacterAt(Game, Room, layer, at, SpriteSize);
            if (thing == null)
            {
                if (button == MouseButton.Left)
                {
                    SelectItem(layer, null);
                }
                return;
            }
            int id = thing is RoomObject ? ((RoomObject)thing).ID : ((Character)thing).ID;
            SelectItem(layer, RoomLayers.ItemID(id));
            if (button != MouseButton.Left)
            {
                return;
            }
            string refusal = RoomThings.ItemRefusal(layer, RoomLayers.ItemID(id));
            if (refusal != null)
            {
                StatusText = refusal;
                return;
            }
            Point start = StartOf(thing);
            _gesture = Gesture.Thing;
            _dragged = thing;
            _dragOffset = new Point(at.X - start.X, at.Y - start.Y);
            _draggedTo = start;
        }

        private static Point StartOf(object thing)
        {
            return thing is RoomObject obj ? new Point(obj.StartX, obj.StartY) : new Point(((Character)thing).StartX, ((Character)thing).StartY);
        }

        private void EdgePressed(RoomLayer layer, Point at, MouseButton button)
        {
            string edge = RoomThings.EdgeAt(Room, layer, at);
            if (edge == null || button != MouseButton.Left)
            {
                return;
            }
            SelectItem(layer, edge);
            _lastEdge = edge;
            _gesture = Gesture.Edge;
            _draggedEdge = edge;
            _draggedEdgeTo = RoomThings.EdgeValue(Room, edge);
        }

        /// <summary>
        /// The pointer moved to the room point: the status line's coordinates, and the gesture's preview.
        /// </summary>
        public void PointerMoved(Point at)
        {
            PointerText = at.X >= 0 && at.Y >= 0 && at.X < Room.Width && at.Y < Room.Height ? at.X + ", " + at.Y : "?";
            switch (_gesture)
            {
                case Gesture.Stroke:
                    _stroke.MoveTo(at);
                    break;
                case Gesture.Thing:
                    _draggedTo = new Point(at.X - _dragOffset.X, at.Y - _dragOffset.Y);
                    break;
                case Gesture.Edge:
                    bool vertical = _draggedEdge == RoomThings.LEFT || _draggedEdge == RoomThings.RIGHT;
                    _draggedEdgeTo = RoomThings.EdgeWithinLimits(Room, _draggedEdge, vertical ? at.X : at.Y);
                    break;
                case Gesture.Baseline:
                    _baselineTo = RoomThings.BaselineWithinLimits(Room, at.Y);
                    break;
                default:
                    return;
            }
            PictureChanged?.Invoke(this, EventArgs.Empty);
        }

        /// <summary>
        /// The button released at the room point: the gesture's command runs (none when nothing changed).
        /// </summary>
        public void PointerReleased(Point at, MouseButton button)
        {
            if (_gesture == Gesture.None)
            {
                return;
            }
            PointerMoved(at);
            Gesture gesture = _gesture;
            MaskStroke stroke = _stroke;
            RoomLayer layer = SelectedLayer;
            _stroke = null;
            _gesture = Gesture.None;
            switch (gesture)
            {
                case Gesture.Stroke:
                    Run(() => stroke.Finish());
                    break;
                case Gesture.Thing:
                    Run(() => RoomThings.Move(Game, layer, _dragged, _draggedTo));
                    break;
                case Gesture.Edge:
                    Run(() => RoomThings.MoveEdge(Game, Room, layer, _draggedEdge, _draggedEdgeTo));
                    break;
                case Gesture.Baseline:
                    Run(() => RoomThings.MoveBaseline(Game, Room, layer, _draggedArea, _baselineTo));
                    break;
            }
            EndGesture();
        }

        /// <summary>
        /// A key on the picture: Escape cancels a gesture; the arrows move the selected object or character, or the
        /// edge selected last, by a pixel (a command a key); Delete deletes the selected object. Returns whether it took
        /// the key.
        /// </summary>
        public bool KeyPressed(Key key, KeyModifiers modifiers)
        {
            if (key == Key.Escape)
            {
                if (_gesture == Gesture.None)
                {
                    return false;
                }
                EndGesture();
                return true;
            }
            RoomLayer layer = SelectedLayer;
            if (layer == null || modifiers != KeyModifiers.None || _gesture != Gesture.None)
            {
                return false;
            }
            int dx = key == Key.Left ? -1 : key == Key.Right ? 1 : 0;
            int dy = key == Key.Up ? -1 : key == Key.Down ? 1 : 0;
            object selected = SelectedItemOf(layer);
            if (dx != 0 || dy != 0)
            {
                if (selected is RoomObject || selected is Character)
                {
                    Point start = StartOf(selected);
                    Run(() => RoomThings.Move(Game, layer, selected, new Point(start.X + dx, start.Y + dy)));
                    return true;
                }
                string edge = layer.Name == "Edges" ? (selected as string ?? _lastEdge) : null;
                if (edge != null)
                {
                    bool vertical = edge == RoomThings.LEFT || edge == RoomThings.RIGHT;
                    if ((vertical ? dx : dy) != 0)
                    {
                        Run(() => RoomThings.MoveEdge(Game, Room, layer, edge, RoomThings.EdgeValue(Room, edge) + (vertical ? dx : dy)));
                    }
                    return true;
                }
                return false;
            }
            if (key == Key.Delete && selected is RoomObject obj)
            {
                Run(() => RoomThings.DeleteObject(Game, layer, obj));
                return true;
            }
            return false;
        }

        /// <summary>
        /// The right button's menu at the room point: on the objects' layer Place new object here, and with a selected
        /// object Delete and Copy object coordinates; on the characters' layer, with a selected character, Copy
        /// character coordinates; on every layer Copy mouse coordinates. No menu on an area layer with a drawing tool,
        /// where the right button erases.
        /// </summary>
        public IReadOnlyList<TreeMenuEntry> MenuAt(Point at)
        {
            var entries = new List<TreeMenuEntry>();
            RoomLayer layer = SelectedLayer;
            if (IsAreaLayerSelected && _tool != AreaDrawMode.Select)
            {
                return entries;
            }
            object selected = layer != null ? SelectedItemOf(layer) : null;
            if (layer != null && layer.Name == "Objects")
            {
                entries.Add(new TreeMenuEntry(PLACE_NEW_OBJECT, null, () => Run(() => RoomThings.NewObjectAt(Game, Room, at))));
                if (selected is RoomObject obj)
                {
                    entries.Add(new TreeMenuEntry(DELETE_OBJECT, "Delete", () => Run(() => RoomThings.DeleteObject(Game, layer, obj))));
                    entries.Add(new TreeMenuEntry(COPY_OBJECT_COORDINATES, null, () => _ = CopyText(obj.StartX + ", " + obj.StartY)));
                }
            }
            if (layer != null && layer.Name == "Characters" && selected is Character character)
            {
                entries.Add(new TreeMenuEntry(COPY_CHARACTER_COORDINATES, null, () => _ = CopyText(character.StartX + ", " + character.StartY)));
            }
            if (entries.Count > 0)
            {
                entries.Add(TreeMenuEntry.Separator);
            }
            entries.Add(new TreeMenuEntry(COPY_MOUSE_COORDINATES, null, () => _ = CopyText(at.X + ", " + at.Y)));
            return entries;
        }

        private Task CopyText(string text)
        {
            IUserDialogs dialogs = DialogsOf?.Invoke();
            return dialogs != null ? dialogs.SetClipboardText(text) : Task.CompletedTask;
        }

        // The command that make gives, run on the stack; a refusal is the status line. Returns whether it ran
        private bool Run(Func<IProjectCommand> make)
        {
            try
            {
                IProjectCommand command = make();
                if (command != null && RunCommand != null)
                {
                    RunCommand(command);
                }
                return command != null;
            }
            catch (AGSEditorException ex)
            {
                StatusText = ex.Message;
                return false;
            }
        }

        // A gesture ends: a stroke not finished puts the mask back; the previews go
        private void EndGesture()
        {
            if (_stroke != null)
            {
                _stroke.Cancel();
                _stroke = null;
            }
            bool had = _gesture != Gesture.None;
            _gesture = Gesture.None;
            _dragged = null;
            _draggedEdge = null;
            if (had)
            {
                PictureChanged?.Invoke(this, EventArgs.Empty);
            }
        }

        // Where a drag shows the thing, from its position
        private Point DragOffset(object thing, int x, int y)
        {
            return _gesture == Gesture.Thing && thing == _dragged ? new Point(_draggedTo.X - x, _draggedTo.Y - y) : Point.Empty;
        }

        // Where a drag shows the edge
        private int EdgeAt(string edge, int value)
        {
            return _gesture == Gesture.Edge && edge == _draggedEdge ? _draggedEdgeTo : value;
        }

        /// <summary>
        /// Import mask...: a PNG file read into the selected area layer's mask, one command (RoomImages.ImportMask); the
        /// values above the mask's limit cleared, as the status line says.
        /// </summary>
        public async Task ImportMask()
        {
            RoomLayer layer = SelectedLayer;
            IUserDialogs dialogs = DialogsOf?.Invoke();
            if (!IsAreaLayerSelected || dialogs == null)
            {
                return;
            }
            IReadOnlyList<string> files = await dialogs.OpenFiles("Select mask to import...", "PNG images", new[] { "*.png" });
            if (files.Count == 0)
            {
                return;
            }
            int cleared = 0;
            if (Run(() => Images.ImportMask(layer.MaskToDraw, files[0], out cleared)) && cleared > 0)
            {
                StatusText = cleared + " pixels of the file had values above the mask's areas: they are no area (0).";
            }
        }

        /// <summary>
        /// Export mask...: the selected area layer's mask written to a PNG file as it is held (RoomImages.ExportMask).
        /// </summary>
        public async Task ExportMask()
        {
            RoomLayer layer = SelectedLayer;
            IUserDialogs dialogs = DialogsOf?.Invoke();
            if (!IsAreaLayerSelected || dialogs == null)
            {
                return;
            }
            string file = await dialogs.SaveFile("Save mask as...", "PNG images", new[] { "*.png" }, layer.MaskToDraw.ToString().ToLowerInvariant() + ".png");
            if (file == null)
            {
                return;
            }
            try
            {
                Images.ExportMask(layer.MaskToDraw, file);
                StatusText = "Exported to " + file + ".";
            }
            catch (Exception ex) when (ex is AGSEditorException || ex is System.IO.IOException || ex is UnauthorizedAccessException)
            {
                StatusText = ex.Message;
            }
        }
    }
}
