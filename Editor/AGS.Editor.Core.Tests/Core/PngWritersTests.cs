using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Linq;
using NUnit.Framework;

namespace AGS.Editor
{
    /// <summary>
    /// The writers of PNG files (PaletteImage.Write, TrueColorPng.Write): a palette image read back by
    /// PaletteImage.Read gives its size, indices, palette and tRNS (a pixel, odd widths, 256 colors and fewer); the
    /// chunks of both writers have their CRCs and the image data its zlib header and Adler-32, by the test's own
    /// arithmetic (PngFiles); the true color file inflated by the test gives the pixels. A test never compares a
    /// written file with a stored one: DeflateStream compresses differently on each framework.
    /// </summary>
    [TestFixture]
    public class PngWritersTests
    {
        private static byte[] SomeIndices(int width, int height, int colors, int seed)
        {
            var random = new Random(seed);
            return Enumerable.Range(0, width * height).Select(i => (byte)random.Next(colors)).ToArray();
        }

        private static byte[] Written(PaletteImage image)
        {
            var stream = new MemoryStream();
            image.Write(stream);
            return stream.ToArray();
        }

        [TestCase(1, 1, 256)]
        [TestCase(13, 6, 256)]
        [TestCase(1, 9, 2)]
        [TestCase(255, 3, 17)]
        [TestCase(64, 64, 16)]
        [TestCase(321, 7, 1)]
        public void APaletteImageReadsBackAsItWasWritten(int width, int height, int colors)
        {
            var image = new PaletteImage(width, height, SomeIndices(width, height, colors, width * height + colors), PngFiles.Colors(colors));

            PaletteImage read = PaletteImage.Read(new MemoryStream(Written(image)));

            Assert.That(read.Width, Is.EqualTo(width));
            Assert.That(read.Height, Is.EqualTo(height));
            Assert.That(read.Indices, Is.EqualTo(image.Indices));
            Assert.That(read.Palette, Is.EqualTo(image.Palette));
            Assert.That(read.Transparency, Is.Null);
        }

        [Test]
        public void ATransparencyIsWrittenAsTheTrnsChunkAndOnlyThen()
        {
            byte[] alpha = { 0, 64, 255, 128 };
            var image = new PaletteImage(5, 3, SomeIndices(5, 3, 6, 1), PngFiles.Colors(6), alpha);

            byte[] png = Written(image);

            Assert.That(PaletteImage.Read(new MemoryStream(png)).Transparency, Is.EqualTo(alpha));
            Assert.That(PngFiles.Chunks(png).Select(c => c.Key), Is.EqualTo(new[] { "IHDR", "PLTE", "tRNS", "IDAT", "IEND" }));
            var opaque = new PaletteImage(5, 3, image.Indices, image.Palette);
            Assert.That(PngFiles.Chunks(Written(opaque)).Select(c => c.Key), Is.EqualTo(new[] { "IHDR", "PLTE", "IDAT", "IEND" }));
        }

        // The palette's alpha is not written: a mask's palette is the game's, whose entries are opaque
        [Test]
        public void ThePaletteIsWrittenWithoutItsAlpha()
        {
            Color[] palette = { Color.FromArgb(0, 1, 2, 3), Color.FromArgb(128, 250, 251, 252) };
            List<KeyValuePair<string, byte[]>> chunks = PngFiles.Chunks(Written(new PaletteImage(2, 1, new byte[] { 0, 1 }, palette)));

            Assert.That(chunks.Single(c => c.Key == "PLTE").Value, Is.EqualTo(new byte[] { 1, 2, 3, 250, 251, 252 }));
        }

