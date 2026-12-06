using AGS.Types;
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Imaging;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;

namespace AGS.Editor
{
    /// <summary>
    /// Draws sprites as a sheet that a client of the MCP server shows to a model (the tool picture): pages of at
    /// most 200 cells and 1932 pixels a side, a PNG under 500,000 bytes, every pixel opaque. Each cell has the
    /// sprite's number above it in the sheet's own 6x10 digits, light on dark, and the sprite over a checker of
    /// two grays, nearest neighbor at a whole scale; a sprite larger than its page's cell is drawn smaller by a
    /// whole divisor. A sheet of one sprite has no number. The numbers are measured with a real client
    /// (Claude Code): a larger picture is shrunk, a larger PNG re-encoded lossy, transparency shown as white, a
    /// smaller font misread and more cells miscounted, and none of it told to the model.
    /// </summary>
    public static class SpriteSheetPicture
    {
        public const int MAX_SIDE = 1932;
        public const int MAX_CELLS = 200;
        public const int MAX_PNG_BYTES = 500000;
        public const int MAX_COLUMNS = 20;
        // The largest cell side of a sheet of several sprites, before the scale
        public const int CELL_CAP = 256;
        // The scale chosen for a page of at most AUTO_SCALE_CELLS: the largest up to AUTO_SCALE_MAX that keeps
        // the cell's longer side at or under AUTO_SCALE_SIDE
        public const int AUTO_SCALE_CELLS = 20;
        public const int AUTO_SCALE_MAX = 4;
        public const int AUTO_SCALE_SIDE = 128;
        public const int MAX_SCALE = 8;
        // Around and between the cells
        public const int GAP = 2;
        public const int DIGIT_WIDTH = 6;
        public const int DIGIT_HEIGHT = 10;
        // The label band above a sprite: the digits with 2 pixels above and below, as wide as five digits
        // (a number below 90,000) with 2 pixels each side at the least
        public const int LABEL_HEIGHT = DIGIT_HEIGHT + 4;
        public const int LABEL_WIDTH = 5 * (DIGIT_WIDTH + 1) - 1 + 4;
        public const int CHECKER_SIZE = 8;

        public static readonly Color Background = Color.FromArgb(32, 32, 32);
        public static readonly Color Digits = Color.FromArgb(240, 240, 240);
        public static readonly Color CheckerLight = Color.FromArgb(168, 168, 168);
        public static readonly Color CheckerDark = Color.FromArgb(120, 120, 120);

        // The digits 0 to 9, ten rows of six pixels each ('#' drawn)
        private static readonly string[][] Font =
        {
            new[] { ".####.", "##..##", "##..##", "##..##", "##..##", "##..##", "##..##", "##..##", "##..##", ".####." },
            new[] { "..##..", ".###..", "####..", "..##..", "..##..", "..##..", "..##..", "..##..", "..##..", "######" },
            new[] { ".####.", "##..##", "....##", "....##", "...##.", "..##..", ".##...", "##....", "##....", "######" },
            new[] { ".####.", "##..##", "....##", "....##", "..###.", "....##", "....##", "....##", "##..##", ".####." },
            new[] { "...##.", "..###.", ".####.", "##.##.", "##.##.", "######", "...##.", "...##.", "...##.", "...##." },
            new[] { "######", "##....", "##....", "#####.", "....##", "....##", "....##", "....##", "##..##", ".####." },
            new[] { ".####.", "##..##", "##....", "##....", "#####.", "##..##", "##..##", "##..##", "##..##", ".####." },
            new[] { "######", "....##", "....##", "...##.", "...##.", "..##..", "..##..", ".##...", ".##...", ".##..." },
            new[] { ".####.", "##..##", "##..##", "##..##", ".####.", "##..##", "##..##", "##..##", "##..##", ".####." },
            new[] { ".####.", "##..##", "##..##", "##..##", "##..##", ".#####", "....##", "....##", "##..##", ".####." },
        };

        /// <summary>
        /// The geometry of one page: which sprites (First and Count, indexes into the list), the cell of the
        /// sprites before the scale, the scale, the columns and rows, and the picture's size.
        /// </summary>
        public sealed class PageLayout
        {
            public int First;
            public int Count;
            public int CellWidth;
            public int CellHeight;
            public int Scale;
            public int Columns;
            public int Rows;
            // A sheet of one sprite: no number, no gap
            public bool Single;
            public int Width;
            public int Height;

            public int Gap
            {
                get { return Single ? 0 : GAP; }
            }

            // A cell's size on the picture: the label band above the sprite's area, at least as wide as the label
            public int OuterWidth
            {
                get { return Single ? CellWidth * Scale : Math.Max(CellWidth * Scale, LABEL_WIDTH); }
            }

            public int OuterHeight
            {
                get { return Single ? CellHeight * Scale : LABEL_HEIGHT + CellHeight * Scale; }
            }
        }

