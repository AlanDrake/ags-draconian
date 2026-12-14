using System;
using System.Drawing;
using System.IO;
using System.IO.Compression;
using System.Text;

namespace AGS.Editor
{
    /// <summary>
    /// A palette PNG (color type 3, bit depth 1, 2, 4 or 8, not interlaced) read into its size, one palette index
    /// per pixel and its palette: what a room's mask holds, and the background of an 8-bit room. A picture
    /// decoder gives colors, and a mask's palette holds one color more than once, so its indices cannot be read
    /// back from them. The tRNS chunk is read into Transparency and not applied to the palette. Written as a
    /// palette PNG of bit depth 8 (Write).
    /// </summary>
    public sealed class PaletteImage
    {
        private const int PALETTE_COLOR_TYPE = 3;

        public PaletteImage(int width, int height, byte[] indices, Color[] palette, byte[] transparency = null)
        {
            if (width < 0 || height < 0 || indices == null || indices.Length != (long)width * height)
            {
                throw new ArgumentException("The indices are not one per pixel of the size.");
            }
            Width = width;
            Height = height;
            Indices = indices;
            Palette = palette ?? new Color[0];
            Transparency = transparency;
        }

        public int Width { get; }

        public int Height { get; }

        /// <summary>
        /// The palette index of each pixel, row by row from the top, Width by Height.
        /// </summary>
        public byte[] Indices { get; }

        /// <summary>
        /// The colors of the PLTE chunk, opaque; it may hold fewer than 256.
        /// </summary>
        public Color[] Palette { get; }

        /// <summary>
        /// The alpha of the first palette entries, as the tRNS chunk gives them (the others are opaque); null
        /// without that chunk.
        /// </summary>
        public byte[] Transparency { get; }

        /// <summary>
        /// Tells whether the file is a PNG of color type 3, reading its header alone: a caller chooses its
        /// decoder with it. False for another file or another color type.
        /// </summary>
        public static bool IsPaletteImage(string path)
        {
            byte[] header = new byte[33];
            using (FileStream stream = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite))
            {
                if (ReadFully(stream, header, 0, header.Length) < header.Length)
                {
                    return false;
                }
            }
            return IsPaletteImage(header);
        }

        /// <summary>
        /// Tells whether a PNG file's bytes (its header at least) are of color type 3.
        /// </summary>
        public static bool IsPaletteImage(byte[] file)
        {
            return file.Length >= 33 && HasSignature(file) && Encoding.ASCII.GetString(file, 12, 4) == "IHDR" &&
                file[25] == PALETTE_COLOR_TYPE;
        }

