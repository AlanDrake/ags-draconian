using System;
using System.Drawing;
using AGS.Types;

namespace AGS.Editor
{
    /// <summary>
    /// How a room's mask is drawn over its background: the color of each of its 256 values and the alpha of
    /// the whole mask.
    /// </summary>
    public static class RoomMaskColors
    {
        public const int COLORS = 256;
        // The gray of an area steps by this much, so that the grays are light enough to tell apart
        private const int GRAY_STEP = 6;

        /// <summary>
        /// The 256 colors a mask is drawn with. Value 0 (no area) is clear. With grayOut, the others are grays
        /// (black from Room.MAX_HOTSPOTS on), but the selected area (above 0), which has its color in the game's
        /// palette where that is a bright one (below 15, not 7 or 8), else red. Without grayOut, the mask's own
        /// palette, with the alpha its colors have (GDI+ gives a palette PNG's tRNS there, PaletteImage.Palette is
        /// opaque); a value past its end is black.
        /// </summary>
        public static Color[] Of(Color[] maskPalette, PaletteEntry[] gamePalette, int selectedArea, bool grayOut)
        {
            var colors = new Color[COLORS];
            for (int i = 1; i < COLORS; ++i)
            {
                if (grayOut)
                {
                    int gray = i < Room.MAX_HOTSPOTS ? ((Room.MAX_HOTSPOTS - i) % 30) * GRAY_STEP : 0;
                    colors[i] = Color.FromArgb(gray, gray, gray);
                }
                else
                {
                    colors[i] = i < maskPalette.Length ? maskPalette[i] : Color.FromArgb(0, 0, 0);
                }
            }
            if (grayOut && selectedArea > 0 && selectedArea < COLORS)
            {
                colors[selectedArea] = selectedArea < 15 && selectedArea != 7 && selectedArea != 8
                    ? gamePalette[selectedArea].Color
                    : Color.FromArgb(255, 0, 0);
            }
            colors[0] = Color.FromArgb(0, 255, 255, 255);
            return colors;
        }

        /// <summary>
        /// The alpha the whole mask is drawn with, for a transparency of 0 to 100: from 1 down to 155 / 255.
        /// </summary>
        public static float Alpha(int maskTransparency)
        {
            if (maskTransparency < 0 || maskTransparency > 100)
            {
                throw new ArgumentOutOfRangeException(nameof(maskTransparency), "Mask Transparency must be between 0 and 100");
            }
            return (100 - maskTransparency + 155) / 255f;
        }
    }
}
