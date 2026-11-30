using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Drawing;
using System.Text;

namespace AGS.Types
{
    [DefaultProperty("Color")]
    public class PaletteEntry
    {
        public const string PROPERTY_COLOR_TYPE = "ColorType";
        public const string PROPERTY_COLOR_RGB = "Color";

        private Color _color;
        private PaletteColorType _type;
        private int _index;

        public PaletteEntry(int index, Color color)
        {
            _color = color;
            _type = PaletteColorType.Background;
            _index = index;
        }

        /// <summary>
        /// Makes an independent entry with the same index, color and color type.
        /// </summary>
        public PaletteEntry Clone()
        {
            PaletteEntry copy = new PaletteEntry(_index, _color);
            copy._type = _type;
            return copy;
        }

        [Description("The color represented by this palette index")]
        [Category("Appearance")]
        [DisplayName(PROPERTY_COLOR_RGB)]
        [Editor(typeof(ColorUIEditor), typeof(System.Drawing.Design.UITypeEditor))]
        [TypeConverter(typeof(CustomColorConverter))]
        [SerializeAsHex]
        public Color Color
        {
            get { return _color; }
            set { _color = value; }
        }

        [Description("Whether this color is game-wide, or dependant on the room background")]
        [Category("Appearance")]
        [DisplayName(PROPERTY_COLOR_TYPE)]
        public PaletteColorType ColorType
        {
            get { return _type; }
            set { _type = value; }
        }

        [Description("The color number of this color")]
        [Category("Design")]
        [BrowsableMultiedit(false)]
        public int Index
        {
            get { return _index; }
        }
    }
}
