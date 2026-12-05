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
                return FindNearestColorInGamePalette(rgbColor, _editor.CurrentGame.Palette);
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
            return AgsColorNumberToColorDirect(agsColorNumber);
        }

        #endregion

        /// <summary>
        /// Converts AGS color number to RGB Color directly, without use of palette or "special" entries.
        /// </summary>
        public static Color AgsColorNumberToColorDirect(int agsColorNumber)
        {
            return Color.FromArgb(
                (agsColorNumber >> 24) & 0xff,
                (agsColorNumber >> 16) & 0xff,
                (agsColorNumber >> 8) & 0xff,
                agsColorNumber & 0xff);
        }

        /// <summary>
        /// Finds a palette index which color is closest to the given RGB.
        /// Any non-zero alpha value is ignored; any color with zero alpha is treated as the
        /// same "transparent color" palette entry
        /// </summary>
        public static int FindNearestColorInGamePalette(Color rgbColor, PaletteEntry[] palette)
        {
            // Special case: ARGB colors with zero alpha are converted to transparent entry 0
            if (rgbColor.A == 0)
                return 0;

            int nearestDistance = int.MaxValue;
            int nearestIndex = 0;

            foreach (PaletteEntry entry in palette)
            {
                int thisDistance = Math.Abs(entry.Color.R - rgbColor.R) +
                                   Math.Abs(entry.Color.G - rgbColor.G) +
                                   Math.Abs(entry.Color.B - rgbColor.B);

                if (thisDistance < nearestDistance)
                {
                    nearestDistance = thisDistance;
                    nearestIndex = entry.Index;
                }
            }

            return nearestIndex;
        }

        /// <summary>
        /// Remaps a color number between two game depths.
        /// </summary>
        public static int RemapColorNumberToDepth(int colorNumber, PaletteEntry[] palette,
            GameColorDepth gameColorDepth, GameColorDepth oldColorDepth)
        {
            // If depth settings are identical, then simply return same color
            if (gameColorDepth == oldColorDepth)
                return colorNumber;

            // First get a rgb Color from the old color number
            Color rgbColor;
            if (oldColorDepth == GameColorDepth.Palette)
            {
                if (colorNumber >= 0 && colorNumber < palette.Length)
                    rgbColor = palette[colorNumber].Color;
                else
                    rgbColor = Color.FromArgb(0);
            }
            else
            {
                rgbColor = AgsColorNumberToColorDirect(colorNumber);
            }

            // Then generate a new color number for the new depth setting
            if (gameColorDepth == GameColorDepth.Palette)
            {
                return FindNearestColorInGamePalette(rgbColor, palette);
            }
            else
            {
                return GameColors.ColorToAgsColorNumberDirect(rgbColor);
            }
        }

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
                return FindNearestColorInGamePalette(rgbColor, palette);
            }

            // Generate a 16-bit R5G6R5 color number
            return (rgbColor.B >> 3) + ((rgbColor.G >> 2) << 5) + ((rgbColor.R >> 3) << 11);
        }
    }
}
