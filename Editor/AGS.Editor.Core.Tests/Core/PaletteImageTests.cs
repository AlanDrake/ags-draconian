using System;
using System.Drawing;
using System.IO;
using System.Linq;
using NUnit.Framework;

namespace AGS.Editor
{
    /// <summary>
    /// The reader of palette PNGs (PaletteImage) on files made in the test (PngFiles): each bit depth with each
    /// of the five row filters and with them mixed, a tRNS chunk read and not applied, the known pixels of a
    /// mask whose palette repeats a color, the header test, and the refusal of another color type, of an
    /// interlaced file and of a file that is no PNG.
    /// </summary>
    [TestFixture]
    public class PaletteImageTests
    {
        private string _dir;

        [SetUp]
        public void SetUp()
        {
            _dir = Path.Combine(Path.GetTempPath(), "ags-palette-image-test-" + Path.GetRandomFileName());
            Directory.CreateDirectory(_dir);
        }

        [TearDown]
        public void TearDown()
        {
            Directory.Delete(_dir, true);
        }

        private static byte[] SomeIndices(int width, int height, int bitDepth, int seed)
        {
            var random = new Random(seed);
            return Enumerable.Range(0, width * height).Select(i => (byte)random.Next(1 << bitDepth)).ToArray();
        }

        private static PaletteImage ReadBytes(byte[] png)
        {
            return PaletteImage.Read(new MemoryStream(png));
        }

        [Test]
        public void EachBitDepthAndFilterGivesTheIndices([Values(1, 2, 4, 8)] int bitDepth, [Range(0, 4)] int filter)
        {
            // 13 pixels: a row's last byte is part filled below 8 bits
            const int width = 13, height = 6;
            byte[] indices = SomeIndices(width, height, bitDepth, bitDepth * 10 + filter);
            Color[] palette = PngFiles.Colors(1 << bitDepth);

            PaletteImage image = ReadBytes(PngFiles.Palette(width, height, bitDepth, indices, palette, null, filter));

            Assert.That(image.Width, Is.EqualTo(width));
            Assert.That(image.Height, Is.EqualTo(height));
            Assert.That(image.Indices, Is.EqualTo(indices));
            Assert.That(image.Palette, Is.EqualTo(palette));
            Assert.That(image.Transparency, Is.Null);
        }

        [Test]
        public void RowsOfMixedFiltersGiveTheIndices()
        {
            const int width = 40, height = 25;
            byte[] indices = SomeIndices(width, height, 8, 7);
            PaletteImage image = ReadBytes(PngFiles.Palette(width, height, 8, indices, PngFiles.Colors(256), null,
                4, 0, 3, 1, 2, 4, 4, 3));
            Assert.That(image.Indices, Is.EqualTo(indices));
        }

        [Test]
        public void TheTransparencyIsReadAndNotApplied()
        {
            byte[] alpha = { 0, 128, 255 };
            Color[] palette = PngFiles.Colors(16);
            PaletteImage image = ReadBytes(PngFiles.Palette(4, 2, 4, new byte[8], palette, alpha, 0));

            Assert.That(image.Transparency, Is.EqualTo(alpha));
            Assert.That(image.Palette, Is.EqualTo(palette));
            Assert.That(image.Palette.All(color => color.A == 255), Is.True);
        }

        [Test]
        public void AMaskGivesItsAreasWhereTheyAreDrawn()
        {
            // A mask as the editor writes them: 256 colors, several of them the same
            const int width = 20, height = 10;
            Color[] palette = Enumerable.Range(0, 256).Select(i => i < 3 ? Color.FromArgb(i * 80, 0, 0) : Color.Black).ToArray();
            byte[] indices = new byte[width * height];
            for (int y = 2; y < 5; ++y)
            {
                for (int x = 3; x < 8; ++x)
                {
                    indices[y * width + x] = 1;
                }
            }
            indices[9 * width + 19] = 200;
            string file = Path.Combine(_dir, "hotspots.png");
            File.WriteAllBytes(file, PngFiles.Palette(width, height, 8, indices, palette, null, 1, 2, 4));

            Assert.That(PaletteImage.IsPaletteImage(file), Is.True);
            PaletteImage mask = PaletteImage.Read(file);

            Assert.That(mask.Indices[2 * width + 3], Is.EqualTo(1));
            Assert.That(mask.Indices[4 * width + 7], Is.EqualTo(1));
            Assert.That(mask.Indices[4 * width + 8], Is.EqualTo(0));
            Assert.That(mask.Indices[9 * width + 19], Is.EqualTo(200));
            Assert.That(mask.Indices.Count(index => index != 0), Is.EqualTo(16));
            Assert.That(mask.Palette[200], Is.EqualTo(mask.Palette[3]), "the color repeats; the index tells the area");
        }

        [Test]
        public void TheHeaderTellsAPaletteImage()
        {
            string palette = Path.Combine(_dir, "palette.png");
            string rgb = Path.Combine(_dir, "rgb.png");
            string text = Path.Combine(_dir, "text.png");
            File.WriteAllBytes(palette, PngFiles.HeaderOnly(4, 4, 8, 3, 0));
            File.WriteAllBytes(rgb, PngFiles.HeaderOnly(4, 4, 8, 2, 0));
            File.WriteAllText(text, "not a picture");

            Assert.That(PaletteImage.IsPaletteImage(palette), Is.True);
            Assert.That(PaletteImage.IsPaletteImage(rgb), Is.False);
            Assert.That(PaletteImage.IsPaletteImage(text), Is.False);
        }

        [Test]
        public void AnotherColorTypeOrAnInterlacedFileIsRefusedWithWhy()
        {
            string rgb = Path.Combine(_dir, "rgb.png");
            File.WriteAllBytes(rgb, PngFiles.HeaderOnly(4, 4, 8, 6, 0));

            Assert.That(Assert.Throws<InvalidDataException>(() => PaletteImage.Read(rgb)).Message,
                Does.Contain("rgb.png").And.Contain("color type 6"));
            Assert.That(Assert.Throws<InvalidDataException>(() => ReadBytes(PngFiles.HeaderOnly(4, 4, 8, 3, 1))).Message,
                Does.Contain("interlaced"));
            Assert.That(Assert.Throws<InvalidDataException>(() => ReadBytes(new byte[] { 1, 2, 3 })).Message,
                Does.Contain("not a PNG"));
        }
    }
}
