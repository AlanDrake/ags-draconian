using System;
using System.Drawing;
using AGS.Types;

namespace AGS.Editor
{
    /// <summary>
    /// The pixel formats of ags_editor_native (agsn_pixel_format). The 32-bit pixels are A8R8G8B8 in the byte order
    /// B, G, R, A, which GDI+ and Avalonia take as they are.
    /// </summary>
    public enum NativePixelFormat
    {
        Undefined = 0,
        Indexed8 = 1,
        R5G5B5 = 2,
        R5G6B5 = 3,
        R8G8B8 = 4,
        A8R8G8B8 = 5,
        // A palette index in 1 bit, eight pixels a byte, the first in the highest bit; an input of Create only
        Indexed1 = 6,
        // A palette index in 4 bits, two pixels a byte, the first in the high half; an input of Create only
        Indexed4 = 7,
    }

    /// <summary>
    /// An image that ags_editor_native holds: the result of a load, a conversion or a drawing, and the input of a
    /// conversion, a sprite file's writer or a GUI's drawing. Its pixels stay in the library; a caller takes them as
    /// bytes (CopyPixels, CopyArgb), its palette as colors (CopyPalette), an indexed image as a PaletteImage
    /// (ToPaletteImage), and gives them the same way (Create, FromPaletteImage). A failed call throws an
    /// AGSEditorException with the library's text. Disposing frees the library's image.
    /// </summary>
    public sealed class NativeImage : IDisposable
    {
        private readonly NativeImageHandle _handle;
        private readonly AgsnImageInfo _info;

        internal NativeImage(NativeImageHandle handle)
        {
            _handle = handle;
            NativeApi.Check(NativeApi.agsn_image_get_info(handle, out _info));
        }

        internal NativeImageHandle Handle
        {
            get { return _handle; }
        }

        public int Width
        {
            get { return _info.Width; }
        }

        public int Height
        {
            get { return _info.Height; }
        }

        public NativePixelFormat Format
        {
            get { return (NativePixelFormat)_info.Format; }
        }

        /// <summary>
        /// The format that the file held (a 4-bit file is loaded as Indexed8).
        /// </summary>
        public NativePixelFormat SourceFormat
        {
            get { return (NativePixelFormat)_info.SourceFormat; }
        }

        /// <summary>
        /// The bits per pixel in the file: 1, 4, 8, 15, 16, 24 or 32.
        /// </summary>
        public int SourceBits
        {
            get { return _info.SourceBits; }
        }

        /// <summary>
        /// The bytes of a row of pixels without padding: Width times the format's bytes per pixel.
        /// </summary>
        public int RowBytes
        {
            get { return (int)RowBytesOf(Format, Width); }
        }

        /// <summary>
        /// Loads an image file (.bmp, .pcx or .png, by its extension). An indexed image has the file's palette.
        /// </summary>
        public static NativeImage Load(string path)
        {
            return new NativeImage(NativeApi.Check(NativeApi.agsn_image_load(path)));
        }

        /// <summary>
        /// An image of the pixels given: rows stride bytes apart, from the top. An indexed format takes the palette
        /// (at most 256 colors, their alpha included; the others are transparent black); the other formats read none.
        /// </summary>
        public static NativeImage Create(int width, int height, NativePixelFormat format, byte[] pixels, int stride,
            Color[] palette = null)
        {
            CheckRows(width, height, format, pixels, stride);
            AgsnRgba[] entries = palette != null ? ToRgba(palette) : null;
            return new NativeImage(NativeApi.Check(NativeApi.agsn_image_create(width, height, (int)format, pixels,
                NativeApi.Size(stride), entries, entries != null ? entries.Length : 0)));
        }

        /// <summary>
        /// An indexed image of a PaletteImage: its indices and its palette, with the alpha of its tRNS chunk.
        /// </summary>
        public static NativeImage FromPaletteImage(PaletteImage image)
        {
            var palette = new Color[Math.Min(image.Palette.Length, 256)];
            for (int i = 0; i < palette.Length; ++i)
            {
                int alpha = image.Transparency != null && i < image.Transparency.Length ? image.Transparency[i] : 255;
                palette[i] = Color.FromArgb(alpha, image.Palette[i]);
            }
            return Create(image.Width, image.Height, NativePixelFormat.Indexed8, image.Indices, image.Width, palette);
        }

        /// <summary>
        /// The rows of pixels, RowBytes each, without padding.
        /// </summary>
        public byte[] CopyPixels()
        {
            int row = RowBytes;
            var pixels = new byte[(long)row * Height];
            NativeApi.Check(NativeApi.agsn_image_copy_pixels(_handle, pixels, NativeApi.Size(pixels.LongLength),
                NativeApi.Size(row)));
            return pixels;
        }

