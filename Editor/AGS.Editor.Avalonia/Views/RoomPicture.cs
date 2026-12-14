using System;
using System.Collections.Generic;
using System.Globalization;
using AGS.Editor.ViewModels;
using AGS.Types;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Media;
using Avalonia.Media.Imaging;
using Avalonia.VisualTree;

namespace AGS.Editor.Views
{
    /// <summary>
    /// A room's picture at its document's zoom, drawn in Render: the background shown, the mask of the visible
    /// mask layer over it (its other areas gray when the document greys them out, the selected one bright, at the
    /// document's transparency, scaled to the room by nearest neighbor), a line's or a rectangle's preview, the selected
    /// walk-behind's baseline, the hotspots' walk-to points, and the outlines of the visible edges, objects and characters
    /// with their names (the selected one brighter, a locked selected one crossed). The middle button drags the picture
    /// inside its ScrollViewer; the other buttons, the pointer's moves and the keys go to the document in room
    /// coordinates, and the right button opens the document's menu at its point.
    /// </summary>
    public sealed class RoomPicture : Control
    {
        private static readonly IPen EdgePen = new Pen(Brushes.Yellow, 1);
        private static readonly IPen ObjectPen = new Pen(Brushes.Cyan, 1);
        private static readonly IPen CharacterPen = new Pen(Brushes.Magenta, 1);
        private static readonly IPen SelectedPen = new Pen(Brushes.White, 2);
        private static readonly IPen PreviewPen = new Pen(Brushes.White, 1);
        private static readonly IPen BaselinePen = new Pen(Brushes.Yellow, 2, new DashStyle(new double[] { 4, 3 }, 0));
        private static readonly IPen WalkToPen = new Pen(Brushes.Red, 2);
        private static readonly IBrush NameBackground = new SolidColorBrush(Color.FromArgb(160, 0, 0, 0));
        private const double NAME_SIZE = 11;

        private readonly Dictionary<int, KeyValuePair<byte[], Bitmap>> _backgrounds = new Dictionary<int, KeyValuePair<byte[], Bitmap>>();
        private RoomDocumentViewModel _document;
        private Bitmap _mask;
        private RoomAreaMaskType _maskType;
        private int _maskArea = -1;
        private PaletteImage _maskImage;
        private int _maskVersion;
        private bool _maskGreyOut;
        private Point? _panStart;
        private Vector _panOffset;

        public RoomPicture()
        {
            RenderOptions.SetBitmapInterpolationMode(this, Avalonia.Media.Imaging.BitmapInterpolationMode.None);
            ClipToBounds = true;
            Focusable = true;
        }

        public static readonly DirectProperty<RoomPicture, RoomDocumentViewModel> DocumentProperty =
            AvaloniaProperty.RegisterDirect<RoomPicture, RoomDocumentViewModel>(nameof(Document), picture => picture.Document,
                (picture, document) => picture.Document = document);

        /// <summary>
        /// The room document drawn; the view binds it to its DataContext.
        /// </summary>
        public RoomDocumentViewModel Document
        {
            get { return _document; }
            set
            {
                RoomDocumentViewModel old = _document;
                if (!SetAndRaise(DocumentProperty, ref _document, value))
                {
                    return;
                }
                if (old != null)
                {
                    old.PictureChanged -= DocumentPictureChanged;
                }
                _backgrounds.Clear();
                _mask = null;
                if (_document != null)
                {
                    _document.PictureChanged += DocumentPictureChanged;
                }
                InvalidateMeasure();
                InvalidateVisual();
            }
        }

        private void DocumentPictureChanged(object sender, EventArgs e)
        {
            InvalidateMeasure();
            InvalidateVisual();
        }

        protected override Size MeasureOverride(Size availableSize)
        {
            if (_document == null)
            {
                return new Size();
            }
            return new Size(_document.Room.Width * _document.Scale, _document.Room.Height * _document.Scale);
        }

