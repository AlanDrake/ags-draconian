using System;
using System.Drawing;
using System.Linq;
using AGS.Types;

namespace AGS.Editor
{
    /// <summary>
    /// The palette of an 8-bit room's background against the game's palette, for both editors: with "exact palette"
    /// the image keeps its indices and the game-wide slots take the game's colors (Exact); else the image's colors go
    /// into the background slots and its pixels are mapped to them by the best fit (Remap).
    /// </summary>
    public static class BackgroundPalette
    {
        static BackgroundPalette()
        {
            BestFitInit();
        }

        /// <summary>
        /// The image's palette with the game's color in each slot that the game holds game-wide, so that the editor shows
        /// what the game draws; of the palette's length.
        /// </summary>
        public static Color[] Exact(Color[] palette, PaletteEntry[] gamePalette)
        {
            Color[] colors = (Color[])palette.Clone();
            // We should still copy all the Game-wide slots over,
            // otherwise the user will get false picture in the Editor.
            foreach (var color in gamePalette.Where(
                p => (p.Index < colors.Length) && (p.ColorType == PaletteColorType.Gamewide)))
            {
                colors[color.Index] = color.Color;
            }
            return colors;
        }

        /// <summary>
        /// Remaps the image to the game's background slots: the unique colors of the indices that pixels use (black left
        /// out) go into the slots of type Background from 255 down, the game-wide slots are black for the mapping, and
        /// each pixel is mapped in place to the best fit. Returns the new palette (256 colors, opaque); colorsImage is the
        /// count of unique colors, colorsLimit the count of the slots that are not game-wide. pixels is read as it is
        /// given, every byte a pixel: a caller that passes rows with their padding counts the padding's indices too.
        /// </summary>
        public static Color[] Remap(byte[] pixels, Color[] palette, PaletteEntry[] gamePalette, out int colorsImage, out int colorsLimit)
        {
            // Now do palette remap...
            // Find how many slots there are reserved for backgrounds
            // NOTE: this was counting non-Gamewide in original code, meaning this counts Bg + Locked
            int bgSlotCount = gamePalette.Count(p => p.ColorType != PaletteColorType.Gamewide);
            // Find which colors from the image palette are actually used
            int[] slotUsed = new int[256];
            int usedSlotCount = 0;
            for (int p = 0; p < pixels.Length; ++p)
            {
                slotUsed[pixels[p]]++;
            }
            for (int i = 0; i < 256; ++i)
            {
                if (slotUsed[i] > 0)
                    usedSlotCount++;
            }

            Color[] srcColors = new Color[256];
            for (int i = 0; i < palette.Length; ++i)
            {
                srcColors[i] = Color.FromArgb(0xFF, palette[i].R, palette[i].G, palette[i].B);
            }
            // Fill any remaining slots with black color
            for (int i = palette.Length; i < 256; ++i)
            {
                srcColors[i] = Color.FromArgb(0xFF, 0, 0, 0);
            }

            // Count and remember the unique colors in the image
            // We have to do this separately, because some of the palette colors could be duplicates.
            Color[] uniqueColors = new Color[256];
            int uniqueColorCount = 0;
            for (int i = 0; i < 256; ++i)
            {
                // slot not used
                if (slotUsed[i] == 0)
                {
                    continue;
                }

                // full-black color, skip it
                if ((srcColors[i].R == 0) & (srcColors[i].G == 0) & (srcColors[i].B == 0))
                {
                    continue;
                }

                bool foundRepeat = false;
                for (int j = 0; j < uniqueColorCount; ++j)
                {
                    if ((srcColors[i].R == uniqueColors[j].R) &
                        (srcColors[i].G == uniqueColors[j].G) &
                        (srcColors[i].B == uniqueColors[j].B))
                    {
                        foundRepeat = true;
                        break;
                    }
                }

                if (foundRepeat)
                {
                    continue;
                }

                // Save new unique color
                uniqueColors[uniqueColorCount++] = srcColors[i];
            }

            // Create new set of colors for the final mapping
            Color[] finalColors = new Color[256];
            // Clear the game-wide color slots, so that they are not used during following remap
            foreach (var color in gamePalette.Where(p => p.ColorType == PaletteColorType.Gamewide))
            {
                finalColors[color.Index] = Color.Black;
            }
            // Fill the background slots in the palette with the unique colors
            // Start from end of palette and work backwards
            for (int uc = 0, slot = 255; (uc < uniqueColorCount) && (slot >= 0); ++uc, --slot)
            {
                // find the next background slot for this unique color
                for (; (slot >= 0) &&
                    (gamePalette[slot].ColorType != PaletteColorType.Background);
                    --slot) ;

                if (slot >= 0)
                {
                    finalColors[slot] = uniqueColors[uc];
                }
            }

            // Use the final color list to remap the palette
            RemapPixels(pixels, srcColors, finalColors, false /* don't keep transparency */);

            Color[] finalPalette = new Color[256];
            for (int i = 0; i < 256; ++i)
            {
                finalPalette[i] = Color.FromArgb(0xFF, finalColors[i].R, finalColors[i].G, finalColors[i].B);
            }
            colorsImage = uniqueColorCount;
            colorsLimit = bgSlotCount;
            return finalPalette;
        }

