using System;
using System.Drawing;
using System.Drawing.Imaging;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using NUnit.Framework;

namespace AGS.Editor
{
    /// <summary>
    /// The core's reader of palette PNGs (PaletteImage) against GDI+, which the WinForms editor reads room images
    /// with: the same size, indices and palette. On files made in the test (each bit depth, the five filters, a
    /// tRNS chunk) and on a mask that GDI+ writes, as the editor saves a room's mask (Bitmap.Save as PNG). And the
    /// core's writers against GDI+: a palette image and a true color image that they write read as GDI+ reads them.
    /// </summary>
    [TestFixture]
    public class PaletteImageGdiTests
    {
        private string _dir;

        [SetUp]
        public void SetUp()
        {
            _dir = Path.Combine(Path.GetTempPath(), "ags-palette-gdi-test-" + Path.GetRandomFileName());
            Directory.CreateDirectory(_dir);
        }

        [TearDown]
        public void TearDown()
        {
            Directory.Delete(_dir, true);
        }

        // Compares what the core reads from the file with what GDI+ reads: the size; each pixel's color as GDI+
        // gives it and the palette's color of the core's index, with the tRNS alpha; and the indices themselves
        // where GDI+ gives an indexed bitmap. Returns GDI+'s pixel format.
        private static PixelFormat CompareWithGdi(string file)
        {
            PaletteImage image = PaletteImage.Read(file);
            using (var bitmap = new Bitmap(file))
            {
                Assert.That(bitmap.Width, Is.EqualTo(image.Width));
                Assert.That(bitmap.Height, Is.EqualTo(image.Height));
                for (int y = 0; y < image.Height; ++y)
                {
                    for (int x = 0; x < image.Width; ++x)
                    {
                        int index = image.Indices[y * image.Width + x];
                        int alpha = image.Transparency != null && index < image.Transparency.Length ? image.Transparency[index] : 255;
                        Color expected = Color.FromArgb(alpha, image.Palette[index]);
                        Assert.That(bitmap.GetPixel(x, y).ToArgb(), Is.EqualTo(expected.ToArgb()), "pixel {0}, {1}", x, y);
                    }
                }
                int bits = bitmap.PixelFormat == PixelFormat.Format8bppIndexed ? 8 :
                    bitmap.PixelFormat == PixelFormat.Format4bppIndexed ? 4 :
                    bitmap.PixelFormat == PixelFormat.Format1bppIndexed ? 1 : 0;
                if (bits > 0)
                {
                    Assert.That(GdiIndices(bitmap, bits), Is.EqualTo(image.Indices));
                    Color[] gdiPalette = bitmap.Palette.Entries;
                    for (int i = 0; i < Math.Min(gdiPalette.Length, image.Palette.Length); ++i)
                    {
                        Assert.That(Color.FromArgb(255, gdiPalette[i]), Is.EqualTo(image.Palette[i]), "palette entry {0}", i);
                    }
                }
                return bitmap.PixelFormat;
            }
        }

        private static byte[] GdiIndices(Bitmap bitmap, int bits)
        {
            var rect = new Rectangle(0, 0, bitmap.Width, bitmap.Height);
            BitmapData data = bitmap.LockBits(rect, ImageLockMode.ReadOnly, bitmap.PixelFormat);
            try
            {
                byte[] rows = new byte[data.Stride * bitmap.Height];
                Marshal.Copy(data.Scan0, rows, 0, rows.Length);
                byte[] indices = new byte[bitmap.Width * bitmap.Height];
                int perByte = 8 / bits;
                for (int y = 0; y < bitmap.Height; ++y)
                {
                    for (int x = 0; x < bitmap.Width; ++x)
                    {
                        int shift = 8 - bits * (x % perByte + 1);
                        indices[y * bitmap.Width + x] = (byte)((rows[y * data.Stride + x / perByte] >> shift) & ((1 << bits) - 1));
                    }
                }
                return indices;
            }
            finally
            {
                bitmap.UnlockBits(data);
            }
        }

        [Test]
        public void EachBitDepthReadsAsGdiReadsIt([Values(1, 2, 4, 8)] int bitDepth)
        {
            const int width = 21, height = 9;
            var random = new Random(bitDepth);
            byte[] indices = Enumerable.Range(0, width * height).Select(i => (byte)random.Next(1 << bitDepth)).ToArray();
            string file = Path.Combine(_dir, bitDepth + ".png");
            File.WriteAllBytes(file, PngFiles.Palette(width, height, bitDepth, indices, PngFiles.Colors(1 << bitDepth), null,
                0, 1, 2, 3, 4));

            PixelFormat format = CompareWithGdi(file);
            TestContext.WriteLine("bit depth {0}: GDI+ gives {1}", bitDepth, format);
        }

