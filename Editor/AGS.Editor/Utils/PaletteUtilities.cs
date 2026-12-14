using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Imaging;
using System.Linq;
using System.Text;
using System.Threading.Tasks;
using AGS.Types;

namespace AGS.Editor
{
    /// <summary>
    /// PaletteUtilities is meant to be a group of methods which handle AGS Game Palette,
    /// and perform various operations over it, or between AGS Palette and Image's Palette.
    /// </summary>
    public static class PaletteUtilities
    {
        /// <summary>
        /// Assigns Background slots in the AGS palette from this Bitmap.
        /// </summary>
        public static void CopyToAGSBackgroundPalette(this Bitmap bmp, PaletteEntry[] dstPalette)
        {
            var srcPalette = bmp.Palette;
            foreach (PaletteEntry global in dstPalette.Where(
                p => (p.Index < srcPalette.Entries.Length) && (p.ColorType == PaletteColorType.Background)))
            {
                dstPalette[global.Index].Color = srcPalette.Entries[global.Index];
            }
        }

        /// <summary>
        /// Assigns the AGS palette to a bitmap.
        /// Note that both Game-wide and Background palette slots are copied.
        /// This assumes that the game palette has been prepared beforehand, by merging
        /// game-wide and room palette colors.
        /// </summary>
        /// <param name="bmp">The bitmap to set to global palette to.</param>
        public static void SetFromAGSPalette(this Bitmap bmp, PaletteEntry[] srcPalette)
        {
            ColorPalette palette = bmp.Palette;

            foreach (PaletteEntry global in srcPalette)
            {
                palette.Entries[global.Index] = Color.FromArgb(255, global.Color);
            }

            bmp.Palette = palette; // Get Bitmap.Palette is deep copy so we need to set it back
        }

        /// <summary>
        /// The background's palette against the game's (BackgroundPalette): with exactPal the game-wide slots take the
        /// game's colors; else the image is remapped to the background slots, its rows read with their padding.
        /// </summary>
        public static void RemapBackground(Bitmap scene, bool exactPal, PaletteEntry[] gamePalette, out int colorsImage, out int colorsLimit)
        {
            if (scene.Palette.Entries.Length == 0)
            {
                colorsImage = 0;
                colorsLimit = 0;
                return;
            }

            ColorPalette palette = scene.Palette;
            if (exactPal)
            {
                Color[] exact = BackgroundPalette.Exact(palette.Entries, gamePalette);
                for (int i = 0; i < exact.Length; ++i)
                {
                    palette.Entries[i] = exact[i];
                }
                scene.Palette = palette;
                colorsImage = 0; // just reset them, no use in this case
                colorsLimit = 0;
                return;
            }

            var pixels = scene.GetRawData();
            Color[] finalColors = BackgroundPalette.Remap(pixels, palette.Entries, gamePalette, out colorsImage, out colorsLimit);
            ColorPalette finalPalette = BitmapExtensions.CreateColorPalette();
            for (int i = 0; i < 256; ++i)
            {
                finalPalette.Entries[i] = finalColors[i];
            }
            scene.SetRawData(pixels);
            scene.Palette = finalPalette;
        }
    }
}
