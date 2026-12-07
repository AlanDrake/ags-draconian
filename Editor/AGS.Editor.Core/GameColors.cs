using AGS.Types;
using System.Drawing;

namespace AGS.Editor
{
    /// <summary>
    /// The color numbers of a game: the conversions that the project upgrade needs (from a legacy
    /// AGS 3 number, to an opaque or a direct 32-bit number), and the remap of every color property
    /// of the game's objects through one conversion.
    /// </summary>
    public static class GameColors
    {
        /// <summary>
        /// Converts RGB Color to a AGS color number directly, without use of palette or "special" entries.
        /// </summary>
        public static int ColorToAgsColorNumberDirect(Color color)
        {
            return color.B | (color.G << 8) | (color.R << 16) | (color.A << 24);
        }

        public static int PaletteToToAgsColorNumberDirect(PaletteEntry[] palette, int index)
        {
            return ColorToAgsColorNumberDirect(palette[index].Color);
        }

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
                int thisDistance = System.Math.Abs(entry.Color.R - rgbColor.R) +
                                   System.Math.Abs(entry.Color.G - rgbColor.G) +
                                   System.Math.Abs(entry.Color.B - rgbColor.B);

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
                return ColorToAgsColorNumberDirect(rgbColor);
            }
        }

        /// <summary>
        /// The remap of a color number from the old depth to the game's own (RemapColorNumberToDepth), for
        /// RemapColorProperties: a new object's default colors are palette indexes.
        /// </summary>
        public static RemapColorProperty ToGameDepth(Game game, GameColorDepth oldColorDepth)
        {
            return (color, isBackgroundColor) => RemapColorNumberToDepth(color, game.Palette, game.Settings.ColorDepth, oldColorDepth);
        }

        /// <summary>
        /// (LEGACY) Lookup table for scaling 5 bit colors up to 8 bits,
        /// copied from Allegro 4 library in order to match Editor and Engine.
        /// </summary>
        private readonly static byte[] RGBScale5 = new byte[32]
        {
           0,   8,   16,  24,  33,  41,  49,  57,
           66,  74,  82,  90,  99,  107, 115, 123,
           132, 140, 148, 156, 165, 173, 181, 189,
           198, 206, 214, 222, 231, 239, 247, 255
        };

        /// <summary>
        /// (LEGACY) Lookup table for scaling 6 bit colors up to 8 bits,
        /// copied from Allegro 4 library in order to match Editor and Engine.
        /// </summary>
        private readonly static byte[] RGBScale6 = new byte[64]
        {
           0,   4,   8,   12,  16,  20,  24,  28,
           32,  36,  40,  44,  48,  52,  56,  60,
           65,  69,  73,  77,  81,  85,  89,  93,
           97,  101, 105, 109, 113, 117, 121, 125,
           130, 134, 138, 142, 146, 150, 154, 158,
           162, 166, 170, 174, 178, 182, 186, 190,
           195, 199, 203, 207, 211, 215, 219, 223,
           227, 231, 235, 239, 243, 247, 251, 255
        };

        /// <summary>
        /// Generates a new color number value from a legacy number.
        /// </summary>
        public static int RemapFromLegacyColorNumber(int legacyColorNumber, PaletteEntry[] palette, GameColorDepth gameColorDepth, bool isBackgroundColor)
        {
            // For 8-bit games simply treat the color number as a palette index
            if (gameColorDepth == GameColorDepth.Palette)
            {
                return legacyColorNumber;
            }

            // Special color number 0 is treated depending on its purpose:
            // * background color becomes fully transparent;
            // * foreground color becomes opaque black
            if (legacyColorNumber == 0)
            {
                return isBackgroundColor ? 0 : (0 | (0xFF << 24));
            }

            // Special color numbers 1-31 were always interpreted as palette indexes;
            // for them we compose a 32-bit ARGB from the palette entry
            if ((legacyColorNumber > 0) && (legacyColorNumber < 32))
            {
                var rgbColor = palette[legacyColorNumber].Color;
                return rgbColor.B | (rgbColor.G << 8) | (rgbColor.R << 16) | (0xFF << 24); // always opaque
            }

            // The rest is a R5G6B5 color; we convert it to a proper 32-bit ARGB;
            // color is always opaque when ported from legacy projects
            byte red = RGBScale5[(legacyColorNumber >> 11) & 0x1f];
            byte green = RGBScale6[(legacyColorNumber >> 5) & 0x3f];
            byte blue = RGBScale5[(legacyColorNumber) & 0x1f];
            return blue | (green << 8) | (red << 16) | (0xFF << 24);
        }

        /// <summary>
        /// Makes a opaque color number value from a number which presumably may not have an alpha component.
        /// </summary>
        public static int MakeOpaque(int colorNumber, GameColorDepth gameColorDepth)
        {
            // For 8-bit games simply treat the color number as a palette index
            if (gameColorDepth == GameColorDepth.Palette)
            {
                return colorNumber;
            }

            return colorNumber | (0xFF << 24);
        }

        public delegate int RemapColorProperty(int color, bool isBackgroundColor = false);

        /// <summary>
        /// Remaps all color properties in game using provided delegate.
        /// </summary>
        public static void RemapColorProperties(Game game, RemapColorProperty remapColor)
        {
            var settings = game.Settings;
            settings.InventoryHotspotMarkerCrosshairColor = remapColor(settings.InventoryHotspotMarkerCrosshairColor);
            settings.InventoryHotspotMarkerDotColor = remapColor(settings.InventoryHotspotMarkerDotColor);

            foreach (var c in game.Characters)
            {
                RemapColorProperties(c, remapColor);
            }

            foreach (var gui in game.GUIs)
            {
                RemapColorProperties(gui, remapColor);
            }
        }

        public static void RemapColorProperties(Character character, RemapColorProperty remapColor)
        {
            character.SpeechColor = remapColor(character.SpeechColor);
        }

        public static void RemapColorProperties(GUI gui, RemapColorProperty remapColor)
        {
            gui.BackgroundColor = remapColor(gui.BackgroundColor, isBackgroundColor: true);
            if (gui is NormalGUI)
            {
                var ngui = gui as NormalGUI;
                ngui.BorderColor = remapColor(ngui.BorderColor, isBackgroundColor: true);
            }
            else if (gui is TextWindowGUI)
            {
                var tw = gui as TextWindowGUI;
                tw.TextColor = remapColor(tw.TextColor);
                // NOTE: TextWindowGUI.BorderColor currently internally maps to TextColor
            }

            foreach (var ctrl in gui.Controls)
            {
                RemapColorProperties(ctrl, remapColor);
            }
        }

        public static void RemapColorProperties(GUIControl guiControl, RemapColorProperty remapColor)
        {
            // TODO: instead of hard-coding every single Color property, which is very bug prone,
            // assign a custom attribute to them, and use reflection: gather all properties with this
            // attribute and remap them!

            // 3.6.3 colors
            guiControl.BackgroundColor = remapColor(guiControl.BackgroundColor);
            guiControl.BorderColor = remapColor(guiControl.BorderColor);

            if (guiControl is GUIButton)
            {
                GUIButton but = guiControl as GUIButton;
                but.TextColor = remapColor(but.TextColor);
                but.TextOutlineColor = remapColor(but.TextOutlineColor);
                // 3.6.3 colors
                but.BorderShadeColor = remapColor(but.BorderShadeColor);
                but.MouseOverBackgroundColor = remapColor(but.MouseOverBackgroundColor);
                but.MouseOverBorderColor = remapColor(but.MouseOverBorderColor);
                but.MouseOverTextColor = remapColor(but.MouseOverTextColor);
                but.PushedBackgroundColor = remapColor(but.PushedBackgroundColor);
                but.PushedBorderColor = remapColor(but.PushedBorderColor);
                but.PushedTextColor = remapColor(but.PushedTextColor);
            }
            else if (guiControl is GUILabel)
            {
                GUILabel lab = guiControl as GUILabel;
                lab.TextColor = remapColor(lab.TextColor);
                lab.TextOutlineColor = remapColor(lab.TextOutlineColor);
            }
            else if (guiControl is GUIListBox)
            {
                GUIListBox list = guiControl as GUIListBox;
                list.TextColor = remapColor(list.TextColor);
                list.TextOutlineColor = remapColor(list.TextOutlineColor);
                list.SelectedTextColor = remapColor(list.SelectedTextColor);
                list.SelectedBackgroundColor = remapColor(list.SelectedBackgroundColor, isBackgroundColor: true);
            }
            else if (guiControl is GUITextBox)
            {
                GUITextBox textbox = guiControl as GUITextBox;
                textbox.TextColor = remapColor(textbox.TextColor);
                textbox.TextOutlineColor = remapColor(textbox.TextOutlineColor);
            }
            else if (guiControl is GUISlider)
            {
                GUISlider slider = guiControl as GUISlider;
                slider.HandleColor = remapColor(slider.HandleColor);
                slider.BorderShadeColor = remapColor(slider.BorderShadeColor);
            }
        }
    }
}
