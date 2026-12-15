using System;
using System.Drawing;
using System.IO;
using System.Linq;
using AGS.Types;
using NUnit.Framework;

namespace AGS.Editor
{
    /// <summary>
    /// The images of ags_editor_native through the wrapper (NativeImage): pixels and palettes go in and come out as
    /// they were, an indexed image goes both ways as a PaletteImage, a file is saved and loaded under a name that is
    /// not ASCII, an error comes back as an AGSEditorException with the library's text, a disposed image is refused,
    /// and an imported image is converted for the game (NativeSpriteImport).
    /// </summary>
    [TestFixture]
    public class EditorNativeImageTests
    {
        private string _dir;

        // The library is checked before each test: a runner may not report the tests of a fixture whose one-time setup
        // failed
        [SetUp]
        public void MakeAFolder()
        {
            _dir = null;
            NativeLibraryCheck.Require();
            _dir = Path.Combine(Path.GetTempPath(), "ags-native-image-" + Path.GetRandomFileName());
            Directory.CreateDirectory(_dir);
        }

        [TearDown]
        public void RemoveTheFolder()
        {
            if (_dir != null)
            {
                Directory.Delete(_dir, true);
            }
        }

        private static Color[] FourColors()
        {
            return new[] { Color.FromArgb(0, 0, 0, 0), Color.Red, Color.FromArgb(255, 0, 128, 0), Color.FromArgb(128, 1, 2, 3) };
        }

        [Test]
        public void TheRowsOfAnImageComeBackWithoutTheirPadding()
        {
            // 3 by 2 pixels of R5G6B5 in rows of 8 bytes
            byte[] padded = { 1, 2, 3, 4, 5, 6, 0xEE, 0xEE, 7, 8, 9, 10, 11, 12, 0xEE, 0xEE };
            using (NativeImage image = NativeImage.Create(3, 2, NativePixelFormat.R5G6B5, padded, 8))
            {
                Assert.That(image.Width, Is.EqualTo(3));
                Assert.That(image.Height, Is.EqualTo(2));
                Assert.That(image.Format, Is.EqualTo(NativePixelFormat.R5G6B5));
                Assert.That(image.RowBytes, Is.EqualTo(6));
                Assert.That(image.CopyPixels(), Is.EqualTo(new byte[] { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12 }));
            }
        }

        // 3 by 2 pixels of R5G6B5 in rows of 8 bytes: the last row ends at byte 14
        [Test]
        public void PixelsThatEndBeforeTheLastRowAreRefused()
        {
            Assert.Throws<ArgumentException>(() => NativeImage.Create(3, 2, NativePixelFormat.R5G6B5, new byte[13], 8));
            Assert.Throws<ArgumentException>(() => NativeImage.Create(3, 2, NativePixelFormat.R5G6B5, new byte[14], 5));
            using (NativeImage image = NativeImage.Create(3, 2, NativePixelFormat.R5G6B5, new byte[14], 8))
            {
                Assert.That(image.Height, Is.EqualTo(2));
            }
            string path = Path.Combine(_dir, "rows.png");
            Assert.Throws<ArgumentException>(() =>
                NativeImage.Save(path, 3, 2, NativePixelFormat.R5G6B5, new byte[13], 8, null, false));
            Assert.That(File.Exists(path), Is.False);
            NativeImage.Save(path, 3, 2, NativePixelFormat.R5G6B5, new byte[14], 8, null, false);
            Assert.That(File.Exists(path), Is.True);
        }

        [Test]
        public void AnIndexedImageHasItsPaletteAndItsArgbThroughIt()
        {
            byte[] indices = { 0, 1, 2, 3 };
            using (NativeImage image = NativeImage.Create(2, 2, NativePixelFormat.Indexed8, indices, 2, FourColors()))
            {
                Color[] palette = image.CopyPalette();
                Assert.That(palette.Length, Is.EqualTo(256));
                Assert.That(palette.Take(4).Select(c => c.ToArgb()), Is.EqualTo(FourColors().Select(c => c.ToArgb())));
                Assert.That(palette[4].ToArgb(), Is.EqualTo(0), "a short palette is filled with transparent black");
                // B, G, R, A: index 0 transparent, the others opaque
                byte[] argb = image.CopyArgb();
                Assert.That(argb.Skip(4).Take(4), Is.EqualTo(new byte[] { 0, 0, 255, 255 }));
                Assert.That(argb[3], Is.EqualTo(0));
                Assert.That(argb.Skip(12).Take(4), Is.EqualTo(new byte[] { 3, 2, 1, 255 }));
                // through another palette
                var other = Enumerable.Repeat(Color.Blue, 256).ToArray();
                Assert.That(image.CopyArgb(other).Skip(4).Take(4), Is.EqualTo(new byte[] { 255, 0, 0, 255 }));
            }
        }

