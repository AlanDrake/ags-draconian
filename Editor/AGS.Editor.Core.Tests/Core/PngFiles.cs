using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Text;
using NUnit.Framework;

namespace AGS.Editor
{
    /// <summary>
    /// Palette PNG files made by the tests of PaletteImage, in both test assemblies: a given filter per row, any
    /// bit depth of a palette image, a tRNS chunk, and files of another color type or interlaced. The chunks have
    /// their CRCs, the image data its zlib header and Adler-32, so that GDI+ reads them too. And the checks of a
    /// written file with the same arithmetic: its chunks and their CRCs, its image data and its Adler-32.
    /// </summary>
    internal static class PngFiles
    {
        private static readonly byte[] Signature = { 137, 80, 78, 71, 13, 10, 26, 10 };
        private static uint[] _crcTable;

        /// <summary>
        /// A palette PNG of these indices (width by height, row by row), its palette and, unless null, a tRNS
        /// chunk; row y is filtered with filters[y % filters.Length] (0 to 4).
        /// </summary>
        public static byte[] Palette(int width, int height, int bitDepth, byte[] indices, Color[] palette,
            byte[] transparency, params int[] filters)
        {
            int rowBytes = (width * bitDepth + 7) / 8;
            byte[] raw = new byte[rowBytes * height];
            int pixelsPerByte = 8 / bitDepth;
            for (int y = 0; y < height; ++y)
            {
                for (int x = 0; x < width; ++x)
                {
                    int shift = 8 - bitDepth * (x % pixelsPerByte + 1);
                    raw[y * rowBytes + x / pixelsPerByte] |= (byte)(indices[y * width + x] << shift);
                }
            }
            byte[] filtered = new byte[(rowBytes + 1) * height];
            for (int y = 0; y < height; ++y)
            {
                int filter = filters.Length > 0 ? filters[y % filters.Length] : 0;
                filtered[y * (rowBytes + 1)] = (byte)filter;
                for (int i = 0; i < rowBytes; ++i)
                {
                    int left = i > 0 ? raw[y * rowBytes + i - 1] : 0;
                    int up = y > 0 ? raw[(y - 1) * rowBytes + i] : 0;
                    int upLeft = y > 0 && i > 0 ? raw[(y - 1) * rowBytes + i - 1] : 0;
                    int predictor = filter == 1 ? left : filter == 2 ? up : filter == 3 ? (left + up) / 2 :
                        filter == 4 ? Paeth(left, up, upLeft) : 0;
                    filtered[y * (rowBytes + 1) + 1 + i] = (byte)(raw[y * rowBytes + i] - predictor);
                }
            }

            var png = new MemoryStream();
            png.Write(Signature, 0, Signature.Length);
            WriteChunk(png, "IHDR", Header(width, height, bitDepth, 3, 0));
            byte[] plte = new byte[palette.Length * 3];
            for (int i = 0; i < palette.Length; ++i)
            {
                plte[i * 3] = palette[i].R;
                plte[i * 3 + 1] = palette[i].G;
                plte[i * 3 + 2] = palette[i].B;
            }
            WriteChunk(png, "PLTE", plte);
            if (transparency != null)
            {
                WriteChunk(png, "tRNS", transparency);
            }
            WriteChunk(png, "IDAT", Zlib(filtered));
            WriteChunk(png, "IEND", new byte[0]);
            return png.ToArray();
        }

        /// <summary>
        /// A PNG of a header and no image: enough for a reader to refuse its color type or interlace.
        /// </summary>
        public static byte[] HeaderOnly(int width, int height, int bitDepth, int colorType, int interlace)
        {
            var png = new MemoryStream();
            png.Write(Signature, 0, Signature.Length);
            WriteChunk(png, "IHDR", Header(width, height, bitDepth, colorType, interlace));
            WriteChunk(png, "IEND", new byte[0]);
            return png.ToArray();
        }

        /// <summary>
        /// A palette of the given size whose colors differ from each other.
        /// </summary>
        public static Color[] Colors(int count)
        {
            var colors = new Color[count];
            for (int i = 0; i < count; ++i)
            {
                colors[i] = Color.FromArgb(i, 255 - i, (i * 37) & 255);
            }
            return colors;
        }

        private static byte[] Header(int width, int height, int bitDepth, int colorType, int interlace)
        {
            return new byte[]
            {
                (byte)(width >> 24), (byte)(width >> 16), (byte)(width >> 8), (byte)width,
                (byte)(height >> 24), (byte)(height >> 16), (byte)(height >> 8), (byte)height,
                (byte)bitDepth, (byte)colorType, 0, 0, (byte)interlace,
            };
        }

        private static int Paeth(int left, int up, int upLeft)
        {
            int estimate = left + up - upLeft;
            int toLeft = Math.Abs(estimate - left), toUp = Math.Abs(estimate - up), toUpLeft = Math.Abs(estimate - upLeft);
            if (toLeft <= toUp && toLeft <= toUpLeft)
            {
                return left;
            }
            return toUp <= toUpLeft ? up : upLeft;
        }