        /// <summary>
        /// The page that starts at the sprite first, with at most limit sprites: the sprites that fit. One cell
        /// size for the page, the largest width and height of its sprites, each capped (256, or 1932 for a list of
        /// one sprite); the scale asked (1 to 8) or chosen (0); a scale is lowered until a cell fits on the
        /// picture; the columns that fit, at most 20 and no more than the sprites; fewer sprites when the rows
        /// would not fit.
        /// </summary>
        public static PageLayout LayoutPage(IList<Size> sizes, int first, int limit, int scale)
        {
            bool single = sizes.Count == 1;
            int cap = single ? MAX_SIDE : CELL_CAP;
            int count = Math.Min(Math.Min(limit, MAX_CELLS), sizes.Count - first);
            if (count < 1)
            {
                throw new ArgumentOutOfRangeException(nameof(first));
            }
            while (true)
            {
                var page = new PageLayout { First = first, Count = count, Single = single };
                IEnumerable<Size> ofPage = sizes.Skip(first).Take(count);
                page.CellWidth = Math.Max(1, Math.Min(cap, ofPage.Max(s => s.Width)));
                page.CellHeight = Math.Max(1, Math.Min(cap, ofPage.Max(s => s.Height)));
                int longer = Math.Max(page.CellWidth, page.CellHeight);
                page.Scale = Math.Min(scale, MAX_SCALE);
                if (page.Scale < 1)
                {
                    page.Scale = 1;
                    while (count <= AUTO_SCALE_CELLS && page.Scale < AUTO_SCALE_MAX && longer * (page.Scale + 1) <= AUTO_SCALE_SIDE)
                    {
                        page.Scale++;
                    }
                }
                while (page.Scale > 1 && (page.OuterWidth + 2 * page.Gap > MAX_SIDE || page.OuterHeight + 2 * page.Gap > MAX_SIDE))
                {
                    page.Scale--;
                }
                int fitColumns = (MAX_SIDE - page.Gap) / (page.OuterWidth + page.Gap);
                int fitRows = (MAX_SIDE - page.Gap) / (page.OuterHeight + page.Gap);
                page.Columns = Math.Min(MAX_COLUMNS, Math.Min(count, fitColumns));
                if (page.Columns * fitRows < count)
                {
                    // Fewer sprites: the cell can only shrink, so this ends
                    count = page.Columns * fitRows;
                    continue;
                }
                page.Rows = (count + page.Columns - 1) / page.Columns;
                page.Width = page.Gap + page.Columns * (page.OuterWidth + page.Gap);
                page.Height = page.Gap + page.Rows * (page.OuterHeight + page.Gap);
                return page;
            }
        }

        /// <summary>
        /// The pages of all the sprites, at most 200 to a page, without the byte limit (Compose).
        /// </summary>
        public static List<PageLayout> Layout(IList<Size> sizes, int scale)
        {
            var pages = new List<PageLayout>();
            for (int first = 0; first < sizes.Count; first += pages[pages.Count - 1].Count)
            {
                pages.Add(LayoutPage(sizes, first, MAX_CELLS, scale));
            }
            return pages;
        }

        /// <summary>
        /// The whole divisor that draws a sprite of the size inside the cell, 1 when it fits.
        /// </summary>
        public static int Divisor(int width, int height, int cellWidth, int cellHeight)
        {
            return Math.Max(1, Math.Max((width + cellWidth - 1) / cellWidth, (height + cellHeight - 1) / cellHeight));
        }

        /// <summary>
        /// The page of the sheet of the sprites of the numbers, in their order: sizeOf gives a sprite's size
        /// for the layout, read its pixels (null draws an empty cell), and the composer disposes what read
        /// gives. The pages are laid out from the first: a page whose PNG is not under 500,000 bytes holds half
        /// as many sprites (unless it holds one), and the pages after it move. Throws an AGSEditorException for
        /// no numbers or a page past the last.
        /// </summary>
        public static SpritePicture Compose(IList<int> numbers, Func<int, Size> sizeOf, Func<int, Bitmap> read, int scale, int page)
        {
            if (numbers.Count == 0)
            {
                throw new AGSEditorException("There are no sprites to draw.");
            }
            List<Size> sizes = numbers.Select(sizeOf).ToList();
            int first = 0;
            for (int pageNumber = 1; ; ++pageNumber)
            {
                if (first >= sizes.Count)
                {
                    throw new AGSEditorException("There is no page " + page + ": the sprites fill " + (pageNumber - 1) + ".");
                }
                int limit = MAX_CELLS;
                PageLayout layout;
                while (true)
                {
                    layout = LayoutPage(sizes, first, limit, scale);
                    // A page before the one asked is drawn only when its PNG could reach the limit: then
                    // where it ends depends on its bytes
                    long rawBytes = (long)layout.Width * layout.Height * 3 + layout.Height + 4096;
                    if (pageNumber < page && rawBytes < MAX_PNG_BYTES)
                    {
                        break;
                    }
                    var shrunk = new Dictionary<int, int>();
                    byte[] png = Draw(layout, numbers, read, shrunk);
                    if (png.Length >= MAX_PNG_BYTES && layout.Count > 1)
                    {
                        limit = layout.Count / 2;
                        continue;
                    }
                    if (pageNumber == page)
                    {
                        int pages = page;
                        for (int next = first + layout.Count; next < sizes.Count; next += LayoutPage(sizes, next, MAX_CELLS, scale).Count)
                        {
                            pages++;
                        }
                        return new SpritePicture
                        {
                            Png = png,
                            Width = layout.Width,
                            Height = layout.Height,
                            Page = page,
                            Pages = pages,
                            Scale = layout.Scale,
                            Columns = layout.Columns,
                            Numbers = numbers.Skip(first).Take(layout.Count).ToList(),
                            Count = numbers.Count,
                            Shrunk = shrunk,
                        };
                    }
                    break;
                }
                first += layout.Count;
            }
        }