        [Test]
        public void ThePaletteFileHasItsHeaderAndItsRowsOfFilterZero()
        {
            const int width = 7, height = 4;
            var image = new PaletteImage(width, height, SomeIndices(width, height, 256, 3), PngFiles.Colors(256));

            List<KeyValuePair<string, byte[]>> chunks = PngFiles.Chunks(Written(image));

            Assert.That(chunks.First().Key, Is.EqualTo("IHDR"));
            Assert.That(chunks.First().Value, Is.EqualTo(new byte[] { 0, 0, 0, width, 0, 0, 0, height, 8, 3, 0, 0, 0 }),
                "bit depth 8, color type 3, deflate, filter method 0, not interlaced");
            Assert.That(chunks.Single(c => c.Key == "PLTE").Value.Length, Is.EqualTo(256 * 3));
            byte[] rows = PngFiles.Inflate(chunks.Single(c => c.Key == "IDAT").Value);
            Assert.That(rows.Length, Is.EqualTo((width + 1) * height));
            for (int y = 0; y < height; ++y)
            {
                Assert.That(rows[y * (width + 1)], Is.EqualTo(0), "row " + y + "'s filter type");
                Assert.That(rows.Skip(y * (width + 1) + 1).Take(width), Is.EqualTo(image.Indices.Skip(y * width).Take(width)));
            }
        }

        [TestCase(1, 1)]
        [TestCase(13, 5)]
        [TestCase(100, 3)]
        public void TheTrueColorFileHoldsThePixels(int width, int height)
        {
            byte[] rgba = SomeIndices(width, height * 4, 256, width + height);
            var stream = new MemoryStream();

            TrueColorPng.Write(stream, width, height, rgba);

            List<KeyValuePair<string, byte[]>> chunks = PngFiles.Chunks(stream.ToArray());
            Assert.That(chunks.Select(c => c.Key), Is.EqualTo(new[] { "IHDR", "IDAT", "IEND" }));
            Assert.That(chunks[0].Value, Is.EqualTo(new byte[] { 0, 0, 0, (byte)width, 0, 0, 0, (byte)height, 8, 6, 0, 0, 0 }),
                "bit depth 8, color type 6 (RGBA), not interlaced");
            byte[] rows = PngFiles.Inflate(chunks[1].Value);
            int rowBytes = width * 4;
            Assert.That(rows.Length, Is.EqualTo((rowBytes + 1) * height));
            for (int y = 0; y < height; ++y)
            {
                Assert.That(rows[y * (rowBytes + 1)], Is.EqualTo(0), "row " + y + "'s filter type");
                Assert.That(rows.Skip(y * (rowBytes + 1) + 1).Take(rowBytes), Is.EqualTo(rgba.Skip(y * rowBytes).Take(rowBytes)));
            }
        }

        [Test]
        public void AFileIsWrittenAndAnImageTheWriterRefusesLeavesItAsItWas()
        {
            string dir = Path.Combine(Path.GetTempPath(), "ags-png-writers-test-" + Path.GetRandomFileName());
            Directory.CreateDirectory(dir);
            try
            {
                string file = Path.Combine(dir, "mask.png");
                var image = new PaletteImage(3, 2, new byte[] { 0, 1, 2, 2, 1, 0 }, PngFiles.Colors(3));
                image.Write(file);
                Assert.That(PaletteImage.Read(file).Indices, Is.EqualTo(image.Indices));
                byte[] written = File.ReadAllBytes(file);

                Assert.Throws<ArgumentException>(() => new PaletteImage(1, 1, new byte[1], new Color[257]).Write(file));
                Assert.Throws<ArgumentException>(() => new PaletteImage(1, 1, new byte[1], new Color[0]).Write(file));
                Assert.Throws<ArgumentException>(() => new PaletteImage(1, 1, new byte[1], new Color[1], new byte[2]).Write(file));
                Assert.Throws<ArgumentException>(() => TrueColorPng.Write(file, 2, 2, new byte[15]));
                Assert.That(File.ReadAllBytes(file), Is.EqualTo(written));

                string rgb = Path.Combine(dir, "background.png");
                TrueColorPng.Write(rgb, 2, 1, new byte[] { 1, 2, 3, 4, 5, 6, 7, 8 });
                Assert.That(PaletteImage.IsPaletteImage(rgb), Is.False);
            }
            finally
            {
                Directory.Delete(dir, true);
            }
        }
    }
}
