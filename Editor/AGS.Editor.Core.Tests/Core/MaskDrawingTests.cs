using System.Drawing;
using System.Linq;
using NUnit.Framework;

namespace AGS.Editor
{
    /// <summary>
    /// The core's mask drawing (MaskDrawing) on small masks with padded rows, against pixels written by hand: what
    /// each function draws, the rectangle of the pixels whose value it changed (empty when none), and a fill that
    /// starts outside the mask, which fills nothing. MaskDrawingGdiTests compares the same functions with the
    /// WinForms editor's IndexedGraphics.
    /// </summary>
    [TestFixture]
    public class MaskDrawingTests
    {
        // 6 by 4 in rows of 8 bytes; the padding holds 99, which no drawing may touch
        private const int WIDTH = 6, HEIGHT = 4, STRIDE = 8;

        private static byte[] Mask(params string[] rows)
        {
            byte[] pixels = Enumerable.Repeat((byte)99, STRIDE * HEIGHT).ToArray();
            for (int y = 0; y < HEIGHT; ++y)
            {
                for (int x = 0; x < WIDTH; ++x)
                {
                    pixels[y * STRIDE + x] = (byte)(rows[y][x] - '0');
                }
            }
            return pixels;
        }

        private static readonly string[] Empty = { "000000", "000000", "000000", "000000" };

        [Test]
        public void ALineDrawsItsPixelsAndGivesTheirRectangle()
        {
            byte[] pixels = Mask(Empty);
            Rectangle changed = MaskDrawing.Line(pixels, STRIDE, WIDTH, HEIGHT, 3, new Point(0, 0), new Point(5, 2));
            Assert.That(pixels, Is.EqualTo(Mask("330000", "003300", "000033", "000000")));
            Assert.That(changed, Is.EqualTo(new Rectangle(0, 0, 6, 3)));

            // Drawn again: nothing changes
            Assert.That(MaskDrawing.Line(pixels, STRIDE, WIDTH, HEIGHT, 3, new Point(0, 0), new Point(5, 2)), Is.EqualTo(Rectangle.Empty));
        }

        [Test]
        public void AScaledLineAndItsEndsOutsideTheMask()
        {
            byte[] pixels = Mask(Empty);
            // Room coordinates at mask scale 1/2: (-4, 3) to (20, 3) is the row 1 from -2 to 10
            Rectangle changed = MaskDrawing.Line(pixels, STRIDE, WIDTH, HEIGHT, 1, new Point(-4, 3), new Point(20, 3), 0.5);
            Assert.That(pixels, Is.EqualTo(Mask("000000", "111111", "000000", "000000")));
            Assert.That(changed, Is.EqualTo(new Rectangle(0, 1, 6, 1)));
            Assert.That(MaskDrawing.Line(pixels, STRIDE, WIDTH, HEIGHT, 1, new Point(-9, -9), new Point(-1, -1)), Is.EqualTo(Rectangle.Empty));
        }

        [Test]
        public void ARectangleIsFilledToBothCornersAndClipped()
        {
            byte[] pixels = Mask(Empty);
            Rectangle changed = MaskDrawing.FillRectangle(pixels, STRIDE, WIDTH, HEIGHT, 2, new Point(4, 3), new Point(1, 1));
            Assert.That(pixels, Is.EqualTo(Mask("000000", "022220", "022220", "022220")));
            Assert.That(changed, Is.EqualTo(new Rectangle(1, 1, 4, 3)));

            changed = MaskDrawing.FillRectangle(pixels, STRIDE, WIDTH, HEIGHT, 5, new Point(9, -3), new Point(4, 0));
            Assert.That(pixels, Is.EqualTo(Mask("000055", "022220", "022220", "022220")));
            Assert.That(changed, Is.EqualTo(new Rectangle(4, 0, 2, 1)));
        }

        // The origin and the size are scaled each on its own: (1, 1) to (4, 4) at 1/2 is the origin (0, 0) and the size 1
        [Test]
        public void AScaledRectangleScalesItsOriginAndItsSize()
        {
            byte[] pixels = Mask(Empty);
            MaskDrawing.FillRectangle(pixels, STRIDE, WIDTH, HEIGHT, 7, new Point(1, 1), new Point(4, 4), 0.5);
            Assert.That(pixels, Is.EqualTo(Mask("770000", "770000", "000000", "000000")));
        }

        [Test]
        public void AFillTakesTheAreaJoinedBySides()
        {
            byte[] pixels = Mask("110000", "010110", "011010", "000011");
            Rectangle changed = MaskDrawing.FillArea(pixels, STRIDE, WIDTH, HEIGHT, 4, new Point(1, 2), 1.0);
            Assert.That(pixels, Is.EqualTo(Mask("440000", "040110", "044010", "000011")), "the corner does not join");
            Assert.That(changed, Is.EqualTo(new Rectangle(0, 0, 3, 3)));

            Assert.That(MaskDrawing.FillArea(pixels, STRIDE, WIDTH, HEIGHT, 4, new Point(0, 0), 1.0), Is.EqualTo(Rectangle.Empty), "the same value");
        }

        // A mask drawn into a canvas of another size: kept at an offset (the rest no area), or scaled and offset; the
        // canvas's padding left alone
        [Test]
        public void AResizeKeepsOrScalesTheMaskAtAnOffset()
        {
            byte[] source = Mask("123000", "456000", "000000", "000000");
            byte[] kept = Enumerable.Repeat((byte)99, STRIDE * HEIGHT).ToArray();
            MaskDrawing.Resize(source, STRIDE, 3, 2, kept, STRIDE, WIDTH, HEIGHT, 3, 2, 2, 1);
            Assert.That(kept, Is.EqualTo(Mask("000000", "001230", "004560", "000000")));

            byte[] scaled = Enumerable.Repeat((byte)99, STRIDE * HEIGHT).ToArray();
            MaskDrawing.Resize(source, STRIDE, 3, 2, scaled, STRIDE, WIDTH, HEIGHT, 6, 4, 0, 0);
            Assert.That(scaled, Is.EqualTo(Mask("112233", "112233", "445566", "445566")));
            byte[] byScale = Enumerable.Repeat((byte)99, STRIDE * HEIGHT).ToArray();
            MaskDrawing.Scale(source, STRIDE, 3, 2, byScale, STRIDE, WIDTH, HEIGHT);
            Assert.That(byScale, Is.EqualTo(scaled));
        }

        [Test]
        public void AFillThatStartsOutsideTheMaskFillsNothing()
        {
            byte[] pixels = Mask(Empty);
            foreach (Point start in new[] { new Point(-1, 0), new Point(6, 0), new Point(0, 4), new Point(12, 2), new Point(2, -1) })
            {
                Assert.That(MaskDrawing.FillArea(pixels, STRIDE, WIDTH, HEIGHT, 1, start, 1.0), Is.EqualTo(Rectangle.Empty), start.ToString());
            }
            // At 1/2, the room point (11, 7) is the mask's last pixel; (12, 7) is outside
            Assert.That(MaskDrawing.FillArea(pixels, STRIDE, WIDTH, HEIGHT, 1, new Point(12, 7), 0.5), Is.EqualTo(Rectangle.Empty));
            Assert.That(pixels, Is.EqualTo(Mask(Empty)));
            Assert.That(MaskDrawing.FillArea(pixels, STRIDE, WIDTH, HEIGHT, 1, new Point(11, 7), 0.5), Is.EqualTo(new Rectangle(0, 0, 6, 4)));
        }
    }
}
