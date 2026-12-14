using System;
using System.Collections.Generic;
using System.Drawing;
using System.Linq;
using AGS.Types;

namespace AGS.Editor
{
    /// <summary>
    /// The things of a room as a front end points at and moves them, without a view, in room coordinates: the object
    /// and the character at a point, the edge at a point, the baseline of a walk-behind; each move as one command for
    /// a gesture (a drag that ended, an arrow key), refused with a text where the layer or the item is locked or
    /// hidden; a new object at a point and the delete of an object. A front end shows the thing at the pointer while
    /// it drags and writes nothing until the release.
    /// </summary>
    public static class RoomThings
    {
        public const string LEFT = "Left";
        public const string RIGHT = "Right";
        public const string TOP = "Top";
        public const string BOTTOM = "Bottom";

        // The edges in the order a point is tried on them
        private static readonly string[] Edges = { LEFT, RIGHT, TOP, BOTTOM };

        /// <summary>
        /// The object at the room point: of the objects whose item the layer shows (DesignTimeProperties.Visible), the
        /// topmost whose rectangle (RoomItemBounds, with the size function) holds the point; the topmost is the one of
        /// the highest EffectiveBaseline, of two the later in the room's list. Null when none.
        /// </summary>
        public static RoomObject ObjectAt(Room room, IRoomLayer objects, Point at, Func<int, Size> spriteSize)
        {
            return Topmost(room.Objects, objects, obj => obj.ID, obj => obj.EffectiveBaseline,
                obj => RoomItemBounds.Of(obj, spriteSize), at);
        }

        /// <summary>
        /// The character at the room point, by the objects' rule (the highest EffectiveBaseline, of two the later in the
        /// game's list), among the characters that start in the room and whose item the layer shows, each by its
        /// rectangle (RoomItemBounds: its normal view's first frame, else a box of 10 around its position). Null when
        /// none.
        /// </summary>
        public static Character CharacterAt(Game game, Room room, IRoomLayer characters, Point at, Func<int, Size> spriteSize)
        {
            return Topmost(game.RootCharacterFolder.AllItemsFlat.Where(c => c.StartingRoom == room.Number).OrderBy(c => c.ID),
                characters, c => c.ID, c => c.EffectiveBaseline, c => RoomItemBounds.Of(c, game.FindViewByID(c.NormalView), spriteSize), at);
        }

        private static T Topmost<T>(IEnumerable<T> things, IRoomLayer layer, Func<T, int> id, Func<T, int> baseline,
            Func<T, Rectangle> bounds, Point at) where T : class
        {
            T found = null;
            int foundBaseline = int.MinValue;
            foreach (T thing in things)
            {
                DesignTimeProperties design;
                if (!layer.DesignItems.TryGetValue(RoomLayers.ItemID(id(thing)), out design) || !design.Visible)
                {
                    continue;
                }
                if (baseline(thing) >= foundBaseline && bounds(thing).Contains(at))
                {
                    found = thing;
                    foundBaseline = baseline(thing);
                }
            }
            return found;
        }

        /// <summary>
        /// The edge at the room point, within one room pixel of it, tried in the order left, right, top, bottom; only an
        /// edge that the layer shows and does not lock, in a layer that is not locked. Null when none.
        /// </summary>
        public static string EdgeAt(Room room, IRoomLayer edges, Point at)
        {
            if (edges.Locked)
            {
                return null;
            }
            foreach (string edge in Edges)
            {
                bool vertical = edge == LEFT || edge == RIGHT;
                if (Math.Abs((vertical ? at.X : at.Y) - EdgeValue(room, edge)) <= 1 && ItemRefusal(edges, edge) == null)
                {
                    return edge;
                }
            }
            return null;
        }

        /// <summary>
        /// Whether the room point is on the baseline of the walk-behind area, within the tolerance in room pixels;
        /// never for area 0 (no area) nor one outside the room's walk-behinds.
        /// </summary>
        public static bool IsOnBaseline(Room room, int area, Point at, int tolerance)
        {
            return area > 0 && area < room.WalkBehinds.Count && Math.Abs(at.Y - room.WalkBehinds[area].Baseline) <= tolerance;
        }

        /// <summary>
        /// Why the item of the layer cannot be moved, deleted or drawn on: the layer is locked, the item is locked or
        /// hidden; null when it can.
        /// </summary>
        public static string ItemRefusal(IRoomLayer layer, string itemID)
        {
            if (layer.Locked)
            {
                return layer.DisplayName + " are locked.";
            }
            DesignTimeProperties design;
            if (layer.DesignItems.TryGetValue(itemID, out design))
            {
                if (design.Locked)
                {
                    return (layer.GetItemName(itemID) ?? itemID) + " is locked.";
                }
                if (!design.Visible)
                {
                    return (layer.GetItemName(itemID) ?? itemID) + " is hidden.";
                }
            }
            return null;
        }

        /// <summary>
        /// The command that puts the object (a RoomObject) or the character at the room position: its StartX and StartY;
        /// null when it is there. Throws an AGSEditorException with the refusal (ItemRefusal) of the layer that lists it.
        /// </summary>
        public static SetPropertiesCommand Move(Game game, IRoomLayer layer, object thing, Point to)
        {
            int id = thing is RoomObject ? ((RoomObject)thing).ID : ((Character)thing).ID;
            Refuse(ItemRefusal(layer, RoomLayers.ItemID(id)));
            return SetPropertiesCommand.Create(game, EntityPaths.PathOf(game, thing), new[]
            {
                new KeyValuePair<string, object>("StartX", to.X), new KeyValuePair<string, object>("StartY", to.Y),
            });
        }

