using System;
using System.Drawing;
using AGS.Types;

namespace AGS.Editor
{
    /// <summary>
    /// A stroke of a drawing tool on a room's mask, without a view: begun at a room point (Begin), moved to
    /// further points (MoveTo), then finished, which gives the command to run on the stack, or canceled. Freehand
    /// draws a line from the last point to each new one, and its first point at once (a press without a move draws
    /// that pixel); line and rectangle draw at the end (From and To are their preview); fill draws at the start. A
    /// stroke draws into the mask so that a view shows it, and marks nothing: Finish puts the mask back and gives
    /// the MaskChangeCommand that draws it (none when nothing changed), Cancel puts the mask back. A point outside
    /// the room is clipped by the drawing. Area 0 erases.
    /// </summary>
    public sealed class MaskStroke
    {
        private readonly RoomImages _images;
        private readonly Game _game;
        private readonly PaletteImage _mask;
        private readonly byte[] _before;
        private readonly double _scale;
        private Rectangle _changed;
        private bool _ended;

        private MaskStroke(Game game, RoomImages images, RoomAreaMaskType mask, AreaDrawMode tool, int area, Point at)
        {
            _game = game;
            _images = images;
            Mask = mask;
            Tool = tool;
            Area = area;
            _mask = images.MaskImage(mask);
            _before = (byte[])_mask.Indices.Clone();
            _scale = images.Room.GetMaskScale(mask);
            From = at;
            To = at;
        }

        public RoomAreaMaskType Mask { get; }

        public AreaDrawMode Tool { get; }

        /// <summary>
        /// The area drawn with; 0 erases.
        /// </summary>
        public int Area { get; }

        /// <summary>
        /// The first room point of a line or a rectangle, and the last of freehand.
        /// </summary>
        public Point From { get; private set; }

        /// <summary>
        /// The room point the stroke was moved to last.
        /// </summary>
        public Point To { get; private set; }

        /// <summary>
        /// Why a stroke on the layer's mask with the area is refused, as a status line says it; null when it is
        /// not: the layer is hidden or locked, the area's item is locked, the area is not one of the mask's, the
        /// mask's file is no palette PNG.
        /// </summary>
        public static string Refusal(RoomImages images, IRoomLayer layer, int area)
        {
            RoomAreaMaskType mask = layer.MaskToDraw;
            if (mask == RoomAreaMaskType.None)
            {
                return layer.DisplayName + " have no mask to draw on.";
            }
            if (!layer.Visible)
            {
                return layer.DisplayName + " are hidden: show the layer to draw on it.";
            }
            if (layer.Locked)
            {
                return layer.DisplayName + " are locked.";
            }
            int max = Room.GetMaskMaxColor(mask);
            if (area < 0 || area >= max)
            {
                return string.Format("{0} has no area {1}: its areas are 0 to {2}.", layer.DisplayName, area, max - 1);
            }
            DesignTimeProperties item;
            if (layer.DesignItems.TryGetValue(RoomLayers.ItemID(area), out item) && item.Locked)
            {
                return RoomLayers.AreaItemName(images.Room, mask, area) + " is locked.";
            }
            return images.MaskRefusal(mask);
        }

        /// <summary>
        /// Begins a stroke of the tool (not Select) with the area on the layer's mask at the room point; a fill
        /// draws at once, freehand its first point. Throws an AGSEditorException with the Refusal when it is
        /// refused, and draws nothing then.
        /// </summary>
        public static MaskStroke Begin(Game game, RoomImages images, IRoomLayer layer, AreaDrawMode tool, int area, Point at)
        {
            if (tool == AreaDrawMode.Select)
            {
                throw new ArgumentException("Select draws nothing: it picks an area (RoomImages.AreaAt).", nameof(tool));
            }
            string refusal = Refusal(images, layer, area);
            if (refusal != null)
            {
                throw new AGSEditorException(refusal);
            }
            var stroke = new MaskStroke(game, images, layer.MaskToDraw, tool, area, at);
            if (tool == AreaDrawMode.Fill)
            {
                stroke.Drawn(MaskDrawing.FillArea(stroke._mask.Indices, stroke._mask.Width, stroke._mask.Width,
                    stroke._mask.Height, area, at, stroke._scale));
            }
            else if (tool == AreaDrawMode.Freehand)
            {
                stroke.DrawLine(at, at);
            }
            return stroke;
        }

        /// <summary>
        /// Moves the stroke to the room point: freehand draws the line from the last point; line and rectangle
        /// take it as their end.
        /// </summary>
        public void MoveTo(Point at)
        {
            CheckNotEnded();
            if (Tool == AreaDrawMode.Freehand)
            {
                DrawLine(From, at);
                From = at;
            }
            To = at;
        }

        /// <summary>
        /// Ends the stroke: line and rectangle draw from From to To. The mask is put back as it was, and the
        /// command that makes the change is returned, for the caller to run on the stack; null when the stroke
        /// changed no pixel.
        /// </summary>
        public MaskChangeCommand Finish()
        {
            CheckNotEnded();
            if (Tool == AreaDrawMode.Line)
            {
                DrawLine(From, To);
            }
            else if (Tool == AreaDrawMode.Rectangle)
            {
                Drawn(MaskDrawing.FillRectangle(_mask.Indices, _mask.Width, _mask.Width, _mask.Height, Area, From, To, _scale));
            }
            byte[] after = (byte[])_mask.Indices.Clone();
            PutBack();
            if (_changed.IsEmpty)
            {
                return null;
            }
            string verb = Area == 0 ? "Erase on " : Tool == AreaDrawMode.Fill ? "Fill on " : "Draw on ";
            return MaskChangeCommand.Between(_game, _images.Room, Mask, _before, after, _changed,
                verb + MaskChangeCommand.MaskName(Mask) + " of room " + _images.Room.Number);
        }

        /// <summary>
        /// Ends the stroke without a change: the mask is put back as it was.
        /// </summary>
        public void Cancel()
        {
            CheckNotEnded();
            PutBack();
        }

        private void DrawLine(Point from, Point to)
        {
            Drawn(MaskDrawing.Line(_mask.Indices, _mask.Width, _mask.Width, _mask.Height, Area, from, to, _scale));
        }

        private void Drawn(Rectangle changed)
        {
            if (changed.IsEmpty)
            {
                return;
            }
            _changed = _changed.IsEmpty ? changed : Rectangle.Union(_changed, changed);
            _images.MarkShown(Mask);
        }

        private void PutBack()
        {
            _ended = true;
            if (!_changed.IsEmpty)
            {
                for (int y = _changed.Top; y < _changed.Bottom; ++y)
                {
                    Array.Copy(_before, y * _mask.Width + _changed.Left, _mask.Indices, y * _mask.Width + _changed.Left, _changed.Width);
                }
                _images.MarkShown(Mask);
            }
        }

        private void CheckNotEnded()
        {
            if (_ended)
            {
                throw new InvalidOperationException("The stroke has ended.");
            }
        }
    }
}