        /// <summary>
        /// Remaps pixel values from old palette to the new palette,
        /// by finding the "best match" colors in the new palette.
        /// </summary>
        private static void RemapPixels(byte[] pixels, Color[] oldPal, Color[] newPal, bool keepTransparency)
        {
            byte[] colorMap = new byte[256];
            for (int i = 0; i < 256; ++i)
            {
                if ((oldPal[i].R == 0) && (oldPal[i].G == 0) && (oldPal[i].B == 0))
                {
                    colorMap[i] = 0;
                }
                else
                {
                    colorMap[i] = BestFitColor(newPal, oldPal[i].R, oldPal[i].G, oldPal[i].B);
                }
            }

            if (keepTransparency)
            {
                colorMap[0] = 0;
                // Any other pixels which are being mapped to 0, map to 16 instead
                // TODO: find out why "16" (was in the old code) and comment here;
                // probably a "magic" color value...
                for (int i = 1; i < 256; ++i)
                {
                    if (colorMap[i] == 0)
                        colorMap[i] = 16;
                }
            }

            for (int p = 0; p < pixels.Length; ++p)
            {
                pixels[p] = colorMap[pixels[p]];
            }
        }

        // 6k lookup table for color matching
        private static uint[] ColDiffTable = new uint[3 * 512];

        /// <summary>
        /// Color matching is done with weighted squares, which are much faster
        /// if we pregenerate a little lookup table...
        /// </summary>
        private static void BestFitInit()
        {
            for (uint i = 1; i < 256; i++)
            {
                uint k = i * i;
                ColDiffTable[0 + i] = ColDiffTable[0 + 512 - i] = k * (14 * 14);
                ColDiffTable[512 + i] = ColDiffTable[512 + 512 - i] = k * (8 * 8);
                ColDiffTable[1024 + i] = ColDiffTable[1024 + 512 - i] = k * (3 * 3);
            }
        }

        /// <summary>
        /// Searches a palette for the color closest to the requested R, G, B value.
        /// </summary>
        private static byte BestFitColor(Color[] pal, int r, int g, int b)
        {
            // only the transparent (pink) color can be mapped to index 0
            uint slot;
            if ((r == 255) && (g == 0) && (b == 255))
                slot = 0;
            else
                slot = 1;

            uint bestfit = 0;
            uint lowest = uint.MaxValue;

            for (; slot < 256; ++slot)
            {
                Color col = pal[slot];
                uint coldiff = ColDiffTable[0 + ((col.G - g) & 0x1FF)];
                if (coldiff < lowest)
                {
                    coldiff += ColDiffTable[512 + ((col.R - r) & 0x1FF)];
                    if (coldiff < lowest)
                    {
                        coldiff += ColDiffTable[1024 + ((col.B - b) & 0x1FF)];
                        if (coldiff < lowest)
                        {
                            bestfit = slot;
                            if (coldiff == 0)
                                return (byte)bestfit;
                            lowest = coldiff;
                        }
                    }
                }
            }

            return (byte)bestfit;
        }
    }
}
