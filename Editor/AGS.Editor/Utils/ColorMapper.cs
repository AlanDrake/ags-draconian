using System;
using System.Collections.Generic;
using System.Text;
using AGS.Types;
using System.Drawing;

namespace AGS.Editor
{
    public class ColorMapper : IColorMapper
    {
        private AGSEditor _editor;

        public ColorMapper(AGSEditor editor)
        {
            _editor = editor;
        }

        #region IColorMapper

        public int MapRgbColorToAgsColorNumber(Color rgbColor)
        {
            // For 8-bit games find the nearest matching palette index
            if (_editor.CurrentGame.Settings.ColorDepth == GameColorDepth.Palette)
            {
                return GameColors.FindNearestColorInGamePalette(rgbColor, _editor.CurrentGame.Palette);
            }
            // Otherwise compose a 32-bit ARGB
            return GameColors.ColorToAgsColorNumberDirect(rgbColor);
        }

        public Color MapAgsColorNumberToRgbColor(int agsColorNumber)
        {
            // For 8-bit games treat the color number as a palette index
            if (_editor.CurrentGame.Settings.ColorDepth == GameColorDepth.Palette)
            {
                if (agsColorNumber < 0 || agsColorNumber >= _editor.CurrentGame.Palette.Length)
                {
                    // don't attempt to map invalid 8-bit color numbers
                    return Color.FromArgb(0);
                }
                return _editor.CurrentGame.Palette[agsColorNumber].Color;
            }
            // Otherwise treat number as a 32-bit ARGB
            return GameColors.AgsColorNumberToColorDirect(agsColorNumber);
        }

        #endregion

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
