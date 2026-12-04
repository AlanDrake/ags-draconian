using System;
using System.Drawing;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;
using NUnit.Framework;

namespace AGS.Editor
{
    /// <summary>
    /// BitmapHelper.SaveDIB, the image that "Copy to clipboard" gives other programs.
    /// </summary>
    [TestFixture]
    public class BitmapHelperTests
    {
        // An indexed image has a plain BITMAPINFOHEADER and its palette before the pixels; the buffer had room for a
        // BITFIELDS header and no palette, so copying an 8-bit sprite threw "Memory stream is not expandable"
        [Test]
        public void SaveDIB_IndexedImage_HoldsTheHeaderPaletteAndPixels()
        {
            using (var image = new Bitmap(3, 2, PixelFormat.Format8bppIndexed))
            {
                ColorPalette palette = image.Palette;
                palette.Entries[5] = Color.FromArgb(255, 10, 20, 30);
                image.Palette = palette;
                SetIndices(image, new byte[] { 0, 1, 2, 3, 4, 5 });

                byte[] dib = BitmapHelper.SaveDIB(image);

                int colors = image.Palette.Entries.Length;
                const int stride = 4; // 3 bytes, padded to 4
                Assert.That(dib.Length, Is.EqualTo(40 + colors * 4 + stride * 2));
                Assert.That(BitConverter.ToInt32(dib, 0), Is.EqualTo(40), "biSize");
                Assert.That(BitConverter.ToInt16(dib, 14), Is.EqualTo(8), "biBitCount");
                Assert.That(BitConverter.ToInt32(dib, 16), Is.EqualTo(0), "biCompression: BI_RGB");
                Assert.That(BitConverter.ToInt32(dib, 32), Is.EqualTo(colors), "biClrUsed");
                // the palette entry as RGBQUAD: blue, green, red
                Assert.That(new[] { dib[40 + 5 * 4], dib[41 + 5 * 4], dib[42 + 5 * 4] }, Is.EqualTo(new byte[] { 30, 20, 10 }));
                // the rows bottom up
                int pixels = 40 + colors * 4;
                Assert.That(new[] { dib[pixels], dib[pixels + 1], dib[pixels + 2] }, Is.EqualTo(new byte[] { 3, 4, 5 }));
                Assert.That(new[] { dib[pixels + 4], dib[pixels + 5], dib[pixels + 6] }, Is.EqualTo(new byte[] { 0, 1, 2 }));
            }
        }

        [Test]
        public void SaveDIB_32BitImage_HasTheBitfieldsHeader()
        {
            using (var image = new Bitmap(3, 2, PixelFormat.Format32bppArgb))
            {
                byte[] dib = BitmapHelper.SaveDIB(image);

                Assert.That(dib.Length, Is.EqualTo(52 + 3 * 4 * 2));
                Assert.That(BitConverter.ToInt32(dib, 0), Is.EqualTo(40), "biSize, as most programs read it");
                Assert.That(BitConverter.ToInt32(dib, 16), Is.EqualTo(3), "biCompression: BI_BITFIELDS");
                Assert.That(BitConverter.ToInt32(dib, 32), Is.EqualTo(0), "biClrUsed");
            }
        }

        private static void SetIndices(Bitmap image, byte[] indices)
        {
            BitmapData data = image.LockBits(new Rectangle(0, 0, image.Width, image.Height), ImageLockMode.WriteOnly,
                image.PixelFormat);
            for (int y = 0; y < image.Height; ++y)
            {
                Marshal.Copy(indices, y * image.Width, new IntPtr(data.Scan0.ToInt64() + y * data.Stride), image.Width);
            }
            image.UnlockBits(data);
        }
    }
}
