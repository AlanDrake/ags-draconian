using System;
using System.Collections.Generic;
using System.Drawing;
using AGS.Types;

namespace AGS.Editor
{
    /// <summary>
    /// A change of a room's mask (RoomImages): a rectangle of mask pixels with its indices before and after. Do
    /// writes the after part, Undo the before part; both mark the mask (the room's save writes it) and the room
    /// modified. Made from the mask before and after a change (Between: the smallest rectangle that holds every
    /// difference), whose first Do writes the change: the mask holds the before part when it runs. Before an undo
    /// or a redo it checks that the game still holds the room (an ObjectGoneException: the stack cuts its history)
    /// and that the rectangle still holds what the command left there (an AGSEditorException, nothing written).
    /// </summary>
    public sealed class MaskChangeCommand : IProjectCommand
    {
        private readonly Game _game;
        private readonly Size _maskSize;
        private readonly byte[] _before;
        private readonly byte[] _after;

        private MaskChangeCommand(Game game, Room room, RoomAreaMaskType mask, Size maskSize, Rectangle changed,
            byte[] before, byte[] after, string description)
        {
            _game = game;
            Room = room;
            Mask = mask;
            _maskSize = maskSize;
            Changed = changed;
            _before = before;
            _after = after;
            Description = description;
            Documents = new[] { ProjectDocument.Room(room.Number) };
        }

        /// <summary>
        /// The command that changes the room's mask from before to after, whole masks of the mask's size (Width by
        /// Height indices, row by row); null when they do not differ. within: where they may differ, in mask
        /// pixels (null: anywhere); the rest is not compared. The mask is not changed: the command's Do changes it.
        /// </summary>
        public static MaskChangeCommand Between(Game game, Room room, RoomAreaMaskType mask, byte[] before, byte[] after,
            Rectangle? within, string description)
        {
            PaletteImage image = RoomImages.Of(game, room).MaskImage(mask);
            if (image == null)
            {
                throw new AGSEditorException(RoomImages.Of(game, room).MaskRefusal(mask));
            }
            int width = image.Width, height = image.Height;
            if (before.Length != width * height || after.Length != width * height)
            {
                throw new ArgumentException("The indices are not those of the mask's size.");
            }
            Rectangle area = Rectangle.Intersect(within ?? new Rectangle(0, 0, width, height), new Rectangle(0, 0, width, height));
            int left = int.MaxValue, top = int.MaxValue, right = -1, bottom = -1;
            for (int y = area.Top; y < area.Bottom; ++y)
            {
                for (int x = area.Left, i = y * width + area.Left; x < area.Right; ++x, ++i)
                {
                    if (before[i] != after[i])
                    {
                        left = Math.Min(left, x);
                        right = Math.Max(right, x);
                        top = Math.Min(top, y);
                        bottom = y;
                    }
                }
            }
            if (right < 0)
            {
                return null;
            }
            var changed = Rectangle.FromLTRB(left, top, right + 1, bottom + 1);
            return new MaskChangeCommand(game, room, mask, new Size(width, height), changed, Part(before, width, changed),
                Part(after, width, changed), description);
        }

        public Room Room { get; }

        public RoomAreaMaskType Mask { get; }

        /// <summary>
        /// The rectangle of mask pixels that the command changes.
        /// </summary>
        public Rectangle Changed { get; }

        public string Description { get; }

        public IReadOnlyList<ProjectDocument> Documents { get; }

        /// <summary>
        /// The mask's name in a command's description: "hotspots", "walkable areas", "walk-behinds", "regions".
        /// </summary>
        public static string MaskName(RoomAreaMaskType mask)
        {
            switch (mask)
            {
                case RoomAreaMaskType.WalkableAreas:
                    return "walkable areas";
                case RoomAreaMaskType.WalkBehinds:
                    return "walk-behinds";
                default:
                    return mask.ToString().ToLowerInvariant();
            }
        }

        public void Do()
        {
            Put(_before, _after, "redo");
        }

        public void Undo()
        {
            Put(_after, _before, "undo");
        }

        // Writes the part into the mask after the checks that it holds the other one
        private void Put(byte[] holds, byte[] part, string what)
        {
            if (!EntityPaths.Holds(_game, "Rooms/" + Room.Number, Room))
            {
                throw new ObjectGoneException("The " + what + " of \"" + Description + "\" cannot run, and nothing was changed: room " +
                    Room.Number + " is no longer held in memory (it was closed without a save or read again from its file).");
            }
            RoomImages images = RoomImages.Of(_game, Room);
            PaletteImage image = images.MaskImage(Mask);
            if (image == null || image.Width != _maskSize.Width || image.Height != _maskSize.Height ||
                !HoldsPart(image.Indices, holds))
            {
                throw new AGSEditorException("The " + what + " of \"" + Description + "\" is refused, and nothing was changed: the " +
                    MaskName(Mask) + " mask of room " + Room.Number + " was changed since (by another command or in the editor).");
            }
            for (int y = 0; y < Changed.Height; ++y)
            {
                Array.Copy(part, y * Changed.Width, image.Indices, (Changed.Top + y) * image.Width + Changed.Left, Changed.Width);
            }
            images.MarkChanged(Mask);
            Room.Modified = true;
        }

        private bool HoldsPart(byte[] indices, byte[] part)
        {
            for (int y = 0; y < Changed.Height; ++y)
            {
                int row = (Changed.Top + y) * _maskSize.Width + Changed.Left;
                for (int x = 0; x < Changed.Width; ++x)
                {
                    if (indices[row + x] != part[y * Changed.Width + x])
                    {
                        return false;
                    }
                }
            }
            return true;
        }

        private static byte[] Part(byte[] indices, int width, Rectangle rect)
        {
            byte[] part = new byte[rect.Width * rect.Height];
            for (int y = 0; y < rect.Height; ++y)
            {
                Array.Copy(indices, (rect.Top + y) * width + rect.Left, part, y * rect.Width, rect.Width);
            }
            return part;
        }
    }
}
