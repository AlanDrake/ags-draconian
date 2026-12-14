using System;
using System.Collections.Generic;
using System.Drawing;

namespace AGS.Editor
{
    /// <summary>
    /// The drawing of a room's mask, for both editors: a line, a filled rectangle and a flood fill over the
    /// indices of an 8-bit image, a byte a pixel in rows of stride bytes, width by height, and its scaling to
    /// another size. A point of a drawing is in room coordinates and is scaled to the mask (scale:
    /// Room.GetMaskScale; a mask pixel is (int)(coordinate * scale)); what falls outside the mask is not drawn,
    /// never an error. Each drawing returns the rectangle of the mask's pixels whose value it changed, empty when
    /// it changed none.
    /// </summary>
    public static class MaskDrawing
    {
        /// <summary>
        /// Draws a line one mask pixel wide from p0 to p1, both ends included (Bresenham).
        /// </summary>
        public static Rectangle Line(byte[] pixels, int stride, int width, int height, int color, Point p0, Point p1, double scale = 1.0)
        {
            p0 = new Point((int)(p0.X * scale), (int)(p0.Y * scale));
            p1 = new Point((int)(p1.X * scale), (int)(p1.Y * scale));

            IEnumerable<Point> points;
            if (Math.Abs(p1.Y - p0.Y) < Math.Abs(p1.X - p0.X))
            {
                points = p0.X > p1.X ? BresenhamsLineLow(p1, p0) : BresenhamsLineLow(p0, p1);
            }
            else
            {
                points = p0.Y > p1.Y ? BresenhamsLineHigh(p1, p0) : BresenhamsLineHigh(p0, p1);
            }

            var changed = new ChangedPixels(pixels, stride, (byte)color);
            foreach (Point p in points)
            {
                if (p.X >= 0 && p.X < width && p.Y >= 0 && p.Y < height)
                {
                    changed.Set(p.X, p.Y);
                }
            }
            return changed.Bounds;
        }

        /// <summary>
        /// Fills the rectangle of the two corners, both included; its origin and its size are scaled each on its
        /// own, as the room pane has always drawn it.
        /// </summary>
        public static Rectangle FillRectangle(byte[] pixels, int stride, int width, int height, int color, Point p0, Point p1, double scale = 1.0)
        {
            Point origin = new Point(Math.Min(p0.X, p1.X), Math.Min(p0.Y, p1.Y));
            Point originScaled = new Point((int)(origin.X * scale), (int)(origin.Y * scale));

            Size size = new Size(Math.Abs(p0.X - p1.X), Math.Abs(p0.Y - p1.Y));
            Size sizeScaled = new Size((int)(size.Width * scale), (int)(size.Height * scale));

            var changed = new ChangedPixels(pixels, stride, (byte)color);
            int left = Math.Max(0, originScaled.X), right = Math.Min(width - 1, originScaled.X + sizeScaled.Width);
            int top = Math.Max(0, originScaled.Y), bottom = Math.Min(height - 1, originScaled.Y + sizeScaled.Height);
            for (int y = top; y <= bottom; y++)
            {
                for (int x = left; x <= right; x++)
                {
                    changed.Set(x, y);
                }
            }
            return changed.Bounds;
        }

        /// <summary>
        /// Fills the area of the value under the point, its pixels joined by their sides, with the color. A point
        /// outside the mask fills nothing.
        /// </summary>
        public static Rectangle FillArea(byte[] pixels, int stride, int width, int height, int color, Point position, double scale)
        {
            Point start = new Point((int)(position.X * scale), (int)(position.Y * scale));
            var changed = new ChangedPixels(pixels, stride, (byte)color);
            if (start.X < 0 || start.X >= width || start.Y < 0 || start.Y >= height)
            {
                return changed.Bounds;
            }
            byte initial = pixels[(start.Y * stride) + start.X];
            if (initial == (byte)color)
            {
                return changed.Bounds;
            }

            // A queue instead of recursion, which would overflow the stack
            Queue<Point> queue = new Queue<Point>();
            queue.Enqueue(start);
            while (queue.Count > 0)
            {
                Point p = queue.Dequeue();
                if (p.X >= 0 && p.X < width && p.Y >= 0 && p.Y < height && pixels[(p.Y * stride) + p.X] == initial)
                {
                    changed.Set(p.X, p.Y);
                    queue.Enqueue(new Point(p.X + 1, p.Y));
                    queue.Enqueue(new Point(p.X - 1, p.Y));
                    queue.Enqueue(new Point(p.X, p.Y + 1));
                    queue.Enqueue(new Point(p.X, p.Y - 1));
                }
            }
            return changed.Bounds;
        }

