using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Imaging;
using NUnit.Framework;

namespace AGS.Editor
{
    /// <summary>
    /// The core's mask drawing (MaskDrawing) against the WinForms editor's IndexedGraphics on an 8-bit Bitmap,
    /// whose rows are padded to four bytes: the same lines (the eight octants, a point, ends outside the mask),
    /// rectangles (given by either pair of corners, outside the mask in part) and fills give the same indices, at
    /// the mask scales of the resolutions 1 to 4. And ScaleIndexed gives the core's scaling (MaskDrawing.Scale).
    /// </summary>
    [TestFixture]
    public class MaskDrawingGdiTests
    {
        // A mask of an odd width, so that its rows have padding
        private const int WIDTH = 23, HEIGHT = 17;
        private static readonly double[] Scales = { 1.0, 1.0 / 2, 1.0 / 3, 1.0 / 4 };

        // Regions of a few values, for the fills
        private static byte Pattern(int x, int y)
        {
            return (byte)((x / 5 + y / 4) % 3 + ((x * 7 + y * 3) % 11 == 0 ? 5 : 0));
        }

        private static Bitmap PatternBitmap()
        {
            var bitmap = new Bitmap(WIDTH, HEIGHT, PixelFormat.Format8bppIndexed);
            int stride = bitmap.GetStride();
            byte[] raw = new byte[stride * HEIGHT];
            for (int y = 0; y < HEIGHT; ++y)
            {
                for (int x = 0; x < WIDTH; ++x)
                {
                    raw[y * stride + x] = Pattern(x, y);
                }
            }
            bitmap.SetRawData(raw);
            return bitmap;
        }

        // Each case draws through IndexedGraphics and through the core on a copy of the bitmap's bytes
        private static void Compare(string what, Action<IndexedGraphics> gdi, Action<byte[], int> core)
        {
            using (Bitmap bitmap = PatternBitmap())
            {
                int stride = bitmap.GetStride();
                byte[] expected = bitmap.GetRawData();
                core(expected, stride);
                using (IndexedGraphics graphics = IndexedGraphics.FromBitmap(bitmap))
                {
                    gdi(graphics);
                }
                Assert.That(bitmap.GetRawData(), Is.EqualTo(expected), what);
            }
        }

        // Points in room coordinates: a mask pixel times the scale's inverse, and an offset in mask pixels
        private static Point Room(double scale, int maskX, int maskY)
        {
            return new Point((int)Math.Round(maskX / scale), (int)Math.Round(maskY / scale));
        }

        private static IEnumerable<Point[]> Lines(double scale)
        {
            int cx = WIDTH / 2, cy = HEIGHT / 2;
            int[][] octants =
            {
                new[] { 10, 3 }, new[] { 3, 10 }, new[] { -3, 10 }, new[] { -10, 3 },
                new[] { -10, -3 }, new[] { -3, -10 }, new[] { 3, -10 }, new[] { 10, -3 },
                new[] { 9, 0 }, new[] { 0, 7 }, new[] { 6, 6 }, new[] { -6, 6 },
            };
            foreach (int[] d in octants)
            {
                yield return new[] { Room(scale, cx, cy), Room(scale, cx + d[0], cy + d[1]) };
            }
            yield return new[] { Room(scale, 4, 5), Room(scale, 4, 5) };
            yield return new[] { Room(scale, -5, -5), Room(scale, WIDTH + 5, HEIGHT / 2) };
            yield return new[] { Room(scale, WIDTH / 2, -10), Room(scale, WIDTH / 2 + 3, HEIGHT + 20) };
            yield return new[] { Room(scale, WIDTH - 1, HEIGHT - 1), Room(scale, WIDTH + 7, HEIGHT + 2) };
            // odd room coordinates, which the scale truncates
            yield return new[] { new Point(3, 7), new Point(29, 13) };
        }

        private static IEnumerable<Point[]> Rectangles(double scale)
        {
            yield return new[] { Room(scale, 2, 3), Room(scale, 9, 11) };
            yield return new[] { Room(scale, 9, 11), Room(scale, 2, 3) };
            yield return new[] { Room(scale, 9, 3), Room(scale, 2, 11) };
            yield return new[] { Room(scale, 2, 11), Room(scale, 9, 3) };
            yield return new[] { Room(scale, 6, 6), Room(scale, 6, 6) };
            yield return new[] { Room(scale, -4, 10), Room(scale, WIDTH + 3, HEIGHT + 5) };
            yield return new[] { new Point(3, 7), new Point(30, 14) };
        }

        [Test]
        public void LinesAreTheSame([ValueSource(nameof(Scales))] double scale)
        {
            foreach (Point[] line in Lines(scale))
            {
                foreach (int color in new[] { 0, 1, 7 })
                {
                    Compare("line " + line[0] + " to " + line[1] + " in " + color,
                        g => g.DrawLine(color, line[0], line[1], scale),
                        (pixels, stride) => MaskDrawing.Line(pixels, stride, WIDTH, HEIGHT, color, line[0], line[1], scale));
                }
            }
        }

        [Test]
        public void RectanglesAreTheSame([ValueSource(nameof(Scales))] double scale)
        {
            foreach (Point[] rect in Rectangles(scale))
            {
                Compare("rectangle " + rect[0] + " to " + rect[1],
                    g => g.FillRectangle(4, rect[0], rect[1], scale),
                    (pixels, stride) => MaskDrawing.FillRectangle(pixels, stride, WIDTH, HEIGHT, 4, rect[0], rect[1], scale));
            }
        }

        // The WinForms editor's mask scaling (a new mask resolution) is the core's, through padded rows both ways
        [TestCase(11, 8)]
        [TestCase(46, 34)]
        [TestCase(7, 17)]
        public void ScaleIndexedIsTheCoresScale(int width, int height)
        {
            using (Bitmap bitmap = PatternBitmap())
            using (Bitmap scaled = bitmap.ScaleIndexed(width, height))
            {
                int stride = scaled.GetStride();
                byte[] expected = new byte[stride * height];
                MaskDrawing.Scale(bitmap.GetRawData(), bitmap.GetStride(), WIDTH, HEIGHT, expected, stride, width, height);
                Assert.That(scaled.GetRawData(), Is.EqualTo(expected));
                Assert.That(scaled.GetRawData()[(height - 1) * stride + width - 1], Is.EqualTo(Pattern((width - 1) * WIDTH / width, (height - 1) * HEIGHT / height)));
            }
        }

        [Test]
        public void FillsAreTheSame([ValueSource(nameof(Scales))] double scale)
        {
            for (int y = 0; y < HEIGHT; y += 3)
            {
                for (int x = 0; x < WIDTH; x += 4)
                {
                    Point at = Room(scale, x, y);
                    foreach (int color in new[] { 0, 2, 9 })
                    {
                        Compare("fill at " + at + " with " + color,
                            g => g.FillArea(color, at, scale),
                            (pixels, stride) => MaskDrawing.FillArea(pixels, stride, WIDTH, HEIGHT, color, at, scale));
                    }
                }
            }
        }
    }
}