        // The page as a PNG, with the sprites drawn smaller and their divisors
        private static byte[] Draw(PageLayout layout, IList<int> numbers, Func<int, Bitmap> read, IDictionary<int, int> shrunk)
        {
            int stride = (layout.Width * 3 + 3) & ~3;
            var pixels = new byte[stride * layout.Height];
            for (int y = 0; y < layout.Height; ++y)
            {
                for (int x = 0; x < layout.Width; ++x)
                {
                    Put(pixels, stride, x, y, Background);
                }
            }

            for (int i = 0; i < layout.Count; ++i)
            {
                int number = numbers[layout.First + i];
                int left = layout.Gap + (i % layout.Columns) * (layout.OuterWidth + layout.Gap);
                int top = layout.Gap + (i / layout.Columns) * (layout.OuterHeight + layout.Gap);
                if (!layout.Single)
                {
                    // The number, cut at the cell's right edge
                    string digits = number.ToString(System.Globalization.CultureInfo.InvariantCulture);
                    for (int d = 0; d < digits.Length; ++d)
                    {
                        string[] glyph = Font[digits[d] - '0'];
                        for (int row = 0; row < DIGIT_HEIGHT; ++row)
                        {
                            for (int column = 0; column < DIGIT_WIDTH; ++column)
                            {
                                int x = left + 2 + d * (DIGIT_WIDTH + 1) + column;
                                if (glyph[row][column] == '#' && x < left + layout.OuterWidth)
                                {
                                    Put(pixels, stride, x, top + 2 + row, Digits);
                                }
                            }
                        }
                    }
                    top += LABEL_HEIGHT;
                }

                using (Bitmap sprite = read(number))
                {
                    if (sprite == null)
                    {
                        continue;
                    }
                    int width = sprite.Width;
                    int height = sprite.Height;
                    var argb = new int[width * height];
                    BitmapData data = sprite.LockBits(new Rectangle(0, 0, width, height), ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb);
                    try
                    {
                        for (int y = 0; y < height; ++y)
                        {
                            Marshal.Copy(data.Scan0 + y * data.Stride, argb, y * width, width);
                        }
                    }
                    finally
                    {
                        sprite.UnlockBits(data);
                    }

                    int divisor = Divisor(width, height, layout.CellWidth, layout.CellHeight);
                    if (divisor > 1)
                    {
                        shrunk[number] = divisor;
                    }
                    int scale = layout.Scale;
                    int drawnWidth = (width + divisor - 1) / divisor * scale;
                    int drawnHeight = (height + divisor - 1) / divisor * scale;
                    for (int y = 0; y < drawnHeight; ++y)
                    {
                        for (int x = 0; x < drawnWidth; ++x)
                        {
                            int source = argb[(y / scale) * divisor * width + (x / scale) * divisor];
                            int alpha = (source >> 24) & 0xFF;
                            Color under = ((x / CHECKER_SIZE + y / CHECKER_SIZE) & 1) == 0 ? CheckerLight : CheckerDark;
                            Put(pixels, stride, left + x, top + y, Color.FromArgb(
                                Blend((source >> 16) & 0xFF, under.R, alpha),
                                Blend((source >> 8) & 0xFF, under.G, alpha),
                                Blend(source & 0xFF, under.B, alpha)));
                        }
                    }
                }
            }

            using (var sheet = new Bitmap(layout.Width, layout.Height, PixelFormat.Format24bppRgb))
            using (var png = new MemoryStream())
            {
                BitmapData data = sheet.LockBits(new Rectangle(0, 0, layout.Width, layout.Height), ImageLockMode.WriteOnly, PixelFormat.Format24bppRgb);
                try
                {
                    for (int y = 0; y < layout.Height; ++y)
                    {
                        Marshal.Copy(pixels, y * stride, data.Scan0 + y * data.Stride, layout.Width * 3);
                    }
                }
                finally
                {
                    sheet.UnlockBits(data);
                }
                sheet.Save(png, ImageFormat.Png);
                return png.ToArray();
            }
        }

        private static int Blend(int over, int under, int alpha)
        {
            return (over * alpha + under * (255 - alpha) + 127) / 255;
        }

        // A pixel of the 24-bit buffer, stored blue, green, red
        private static void Put(byte[] pixels, int stride, int x, int y, Color color)
        {
            int at = y * stride + x * 3;
            pixels[at] = color.B;
            pixels[at + 1] = color.G;
            pixels[at + 2] = color.R;
        }
    }
}
