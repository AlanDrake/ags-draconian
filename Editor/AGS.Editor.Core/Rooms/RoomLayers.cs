using System;
using System.Collections.Generic;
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

        private static readonly string[] Edges = { "Left", "Right", "Top", "Bottom" };

        /// <summary>
        /// The room's layers: edges, characters, objects, hotspots, walkable areas, walk-behinds, regions. images:
        /// the room's (RoomImages), whose masks tell which areas are drawn, counted again after a mask changed
        /// (RoomImages.MaskVersion) when the layer tree asks; an area of a mask that is not there is listed as
        /// drawn, as the pane lists the areas of a mask that is not an 8-bit image. Every layer starts hidden and
        /// unlocked, every item shown and unlocked, as the pane's do without the room's user file.
        /// </summary>
        public static IReadOnlyList<RoomLayer> Of(Room room, Game game, RoomImages images)
        {
            var layers = new List<RoomLayer>
            {
                new RoomLayer("Edges", "Edges", RoomAreaMaskType.None, true,
                    () => new SortedDictionary<string, object>(Edges.ToDictionary(edge => edge, edge => (object)edge)),
                    item => (string)item, item => RoomLayerItemState.Normal, item => null),
                new RoomLayer("Characters", "Characters", RoomAreaMaskType.None, true,
                    () => new SortedDictionary<string, object>(game.RootCharacterFolder.AllItemsFlat
                        .Where(character => character.StartingRoom == room.Number)
                        .ToDictionary(character => ItemID(character.ID), character => (object)character)),
                    item => CharacterItemName((Character)item), item => RoomLayerItemState.Normal, item => item),
                new RoomLayer("Objects", "Objects", RoomAreaMaskType.None, true,
                    () => new SortedDictionary<string, object>(room.Objects.ToDictionary(obj => ItemID(obj.ID), obj => (object)obj)),
                    item => ObjectItemName((RoomObject)item), item => RoomLayerItemState.Normal, item => item),
            };
            foreach (RoomAreaMaskType mask in RoomImages.MaskTypes)
            {
                var drawn = new DrawnAreas(images, mask);
                var areas = new SortedDictionary<string, object>();
                foreach (int area in AreaIDs(room, mask))
                {
                    areas.Add(ItemID(area), area);
                }
                layers.Add(new RoomLayer(mask.ToString(), AreaLayerDisplayName(mask), mask, false, () => areas,
                    item => AreaItemName(room, mask, (int)item),
                    item => RoomAreaUsage.GetItemState((int)item, drawn.Of((int)item),
                        RoomAreaUsage.HasDefaultProperties(room, mask, (int)item)),
                    item => AreaObject(room, mask, (int)item)));
            }
            return layers;
        }

        // The areas drawn in a mask, counted when asked after the mask changed (RoomImages.MaskVersion)
        private sealed class DrawnAreas
        {
            private readonly RoomImages _images;
            private readonly RoomAreaMaskType _mask;
            private PaletteImage _countedImage;
            private int _countedVersion;
            private bool[] _drawn;

            public DrawnAreas(RoomImages images, RoomAreaMaskType mask)
            {
                _images = images;
                _mask = mask;
            }

            public bool Of(int area)
            {
                PaletteImage image = _images.MaskImage(_mask);
                int version = _images.MaskVersion(_mask);
                if (_drawn == null || image != _countedImage || version != _countedVersion)
                {
                    _drawn = image != null
                        ? RoomAreaUsage.FindDrawnAreas(image.Indices, image.Width, image.Height, image.Width)
                        : Enumerable.Repeat(true, RoomAreaUsage.MASK_VALUES).ToArray();
                    _countedImage = image;
                    _countedVersion = version;
                }
                return _drawn[area];
            }
        }

        /// <summary>
        /// Gives the items of a layer the design-time state their objects had: designItems held the state of
        /// oldItems by ID, and holds that of newItems after it, each item whose object was there (the same
        /// reference; for a value, an equal one) with its state under its new ID, a new one with the default state.
        /// A list that a command changed (an object made or deleted, whose IDs above it move) keeps the states.
        /// </summary>
        public static void KeepDesignByObject<T>(IEnumerable<KeyValuePair<string, T>> oldItems, IEnumerable<KeyValuePair<string, T>> newItems,
            IDictionary<string, DesignTimeProperties> designItems)
        {
            var byObject = new List<KeyValuePair<T, DesignTimeProperties>>();
            foreach (KeyValuePair<string, T> item in oldItems)
            {
                DesignTimeProperties design;
                if (designItems.TryGetValue(item.Key, out design))
                {
                    byObject.Add(new KeyValuePair<T, DesignTimeProperties>(item.Value, design));
                }
            }
            designItems.Clear();
            foreach (KeyValuePair<string, T> item in newItems)
            {
                DesignTimeProperties design = byObject.FirstOrDefault(had => SameItem(had.Key, item.Value)).Value;
                designItems.Add(item.Key, design ?? new DesignTimeProperties());
            }
        }

        // The same object, or an equal value (an area's number, an edge's name)
        internal static bool SameItem(object a, object b)
        {
            return ReferenceEquals(a, b) || ((a is ValueType || a is string) && Equals(a, b));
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
