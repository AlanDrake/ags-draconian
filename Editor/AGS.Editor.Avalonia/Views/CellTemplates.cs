using System;
using System.Collections.Generic;
using System.Globalization;
using AGS.Editor.ViewModels;
using Avalonia.Controls;
using Avalonia.Controls.Templates;
using Avalonia.Data.Converters;
using Avalonia.Media;
using Avalonia.Metadata;

namespace AGS.Editor.Views
{
    /// <summary>
    /// The property grid's cells: a template per cell kind (Views/PropertyGridView.axaml, keyed by the kind's name),
    /// chosen from the row's kind.
    /// </summary>
    public sealed class CellTemplates : IDataTemplate
    {
        [Content]
        public Dictionary<string, IDataTemplate> Templates { get; } = new Dictionary<string, IDataTemplate>();

        public Control Build(object param)
        {
            var row = (PropertyRowViewModel)param;
            return Templates[row.Kind.ToString()].Build(param);
        }

        public bool Match(object data)
        {
            return data is PropertyRowViewModel;
        }
    }

    /// <summary>
    /// A color cell's swatch: the row's ARGB as a brush, none without a color.
    /// </summary>
    public sealed class SwatchBrushes : IValueConverter
    {
        public static readonly SwatchBrushes Converter = new SwatchBrushes();

        public object Convert(object value, Type targetType, object parameter, CultureInfo culture)
        {
            return value is int argb ? new SolidColorBrush(Color.FromUInt32(unchecked((uint)argb))) : null;
        }

        public object ConvertBack(object value, Type targetType, object parameter, CultureInfo culture)
        {
            throw new NotSupportedException();
        }
    }
}
