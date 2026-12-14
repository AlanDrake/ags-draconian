using System;
using System.Collections.Generic;
using System.Drawing;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// The drawing of a room's mask, for both editors: a line, a filled rectangle and a flood fill over the
    /// indices of an 8-bit image, a byte a pixel in rows of stride bytes, width by height. A point is in room
    /// coordinates and is scaled to the mask (scale: Room.GetMaskScale).
    /// </summary>
    public static class MaskDrawing
    {
        /// <summary>
        /// Draws a line.
        /// </summary>
        /// <param name="color">The color index of the line.</param>
        /// <param name="p0">The starting point for the line.</param>
        /// <param name="p1">The end point for the line.</param>
        /// <param name="scale">Adjust coordinates for the input scale.</param>
        public static void Line(byte[] pixels, int stride, int width, int height, int color, Point p0, Point p1, double scale = 1.0)
        {
            p0 = new Point((int)(p0.X * scale), (int)(p0.Y * scale));
            p1 = new Point((int)(p1.X * scale), (int)(p1.Y * scale));

            IEnumerable<Point> points;
            if (Math.Abs(p1.Y - p0.Y) < Math.Abs(p1.X - p0.X))
                points = p0.X > p1.X
                    ? BresenhamsLineLow(p1, p0)
                    : BresenhamsLineLow(p0, p1);
            else
                points = p0.Y > p1.Y
                    ? BresenhamsLineHigh(p1, p0)
                    : BresenhamsLineHigh(p0, p1);

            byte colorAsByte = (byte)color;

            foreach (int i in points.Where(p => Intersects(width, height, p)).Select(p => (stride * p.Y) + p.X))
                pixels[i] = colorAsByte;
        }

        /// <summary>
        /// Draws a rectangle.
        /// </summary>
        /// <param name="color">The color index of the line.</param>
        /// <param name="p0">The starting point for the line.</param>
        /// <param name="p1">The end point for the line.</param>
        /// <param name="scale">Adjust coordinates for the input scale.</param>
        public static void FillRectangle(byte[] pixels, int stride, int width, int height, int color, Point p0, Point p1, double scale = 1.0)
        {
            Point origin = new Point(Math.Min(p0.X, p1.X), Math.Min(p0.Y, p1.Y));
            Point originScaled = new Point((int)(origin.X * scale), (int)(origin.Y * scale));

            Size size = new Size(Math.Abs(p0.X - p1.X), Math.Abs(p0.Y - p1.Y));
            Size sizeScaled = new Size((int)(size.Width * scale), (int)(size.Height * scale));

            byte colorAsByte = (byte)color;
            IEnumerable<Point> points = CalculatRecanglePixels(originScaled, sizeScaled);

            foreach (int i in points.Where(p => Intersects(width, height, p)).Select(p => (stride * p.Y) + p.X))
                pixels[i] = colorAsByte;
        }

        /// <summary>
        /// Fills the area with the target color
        /// </summary>
        /// <param name="color">The color to use for the filling.</param>
        /// <param name="position">The position we want to fill from.</param>
        /// <param name="scale">Adjust coordinates for the input scale.</param>
        public static void FillArea(byte[] pixels, int stride, int width, int height, int color, Point position, double scale)
        {
            Point positionScaled = new Point((int)(position.X * scale), (int)(position.Y * scale));
            FloodFillImage(pixels, stride, positionScaled, new Size(width, height), pixels[(positionScaled.Y * stride) + positionScaled.X], (byte)color);
        }

        private static bool Intersects(int width, int height, Point position)
        {
            return position.X >= 0 && position.X < width && position.Y >= 0 && position.Y < height;
        }

        private static IEnumerable<Point> CalculatRecanglePixels(Point origin, Size size)
        {
            for (int y = origin.Y; y <= origin.Y + size.Height; y++)
                for (int x = origin.X; x <= origin.X + size.Width; x++)
                    yield return new Point(x, y);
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
                    difference += 2 * delta.Y;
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
                    difference += 2 * delta.X;
            }
        }

        /// <summary>
        /// Flood fill algorithm with for-loop instead of recursion to avoid stack overflow issues.
        /// </summary>
        /// <param name="image">The raw byte array of the image.</param>
        /// <param name="paddedWidth">The padded width of the image.</param>
        /// <param name="position">The starting position for the fill.</param>
        /// <param name="size">The dimensions of the image.</param>
        /// <param name="initial">The color of the starting position.</param>
        /// <param name="replacement">The color to replace the pixels with.</param>
        private static void FloodFillImage(byte[] image, int paddedWidth, Point position, Size size, byte initial, byte replacement)
        {
            if  (initial == replacement)
                return;

            Queue<Point> queue = new Queue<Point>();
            queue.Enqueue(position);

            while (queue.Any())
            {
                position = queue.Dequeue();

                if (position.X >= 0 && position.X < size.Width && position.Y >= 0 && position.Y < size.Height)
                {
                    int i = (position.Y * paddedWidth) + position.X;

                    if (image[i] == initial)
                    {
                        image[i] = replacement;

                        queue.Enqueue(new Point(position.X + 1, position.Y));
                        queue.Enqueue(new Point(position.X - 1, position.Y));
                        queue.Enqueue(new Point(position.X, position.Y + 1));
                        queue.Enqueue(new Point(position.X, position.Y - 1));
                    }
                }
            }
        }
    }
}
