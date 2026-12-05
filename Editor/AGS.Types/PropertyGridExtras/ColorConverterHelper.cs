using System;
using System.Drawing;

namespace AGS.Types
{
    internal static class ColorConverterHelper
    {
        public static GameColorDepth ColorMode = GameColorDepth.TrueColor;
        public const int SpecialColorSlotCount = 32;

        /// <summary>
        /// The color of a text in one of the forms that the property grid takes (CustomColorConverter's
        /// TEXT_FORMS); false for a text that is none of them, or has a part out of 0 to 255. An empty text
        /// and "0" are transparent.
        /// </summary>
        public static bool TryColorFromString(string value, out Color color)
        {
            value = value.Trim();
            color = Color.FromArgb(0);
            // Special case: input "0" is a shortcut for "transparent"
            if (value.Length == 0 || value == "0")
                return true;

            // First check explicit notations
            if (value.StartsWith("#"))
            {
                color = Utilities.ColorFromHTMLHex(value);
            }
            else if (value.StartsWith("0x"))
            {
                color = Utilities.ColorFromARGBHex(value);
            }
            else
            {
                // If there's no explicit notation prefix, then try to parse as a HTML hex (expect failure!),
                // then as color components separated either by comma or semicolon
                color = Utilities.ColorFromHTMLHex(value);
                if (color.IsEmpty)
                    color = AGS.Types.Utilities.ColorFromSeparatedRGBA(value, ',');
                if (color.IsEmpty)
                    color = AGS.Types.Utilities.ColorFromSeparatedRGBA(value, ';');
            }
            return !color.IsEmpty;
        }

        /// <summary>
        /// The color of the text, transparent for a text that is none of the forms.
        /// </summary>
        public static Color ColorFromString(string value)
        {
            Color color;
            return TryColorFromString(value, out color) ? color : Color.FromArgb(0); // return transparent color on failure
        }

        /// <summary>
        /// The color of the text; a FormatException for a text that is none of the forms. What the property
        /// grid reads from what is typed into a cell.
        /// </summary>
        public static Color ReadColor(string value)
        {
            Color color;
            if (!TryColorFromString(value, out color))
            {
                throw new FormatException("\"" + value + "\" is not a color; a color is " + CustomColorConverter.TEXT_FORMS + ".");
            }
            return color;
        }

        public static string ColorToString(Color color)
        {
            // We make transparent color a special case, for user's convenience
            switch (color.A)
            {
                case 0: return "0";
                case 255: return string.Format($"{color.R}; {color.G}; {color.B}");
                default: return string.Format($"{color.R}; {color.G}; {color.B}; {color.A}");
            }
        }

        public static int AgsColorNumberFromString(string value)
        {
            if (ColorMode == GameColorDepth.Palette)
                return int.Parse(value);
            Color color = ColorFromString(value);
            return AGSColor.ColorMapper.MapRgbColorToAgsColorNumber(color);
        }

        public static int AgsColorNumberFromRGBString(string value)
        {
            Color color = ReadColor(value);
            return AGSColor.ColorMapper.MapRgbColorToAgsColorNumber(color);
        }

        /// <summary>
        /// The color number of the text as AgsColorNumberFromString gives it; a FormatException for a text
        /// that is none of the forms.
        /// </summary>
        public static int ReadAgsColorNumber(string value)
        {
            if (ColorMode == GameColorDepth.Palette)
                return int.Parse(value);
            return AGSColor.ColorMapper.MapRgbColorToAgsColorNumber(ReadColor(value));
        }

        public static string AgsColorNumberToString(int value)
        {
            if (ColorMode == GameColorDepth.Palette)
                return value.ToString();
            return ColorToString(AGSColor.ColorMapper.MapAgsColorNumberToRgbColor(value));
        }

        public static string AgsColorNumberToRGBString(int value)
        {
            return ColorToString(AGSColor.ColorMapper.MapAgsColorNumberToRgbColor(value));
        }
    }
}
