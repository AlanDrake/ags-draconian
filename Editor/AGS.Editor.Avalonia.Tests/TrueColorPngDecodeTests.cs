using System;
using System.IO;
using System.Runtime.InteropServices;
using Avalonia;
using Avalonia.Headless.NUnit;
using Avalonia.Media.Imaging;
using Avalonia.Platform;
using NUnit.Framework;

namespace AGS.Editor
{
    /// <summary>
    /// The core's writer of true color PNGs (TrueColorPng) against Avalonia's decoder, which the program reads a
    /// room's background with: the same size and pixels, alpha included.
    /// </summary>
    [TestFixture]
    public class TrueColorPngDecodeTests
    {
        [AvaloniaTest]
        public void AvaloniasDecoderReadsAWrittenFileWithItsPixels()
        {
            const int width = 19, height = 7;
            var random = new Random(4);
            byte[] rgba = new byte[width * height * 4];
            random.NextBytes(rgba);
            // opaque pixels, and some clear ones, whose colors a premultiplied picture does not keep
            for (int i = 3; i < rgba.Length; i += 4)
            {
                rgba[i] = (byte)(i % 20 == 3 ? 0 : 255);
            }
            var stream = new MemoryStream();
            TrueColorPng.Write(stream, width, height, rgba);
            stream.Position = 0;

            using (var bitmap = new Bitmap(stream))
            {
                Assert.That(bitmap.PixelSize, Is.EqualTo(new PixelSize(width, height)));
                PixelFormat format = bitmap.Format ?? PixelFormat.Bgra8888;
                // the bytes of a pixel: blue, green, red, alpha, or red first (Skia gives each, by system)
                Assert.That(format, Is.EqualTo(PixelFormat.Bgra8888).Or.EqualTo(PixelFormat.Rgba8888));
                byte[] pixels = new byte[width * height * 4];
                GCHandle pinned = GCHandle.Alloc(pixels, GCHandleType.Pinned);
                try
                {
                    bitmap.CopyPixels(new PixelRect(0, 0, width, height), pinned.AddrOfPinnedObject(), pixels.Length, width * 4);
                }
                finally
                {
                    pinned.Free();
                }
                bool unpremultiplied = bitmap.AlphaFormat == AlphaFormat.Unpremul;
                for (int at = 0; at < pixels.Length; at += 4)
                {
                    byte red = format == PixelFormat.Rgba8888 ? pixels[at] : pixels[at + 2];
                    byte blue = format == PixelFormat.Rgba8888 ? pixels[at + 2] : pixels[at];
                    byte alpha = rgba[at + 3];
                    string where = "pixel " + at / 4;
                    Assert.That(pixels[at + 3], Is.EqualTo(alpha), where);
                    if (alpha == 255 || unpremultiplied)
                    {
                        Assert.That(new[] { red, pixels[at + 1], blue }, Is.EqualTo(new[] { rgba[at], rgba[at + 1], rgba[at + 2] }), where);
                    }
                }
            }
        }
    }
}
