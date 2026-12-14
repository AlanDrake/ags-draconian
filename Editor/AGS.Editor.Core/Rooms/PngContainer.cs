using System;
using System.IO;
using System.IO.Compression;
using System.Text;

namespace AGS.Editor
{
    /// <summary>
    /// The PNG container as the writers of palette and true color PNGs write it (PaletteImage.Write,
    /// TrueColorPng.Write): the signature, which the reader checks too, a chunk with its CRC-32, the header chunk,
    /// and the image data, each row of filter type 0, as one zlib stream (its two header bytes, deflate, its
    /// Adler-32). DeflateStream compresses differently on each framework, so a file is the same in its pixels,
    /// not in its bytes.
    /// </summary>
    internal static class PngContainer
    {
        public static readonly byte[] Signature = { 137, 80, 78, 71, 13, 10, 26, 10 };

        private static uint[] _crcTable;

        /// <summary>
        /// Writes a whole PNG: the signature, IHDR of the size, bit depth 8, the color type and no interlace, the
        /// chunks given (each a type and its data, null for none), IDAT of the rows and IEND. rows holds Height
        /// rows of rowBytes bytes each, without their filter type bytes.
        /// </summary>
        public static void Write(Stream stream, int width, int height, int colorType, int rowBytes, byte[] rows,
            params Tuple<string, byte[]>[] chunks)
        {
            if (width <= 0 || height <= 0)
            {
                throw new ArgumentException("A PNG image has at least one pixel.");
            }
            stream.Write(Signature, 0, Signature.Length);
            var header = new byte[13];
            PutUInt32(header, 0, (uint)width);
            PutUInt32(header, 4, (uint)height);
            header[8] = 8;
            header[9] = (byte)colorType;
            WriteChunk(stream, "IHDR", header);
            foreach (Tuple<string, byte[]> chunk in chunks)
            {
                if (chunk != null)
                {
                    WriteChunk(stream, chunk.Item1, chunk.Item2);
                }
            }
            WriteChunk(stream, "IDAT", Zlib(rows, rowBytes, height));
            WriteChunk(stream, "IEND", new byte[0]);
        }

        /// <summary>
        /// Writes an encoded file, creating or replacing it.
        /// </summary>
        public static void WriteFile(string path, MemoryStream encoded)
        {
            using (var file = new FileStream(path, FileMode.Create, FileAccess.Write, FileShare.Read))
            {
                encoded.WriteTo(file);
            }
        }

        // The rows, each after its filter type byte 0, as a zlib stream
        private static byte[] Zlib(byte[] rows, int rowBytes, int height)
        {
            var output = new MemoryStream();
            // Deflate, the default window, no preset dictionary; the check bits make the pair a multiple of 31
            output.WriteByte(0x78);
            output.WriteByte(0x9C);
            uint a = 1, b = 0;
            var filter = new byte[1];
            using (var deflate = new DeflateStream(output, CompressionLevel.Optimal, true))
            {
                for (int y = 0; y < height; ++y)
                {
                    deflate.Write(filter, 0, 1);
                    deflate.Write(rows, y * rowBytes, rowBytes);
                    // The Adler-32 of the filter byte (0: a is unchanged) and of the row
                    b = (b + a) % 65521;
                    for (int i = y * rowBytes, end = i + rowBytes; i < end; ++i)
                    {
                        a = (a + rows[i]) % 65521;
                        b = (b + a) % 65521;
                    }
                }
            }
            var adler = new byte[4];
            PutUInt32(adler, 0, (b << 16) | a);
            output.Write(adler, 0, 4);
            return output.ToArray();
        }

        private static void WriteChunk(Stream stream, string type, byte[] data)
        {
            var lengthAndType = new byte[8];
            PutUInt32(lengthAndType, 0, (uint)data.Length);
            Encoding.ASCII.GetBytes(type, 0, 4, lengthAndType, 4);
            stream.Write(lengthAndType, 0, 8);
            stream.Write(data, 0, data.Length);
            uint crc = Crc(Crc(0xFFFFFFFF, lengthAndType, 4, 4), data, 0, data.Length) ^ 0xFFFFFFFF;
            var crcBytes = new byte[4];
            PutUInt32(crcBytes, 0, crc);
            stream.Write(crcBytes, 0, 4);
        }

        // The CRC-32 of PNG (ISO 3309), over the chunk's type and data
        private static uint Crc(uint crc, byte[] data, int offset, int count)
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
            for (int i = offset; i < offset + count; ++i)
            {
                crc = _crcTable[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
            }
            return crc;
        }

        private static void PutUInt32(byte[] bytes, int offset, uint value)
        {
            bytes[offset] = (byte)(value >> 24);
            bytes[offset + 1] = (byte)(value >> 16);
            bytes[offset + 2] = (byte)(value >> 8);
            bytes[offset + 3] = (byte)value;
        }
    }
}
