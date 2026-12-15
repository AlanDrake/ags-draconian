using NUnit.Framework;
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Imaging;
using System.Linq;
using System.Runtime.InteropServices;

namespace AGS.Editor
{
    /// <summary>
    /// What the comparisons of the C++/CLI bridge and ags_editor_native share: a GDI+ bitmap handed to the library as
    /// the front end hands it (GdiToNative), the pixels of either side, and the list of differences with the known
    /// ones, each with its reason, where the library is right and the bridge is not.
    /// </summary>
    internal static class NativeComparison
    {
        /// <summary>
        /// Fails unless ags_editor_native is beside the tests, saying how to build it.
        /// </summary>
        public static void RequireTheLibrary()
        {
            try
            {
                Assert.That(EditorNativeLibrary.ApiVersion, Is.EqualTo(EditorNativeLibrary.ExpectedApiVersion),
                    "the library beside the tests has another interface than the wrapper: build it again");
            }
            catch (DllNotFoundException e)
            {
                Assert.Fail("ags_editor_native was not found beside the tests (" + e.Message + "): build the solution "
                    + "Solutions/AGS.Editor.Full.sln, whose project EditorNative.Lib makes it, and the tests again.");
            }
        }

        /// <summary>
        /// The bitmap as an image of the library: its rows and its palette as they are, in the format of its pixels; a
        /// Format32bppRgb bitmap, whose fourth byte is no alpha, with alpha 255.
        /// </summary>
        public static NativeImage GdiToNative(Bitmap bitmap)
        {
            NativePixelFormat format;
            switch (bitmap.PixelFormat)
            {
                case PixelFormat.Format1bppIndexed: format = NativePixelFormat.Indexed1; break;
                case PixelFormat.Format4bppIndexed: format = NativePixelFormat.Indexed4; break;
                case PixelFormat.Format8bppIndexed: format = NativePixelFormat.Indexed8; break;
                case PixelFormat.Format16bppRgb555: format = NativePixelFormat.R5G5B5; break;
                case PixelFormat.Format16bppRgb565: format = NativePixelFormat.R5G6B5; break;
                case PixelFormat.Format24bppRgb: format = NativePixelFormat.R8G8B8; break;
                case PixelFormat.Format32bppRgb:
                case PixelFormat.Format32bppArgb: format = NativePixelFormat.A8R8G8B8; break;
                default: throw new ArgumentException("No native format for " + bitmap.PixelFormat);
            }
            int stride;
            byte[] pixels = RawPixels(bitmap, out stride);
            if (bitmap.PixelFormat == PixelFormat.Format32bppRgb)
            {
                for (int i = 3; i < pixels.Length; i += 4)
                {
                    pixels[i] = 255;
                }
            }
            Color[] palette = (bitmap.PixelFormat & PixelFormat.Indexed) != 0 ? bitmap.Palette.Entries : null;
            return NativeImage.Create(bitmap.Width, bitmap.Height, format, pixels, stride, palette);
        }

        /// <summary>
        /// The bitmap's memory, rows stride bytes apart, in its own format.
        /// </summary>
        public static byte[] RawPixels(Bitmap bitmap, out int stride)
        {
            BitmapData data = bitmap.LockBits(new Rectangle(0, 0, bitmap.Width, bitmap.Height), ImageLockMode.ReadOnly,
                bitmap.PixelFormat);
            try
            {
                stride = data.Stride;
                var pixels = new byte[stride * bitmap.Height];
                Marshal.Copy(data.Scan0, pixels, 0, pixels.Length);
                return pixels;
            }
            finally
            {
                bitmap.UnlockBits(data);
            }
        }

        /// <summary>
        /// The rows of the bitmap without their padding: width times the bytes of a pixel each.
        /// </summary>
        public static byte[] PackedPixels(Bitmap bitmap, int bytesPerPixel)
        {
            int stride;
            byte[] raw = RawPixels(bitmap, out stride);
            int row = bitmap.Width * bytesPerPixel;
            var packed = new byte[row * bitmap.Height];
            for (int y = 0; y < bitmap.Height; ++y)
            {
                Array.Copy(raw, y * stride, packed, y * row, row);
            }
            return packed;
        }

        /// <summary>
        /// The colors of a 32-bit bitmap as 0xRRGGBB, row by row: what a DC shows, without alpha.
        /// </summary>
        public static int[] Rgb(Bitmap bitmap)
        {
            using (Bitmap argb = bitmap.PixelFormat == PixelFormat.Format32bppArgb ? null : new Bitmap(bitmap))
            {
                Bitmap source = argb ?? bitmap;
                int stride;
                byte[] raw = RawPixels(source, out stride);
                var rgb = new int[source.Width * source.Height];
                for (int y = 0; y < source.Height; ++y)
                {
                    for (int x = 0; x < source.Width; ++x)
                    {
                        int at = y * stride + x * 4;
                        rgb[y * source.Width + x] = (raw[at + 2] << 16) | (raw[at + 1] << 8) | raw[at];
                    }
                }
                return rgb;
            }
        }