        [Test]
        public void APaletteImageGoesThroughTheLibraryAsItWas()
        {
            var source = new PaletteImage(3, 1, new byte[] { 2, 0, 1 },
                new[] { Color.Black, Color.White, Color.FromArgb(255, 10, 20, 30) }, new byte[] { 0, 255, 77 });
            using (NativeImage image = NativeImage.FromPaletteImage(source))
            {
                PaletteImage back = image.ToPaletteImage();
                Assert.That(back.Indices, Is.EqualTo(source.Indices));
                Assert.That(back.Palette.Take(3).Select(c => c.ToArgb()), Is.EqualTo(source.Palette.Select(c => c.ToArgb())));
                Assert.That(back.Transparency.Take(3), Is.EqualTo(source.Transparency));
            }
        }

        [Test]
        public void AFileWhoseNameIsNotAsciiIsSavedAndLoaded()
        {
            string path = Path.Combine(_dir, "Sprîte 日本.png");
            byte[] pixels = { 0x10, 0x20, 0x30, 0xFF, 0x40, 0x50, 0x60, 0x80 };
            NativeImage.Save(path, 2, 1, NativePixelFormat.A8R8G8B8, pixels, 8, null, false);
            Assert.That(File.Exists(path), Is.True);
            using (NativeImage image = NativeImage.Load(path))
            {
                Assert.That(image.Format, Is.EqualTo(NativePixelFormat.A8R8G8B8));
                Assert.That(image.CopyPixels(), Is.EqualTo(pixels));
            }
        }

        [Test]
        public void AnErrorIsTheLibrarysText()
        {
            string missing = Path.Combine(_dir, "näo.png");
            var e = Assert.Throws<AGSEditorException>(() => NativeImage.Load(missing));
            Assert.That(e.Message, Does.Contain("näo.png"), "the library's text, with the name as given");
            e = Assert.Throws<AGSEditorException>(() => NativeImage.Create(-1, 1, NativePixelFormat.Indexed8, new byte[4], 4));
            Assert.That(e.Message, Is.Not.Empty);
            Assert.Throws<ArgumentException>(() => NativeImage.Create(4, 4, NativePixelFormat.A8R8G8B8, new byte[8], 16));
        }

        [Test]
        public void ADisposedImageIsRefused()
        {
            NativeImage image = NativeImage.Create(1, 1, NativePixelFormat.A8R8G8B8, new byte[4], 4);
            image.Dispose();
            Assert.Throws<ObjectDisposedException>(() => image.CopyPixels());
            image.Dispose();
        }

        [Test]
        public void AnImportedImageIsConvertedForTheGame()
        {
            // 2 by 1 pixels of indices 0 and 1, into a 32-bit game: index 0 transparent, index 1 red
            using (NativeImage source = NativeImage.Create(2, 1, NativePixelFormat.Indexed8, new byte[] { 0, 1 }, 2,
                new[] { Color.Black, Color.Red }))
            {
                var options = new NativeSpriteImportOptions { Transparency = SpriteImportTransparency.PaletteIndex0 };
                using (NativeImage sprite = NativeSpriteImport.Convert(source, options, GameColorDepth.TrueColor, null, null))
                {
                    Assert.That(sprite.Format, Is.EqualTo(NativePixelFormat.A8R8G8B8));
                    Assert.That(sprite.CopyPixels(), Is.EqualTo(new byte[] { 255, 0, 255, 0, 0, 0, 255, 255 }));
                }
                // kept 8-bit in a true color game
                options.ColorDepth = SpriteImportColorDepth.Indexed8Bit;
                using (NativeImage sprite = NativeSpriteImport.Convert(source, options, GameColorDepth.TrueColor, null, null))
                {
                    Assert.That(sprite.Format, Is.EqualTo(NativePixelFormat.Indexed8));
                }
                // an 8-bit game's palette of the wrong size
                Assert.Throws<ArgumentException>(() =>
                    NativeSpriteImport.Convert(source, options, GameColorDepth.Palette, new PaletteEntry[3], null));
            }
        }
    }
}
