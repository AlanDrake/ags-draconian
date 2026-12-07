using NUnit.Framework;
using System;
using System.Drawing;
using System.Drawing.Imaging;
using System.IO;

namespace AGS.Editor
{
    /// <summary>
    /// The sprite import of an animated GIF (SpriteTools.LoadSpritesFromFile, GetMultiFrameFileInfo) reads it
    /// through GifDecoder, the only user of Magick.NET; the tests need its native DLL in the test folder.
    /// </summary>
    [TestFixture]
    public class GifDecoderTests
    {
        // A GIF89a of 4x4 pixels, written by hand: a global palette of four colors (#102030, #FF0000, #00C000,
        // #0000FF), a NETSCAPE2.0 loop block and three full frames without local palettes or transparency, each
        // 0.1 s, disposal "keep". The pixel (x, y) of frame k has the palette index (x + y + k) % 4.
        private const string AnimatedGif =
            "R0lGODlhBAAEAIEAABAgMP8AAADAAAAA/yH/C05FVFNDQVBFMi4wAwEAAAAh+QQECgAAACwAAAAABAAEAAACCkSoMeJAjQgHRgUA" +
            "IfkEBAoAAAAsAAAAAAQABAAAAgqMOFAjwoEREWoFACH5BAQKAAAALAAAAAAEAAQAAAIK1IhwYESEGiMOBQA7";

        private static readonly Color[] Palette =
        {
            Color.FromArgb(0x10, 0x20, 0x30), Color.FromArgb(0xFF, 0x00, 0x00),
            Color.FromArgb(0x00, 0xC0, 0x00), Color.FromArgb(0x00, 0x00, 0xFF)
        };

        private string _dir;

        [SetUp]
        public void SetUp()
        {
            _dir = Path.Combine(Path.GetTempPath(), "AGS.Editor.Tests", "gif " + Guid.NewGuid().ToString("N"));
            Directory.CreateDirectory(_dir);
        }

        [TearDown]
        public void TearDown()
        {
            Directory.Delete(_dir, true);
        }

        private string WriteGif()
        {
            string path = Path.Combine(_dir, "anim.gif");
            File.WriteAllBytes(path, Convert.FromBase64String(AnimatedGif));
            return path;
        }

        [Test]
        public void ReadsTheFramesAndThePalette()
        {
            using (var decoder = new GifDecoder(WriteGif()))
            {
                Assert.That(decoder.GetFrameCount(), Is.EqualTo(3));

                Color[] palette = decoder.GetOriginalPalette();
                Assert.That(palette.Length, Is.EqualTo(Palette.Length));
                for (int i = 0; i < Palette.Length; i++)
                {
                    Assert.That(palette[i].ToArgb(), Is.EqualTo(Palette[i].ToArgb()), "palette entry " + i);
                }
            }
        }

        [Test]
        public void AFrameIsAnIndexedBitmapOfItsPixels()
        {
            using (var decoder = new GifDecoder(WriteGif()))
            {
                for (int frame = 0; frame < 3; frame++)
                {
                    using (Bitmap bitmap = decoder.GetFrame(frame))
                    {
                        Assert.That(bitmap.Size, Is.EqualTo(new Size(4, 4)));
                        Assert.That(bitmap.PixelFormat, Is.EqualTo(PixelFormat.Format8bppIndexed));
                        for (int y = 0; y < 4; y++)
                        {
                            for (int x = 0; x < 4; x++)
                            {
                                Assert.That(bitmap.GetPixel(x, y).ToArgb(), Is.EqualTo(Palette[(x + y + frame) % 4].ToArgb()),
                                    "frame " + frame + " pixel " + x + "," + y);
                            }
                        }
                    }
                }
            }
        }

        [Test]
        public void AFileThatIsNotAGifIsRefused()
        {
            string path = Path.Combine(_dir, "picture.png");
            using (var bitmap = new Bitmap(2, 2))
            {
                bitmap.Save(path, ImageFormat.Png);
            }

            Assert.Throws<AGS.Types.InvalidDataException>(() => new GifDecoder(path));
        }
    }
}