        /// <summary>
        /// What a DC of the size, cleared to background, shows after the library's image is put at its corner: an
        /// opaque image as it is, or one with alpha blended onto opaque magenta first, as the bridge's GUI preview does
        /// (drawGUIAt: Allegro's draw_trans_sprite with the ARGB blender of Common/gfx/blender.cpp).
        /// </summary>
        public static int[] OnDc(NativeImage image, int width, int height, int background, bool onMagenta)
        {
            var dc = Enumerable.Repeat(background & 0xFFFFFF, width * height).ToArray();
            byte[] argb = image.CopyArgb();
            for (int y = 0; y < Math.Min(height, image.Height); ++y)
            {
                for (int x = 0; x < Math.Min(width, image.Width); ++x)
                {
                    int at = (y * image.Width + x) * 4;
                    uint pixel = (uint)(argb[at] | (argb[at + 1] << 8) | (argb[at + 2] << 16) | (argb[at + 3] << 24));
                    if (onMagenta)
                    {
                        pixel = pixel == 0x00FF00FFu ? 0xFFFF00FFu : ArgbBlend(pixel, 0xFFFF00FFu);
                    }
                    dc[y * width + x] = (int)(pixel & 0xFFFFFF);
                }
            }
            return dc;
        }

        // _argb2argb_blender with the blend alpha 0xFF, as set_argb2any_blender sets it
        private static uint ArgbBlend(uint src, uint dst)
        {
            uint srcAlpha = (src >> 24) * 256 / 256;
            if (srcAlpha == 0)
            {
                return dst;
            }
            srcAlpha++;
            uint dstAlpha = dst >> 24;
            if (dstAlpha != 0)
            {
                dstAlpha++;
            }
            uint dstG = (dst & 0x00FF00) * dstAlpha / 256;
            uint dstRB = (dst & 0xFF00FF) * dstAlpha / 256;
            dstG = (((src & 0x00FF00) - (dstG & 0x00FF00)) * srcAlpha / 256 + dstG) & 0x00FF00;
            dstRB = (((src & 0xFF00FF) - (dstRB & 0xFF00FF)) * srcAlpha / 256 + dstRB) & 0xFF00FF;
            dstAlpha = 256 - (256 - srcAlpha) * (256 - dstAlpha) / 256;
            uint factor = 0x10000u / dstAlpha;
            dstG = (dstG * factor / 256) & 0x00FF00;
            dstRB = (dstRB * factor / 256) & 0xFF00FF;
            return dstRB | dstG | ((dstAlpha - 1) << 24);
        }

        /// <summary>
        /// "" when the two are the same, else how many pixels differ and the first of them.
        /// </summary>
        public static string Difference(int[] bridge, int[] library, int width)
        {
            if (bridge.Length != library.Length)
            {
                return "sizes " + bridge.Length + " and " + library.Length;
            }
            int count = 0, first = -1;
            for (int i = 0; i < bridge.Length; ++i)
            {
                if (bridge[i] != library[i])
                {
                    if (first < 0)
                    {
                        first = i;
                    }
                    ++count;
                }
            }
            return count == 0 ? string.Empty : string.Format("{0} pixels, the first at ({1},{2}): bridge {3:X6}, library {4:X6}",
                count, first % width, first / width, bridge[first], library[first]);
        }
    }

    /// <summary>
    /// A difference that the comparison expects: the cases it covers, by their names, and why the library is right
    /// there. Every case it covers must differ, and it must cover at least one.
    /// </summary>
    internal sealed class KnownDifference
    {
        public KnownDifference(string reason, Func<string, bool> covers)
        {
            Reason = reason;
            Covers = covers;
        }

        public string Reason { get; }
        public Func<string, bool> Covers { get; }

        /// <summary>
        /// The failures of a comparison: a difference that no known one covers, a case that a known one covers and
        /// that does not differ, a known one that covers no case. differences maps every compared case to "" or its
        /// difference.
        /// </summary>
        public static List<string> Failures(IDictionary<string, string> cases, IEnumerable<KnownDifference> known)
        {
            var failures = new List<string>();
            foreach (KeyValuePair<string, string> c in cases)
            {
                KnownDifference by = known.FirstOrDefault(k => k.Covers(c.Key));
                if (by == null && c.Value.Length > 0)
                {
                    failures.Add(c.Key + ": " + c.Value);
                }
                else if (by != null && c.Value.Length == 0)
                {
                    failures.Add(c.Key + ": the same, but listed as a known difference (" + by.Reason + ")");
                }
            }
            foreach (KnownDifference k in known)
            {
                if (!cases.Keys.Any(k.Covers))
                {
                    failures.Add("a known difference that covers no case: " + k.Reason);
                }
            }
            return failures;
        }
    }
}
