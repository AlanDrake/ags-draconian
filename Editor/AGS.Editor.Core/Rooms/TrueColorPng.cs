using System;
using System.IO;

namespace AGS.Editor
{
    /// <summary>
    /// The writer of true color PNGs: color type 6 (RGBA), 8 bits a channel, not interlaced; for an image that is
    /// no palette image (the background of a room in a true color game). DeflateStream compresses differently on
    /// each framework: a file is the same in its pixels, not in its bytes.
    /// </summary>
    public static class TrueColorPng
    {
        private const int RGBA_COLOR_TYPE = 6;

        /// <summary>
        /// Writes the pixels as a PNG: rgba holds four bytes a pixel, red, green, blue and alpha, row by row from
        /// the top. Throws an ArgumentException for an image without pixels or pixels that are not of the size.
        /// </summary>
        public static void Write(Stream stream, int width, int height, byte[] rgba)
        {
            if (width <= 0 || height <= 0 || rgba == null || rgba.Length != (long)width * height * 4)
            {
                throw new ArgumentException("The pixels are not four bytes for each pixel of the size.");
            }
            PngContainer.Write(stream, width, height, RGBA_COLOR_TYPE, width * 4, rgba);
        }

        /// <summary>
        /// Writes the pixels as a PNG file (Write(Stream)), creating or replacing it; the file is opened once the
        /// image is encoded, so that refused pixels leave it as it was.
        /// </summary>
        public static void Write(string path, int width, int height, byte[] rgba)
        {
            var encoded = new MemoryStream();
            Write(encoded, width, height, rgba);
            PngContainer.WriteFile(path, encoded);
        }
    }
}