        public static PaletteImage Read(string path)
        {
            using (FileStream stream = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite))
            {
                try
                {
                    return Read(stream);
                }
                catch (InvalidDataException ex)
                {
                    throw new InvalidDataException(path + ": " + ex.Message, ex);
                }
            }
        }

        /// <summary>
        /// Reads a palette PNG. Throws InvalidDataException, with a text that says why, for a file that is no
        /// PNG, of another color type, interlaced, of another bit depth or cut short.
        /// </summary>
        public static PaletteImage Read(Stream stream)
        {
            byte[] signature = new byte[PngContainer.Signature.Length];
            if (ReadFully(stream, signature, 0, signature.Length) < signature.Length || !HasSignature(signature))
            {
                throw new InvalidDataException("not a PNG file");
            }
            int width = 0, height = 0, bitDepth = 0;
            bool headerRead = false;
            Color[] palette = null;
            byte[] transparency = null;
            var data = new MemoryStream();
            while (true)
            {
                byte[] lengthAndType = new byte[8];
                if (ReadFully(stream, lengthAndType, 0, 8) < 8)
                {
                    throw new InvalidDataException("the PNG file ends before its IEND chunk");
                }
                long length = ReadUInt32(lengthAndType, 0);
                string type = Encoding.ASCII.GetString(lengthAndType, 4, 4);
                if (length > int.MaxValue - 4)
                {
                    throw new InvalidDataException("the PNG chunk " + type + " is too long");
                }
                byte[] chunk = new byte[length + 4]; // and its CRC, which is not checked
                if (ReadFully(stream, chunk, 0, chunk.Length) < chunk.Length)
                {
                    throw new InvalidDataException("the PNG chunk " + type + " is cut short");
                }
                if (!headerRead && type != "IHDR")
                {
                    throw new InvalidDataException("the PNG file does not start with its IHDR chunk");
                }
                switch (type)
                {
                    case "IHDR":
                        if (length < 13)
                        {
                            throw new InvalidDataException("the PNG chunk IHDR is too short");
                        }
                        width = CheckedSize(ReadUInt32(chunk, 0));
                        height = CheckedSize(ReadUInt32(chunk, 4));
                        bitDepth = chunk[8];
                        int colorType = chunk[9];
                        if (colorType != PALETTE_COLOR_TYPE)
                        {
                            throw new InvalidDataException(string.Format(
                                "the PNG file has color type {0}, not a palette (color type 3)", colorType));
                        }
                        if (bitDepth != 1 && bitDepth != 2 && bitDepth != 4 && bitDepth != 8)
                        {
                            throw new InvalidDataException(string.Format("the palette PNG file has bit depth {0}", bitDepth));
                        }
                        if (chunk[12] != 0)
                        {
                            throw new InvalidDataException("the PNG file is interlaced");
                        }
                        headerRead = true;
                        break;
                    case "PLTE":
                        palette = new Color[length / 3];
                        for (int i = 0; i < palette.Length; ++i)
                        {
                            palette[i] = Color.FromArgb(chunk[i * 3], chunk[i * 3 + 1], chunk[i * 3 + 2]);
                        }
                        break;
                    case "tRNS":
                        transparency = new byte[length];
                        Array.Copy(chunk, transparency, length);
                        break;
                    case "IDAT":
                        data.Write(chunk, 0, (int)length);
                        break;
                    case "IEND":
                        if (palette == null)
                        {
                            throw new InvalidDataException("the palette PNG file has no PLTE chunk");
                        }
                        return new PaletteImage(width, height, Decode(data.ToArray(), width, height, bitDepth),
                            palette, transparency);
                }
            }
        }

        /// <summary>
        /// Writes the image as a palette PNG: color type 3, bit depth 8, not interlaced, the palette (1 to 256
        /// entries; their alpha is not written) and, when Transparency is not null, a tRNS chunk of it.
        /// DeflateStream compresses differently on each framework: the file is the same in its pixels, not in its
        /// bytes. Throws an ArgumentException for an image without pixels, a palette of no entry or more than
        /// 256, or a Transparency longer than the palette.
        /// </summary>
        public void Write(Stream stream)
        {
            if (Palette.Length == 0 || Palette.Length > 256)
            {
                throw new ArgumentException(string.Format("A palette PNG has 1 to 256 colors, not {0}.", Palette.Length));
            }
            if (Transparency != null && Transparency.Length > Palette.Length)
            {
                throw new ArgumentException("The transparency has more entries than the palette.");
            }
            byte[] plte = new byte[Palette.Length * 3];
            for (int i = 0; i < Palette.Length; ++i)
            {
                plte[i * 3] = Palette[i].R;
                plte[i * 3 + 1] = Palette[i].G;
                plte[i * 3 + 2] = Palette[i].B;
            }
            PngContainer.Write(stream, Width, Height, PALETTE_COLOR_TYPE, Width, Indices, Tuple.Create("PLTE", plte),
                Transparency != null ? Tuple.Create("tRNS", Transparency) : null);
        }

        /// <summary>
        /// Writes the image as a palette PNG file (Write(Stream)), creating or replacing it; the file is opened
        /// once the image is encoded, so that a refused image leaves it as it was.
        /// </summary>
        public void Write(string path)
        {
            var encoded = new MemoryStream();
            Write(encoded);
            PngContainer.WriteFile(path, encoded);
        }

        private static bool HasSignature(byte[] bytes)
        {
            for (int i = 0; i < PngContainer.Signature.Length; ++i)
            {
                if (bytes[i] != PngContainer.Signature[i])
                {
                    return false;
                }
            }
            return true;
        }

        private static long ReadUInt32(byte[] bytes, int offset)
        {
            return ((long)bytes[offset] << 24) | ((long)bytes[offset + 1] << 16) | ((long)bytes[offset + 2] << 8) |
                bytes[offset + 3];
        }

        private static int CheckedSize(long size)
        {
            if (size > int.MaxValue)
            {
                throw new InvalidDataException("the PNG file's size is too large");
            }
            return (int)size;
        }

        private static int ReadFully(Stream stream, byte[] buffer, int offset, int count)
        {
            int total = 0;
            while (total < count)
            {
                int read = stream.Read(buffer, offset + total, count - total);
                if (read == 0)
                {
                    break;
                }
                total += read;
            }
            return total;
        }

        // The zlib stream of the IDAT chunks: two header bytes, then deflate; each row is a filter type byte and
        // the row's bytes, filtered against the row above; a byte holds 8 / bitDepth pixels, the first in its
        // highest bits
        private static byte[] Decode(byte[] zlib, int width, int height, int bitDepth)
        {
            if (zlib.Length < 2)
            {
                throw new InvalidDataException("the PNG file's image data is cut short");
            }
            int rowBytes = (int)(((long)width * bitDepth + 7) / 8);
            byte[] filtered = new byte[(long)(rowBytes + 1) * height];
            using (var deflate = new DeflateStream(new MemoryStream(zlib, 2, zlib.Length - 2), CompressionMode.Decompress))
            {
                if (ReadFully(deflate, filtered, 0, filtered.Length) < filtered.Length)
                {
                    throw new InvalidDataException("the PNG file's image data is cut short");
                }
            }

            byte[] indices = new byte[(long)width * height];
            byte[] row = new byte[rowBytes];
            byte[] above = new byte[rowBytes];
            int pixelsPerByte = 8 / bitDepth;
            int mask = (1 << bitDepth) - 1;
            for (int y = 0; y < height; ++y)
            {
                int start = y * (rowBytes + 1);
                Unfilter(filtered[start], filtered, start + 1, row, above, y);
                int at = y * width;
                if (bitDepth == 8)
                {
                    Array.Copy(row, 0, indices, at, width);
                }
                else
                {
                    for (int x = 0; x < width; ++x)
                    {
                        int shift = 8 - bitDepth * (x % pixelsPerByte + 1);
                        indices[at + x] = (byte)((row[x / pixelsPerByte] >> shift) & mask);
                    }
                }
                byte[] swap = above;
                above = row;
                row = swap;
            }
            return indices;
        }

        // The five filters of PNG on a row of bytes, a pixel being one byte back (the rule for depths up to 8);
        // the row above is zeros for the first row
        private static void Unfilter(byte filter, byte[] source, int offset, byte[] row, byte[] above, int y)
        {
            for (int i = 0; i < row.Length; ++i)
            {
                int left = i > 0 ? row[i - 1] : 0;
                int up = y > 0 ? above[i] : 0;
                int upLeft = y > 0 && i > 0 ? above[i - 1] : 0;
                int value = source[offset + i];
                switch (filter)
                {
                    case 0:
                        break;
                    case 1:
                        value += left;
                        break;
                    case 2:
                        value += up;
                        break;
                    case 3:
                        value += (left + up) / 2;
                        break;
                    case 4:
                        value += Paeth(left, up, upLeft);
                        break;
                    default:
                        throw new InvalidDataException(string.Format("the PNG file has a row of filter type {0}", filter));
                }
                row[i] = (byte)value;
            }
        }

        private static int Paeth(int left, int up, int upLeft)
        {
            int estimate = left + up - upLeft;
            int toLeft = Math.Abs(estimate - left);
            int toUp = Math.Abs(estimate - up);
            int toUpLeft = Math.Abs(estimate - upLeft);
            if (toLeft <= toUp && toLeft <= toUpLeft)
            {
                return left;
            }
            return toUp <= toUpLeft ? up : upLeft;
        }
    }
}
