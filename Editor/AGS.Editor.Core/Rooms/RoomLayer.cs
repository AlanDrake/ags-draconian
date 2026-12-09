using System;
using System.Collections.Generic;
using AGS.Types;

namespace AGS.Editor
{
    /// <summary>
    /// A layer of a room as the room pane lists it, without paint or mouse (RoomLayers.Of makes them): its items by
    /// ID, each with the model object it stands for (a RoomObject, a Character, an area's number, an edge's name),
    /// its name, how the layer tree lists it and the object a view selects for it, and the design-time state of the
    /// layer and its items.
    /// </summary>
    public sealed class RoomLayer : IRoomLayer
    {
        private readonly SortedDictionary<string, object> _items;
        private readonly Func<object, string> _itemName;
        private readonly Func<object, RoomLayerItemState> _itemState;
        private readonly Func<object, object> _itemObject;

        internal RoomLayer(string name, string displayName, RoomAreaMaskType mask, bool supportVisibleItems,
            SortedDictionary<string, object> items, Func<object, string> itemName,
            Func<object, RoomLayerItemState> itemState, Func<object, object> itemObject)
        {
            Name = name;
            DisplayName = displayName;
            MaskToDraw = mask;
            SupportVisibleItems = supportVisibleItems;
            _items = items;
            _itemName = itemName;
            _itemState = itemState;
            _itemObject = itemObject;
            DesignItems = new SortedDictionary<string, DesignTimeProperties>();
            foreach (string id in items.Keys)
            {
                DesignItems.Add(id, new DesignTimeProperties());
            }
        }

        public string Name { get; }

        public string DisplayName { get; }

        public RoomAreaMaskType MaskToDraw { get; }

        public bool SupportVisibleItems { get; }

        /// <summary>
        /// False at first, as the room pane's layers are without the room's user file.
        /// </summary>
        public bool Visible { get; set; }

        public bool Locked { get; set; }

        public bool Modified { get; set; }

        public SortedDictionary<string, DesignTimeProperties> DesignItems { get; }

        /// <summary>
        /// The items by ID, in the order of their IDs, each with the model object it stands for.
        /// </summary>
        public IReadOnlyDictionary<string, object> Items
        {
            get { return _items; }
        }

        public string GetItemName(string id)
        {
            object item;
            return id != null && _items.TryGetValue(id, out item) ? _itemName(item) : null;
        }

        public RoomLayerItemState GetItemState(string id)
        {
            object item;
            return id != null && _items.TryGetValue(id, out item) ? _itemState(item) : RoomLayerItemState.Normal;
        }

        /// <summary>
        /// The model object of the item, which a view selects and the property grid shows, as the room pane does: a
        /// RoomObject, a Character, a RoomHotspot, RoomWalkableArea, RoomWalkBehind or RoomRegion (area 0, the eraser,
        /// too); null for an edge and for an ID that the layer does not have.
        /// </summary>
        public object GetItemObject(string id)
        {
            object item;
            return id != null && _items.TryGetValue(id, out item) ? _itemObject(item) : null;
        }
    }
}