        /// <summary>
        /// The 256 colors of the palette (an image that is not indexed has 256 transparent black ones).
        /// </summary>
        public Color[] CopyPalette()
        {
            var entries = new AgsnRgba[256];
            NativeApi.Check(NativeApi.agsn_image_copy_palette(_handle, entries));
            var palette = new Color[entries.Length];
            for (int i = 0; i < entries.Length; ++i)
            {
                palette[i] = Color.FromArgb(entries[i].A, entries[i].R, entries[i].G, entries[i].B);
            }
            return palette;
        }

        /// <summary>
        /// The pixels as A8R8G8B8, four bytes a pixel in the order B, G, R, A, Width * 4 bytes a row: an indexed image
        /// through the palette given (its own when null), its index 0 with alpha 0; a 15-, 16- or 24-bit image with its
        /// mask color at alpha 0; a 32-bit image as it is.
        /// </summary>
        public byte[] CopyArgb(Color[] palette = null)
        {
            var argb = new byte[(long)Width * 4 * Height];
            NativeApi.Check(NativeApi.agsn_image_copy_argb(_handle, palette != null ? ToRgba(palette, 256) : null, argb,
                NativeApi.Size(argb.LongLength), NativeApi.Size(Width * 4)));
            return argb;
        }

        /// <summary>
        /// An Indexed8 image as a PaletteImage: its indices and its 256 colors, opaque, with their alpha as the
        /// transparency of the palette entries.
        /// </summary>
        public PaletteImage ToPaletteImage()
        {
            if (Format != NativePixelFormat.Indexed8)
            {
                throw new InvalidOperationException("The image is not indexed.");
            }
            Color[] colors = CopyPalette();
            var opaque = new Color[colors.Length];
            var alpha = new byte[colors.Length];
            for (int i = 0; i < colors.Length; ++i)
            {
                opaque[i] = Color.FromArgb(255, colors[i]);
                alpha[i] = colors[i].A;
            }
            return new PaletteImage(Width, Height, CopyPixels(), opaque, alpha);
        }

        /// <summary>
        /// Saves pixel rows (stride bytes apart) as an image file, its format by the extension: Indexed8 with the
        /// palette given, R5G6B5, R8G8B8 or A8R8G8B8 (without its alpha when skipAlpha).
        /// </summary>
        public static void Save(string path, int width, int height, NativePixelFormat format, byte[] pixels, int stride,
            Color[] palette, bool skipAlpha)
        {
            CheckRows(width, height, format, pixels, stride);
            NativeApi.Check(NativeApi.agsn_image_save(path, width, height, (int)format, pixels, NativeApi.Size(stride),
                palette != null ? ToRgba(palette, 256) : null, skipAlpha ? 1 : 0));
        }

        /// <summary>
        /// Saves the image as a file, its format by the extension, with its own palette.
        /// </summary>
        public void Save(string path)
        {
            Save(path, Width, Height, Format, CopyPixels(), RowBytes, CopyPalette(), false);
        }

        public void Dispose()
        {
            _handle.Dispose();
        }

        // The bytes of a row of pixels without padding; width is not negative
        internal static long RowBytesOf(NativePixelFormat format, int width)
        {
            switch (format)
            {
                case NativePixelFormat.Indexed1: return (width + 7L) / 8;
                case NativePixelFormat.Indexed4: return (width + 1L) / 2;
                case NativePixelFormat.Indexed8: return width;
                case NativePixelFormat.R5G5B5:
                case NativePixelFormat.R5G6B5: return width * 2L;
                case NativePixelFormat.R8G8B8: return width * 3L;
                case NativePixelFormat.A8R8G8B8: return width * 4L;
                default: throw new ArgumentException("Unknown pixel format " + format + ".");
            }
        }

        /// <summary>
        /// Throws an ArgumentException unless pixels hold height rows of the format and width, stride bytes apart: at
        /// least stride * (height - 1) plus a row's bytes. An empty or negative size is left to the library, which
        /// refuses it.
        /// </summary>
        internal static void CheckRows(int width, int height, NativePixelFormat format, byte[] pixels, int stride)
        {
            if (pixels == null)
            {
                throw new ArgumentException("No pixels.");
            }
            if (width <= 0 || height <= 0)
            {
                return;
            }
            long row = RowBytesOf(format, width);
            if (stride < row || pixels.LongLength < (long)stride * (height - 1) + row)
            {
                throw new ArgumentException("The pixels are not the rows of the size and stride.");
            }
        }

        // The colors as the library's palette entries, padded with transparent black to count when count is given
        internal static AgsnRgba[] ToRgba(Color[] colors, int count = 0)
        {
            if (count > 0 && colors.Length > count)
            {
                throw new ArgumentException("A palette has at most " + count + " colors.");
            }
            var entries = new AgsnRgba[Math.Max(count, colors.Length)];
            for (int i = 0; i < colors.Length; ++i)
            {
                entries[i] = new AgsnRgba { R = colors[i].R, G = colors[i].G, B = colors[i].B, A = colors[i].A };
            }
            return entries;
        }
    }
}