        /// <summary>
        /// Scales a mask to another size by the nearest pixel, as crmbuild scales a mask (ScaleMask in
        /// Tools/data/room_build.cpp: target pixel x takes source pixel x * width / targetWidth, in integers), so that a
        /// build does not scale it again: from the source's pixels (rows of sourceStride bytes) into the target's
        /// (rows of targetStride bytes, the padding left as it is).
        /// </summary>
        public static void Scale(byte[] source, int sourceStride, int width, int height, byte[] target, int targetStride,
            int targetWidth, int targetHeight)
        {
            Resize(source, sourceStride, width, height, target, targetStride, targetWidth, targetHeight, targetWidth, targetHeight, 0, 0);
        }

        /// <summary>
        /// Draws a mask into another of its own size (a room's new size): the source scaled by the nearest pixel to
        /// drawWidth by drawHeight (its own size: kept as it is), at x, y of the target; the target's pixels outside it
        /// are 0 (no area). Scale's rounding, so a mask scaled to the target's size is Scale's.
        /// </summary>
        public static void Resize(byte[] source, int sourceStride, int width, int height, byte[] target, int targetStride,
            int targetWidth, int targetHeight, int drawWidth, int drawHeight, int x, int y)
        {
            for (int ty = 0; ty < targetHeight; ++ty)
            {
                int sy = ty - y;
                int to = ty * targetStride;
                int from = sy >= 0 && sy < drawHeight ? (int)((long)sy * height / drawHeight) * sourceStride : -1;
                for (int tx = 0; tx < targetWidth; ++tx)
                {
                    int sx = tx - x;
                    target[to + tx] = from >= 0 && sx >= 0 && sx < drawWidth ? source[from + (int)((long)sx * width / drawWidth)] : (byte)0;
                }
            }
        }

        // Writes the color into pixels and keeps the bounds of those whose value it changed
        private struct ChangedPixels
        {
            private readonly byte[] _pixels;
            private readonly int _stride;
            private readonly byte _color;
            private int _left, _top, _right, _bottom;
            private bool _any;

            public ChangedPixels(byte[] pixels, int stride, byte color)
            {
                _pixels = pixels;
                _stride = stride;
                _color = color;
                _left = _top = _right = _bottom = 0;
                _any = false;
            }

            public void Set(int x, int y)
            {
                int i = (y * _stride) + x;
                if (_pixels[i] == _color)
                {
                    return;
                }
                _pixels[i] = _color;
                if (!_any)
                {
                    _left = _right = x;
                    _top = _bottom = y;
                    _any = true;
                    return;
                }
                _left = Math.Min(_left, x);
                _right = Math.Max(_right, x);
                _top = Math.Min(_top, y);
                _bottom = Math.Max(_bottom, y);
            }

            public Rectangle Bounds
            {
                get { return _any ? Rectangle.FromLTRB(_left, _top, _right + 1, _bottom + 1) : Rectangle.Empty; }
            }
        }

        private static IEnumerable<Point> BresenhamsLineLow(Point p0, Point p1)
        {
            Point delta = new Point(p1.X - p0.X, p1.Y - p0.Y);
            int yIncrement = 1;

            if (delta.Y < 0)
            {
                yIncrement = -1;
                delta.Y = -delta.Y;
            }

            int difference = (2 * delta.Y) - delta.X;

            for (Point p = p0; p.X <= p1.X; p.X++)
            {
                yield return p;

                if (difference >= 0)
                {
                    p.Y += yIncrement;
                    difference += 2 * (delta.Y - delta.X);
                }
                else
                {
                    difference += 2 * delta.Y;
                }
            }
        }

        private static IEnumerable<Point> BresenhamsLineHigh(Point p0, Point p1)
        {
            Point delta = new Point(p1.X - p0.X, p1.Y - p0.Y);
            int xIncrement = 1;

            if (delta.X < 0)
            {
                xIncrement = -1;
                delta.X = -delta.X;
            }

            int difference = (2 * delta.X) - delta.Y;

            for (Point p = p0; p.Y <= p1.Y; p.Y++)
            {
                yield return p;

                if (difference >= 0)
                {
                    p.X += xIncrement;
                    difference += 2 * (delta.X - delta.Y);
                }
                else
                {
                    difference += 2 * delta.X;
                }
            }
        }
    }
}