        public override void Render(DrawingContext context)
        {
            if (_document == null)
            {
                return;
            }
            double scale = _document.Scale;
            Room room = _document.Room;
            var roomRect = new Rect(0, 0, room.Width * scale, room.Height * scale);
            context.FillRectangle(Brushes.Black, roomRect);

            Bitmap background = BackgroundPicture(_document.BackgroundNumber);
            if (background != null)
            {
                context.DrawImage(background, new Rect(0, 0, background.PixelSize.Width * scale, background.PixelSize.Height * scale));
            }

            Bitmap mask = MaskPicture();
            if (mask != null)
            {
                using (context.PushOpacity(RoomMaskColors.Alpha(_document.MaskTransparency)))
                {
                    context.DrawImage(mask, roomRect);
                }
            }

            var preview = _document.StrokePreview;
            if (preview != null)
            {
                // the line from its first point's pixel to the last's; the rectangle over both corners' pixels
                var first = new Point((preview.Item2.X + 0.5) * scale, (preview.Item2.Y + 0.5) * scale);
                var last = new Point((preview.Item3.X + 0.5) * scale, (preview.Item3.Y + 0.5) * scale);
                if (preview.Item1 == AreaDrawMode.Line)
                {
                    context.DrawLine(PreviewPen, first, last);
                }
                else
                {
                    context.DrawRectangle(null, PreviewPen, new Rect(first, last));
                }
            }

            int? baseline = _document.ShownBaseline;
            if (baseline.HasValue)
            {
                double y = (baseline.Value + 0.5) * scale;
                context.DrawLine(BaselinePen, new Point(0, y), new Point(roomRect.Width, y));
            }

            foreach (KeyValuePair<int, System.Drawing.Point> walkTo in _document.WalkToPoints)
            {
                var at = new Point((walkTo.Value.X + 0.5) * scale, (walkTo.Value.Y + 0.5) * scale);
                context.DrawLine(WalkToPen, new Point(at.X - 4, at.Y - 4), new Point(at.X + 4, at.Y + 4));
                context.DrawLine(WalkToPen, new Point(at.X - 4, at.Y + 4), new Point(at.X + 4, at.Y - 4));
                var number = new FormattedText(walkTo.Key.ToString(CultureInfo.InvariantCulture), CultureInfo.CurrentCulture,
                    FlowDirection.LeftToRight, Typeface.Default, NAME_SIZE, WalkToPen.Brush);
                context.DrawText(number, new Point(at.X + 5, at.Y - number.Height));
            }

            foreach (RoomOutline outline in _document.Outlines())
            {
                if (outline.Layer == "Edges")
                {
                    // a line through the middle of the edge's pixels
                    var from = new Point((outline.Bounds.X + 0.5) * scale, (outline.Bounds.Y + 0.5) * scale);
                    var to = outline.Bounds.Width > outline.Bounds.Height
                        ? new Point(outline.Bounds.Right * scale, from.Y) : new Point(from.X, outline.Bounds.Bottom * scale);
                    context.DrawLine(outline.Selected ? SelectedPen : EdgePen, from, to);
                }
                else
                {
                    IPen pen = outline.Layer == "Characters" ? CharacterPen : ObjectPen;
                    var rect = new Rect(outline.Bounds.X * scale + 0.5, outline.Bounds.Y * scale + 0.5,
                        Math.Max(0, outline.Bounds.Width * scale - 1), Math.Max(0, outline.Bounds.Height * scale - 1));
                    context.DrawRectangle(null, outline.Selected ? SelectedPen : pen, rect);
                    if (outline.Selected && outline.Locked)
                    {
                        context.DrawLine(SelectedPen, rect.TopLeft, rect.BottomRight);
                        context.DrawLine(SelectedPen, rect.TopRight, rect.BottomLeft);
                    }
                    var text = new FormattedText(outline.Name, CultureInfo.CurrentCulture, FlowDirection.LeftToRight,
                        Typeface.Default, NAME_SIZE, pen.Brush);
                    // above the outline, kept inside the picture
                    var at = new Point(Math.Clamp(rect.X, 0, Math.Max(0, roomRect.Width - text.Width)),
                        Math.Clamp(rect.Y - text.Height, 0, Math.Max(0, roomRect.Height - text.Height)));
                    context.FillRectangle(NameBackground, new Rect(at, new Size(text.Width, text.Height)));
                    context.DrawText(text, at);
                }
            }
        }

        private Bitmap BackgroundPicture(int number)
        {
            // made again when a command gave the background other bytes
            byte[] bytes = _document.Images.BackgroundBytes(number);
            KeyValuePair<byte[], Bitmap> picture;
            if (!_backgrounds.TryGetValue(number, out picture) || picture.Key != bytes)
            {
                picture = new KeyValuePair<byte[], Bitmap>(bytes, RoomBitmaps.Background(_document.Room, _document.Game, number));
                _backgrounds[number] = picture;
            }
            return picture.Value;
        }

