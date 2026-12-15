using System;
using System.Drawing;
using AGS.Types;

namespace AGS.Editor
{
    /// <summary>
    /// A font's metrics as ags_editor_native gives them: its name, the height of its glyphs, the distance of two
    /// lines, its highest character code, the box of every glyph from the pen's position, and whether it is a WFN
    /// font.
    /// </summary>
    public sealed class NativeFontMetrics
    {
        public string Name { get; internal set; }
        public int RealHeight { get; internal set; }
        public int LineSpacing { get; internal set; }
        public int TopmostChar { get; internal set; }
        public Rectangle CharBBox { get; internal set; }
        public bool IsBitmapFont { get; internal set; }
    }

    /// <summary>
    /// The game that ags_editor_native draws fonts and GUIs for, and its fonts: one game in the process, set up by
    /// Setup, which unloads every font; a font is then set by its number. The drawings are A8R8G8B8 images of what the
    /// editor's panes show at scale 1. A failed call throws an AGSEditorException with the library's text.
    /// </summary>
    public static class NativeFonts
    {
        /// <summary>
        /// Sets up the game: the project folder, in which the font files are looked for (and in its Fonts folder), and
        /// the game's color depth, anti-aliased text, clipping of GUI controls and palette. Every font must be set
        /// again after it.
        /// </summary>
        public static void Setup(string projectDir, Game game)
        {
            AgsnRgba[] palette = null;
            if (game.Palette != null)
            {
                palette = new AgsnRgba[256];
                for (int i = 0; i < 256 && i < game.Palette.Length; ++i)
                {
                    Color color = game.Palette[i].Color;
                    palette[i] = new AgsnRgba { R = color.R, G = color.G, B = color.B, A = 255 };
                }
            }
            NativeApi.Check(NativeApi.agsn_game_setup(projectDir, (int)game.Settings.ColorDepth * 8,
                game.Settings.AntiAliasFonts ? 1 : 0, game.Settings.ClipGUIControls ? 1 : 0, palette));
        }

        /// <summary>
        /// Sets the font of its number (Font.ID) from its file and its settings, as the editor's font pane does when
        /// the font changes: it is loaded again when its file, size or height definition changed, or when forceReload.
        /// </summary>
        public static void Set(AGS.Types.Font font, bool forceReload)
        {
            var info = new AgsnFontInfo
            {
                PointSize = font.PointSize,
                SizeMultiplier = font.SizeMultiplier,
                VerticalOffset = font.VerticalOffset,
                LineSpacing = font.LineSpacing,
                CharacterSpacing = font.CharacterSpacing,
                HeightDefinedBy = (int)font.HeightDefinedBy,
                OutlineStyle = (int)font.OutlineStyle,
                OutlineFont = font.OutlineFont,
                AutoOutlineStyle = (int)font.AutoOutlineStyle,
                AutoOutlineThickness = font.AutoOutlineThickness,
            };
            NativeApi.Check(NativeApi.agsn_font_set(font.ID, font.FontFileName, ref info, forceReload ? 1 : 0));
        }

        /// <summary>
        /// Unloads the font of the number, which is no font then until it is set again.
        /// </summary>
        public static void Unload(int number)
        {
            NativeApi.Check(NativeApi.agsn_font_unload(number));
        }

        public static unsafe NativeFontMetrics GetMetrics(int number)
        {
            AgsnFontMetrics metrics;
            NativeApi.Check(NativeApi.agsn_font_get_metrics(number, out metrics));
            return new NativeFontMetrics
            {
                Name = NativeApi.FromUtf8(new IntPtr(metrics.Name)),
                RealHeight = metrics.RealHeight,
                LineSpacing = metrics.LineSpacing,
                TopmostChar = metrics.TopmostChar,
                CharBBox = new Rectangle(metrics.BboxX, metrics.BboxY, metrics.BboxWidth, metrics.BboxHeight),
                IsBitmapFont = metrics.IsBitmapFont != 0,
            };
        }

        /// <summary>
        /// The character codes that the font has a glyph for.
        /// </summary>
        public static int[] GetCharCodes(int number)
        {
            int count;
            NativeApi.Check(NativeApi.agsn_font_get_char_codes(number, null, 0, out count));
            var codes = new int[count];
            NativeApi.Check(NativeApi.agsn_font_get_char_codes(number, codes, codes.Length, out count));
            return codes;
        }

        /// <summary>
        /// The point size that gives a TTF file's font (in the project folder or its Fonts folder) the pixel height.
        /// </summary>
        public static int FindTtfSize(string fileName, int pixelHeight)
        {
            int pointSize;
            NativeApi.Check(NativeApi.agsn_font_find_ttf_size(fileName, pixelHeight, out pointSize));
            return pointSize;
        }

        /// <summary>
        /// The font's characters in a table of cells, as the editor's font pane shows it at scale 1: an opaque
        /// A8R8G8B8 image. firstCell is the character (or with onlyValidChars the valid character) of the first cell.
        /// </summary>
        public static NativeImage DrawTable(int number, bool onlyValidChars, int drawX, int drawY, int cellWidth,
            int cellHeight, int cellSpaceX, int cellSpaceY, int columns, int rows, int firstCell)
        {
            var table = new AgsnFontTable
            {
                DrawX = drawX, DrawY = drawY, CellWidth = cellWidth, CellHeight = cellHeight,
                CellSpaceX = cellSpaceX, CellSpaceY = cellSpaceY, Columns = columns, Rows = rows,
                FirstCell = firstCell, OnlyValidChars = onlyValidChars ? 1 : 0,
            };
            return new NativeImage(NativeApi.Check(NativeApi.agsn_font_draw_table(number, ref table)));
        }

        /// <summary>
        /// A text drawn with the font, as the editor's font preview shows it at scale 1: an opaque A8R8G8B8 image of the
        /// size, the text from (textX, textY), its lines wrapped at maxWidth.
        /// </summary>
        public static NativeImage DrawText(int number, string text, int width, int height, int textX, int textY,
            int maxWidth, bool rightToLeft, bool outline)
        {
            var layout = new AgsnFontText
            {
                Width = width, Height = height, TextX = textX, TextY = textY, MaxWidth = maxWidth,
                RightToLeft = rightToLeft ? 1 : 0, Outline = outline ? 1 : 0,
            };
            return new NativeImage(NativeApi.Check(NativeApi.agsn_font_draw_text(number, text, ref layout)));
        }
    }
}
