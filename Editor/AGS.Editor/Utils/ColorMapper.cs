using System;
using System.Collections.Generic;
using System.Text;
using AGS.Types;
using System.Drawing;

namespace AGS.Editor
{
    public static class ColorMapper
    {
        /// <summary>
        /// Generates a legacy (AGS 3.*) color number from a Color.
        /// </summary>
        public static int MapRgbColorToLegacyColorNumber(Color rgbColor, PaletteEntry[] palette, GameColorDepth gameColorDepth)
        {
            int green = rgbColor.G;

            if (rgbColor.R == 0 && rgbColor.G == 0 && rgbColor.B > 0)
            {
                // make sure the color number doesn't end up being a special EGA color
                green = 4;
            }
            else if (gameColorDepth == GameColorDepth.Palette)
            {
                return GameColors.FindNearestColorInGamePalette(rgbColor, palette);
            }

            // Generate a 16-bit R5G6R5 color number
            return (rgbColor.B >> 3) + ((rgbColor.G >> 2) << 5) + ((rgbColor.R >> 3) << 11);
        }
    }
}
