using System.Collections.Generic;
using System.Drawing;
using System.Linq;
using AGS.Types;

namespace AGS.Editor
{
    /// <summary>
    /// A new mask resolution of a room (Room.MaskResolution, 1 to 4), with the masks it applies to (hotspots,
    /// walkable areas, regions) scaled by the nearest pixel to the room's size at the new resolution
    /// (RoomImages.MaskSize, MaskDrawing.Scale: as crmbuild scales them, so a build does not scale them again).
    /// The first Do scales; Undo puts back the old masks whole and the old value, a redo the scaled masks; each marks
    /// the masks and the room modified. The question about the lost precision is the front end's, asked before.
    /// `set` keeps refusing the property (EditRules.RefusedProperties): the WinForms room pane holds the masks of
    /// its room as its own Bitmaps.
    /// </summary>
    public sealed class MaskResolutionCommand : IProjectCommand
    {
        private static readonly RoomAreaMaskType[] Scaled =
        {
            RoomAreaMaskType.Hotspots, RoomAreaMaskType.WalkableAreas, RoomAreaMaskType.Regions,
        };

        private readonly Game _game;
        private readonly int _old;
        private readonly int _new;
        private PaletteImage[] _oldMasks;
        private PaletteImage[] _newMasks;

        private MaskResolutionCommand(Game game, Room room, int resolution)
        {
            _game = game;
            Room = room;
            _old = room.MaskResolution;
            _new = resolution;
            Description = "Set the mask resolution of room " + room.Number + " to " + resolution;
            Documents = new[] { ProjectDocument.Room(room.Number) };
        }

        /// <summary>
        /// The command that gives the room the mask resolution; null when the room has it. Throws an
        /// AGSEditorException for a resolution outside 1 to 4, and when one of the three masks is not there (its
        /// file is no palette PNG: RoomImages.MaskRefusal).
        /// </summary>
        public static MaskResolutionCommand Create(Game game, Room room, int resolution)
        {
            if (resolution < 1 || resolution > 4)
            {
                throw new AGSEditorException("A room's mask resolution is 1 to 4, not " + resolution + ".");
            }
            if (resolution == room.MaskResolution)
            {
                return null;
            }
            RoomImages images = RoomImages.Of(game, room);
            string refusal = Scaled.Select(images.MaskRefusal).FirstOrDefault(r => r != null);
            if (refusal != null)
            {
                throw new AGSEditorException(refusal);
            }
            return new MaskResolutionCommand(game, room, resolution);
        }

        public Room Room { get; }

        public string Description { get; }

        public IReadOnlyList<ProjectDocument> Documents { get; }

        public void Do()
        {
            RoomImages images = Check(_old, _oldMasks, "redo");
            if (_newMasks == null)
            {
                _oldMasks = Scaled.Select(images.MaskImage).ToArray();
                Room.MaskResolution = _new;
                _newMasks = Scaled.Select((type, i) => ScaledMask(_oldMasks[i], RoomImages.MaskSize(Room, type))).ToArray();
            }
            Put(images, _new, _newMasks);
        }

        public void Undo()
        {
            Put(Check(_new, _newMasks, "undo"), _old, _oldMasks);
        }

        // The images of the room after the checks that the game holds it and that it has the resolution and the masks
        // that the command left
        private RoomImages Check(int resolution, PaletteImage[] masks, string what)
        {
            if (!EntityPaths.Holds(_game, "Rooms/" + Room.Number, Room))
            {
                throw new ObjectGoneException("The " + what + " of \"" + Description + "\" cannot run, and nothing was changed: room " +
                    Room.Number + " is no longer held in memory (it was closed without a save or read again from its file).");
            }
            RoomImages images = RoomImages.Of(_game, Room);
            if (Room.MaskResolution != resolution || (masks != null && Scaled.Where((type, i) => images.MaskImage(type) != masks[i]).Any()))
            {
                throw new AGSEditorException("The " + what + " of \"" + Description + "\" is refused, and nothing was changed: the mask " +
                    "resolution or the masks of room " + Room.Number + " were changed since (by another command or in the editor).");
            }
            return images;
        }

        private void Put(RoomImages images, int resolution, PaletteImage[] masks)
        {
            Room.MaskResolution = resolution;
            for (int i = 0; i < Scaled.Length; ++i)
            {
                images.Replace(Scaled[i], masks[i]);
            }
            Room.Modified = true;
        }

        private static PaletteImage ScaledMask(PaletteImage mask, Size size)
        {
            byte[] indices = new byte[size.Width * size.Height];
            // A mask without pixels (a room narrower than its resolution) gives an empty one
            if (mask.Width > 0 && mask.Height > 0)
            {
                MaskDrawing.Scale(mask.Indices, mask.Width, mask.Width, mask.Height, indices, size.Width, size.Width, size.Height);
            }
            return new PaletteImage(size.Width, size.Height, indices, mask.Palette, mask.Transparency);
        }
    }
}
