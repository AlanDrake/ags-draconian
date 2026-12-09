using AGS.Types;

namespace AGS.Editor
{
    /// <summary>
    /// The name of an object in the list above the property grid, as the WinForms editor's list gives it: the
    /// model's PropertyGridTitle where the type has one ("cEgo, Roger (Character; ID 0)"), a palette entry as the
    /// palette pane names it; any other object by the last segment of its path and its type ("VWALK (View)"), a
    /// root object by its path ("Settings").
    /// </summary>
    public static class PropertyGridTitles
    {
        public static string Of(Game game, object target)
        {
            switch (target)
            {
                case Character character:
                    return character.PropertyGridTitle;
                case Dialog dialog:
                    return dialog.PropertyGridTitle;
                case Font font:
                    return font.PropertyGridTitle;
                case GUI gui:
                    return gui.PropertyGridTitle;
                case GUIControl control:
                    return control.PropertyGridTitle;
                case InventoryItem item:
                    return item.PropertyGridTitle;
                case MouseCursor cursor:
                    return cursor.PropertyGridTitle;
                case Room room:
                    return room.PropertyGridTitle;
                case RoomHotspot hotspot:
                    return hotspot.PropertyGridTitle;
                case RoomObject obj:
                    return obj.PropertyGridTitle;
                case RoomRegion region:
                    return region.PropertyGridTitle;
                case RoomWalkableArea area:
                    return area.PropertyGridTitle;
                case RoomWalkBehind walkBehind:
                    return walkBehind.PropertyGridTitle;
                case PaletteEntry entry:
                    return "Palette entry " + entry.Index + " (Palette entry)";
            }
            if (target == null)
            {
                return string.Empty;
            }
            string path = EntityPaths.PathOf(game, target);
            if (path == null)
            {
                return target.GetType().Name;
            }
            int slash = path.LastIndexOf('/');
            return slash < 0 ? path : path.Substring(slash + 1) + " (" + target.GetType().Name + ")";
        }
    }
}
