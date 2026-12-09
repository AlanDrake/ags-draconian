using System.Collections.Generic;
using System.IO;
using System.Linq;
using AGS.Types;

namespace AGS.Editor
{
    /// <summary>
    /// The layers of a room as the room pane has them (RoomSettingsEditor's filters, in its order), over the room,
    /// the game and the room's masks, without paint or mouse; and the names and IDs of their items, which the
    /// pane's filters take from here.
    /// </summary>
    public static class RoomLayers
    {
        /// <summary>
        /// The name of area 0, which is no area: what a mask is drawn with to erase.
        /// </summary>
        public const string ERASER = "Eraser";

        private static readonly RoomAreaMaskType[] Masks =
        {
            RoomAreaMaskType.Hotspots, RoomAreaMaskType.WalkableAreas, RoomAreaMaskType.WalkBehinds,
            RoomAreaMaskType.Regions,
        };

        private static readonly string[] Edges = { "Left", "Right", "Top", "Bottom" };

        /// <summary>
        /// The room's layers: edges, characters, objects, hotspots, walkable areas, walk-behinds, regions. masks:
        /// the room's masks (ReadMasks); an area of a mask that is not there is listed as drawn, as the pane lists
        /// the areas of a mask that is not an 8-bit image. Every layer starts hidden and unlocked, every item
        /// shown and unlocked, as the pane's do without the room's user file.
        /// </summary>
        public static IReadOnlyList<RoomLayer> Of(Room room, Game game, IDictionary<RoomAreaMaskType, PaletteImage> masks)
        {
            var layers = new List<RoomLayer>
            {
                new RoomLayer("Edges", "Edges", RoomAreaMaskType.None, true,
                    new SortedDictionary<string, object>(Edges.ToDictionary(edge => edge, edge => (object)edge)),
                    item => (string)item, item => RoomLayerItemState.Normal, item => null),
                new RoomLayer("Characters", "Characters", RoomAreaMaskType.None, true,
                    new SortedDictionary<string, object>(game.RootCharacterFolder.AllItemsFlat
                        .Where(character => character.StartingRoom == room.Number)
                        .ToDictionary(character => ItemID(character.ID), character => (object)character)),
                    item => CharacterItemName((Character)item), item => RoomLayerItemState.Normal, item => item),
                new RoomLayer("Objects", "Objects", RoomAreaMaskType.None, true,
                    new SortedDictionary<string, object>(room.Objects.ToDictionary(obj => ItemID(obj.ID), obj => (object)obj)),
                    item => ObjectItemName((RoomObject)item), item => RoomLayerItemState.Normal, item => item),
            };
            foreach (RoomAreaMaskType mask in Masks)
            {
                PaletteImage image;
                masks.TryGetValue(mask, out image);
                bool[] drawn = image != null
                    ? RoomAreaUsage.FindDrawnAreas(image.Indices, image.Width, image.Height, image.Width)
                    : Enumerable.Repeat(true, RoomAreaUsage.MASK_VALUES).ToArray();
                var areas = new SortedDictionary<string, object>();
                foreach (int area in AreaIDs(room, mask))
                {
                    areas.Add(ItemID(area), area);
                }
                layers.Add(new RoomLayer(mask.ToString(), AreaLayerDisplayName(mask), mask, false, areas,
                    item => AreaItemName(room, mask, (int)item),
                    item => RoomAreaUsage.GetItemState((int)item, drawn[(int)item],
                        RoomAreaUsage.HasDefaultProperties(room, mask, (int)item)),
                    item => AreaObject(room, mask, (int)item)));
            }
            return layers;
        }