        /// <summary>
        /// The command that moves the edge (LEFT, RIGHT, TOP, BOTTOM) to the room coordinate, kept as the room pane
        /// keeps it: the left edge in 0 to the right one less one, the right in the left one and one to the room's
        /// width less one, the top and the bottom alike; null when the edge is there. Throws an AGSEditorException with
        /// the refusal of the edge (ItemRefusal).
        /// </summary>
        public static SetPropertiesCommand MoveEdge(Game game, Room room, IRoomLayer edges, string edge, int to)
        {
            Refuse(ItemRefusal(edges, edge));
            return SetPropertiesCommand.Create(game, EntityPaths.PathOf(game, room),
                new[] { new KeyValuePair<string, object>(EdgeProperty(edge), EdgeWithinLimits(room, edge, to)) });
        }

        /// <summary>
        /// The room coordinate kept in the edge's limits (MoveEdge's), where a drag shows the edge.
        /// </summary>
        public static int EdgeWithinLimits(Room room, string edge, int to)
        {
            switch (edge)
            {
                case LEFT:
                    return Math.Max(0, Math.Min(to, room.RightEdgeX - 1));
                case RIGHT:
                    return Math.Min(room.Width - 1, Math.Max(to, room.LeftEdgeX + 1));
                case TOP:
                    return Math.Max(0, Math.Min(to, room.BottomEdgeY - 1));
                case BOTTOM:
                    return Math.Min(room.Height - 1, Math.Max(to, room.TopEdgeY + 1));
                default:
                    throw new ArgumentException("A room has no edge " + edge + ".", nameof(edge));
            }
        }

        /// <summary>
        /// The edge's coordinate in the room: x for the left and right edges, y for the top and bottom ones.
        /// </summary>
        public static int EdgeValue(Room room, string edge)
        {
            switch (edge)
            {
                case LEFT:
                    return room.LeftEdgeX;
                case RIGHT:
                    return room.RightEdgeX;
                case TOP:
                    return room.TopEdgeY;
                default:
                    return room.BottomEdgeY;
            }
        }

        /// <summary>
        /// The room's y kept in a baseline's limits (MoveBaseline's): 0 to the room's height less one.
        /// </summary>
        public static int BaselineWithinLimits(Room room, int to)
        {
            return Math.Max(0, Math.Min(to, room.Height - 1));
        }

        /// <summary>
        /// The command that moves the baseline of the walk-behind area to the room's y, kept in 0 to the room's height
        /// less one; null when it is there. Throws an AGSEditorException for area 0 and for the refusal of the area's
        /// item (ItemRefusal).
        /// </summary>
        public static SetPropertiesCommand MoveBaseline(Game game, Room room, IRoomLayer walkBehinds, int area, int to)
        {
            if (area <= 0 || area >= room.WalkBehinds.Count)
            {
                throw new AGSEditorException("Walk-behind area " + area + " has no baseline to move.");
            }
            Refuse(ItemRefusal(walkBehinds, RoomLayers.ItemID(area)));
            return SetPropertiesCommand.Create(game, EntityPaths.PathOf(game, room.WalkBehinds[area]),
                new[] { new KeyValuePair<string, object>("Baseline", BaselineWithinLimits(room, to)) });
        }

        /// <summary>
        /// The command that makes a new object of the room at the room position, as one step: the object made as the
        /// list's New makes it (EntityPaths.New: the next ID, the first free oObject name), at the position, put in by
        /// ListChangeCommand.Insert. Throws an AGSEditorException when the room has its most objects.
        /// </summary>
        public static ListChangeCommand NewObjectAt(Game game, Room room, Point at)
        {
            string list = EntityPaths.PathOf(game, room) + "/Objects";
            var obj = (RoomObject)EntityPaths.New(game, list, null);
            obj.StartX = at.X;
            obj.StartY = at.Y;
            return ListChangeCommand.Insert(game, list, new object[] { obj }, null);
        }

        /// <summary>
        /// The command that deletes the object (ListChangeCommand.Delete). Throws an AGSEditorException with the refusal
        /// of its item (ItemRefusal: a locked one is refused, also by a menu).
        /// </summary>
        public static ListChangeCommand DeleteObject(Game game, IRoomLayer objects, RoomObject obj)
        {
            Refuse(ItemRefusal(objects, RoomLayers.ItemID(obj.ID)));
            return ListChangeCommand.Delete(game, EntityPaths.PathOf(game, obj));
        }

        private static void Refuse(string refusal)
        {
            if (refusal != null)
            {
                throw new AGSEditorException(refusal);
            }
        }

        private static string EdgeProperty(string edge)
        {
            switch (edge)
            {
                case LEFT:
                    return nameof(Room.LeftEdgeX);
                case RIGHT:
                    return nameof(Room.RightEdgeX);
                case TOP:
                    return nameof(Room.TopEdgeY);
                default:
                    return nameof(Room.BottomEdgeY);
            }
        }
    }
}