        [Test]
        public void ATransparencyChunkReadsAsGdiReadsIt()
        {
            byte[] indices = Enumerable.Range(0, 64).Select(i => (byte)(i % 6)).ToArray();
            string file = Path.Combine(_dir, "trns.png");
            File.WriteAllBytes(file, PngFiles.Palette(8, 8, 8, indices, PngFiles.Colors(256), new byte[] { 0, 64, 255, 128 }, 4));

            CompareWithGdi(file);
        }

        [Test]
        public void AMaskThatGdiWritesReadsTheSame()
        {
            string file = Path.Combine(_dir, "hotspots.png");
            using (var mask = new Bitmap(37, 23, PixelFormat.Format8bppIndexed))
            {
                ColorPalette palette = mask.Palette;
                for (int i = 0; i < palette.Entries.Length; ++i)
                {
                    palette.Entries[i] = i < 16 ? Color.FromArgb(i * 16, 255 - i * 16, 0) : Color.FromArgb(0, 0, 0);
                }
                mask.Palette = palette;
                var rect = new Rectangle(0, 0, mask.Width, mask.Height);
                BitmapData data = mask.LockBits(rect, ImageLockMode.WriteOnly, PixelFormat.Format8bppIndexed);
                byte[] rows = new byte[data.Stride * mask.Height];
                for (int y = 0; y < mask.Height; ++y)
                {
                    for (int x = 0; x < mask.Width; ++x)
                    {
                        rows[y * data.Stride + x] = (byte)((x / 5 + y / 4) % 20);
                    }
                }
                Marshal.Copy(rows, 0, data.Scan0, rows.Length);
                mask.UnlockBits(data);
                mask.Save(file, ImageFormat.Png);
            }

            Assert.That(PaletteImage.IsPaletteImage(file), Is.True);
            Assert.That(CompareWithGdi(file), Is.EqualTo(PixelFormat.Format8bppIndexed));
            PaletteImage image = PaletteImage.Read(file);
            Assert.That(image.Indices[22 * 37 + 36], Is.EqualTo((36 / 5 + 22 / 4) % 20));
        }

        // The core's writer of palette PNGs: GDI+ reads the file as an 8-bit image of the same indices and palette
        [TestCase(1, 1, 256, false)]
        [TestCase(37, 23, 256, false)]
        [TestCase(5, 9, 20, false)]
        [TestCase(8, 8, 256, true)]
        public void AWrittenPaletteImageReadsAsGdiReadsIt(int width, int height, int colors, bool transparency)
        {
            var random = new Random(width * height);
            byte[] indices = Enumerable.Range(0, width * height).Select(i => (byte)random.Next(colors)).ToArray();
            var image = new PaletteImage(width, height, indices, PngFiles.Colors(colors), transparency ? new byte[] { 0, 64, 255, 128 } : null);
            string file = Path.Combine(_dir, "written.png");
            image.Write(file);

            PixelFormat format = CompareWithGdi(file);
            if (!transparency)
            {
                Assert.That(format, Is.EqualTo(PixelFormat.Format8bppIndexed));
            }
            PaletteImage read = PaletteImage.Read(file);
            Assert.That(read.Indices, Is.EqualTo(indices));
            Assert.That(read.Palette, Is.EqualTo(image.Palette));
        }

        // The core's writer of true color PNGs: GDI+ reads the file with the same pixels, alpha included
        [Test]
        public void AWrittenTrueColorImageReadsAsGdiReadsIt()
        {
            const int width = 19, height = 7;
            var random = new Random(4);
            byte[] rgba = new byte[width * height * 4];
            random.NextBytes(rgba);
            for (int i = 3; i < rgba.Length; i += 16)
            {
                rgba[i] = 255;
            }
            string file = Path.Combine(_dir, "rgba.png");
            TrueColorPng.Write(file, width, height, rgba);

            using (var bitmap = new Bitmap(file))
            {
                Assert.That(bitmap.Width, Is.EqualTo(width));
                Assert.That(bitmap.Height, Is.EqualTo(height));
                Assert.That(bitmap.PixelFormat, Is.EqualTo(PixelFormat.Format32bppArgb));
                for (int y = 0; y < height; ++y)
                {
                    for (int x = 0; x < width; ++x)
                    {
                        int at = (y * width + x) * 4;
                        Color expected = Color.FromArgb(rgba[at + 3], rgba[at], rgba[at + 1], rgba[at + 2]);
                        Assert.That(bitmap.GetPixel(x, y).ToArgb(), Is.EqualTo(expected.ToArgb()), "pixel {0}, {1}", x, y);
                    }
                }
            }
        }
    }
}
