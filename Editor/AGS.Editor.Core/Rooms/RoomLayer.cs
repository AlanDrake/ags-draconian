using System;
using System.Collections.Generic;
using System.Linq;
using AGS.Types;

namespace AGS.Editor
{
    /// <summary>
    /// A layer of a room as the room pane lists it, without paint or mouse (RoomLayers.Of makes them): its items by
    /// ID, each with the model object it stands for (a RoomObject, a Character, an area's number, an edge's name),
    /// its name, how the layer tree lists it and the object a view selects for it, and the design-time state of the
    /// layer and its items. The items follow the model (FollowModel): an object made or deleted, a character that
    /// comes or goes; an item that stays keeps its design-time state, found by its object, not by its ID.
    /// </summary>
    public sealed class RoomLayer : IRoomLayer
    {
        private readonly Func<SortedDictionary<string, object>> _itemsOfModel;
        private SortedDictionary<string, object> _items;
        // The design-time state of the items the model took away, by their objects
        private readonly List<KeyValuePair<object, DesignTimeProperties>> _gone = new List<KeyValuePair<object, DesignTimeProperties>>();
        private readonly Func<object, string> _itemName;
        private readonly Func<object, RoomLayerItemState> _itemState;
        private readonly Func<object, object> _itemObject;

        internal RoomLayer(string name, string displayName, RoomAreaMaskType mask, bool supportVisibleItems,
            Func<SortedDictionary<string, object>> items, Func<object, string> itemName,
            Func<object, RoomLayerItemState> itemState, Func<object, object> itemObject)
        {
            Name = name;
            DisplayName = displayName;
            MaskToDraw = mask;
            SupportVisibleItems = supportVisibleItems;
            _itemsOfModel = items;
            _items = items();
            _itemName = itemName;
            _itemState = itemState;
            _itemObject = itemObject;
            DesignItems = new SortedDictionary<string, DesignTimeProperties>();
            foreach (string id in _items.Keys)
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

        /// <summary>
        /// Takes the items the model has now (the room's objects, the characters that start in the room): an item
        /// whose object stays keeps its design-time state under its new ID (a delete moves the IDs above it down),
        /// one that comes back (an undo of its delete) the state it had, a new one the default state. Returns whether
        /// the items changed.
        /// </summary>
        public bool FollowModel()
        {
            SortedDictionary<string, object> items = _itemsOfModel();
            if (items.Count == _items.Count && items.All(item => _items.TryGetValue(item.Key, out object had) && RoomLayers.SameItem(had, item.Value)))
            {
                return false;
            }
            // The states of the items that go are kept while the layer lives: an undo that puts one back gives it its own
            foreach (KeyValuePair<string, object> gone in _items.Where(item => !items.Values.Any(now => RoomLayers.SameItem(now, item.Value))))
            {
                _gone.RemoveAll(had => RoomLayers.SameItem(had.Key, gone.Value));
                _gone.Add(new KeyValuePair<object, DesignTimeProperties>(gone.Value, DesignItems[gone.Key]));
            }
            var back = items.Where(item => !_items.Values.Any(had => RoomLayers.SameItem(had, item.Value)))
                .Select(item => new { item.Key, Kept = _gone.FirstOrDefault(had => RoomLayers.SameItem(had.Key, item.Value)).Value })
                .Where(item => item.Kept != null).ToList();
            RoomLayers.KeepDesignByObject(_items, items, DesignItems);
            foreach (var item in back)
            {
                DesignItems[item.Key] = item.Kept;
            }
            _items = items;
            return true;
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