        // The shown mask in the gray-out colors, made again when the mask, its indices (RoomImages.MaskVersion) or the
        // selected area change
        private Bitmap MaskPicture()
        {
            RoomAreaMaskType type = _document.ShownMask;
            PaletteImage image = type != RoomAreaMaskType.None ? _document.Images.MaskImage(type) : null;
            if (image == null)
            {
                return null;
            }
            int area = _document.SelectedArea;
            int version = _document.Images.MaskVersion(type);
            if (_mask == null || _maskType != type || _maskArea != area || _maskImage != image || _maskVersion != version ||
                _maskGreyOut != _document.GreyOut)
            {
                _mask = RoomBitmaps.FromIndices(image, RoomMaskColors.Of(image.Palette, _document.Game.Palette, area, _document.GreyOut));
                _maskGreyOut = _document.GreyOut;
                _maskType = type;
                _maskArea = area;
                _maskImage = image;
                _maskVersion = version;
            }
            return _mask;
        }

        // The room point of a point of the picture: each room pixel is scale picture pixels
        private System.Drawing.Point RoomPoint(Point at)
        {
            double scale = _document.Scale;
            return new System.Drawing.Point((int)Math.Floor(at.X / scale), (int)Math.Floor(at.Y / scale));
        }

        private static MouseButton ButtonOf(PointerUpdateKind kind)
        {
            switch (kind)
            {
                case PointerUpdateKind.LeftButtonPressed:
                case PointerUpdateKind.LeftButtonReleased:
                    return MouseButton.Left;
                case PointerUpdateKind.RightButtonPressed:
                case PointerUpdateKind.RightButtonReleased:
                    return MouseButton.Right;
                case PointerUpdateKind.MiddleButtonPressed:
                case PointerUpdateKind.MiddleButtonReleased:
                    return MouseButton.Middle;
                default:
                    return MouseButton.None;
            }
        }

        protected override void OnPointerPressed(PointerPressedEventArgs e)
        {
            base.OnPointerPressed(e);
            ScrollViewer viewer = this.FindAncestorOfType<ScrollViewer>();
            PointerPoint point = e.GetCurrentPoint(this);
            if (viewer != null && point.Properties.IsMiddleButtonPressed)
            {
                _panStart = e.GetPosition(viewer);
                _panOffset = viewer.Offset;
                e.Pointer.Capture(this);
                e.Handled = true;
                return;
            }
            if (_document != null)
            {
                Focus();
                e.Pointer.Capture(this);
                _document.PointerPressed(RoomPoint(point.Position), ButtonOf(point.Properties.PointerUpdateKind), e.KeyModifiers);
                e.Handled = true;
            }
        }

        protected override void OnPointerMoved(PointerEventArgs e)
        {
            base.OnPointerMoved(e);
            ScrollViewer viewer = this.FindAncestorOfType<ScrollViewer>();
            if (_panStart.HasValue && viewer != null)
            {
                Point now = e.GetPosition(viewer);
                viewer.Offset = new Vector(_panOffset.X - (now.X - _panStart.Value.X), _panOffset.Y - (now.Y - _panStart.Value.Y));
                return;
            }
            _document?.PointerMoved(RoomPoint(e.GetPosition(this)));
        }

        protected override void OnPointerReleased(PointerReleasedEventArgs e)
        {
            base.OnPointerReleased(e);
            e.Pointer.Capture(null);
            if (_panStart.HasValue)
            {
                _panStart = null;
                return;
            }
            if (_document == null)
            {
                return;
            }
            System.Drawing.Point at = RoomPoint(e.GetPosition(this));
            MouseButton button = ButtonOf(e.GetCurrentPoint(this).Properties.PointerUpdateKind);
            _document.PointerReleased(at, button);
            if (button == MouseButton.Right)
            {
                ShowMenu(_document.MenuAt(at));
            }
            e.Handled = true;
        }

        protected override void OnKeyDown(KeyEventArgs e)
        {
            base.OnKeyDown(e);
            if (_document != null && !e.Handled && _document.KeyPressed(e.Key, e.KeyModifiers))
            {
                e.Handled = true;
            }
        }

        // The document's menu at the pointer: an item an entry, a separator where it has one
        private void ShowMenu(IReadOnlyList<TreeMenuEntry> entries)
        {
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
                Action run = entry.Run;
                item.Click += (sender, args) => run();
                menu.Items.Add(item);
            }
            menu.Open(this);
        }
    }
}
