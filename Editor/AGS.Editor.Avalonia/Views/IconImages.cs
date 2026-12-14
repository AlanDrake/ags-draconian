using System;
using System.Globalization;
using Avalonia;
using Avalonia.Data.Converters;
using Avalonia.Media;

namespace AGS.Editor.Views
{
    /// <summary>
    /// The icons of Icons/ProjectIcons.axaml, merged into the application's resources: one image per icon key
    /// (the WinForms editor's keys, ProjectTreeNodes.IconKeys), the layer tree's marks and the room document's tools.
    /// </summary>
    public sealed class IconImages : IValueConverter
    {
        public const string LAYER_VISIBLE = "LayerVisibleIcon";
        public const string LAYER_HIDDEN = "LayerHiddenIcon";
        public const string LAYER_LOCKED = "LayerLockedIcon";
        public const string LAYER_UNLOCKED = "LayerUnlockedIcon";

        /// <summary>
        /// The room document's tool bar: the area tools (in the order of AreaDrawMode), the mask's import and export and
        /// the grey-out toggle.
        /// </summary>
        public static readonly string[] RoomToolIcons =
        {
            "RoomToolSelectIcon", "RoomToolLineIcon", "RoomToolFreehandIcon", "RoomToolRectangleIcon", "RoomToolFillIcon",
            "MaskImportIcon", "MaskExportIcon", "MaskGreyOutIcon",
        };

        public static readonly IconImages Converter = new IconImages();

        /// <summary>
        /// The image of an icon key; null for a key without one.
        /// </summary>
        public static IImage Find(string key)
        {
            Application app = Application.Current;
            object value;
            if (app == null || string.IsNullOrEmpty(key) || !app.TryGetResource(key, app.ActualThemeVariant, out value))
            {
                return null;
            }
            return value as IImage;
        }

        public object Convert(object value, Type targetType, object parameter, CultureInfo culture)
        {
            return Find(value as string);
        }

        public object ConvertBack(object value, Type targetType, object parameter, CultureInfo culture)
        {
            throw new NotSupportedException();
        }
    }
}
