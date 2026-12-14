using System.IO;
using System.Runtime.InteropServices;
using AGS.Types;
using Avalonia;
using Avalonia.Media.Imaging;
using Avalonia.Platform;
using DrawingColor = System.Drawing.Color;

namespace AGS.Editor.Views
{
    /// <summary>
    /// The pictures of a room's images. A palette PNG is read by PaletteImage, not by the picture decoder: of
    /// an 8-bit room in the colors the WinForms editor shows it (RoomsComponent.LoadBackground, which remaps
    /// with "exact palette": the game-wide slots of the game's palette in the game's colors, the others in the
    /// image's own), opaque, as the engine draws it; of another room in its palette's colors with the tRNS
    /// alpha, as a picture decoder gives them. A mask's picture is its indices in RoomMaskColors' colors.
    /// </summary>
    public static class RoomBitmaps
    {
        /// <summary>
        /// The picture of the room's background: the bytes a command gave it (RoomImages.BackgroundBytes), else its
        /// file's; null when it has neither.
        /// </summary>
        public static Bitmap Background(Room room, Game game, int number)
        {
            byte[] bytes = RoomImages.Of(game, room).BackgroundBytes(number);
            if (bytes == null)
            {
                string file = room.GetBackgroundFileName(number);
                if (!File.Exists(file))
                {
                    return null;
                }
                bytes = File.ReadAllBytes(file);
            }
            if (!PaletteImage.IsPaletteImage(bytes))
            {
                return new Bitmap(new MemoryStream(bytes));
            }
            PaletteImage image = PaletteImage.Read(new MemoryStream(bytes));
            return FromIndices(image, room.ColorDepth == 8 ? EightBitRoomColors(image, game) : PaletteColors(image));
        }

        /// <summary>
        /// The colors an 8-bit room's background is shown with: the image's palette, but the game palette's
        /// color in a slot that it holds game-wide; opaque.
        /// </summary>
        public static DrawingColor[] EightBitRoomColors(PaletteImage image, Game game)
        {
            var colors = new DrawingColor[256];
            for (int i = 0; i < colors.Length; ++i)
            {
                DrawingColor color = i < image.Palette.Length ? image.Palette[i] : DrawingColor.Black;
                if (i < game.Palette.Length && game.Palette[i].ColorType == PaletteColorType.Gamewide)
                {
                    color = game.Palette[i].Color;
                }
                colors[i] = DrawingColor.FromArgb(255, color);
            }
            return colors;
        }

        // The image's palette with its tRNS alpha
        private static DrawingColor[] PaletteColors(PaletteImage image)
        {
            var colors = new DrawingColor[256];
            for (int i = 0; i < colors.Length; ++i)
            {
                DrawingColor color = i < image.Palette.Length ? image.Palette[i] : DrawingColor.Black;
                int alpha = image.Transparency != null && i < image.Transparency.Length ? image.Transparency[i] : 255;
                colors[i] = DrawingColor.FromArgb(alpha, color);
            }
            return colors;
        }

        /// <summary>
        /// A picture of an image's indices in the given colors (256 of them).
        /// </summary>
        public static WriteableBitmap FromIndices(PaletteImage image, DrawingColor[] colors)
        {
            int[] premultiplied = new int[256];
            for (int i = 0; i < premultiplied.Length; ++i)
            {
                DrawingColor c = colors[i];
                int a = c.A;
                premultiplied[i] = (a << 24) | ((c.R * a / 255) << 16) | ((c.G * a / 255) << 8) | (c.B * a / 255);
            }
            int width = System.Math.Max(1, image.Width), height = System.Math.Max(1, image.Height);
            var bitmap = new WriteableBitmap(new PixelSize(width, height), new Vector(96, 96), PixelFormat.Bgra8888, AlphaFormat.Premul);
            using (ILockedFramebuffer buffer = bitmap.Lock())
            {
                int[] row = new int[width];
                for (int y = 0; y < image.Height; ++y)
                {
                    for (int x = 0; x < image.Width; ++x)
                    {
                        row[x] = premultiplied[image.Indices[y * image.Width + x]];
                    }
                    Marshal.Copy(row, 0, buffer.Address + y * buffer.RowBytes, width);
                }
            }
            return bitmap;
        }
    }
}