        /// <summary>
        /// Reads the room's four masks from their files, which are found relative to the current directory (the
        /// project's). A missing file is an empty mask, of the size the room gives the mask and with the game's
        /// palette, as the pane makes it; a file that is no palette PNG is not in the result.
        /// </summary>
        public static Dictionary<RoomAreaMaskType, PaletteImage> ReadMasks(Room room, Game game)
        {
            var masks = new Dictionary<RoomAreaMaskType, PaletteImage>();
            foreach (RoomAreaMaskType mask in Masks)
            {
                string file = room.GetMaskFileName(mask);
                if (!File.Exists(file))
                {
                    double scale = room.GetMaskScale(mask);
                    int width = (int)(room.Width * scale), height = (int)(room.Height * scale);
                    masks.Add(mask, new PaletteImage(width, height, new byte[width * height],
                        game.Palette.Select(entry => entry.Color).ToArray()));
                }
                else if (PaletteImage.IsPaletteImage(file))
                {
                    masks.Add(mask, PaletteImage.Read(file));
                }
            }
            return masks;
        }

        /// <summary>
        /// The ID of an object, a character or an area in its layer: its number in four digits.
        /// </summary>
        public static string ItemID(int number)
        {
            return number.ToString("D4");
        }

        /// <summary>
        /// The label of an item in the layer tree: the type and number without a script name or description, else
        /// those with the number.
        /// </summary>
        public static string ItemName(string typeName, string scriptName, string descName, int numID)
        {
            if (string.IsNullOrEmpty(scriptName) && string.IsNullOrEmpty(descName))
                return $"{typeName} {numID}";
            if (string.IsNullOrEmpty(scriptName))
                return $"{descName} (ID {numID})";
            if (string.IsNullOrEmpty(descName))
                return $"{scriptName} (ID {numID})";
            return $"{scriptName}, {descName} (ID {numID})";
        }

        public static string ObjectItemName(RoomObject obj)
        {
            return ItemName("Object", obj.ScriptName, obj.DisplayName, obj.ID);
        }

        public static string CharacterItemName(Character character)
        {
            return ItemName("Character", character.ScriptName, character.DisplayName, character.ID);
        }

        /// <summary>
        /// The label of an area: the eraser for area 0; a hotspot by its script name and description.
        /// </summary>
        public static string AreaItemName(Room room, RoomAreaMaskType mask, int area)
        {
            if (area == 0)
                return ERASER;
            switch (mask)
            {
                case RoomAreaMaskType.Hotspots:
                    return ItemName("Hotspot", room.Hotspots[area].ScriptName, room.Hotspots[area].DisplayName, area);
                case RoomAreaMaskType.WalkableAreas:
                    return ItemName("Walkable area", null, null, area);
                case RoomAreaMaskType.WalkBehinds:
                    return ItemName("Walk-behind area", null, null, area);
                default:
                    return ItemName("Region", null, null, area);
            }
        }

        // The area of the mask by its number, as the pane's filters select it
        private static object AreaObject(Room room, RoomAreaMaskType mask, int area)
        {
            switch (mask)
            {
                case RoomAreaMaskType.Hotspots:
                    return room.Hotspots[area];
                case RoomAreaMaskType.WalkableAreas:
                    return room.WalkableAreas[area];
                case RoomAreaMaskType.WalkBehinds:
                    return room.WalkBehinds[area];
                default:
                    return room.Regions[area];
            }
        }

        private static string AreaLayerDisplayName(RoomAreaMaskType mask)
        {
            switch (mask)
            {
                case RoomAreaMaskType.WalkableAreas:
                    return "Walkable areas";
                case RoomAreaMaskType.WalkBehinds:
                    return "Walk-behinds";
                default:
                    return mask.ToString();
            }
        }

        private static IEnumerable<int> AreaIDs(Room room, RoomAreaMaskType mask)
        {
            switch (mask)
            {
                case RoomAreaMaskType.Hotspots:
                    return room.Hotspots.Select(area => area.ID);
                case RoomAreaMaskType.WalkableAreas:
                    return room.WalkableAreas.Select(area => area.ID);
                case RoomAreaMaskType.WalkBehinds:
                    return room.WalkBehinds.Select(area => area.ID);
                default:
                    return room.Regions.Select(area => area.ID);
            }
        }
    }
}
