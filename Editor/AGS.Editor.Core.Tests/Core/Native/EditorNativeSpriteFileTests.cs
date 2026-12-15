using System;
using System.IO;
using AGS.Types;
using NUnit.Framework;

namespace AGS.Editor
{
    /// <summary>
    /// Sprite files through the wrapper (NativeSpriteWriter, NativeSpriteFile): slots written from pixels and empty,
    /// read back with their sizes and pixels, copied raw into a second file that has the first one's bytes; an empty
    /// slot loads as null; a closed file is refused.
    /// </summary>
    [TestFixture]
    public class EditorNativeSpriteFileTests
    {
        private string _dir;

        // The library is checked before each test: a runner may not report the tests of a fixture whose one-time setup
        // failed
        [SetUp]
        public void MakeAFolder()
        {
            _dir = null;
            NativeLibraryCheck.Require();
            _dir = Path.Combine(Path.GetTempPath(), "ags-native-sprites-" + Path.GetRandomFileName());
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

        private static readonly byte[] Argb = { 1, 2, 3, 255, 4, 5, 6, 0, 7, 8, 9, 128, 10, 11, 12, 255 };
        private static readonly byte[] Indices = { 1, 2, 3 };

        // Slots 0 (2 by 2 A8R8G8B8), 1 (empty), 2 (3 by 1 Indexed8)
        private void WriteThreeSlots(string sprites, string index)
        {
            using (NativeSpriteWriter writer = NativeSpriteWriter.Create(sprites, 0, SpriteCompression.LZW))
            {
                writer.WriteImage(2, 2, NativePixelFormat.A8R8G8B8, Argb, 8);
                writer.WriteEmpty();
                using (NativeImage image = NativeImage.Create(3, 1, NativePixelFormat.Indexed8, Indices, 3))
                {
                    writer.WriteImage(image);
                }
                writer.Finish(index);
            }
        }

        [Test]
        public void SlotsAreReadBackAsTheyWereWritten()
        {
            string sprites = Path.Combine(_dir, "acsprset.spr");
            string index = Path.Combine(_dir, "sprindex.dat");
            WriteThreeSlots(sprites, index);
            using (NativeSpriteFile file = NativeSpriteFile.Open(sprites, index))
            {
                Assert.That(file.Topmost, Is.EqualTo(2));
                Assert.That(file.Count, Is.EqualTo(2));
                Assert.That(file.Compression, Is.EqualTo(SpriteCompression.LZW));
                NativeSpriteInfo info = file.GetInfo(0);
                Assert.That(info.Exists, Is.True);
                Assert.That(info.Width, Is.EqualTo(2));
                Assert.That(info.BytesPerPixel, Is.EqualTo(4));
                Assert.That(file.GetInfo(1).Exists, Is.False);
                Assert.That(file.GetInfo(7).Exists, Is.False);
                using (NativeImage first = file.Load(0))
                using (NativeImage third = file.Load(2))
                {
                    Assert.That(first.CopyPixels(), Is.EqualTo(Argb));
                    Assert.That(third.Format, Is.EqualTo(NativePixelFormat.Indexed8));
                    Assert.That(third.CopyPixels(), Is.EqualTo(Indices));
                }
                Assert.That(file.Load(1), Is.Null);
                Assert.That(file.Load(9), Is.Null);
                Assert.Throws<AGSEditorException>(() => file.GetInfo(-1));
            }
        }

        [Test]
        public void ACopyOfEverySlotHasTheFilesBytes()
        {
            string sprites = Path.Combine(_dir, "acsprset.spr");
            WriteThreeSlots(sprites, Path.Combine(_dir, "sprindex.dat"));
            string copy = Path.Combine(_dir, "copy.spr");
            string copyIndex = Path.Combine(_dir, "copy.dat");
            using (NativeSpriteFile file = NativeSpriteFile.Open(sprites))
            using (NativeSpriteWriter writer = NativeSpriteWriter.Create(copy, file.StoreFlags, file.Compression))
            {
                for (int i = 0; i <= file.Topmost; ++i)
                {
                    writer.CopyFrom(file, i);
                }
                writer.Finish(copyIndex);
            }
            Assert.That(File.ReadAllBytes(copy), Is.EqualTo(File.ReadAllBytes(sprites)));
            Assert.That(File.ReadAllBytes(copyIndex), Is.EqualTo(File.ReadAllBytes(Path.Combine(_dir, "sprindex.dat"))));
        }

        // 3 by 2 pixels of A8R8G8B8 in rows of 16 bytes: the last row ends at byte 28
        [Test]
        public void PixelsThatEndBeforeTheLastRowAreNotWritten()
        {
            using (NativeSpriteWriter writer = NativeSpriteWriter.Create(Path.Combine(_dir, "rows.spr"), 0, SpriteCompression.None))
            {
                Assert.Throws<ArgumentException>(() => writer.WriteImage(3, 2, NativePixelFormat.A8R8G8B8, new byte[27], 16));
                writer.WriteImage(3, 2, NativePixelFormat.A8R8G8B8, new byte[28], 16);
                writer.Finish();
            }
            using (NativeSpriteFile file = NativeSpriteFile.Open(Path.Combine(_dir, "rows.spr")))
            {
                Assert.That(file.Topmost, Is.EqualTo(0));
            }
        }

        [Test]
        public void AClosedFileIsRefused()
        {
            string sprites = Path.Combine(_dir, "acsprset.spr");
            WriteThreeSlots(sprites, null);
            NativeSpriteFile file = NativeSpriteFile.Open(sprites);
            file.Dispose();
            Assert.Throws<ObjectDisposedException>(() => { int count = file.Count; });
            var e = Assert.Throws<AGSEditorException>(() => NativeSpriteFile.Open(Path.Combine(_dir, "none.spr")));
            Assert.That(e.Message, Is.Not.Empty);
        }
    }
}