        private static byte[] Zlib(byte[] data)
        {
            var stream = new MemoryStream();
            stream.WriteByte(0x78);
            stream.WriteByte(0x9C);
            using (var deflate = new DeflateStream(stream, CompressionMode.Compress, true))
            {
                deflate.Write(data, 0, data.Length);
            }
            uint adler = Adler32(data);
            stream.Write(new[] { (byte)(adler >> 24), (byte)(adler >> 16), (byte)(adler >> 8), (byte)adler }, 0, 4);
            return stream.ToArray();
        }

        private static uint Adler32(byte[] data)
        {
            uint a = 1, b = 0;
            foreach (byte value in data)
            {
                a = (a + value) % 65521;
                b = (b + a) % 65521;
            }
            return (b << 16) | a;
        }

        /// <summary>
        /// The chunks of a PNG file, each its type and data, in their order, after the checks of a reader that
        /// trusts nothing: the signature, each chunk's length and CRC (this class's arithmetic), IEND last.
        /// </summary>
        public static List<KeyValuePair<string, byte[]>> Chunks(byte[] png)
        {
            Assert.That(png.Take(Signature.Length), Is.EqualTo(Signature), "the signature");
            var chunks = new List<KeyValuePair<string, byte[]>>();
            int at = Signature.Length;
            while (at < png.Length)
            {
                Assert.That(at + 12, Is.LessThanOrEqualTo(png.Length), "a chunk cut short");
                int length = (png[at] << 24) | (png[at + 1] << 16) | (png[at + 2] << 8) | png[at + 3];
                Assert.That(length, Is.GreaterThanOrEqualTo(0).And.LessThanOrEqualTo(png.Length - at - 12), "a chunk's length");
                byte[] typeBytes = png.Skip(at + 4).Take(4).ToArray();
                byte[] data = png.Skip(at + 8).Take(length).ToArray();
                uint stored = ((uint)png[at + 8 + length] << 24) | ((uint)png[at + 9 + length] << 16) |
                    ((uint)png[at + 10 + length] << 8) | png[at + 11 + length];
                string type = Encoding.ASCII.GetString(typeBytes);
                Assert.That(stored, Is.EqualTo(Crc(Crc(0xFFFFFFFF, typeBytes), data) ^ 0xFFFFFFFF), "the CRC of " + type);
                chunks.Add(new KeyValuePair<string, byte[]>(type, data));
                at += length + 12;
            }
            Assert.That(chunks.Last().Key, Is.EqualTo("IEND"));
            return chunks;
        }

        /// <summary>
        /// The bytes of a zlib stream, after the checks of its two header bytes (deflate, a multiple of 31) and
        /// of its Adler-32 (this class's arithmetic).
        /// </summary>
        public static byte[] Inflate(byte[] zlib)
        {
            Assert.That(zlib[0] & 0x0F, Is.EqualTo(8), "deflate");
            Assert.That((zlib[0] * 256 + zlib[1]) % 31, Is.EqualTo(0), "the header's check bits");
            Assert.That(zlib[1] & 0x20, Is.EqualTo(0), "no preset dictionary");
            var inflated = new MemoryStream();
            using (var deflate = new DeflateStream(new MemoryStream(zlib, 2, zlib.Length - 6), CompressionMode.Decompress))
            {
                deflate.CopyTo(inflated);
            }
            byte[] data = inflated.ToArray();
            int end = zlib.Length - 4;
            uint stored = ((uint)zlib[end] << 24) | ((uint)zlib[end + 1] << 16) | ((uint)zlib[end + 2] << 8) | zlib[end + 3];
            Assert.That(stored, Is.EqualTo(Adler32(data)), "the Adler-32");
            return data;
        }

        private static void WriteChunk(Stream stream, string type, byte[] data)
        {
            byte[] typeBytes = Encoding.ASCII.GetBytes(type);
            stream.Write(new[] { (byte)(data.Length >> 24), (byte)(data.Length >> 16), (byte)(data.Length >> 8), (byte)data.Length }, 0, 4);
            stream.Write(typeBytes, 0, 4);
            stream.Write(data, 0, data.Length);
            uint crc = Crc(Crc(0xFFFFFFFF, typeBytes), data) ^ 0xFFFFFFFF;
            stream.Write(new[] { (byte)(crc >> 24), (byte)(crc >> 16), (byte)(crc >> 8), (byte)crc }, 0, 4);
        }

        private static uint Crc(uint crc, byte[] data)
        {
            if (_crcTable == null)
            {
                var table = new uint[256];
                for (uint n = 0; n < 256; ++n)
                {
                    uint c = n;
                    for (int k = 0; k < 8; ++k)
                    {
                        c = (c & 1) != 0 ? 0xEDB88320 ^ (c >> 1) : c >> 1;
                    }
                    table[n] = c;
                }
                _crcTable = table;
            }
            foreach (byte value in data)
            {
                crc = _crcTable[(crc ^ value) & 0xFF] ^ (crc >> 8);
            }
            return crc;
        }
    }
}
