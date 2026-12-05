using System;
using System.Collections;
using System.Collections.Generic;
using System.ComponentModel;
using System.Drawing;

namespace AGS.Types
{
    public class CustomColorConverter : TypeConverter
    {
        /// <summary>
        /// The forms of a color's text that the converter reads, in a game of more than 256 colors.
        /// </summary>
        public const string TEXT_FORMS = "\"R; G; B\" or \"R; G; B; A\" with each part from 0 to 255 (or with commas), " +
            "\"#RRGGBB\", \"0xAARRGGBB\", hexadecimal RRGGBB digits, or \"0\" for transparent";

        public CustomColorConverter()
        {
        }

        public static GameColorDepth ColorMode
        {
            get { return ColorConverterHelper.ColorMode; }
            set { ColorConverterHelper.ColorMode = value; }
        }

        public override bool CanConvertTo(ITypeDescriptorContext context, Type destinationType)
        {
            if (destinationType == typeof(string))
            {
                return true;
            }
            return base.CanConvertTo(context, destinationType);
        }

        public override bool CanConvertFrom(ITypeDescriptorContext context, Type sourceType)
        {
            if (sourceType == typeof(string))
            {
                return true;
            }
            return base.CanConvertFrom(context, sourceType);
        }

        public override object ConvertTo(ITypeDescriptorContext context, System.Globalization.CultureInfo culture, object value, Type destinationType)
        {
            if (value is Color && destinationType == typeof(string))
            {
                return ColorConverterHelper.ColorToString((Color)value);
            }
            else if (value is int && destinationType == typeof(string))
            {
                return ColorConverterHelper.AgsColorNumberToString((int)value);
            }
            else if (value is string && destinationType == typeof(Color))
            {
                return ColorConverterHelper.ColorFromString(value as string);
            }
            else if (value is string && destinationType == typeof(int))
            {
                return ColorConverterHelper.AgsColorNumberFromString(value as string);
            }
            return base.ConvertTo(context, culture, value, destinationType);
        }

        // A text that is none of the forms is a FormatException, which the grid shows as an invalid
        // value, keeping the old one
        public override object ConvertFrom(ITypeDescriptorContext context, System.Globalization.CultureInfo culture, object value)
        {
            if (value is string)
            {
                if (context.PropertyDescriptor.PropertyType == typeof(Color))
                {
                    return ColorConverterHelper.ReadColor(value as string);
                }
                else if (context.PropertyDescriptor.PropertyType == typeof(int))
                {
                    return ColorConverterHelper.ReadAgsColorNumber(value as string);
                }
            }
            return base.ConvertFrom(context, culture, value);
        }

        public override PropertyDescriptorCollection GetProperties(ITypeDescriptorContext context, object value, Attribute[] attributes)
        {
            if ((ColorMode != GameColorDepth.Palette) && (context != null))
            {
                var descriptors = new List<PropertyDescriptor>();
                descriptors.Add(new ColorNumberDescriptor(context, new Attribute[] { new ReadOnlyAttribute(true) }));
                descriptors.Add(new ColorRGBDescriptor(context, new Attribute[] {
                    new TypeConverterAttribute(typeof(ColorRGBConverter)), new ReadOnlyAttribute(true)
                }));
                return new PropertyDescriptorCollection(descriptors.ToArray());
            }
            return base.GetProperties(context, value, attributes);
        }

        public override bool GetPropertiesSupported(ITypeDescriptorContext context)
        {
            // Do not expand to sub-properties in Palette mode, because it's always color index then.
            return ColorMode != GameColorDepth.Palette;
        }
    }
}
