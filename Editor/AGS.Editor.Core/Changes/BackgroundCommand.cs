using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Linq;
using AGS.Types;

namespace AGS.Editor
{
    /// <summary>
    /// A background of a room set, added or deleted, as one undo step: the image held by the room's images as its PNG
    /// file's bytes until the save (RoomImages.SetBackground), which writes them and removes the files at and above the
    /// room's count. An 8-bit game takes a palette image only, remapped to the game's background slots as the room
    /// pane's import does (BackgroundPalette; exact keeps the image's indices); a true color game stores true color, a
    /// palette image converted by its palette. A main background of another size gives the room its size, deletes
    /// the other backgrounds and adjusts the masks (MaskAdjustment) and the edges as the room pane does. A delete of a
    /// background above 0 moves the later ones down. The first Do keeps every background it changes, moves or deletes
    /// (the held bytes, else the file's), the masks whole, the edges, the size, the count and the color depth, and Undo
    /// puts them back; both mark the room modified. Before an undo or a redo the game must still hold the room
    /// (ObjectGoneException) and the room have the size, count and color depth the command left (refused otherwise).
    /// </summary>
    public sealed class BackgroundCommand : IProjectCommand
    {
        // A room's background state: its fields, the backgrounds by number (the PNG bytes; RoomImages.NoFile: none), the
        // masks
        private sealed class State
        {
            public int Width, Height, ColorDepth, Count, Left, Right, Top, Bottom;
            public Dictionary<int, byte[]> Backgrounds = new Dictionary<int, byte[]>();
            public PaletteImage[] Masks;
        }

        private readonly Game _game;
        private State _before;
        private State _after;
        // What the first Do makes the room hold
        private readonly Func<RoomImages, State, State> _change;

        // The background numbers whose bytes the first Do keeps
        private readonly List<int> _touched;

        private BackgroundCommand(Game game, Room room, string description, Func<RoomImages, State, State> change, IEnumerable<int> touched)
        {
            _game = game;
            Room = room;
            Description = description;
            _change = change;
            _touched = touched.ToList();
            Documents = new[] { ProjectDocument.Room(room.Number) };
        }

        public Room Room { get; }

        public string Description { get; }

        public IReadOnlyList<ProjectDocument> Documents { get; }

        /// <summary>
        /// The command that makes the palette image the room's background of the number (a background there, or the
        /// next one: an add). In an 8-bit game it is remapped to the game's background slots (exactPalette: its
        /// indices kept, the game-wide slots the game's colors); message is then the text that some colors are lost, when
        /// the image has more than the background slots hold (else null). In a true color game it is stored as true
        /// color. See SetTrueColor for the rest.
        /// </summary>
        public static BackgroundCommand SetPalette(Game game, Room room, int number, PaletteImage image, bool exactPalette,
            MaskAdjustment masks, Point offset, out string message)
        {
            message = null;
            Check(game, room, number, image.Width, image.Height);
            byte[] png;
            int depth;
            if (game.Settings.ColorDepth == GameColorDepth.Palette)
            {
                byte[] indices = (byte[])image.Indices.Clone();
                Color[] palette;
                if (exactPalette)
                {
                    palette = BackgroundPalette.Exact(image.Palette, game.Palette);
                }
                else
                {
                    int colorsImage, colorsLimit;
                    palette = BackgroundPalette.Remap(indices, image.Palette, game.Palette, out colorsImage, out colorsLimit);
                    if (colorsImage > colorsLimit)
                    {
                        message = "The image uses more colors (" + colorsImage + ") than palette slots allocated to backgrounds (" +
                            colorsLimit + "). Some colors will be lost.";
                    }
                }
                png = Bytes(stream => new PaletteImage(image.Width, image.Height, indices, palette).Write(stream));
                depth = 8;
            }
            else
            {
                byte[] rgba = new byte[image.Width * image.Height * 4];
                for (int i = 0; i < image.Indices.Length; ++i)
                {
                    int index = image.Indices[i];
                    Color color = index < image.Palette.Length ? image.Palette[index] : Color.Black;
                    rgba[i * 4] = color.R;
                    rgba[i * 4 + 1] = color.G;
                    rgba[i * 4 + 2] = color.B;
                    rgba[i * 4 + 3] = image.Transparency != null && index < image.Transparency.Length ? image.Transparency[index] : (byte)255;
                }
                png = Bytes(stream => TrueColorPng.Write(stream, image.Width, image.Height, rgba));
                depth = 32;
            }
            return Set(game, room, number, image.Width, image.Height, png, depth, masks, offset);
        }

        /// <summary>
        /// The command that makes the true color image (width, height, four bytes a pixel: red, green, blue, alpha, as a
        /// front end decodes a picture file) the room's background of the number: the one there, or the next one (an
        /// add, up to Room.MAX_BACKGROUNDS). The room's color depth becomes 32. Background 0 of another size than the
        /// room gives the room its size, deletes the other backgrounds, adjusts the masks (masks, offset in room
        /// pixels) and the edges as the room pane does (reset: the whole room; scale: in proportion; keep: as they are).
        /// Throws an AGSEditorException for an 8-bit game (the picture is to be saved as an 8-bit PNG), a number past the
        /// next one or past the limit, another size for a background above 0, and a mask that is not there when the
        /// masks are kept or scaled.
        /// </summary>
        public static BackgroundCommand SetTrueColor(Game game, Room room, int number, int width, int height, byte[] rgba,
            MaskAdjustment masks, Point offset)
        {
            if (game.Settings.ColorDepth == GameColorDepth.Palette)
            {
                throw new AGSEditorException("An 8-bit game's background is an 8-bit image: save the picture as an 8-bit PNG (a " +
                    "palette image), then import it.");
            }
            Check(game, room, number, width, height);
            byte[] png = Bytes(stream => TrueColorPng.Write(stream, width, height, rgba));
            return Set(game, room, number, width, height, png, 32, masks, offset);
        }

        /// <summary>
        /// The command that deletes the background of the number, above 0: the later ones move down, the count goes down
        /// by one. Throws an AGSEditorException for background 0 and a number the room does not have.
        /// </summary>
        public static BackgroundCommand Delete(Game game, Room room, int number)
        {
            if (number <= 0 || number >= room.BackgroundCount)
            {
                throw new AGSEditorException("Room " + room.Number + " has no background " + number + " to delete: its main " +
                    "background is not deleted, and it has " + room.BackgroundCount + ".");
            }
            return new BackgroundCommand(game, room, "Delete background " + number + " of room " + room.Number, (images, before) =>
            {
                State after = Copy(before);
                for (int i = number; i < before.Count - 1; ++i)
                {
                    after.Backgrounds[i] = before.Backgrounds[i + 1];
                }
                after.Backgrounds[before.Count - 1] = RoomImages.NoFile;
                after.Count = before.Count - 1;
                return after;
            }, Enumerable.Range(number, room.BackgroundCount - number));
        }

        private static void Check(Game game, Room room, int number, int width, int height)
        {
            if (number < 0 || number > room.BackgroundCount || number >= Room.MAX_BACKGROUNDS)
            {
                throw new AGSEditorException("Room " + room.Number + " has " + room.BackgroundCount + " backgrounds: a background is " +
                    "set at 0 to " + room.BackgroundCount + (room.BackgroundCount < Room.MAX_BACKGROUNDS ? "" : " but the last") +
                    ", up to " + Room.MAX_BACKGROUNDS + " in all.");
            }
            if (number > 0 && (width != room.Width || height != room.Height))
            {
                throw new AGSEditorException("Background " + number + " is to be of the main background's size: " + room.Width + " x " +
                    room.Height + "; this image is " + width + " x " + height + ".");
            }
        }

        private static BackgroundCommand Set(Game game, Room room, int number, int width, int height, byte[] png, int depth,
            MaskAdjustment masks, Point offset)
        {
            bool resized = number == 0 && (width != room.Width || height != room.Height);
            RoomImages images = RoomImages.Of(game, room);
            if (resized && masks != MaskAdjustment.Reset)
            {
                string refusal = RoomImages.MaskTypes.Select(images.MaskRefusal).FirstOrDefault(r => r != null);
                if (refusal != null)
                {
                    throw new AGSEditorException(refusal);
                }
            }
            IEnumerable<int> touched = resized ? Enumerable.Range(0, room.BackgroundCount) : new[] { number };
            string description = (number == room.BackgroundCount ? "Add background " : "Set background ") + number + " of room " + room.Number;
            return new BackgroundCommand(game, room, description, (held, before) =>
            {
                State after = Copy(before);
                after.Backgrounds[number] = png;
                after.ColorDepth = depth;
                if (number == before.Count)
                {
                    after.Count = before.Count + 1;
                }
                if (resized)
                {
                    for (int i = 1; i < before.Count; ++i)
                    {
                        after.Backgrounds[i] = RoomImages.NoFile;
                    }
                    after.Count = 1;
                    after.Width = width;
                    after.Height = height;
                    after.Masks = AdjustedMasks(game, held, before, width, height, masks, offset);
                    Edges(after, before, masks);
                }
                return after;
            }, touched);
        }

        public void Do()
        {
            RoomImages images = Check("redo");
            if (_after == null)
            {
                _before = Read(images);
                _after = _change(images, _before);
            }
            Apply(images, _after);
        }

        public void Undo()
        {
            Apply(Check("undo"), _before);
        }

        // The images of the room after the checks: the game holds the room, and the room has what the state says
        private RoomImages Check(string what)
        {
            if (!EntityPaths.Holds(_game, "Rooms/" + Room.Number, Room))
            {
                throw new ObjectGoneException("The " + what + " of \"" + Description + "\" cannot run, and nothing was changed: room " +
                    Room.Number + " is no longer held in memory (it was closed without a save or read again from its file).");
            }
            State expected = what == "undo" ? _after : _before;
            if (expected != null && (Room.Width != expected.Width || Room.Height != expected.Height ||
                Room.BackgroundCount != expected.Count || Room.ColorDepth != expected.ColorDepth))
            {
                throw new AGSEditorException("The " + what + " of \"" + Description + "\" is refused, and nothing was changed: the " +
                    "backgrounds of room " + Room.Number + " were changed since (by another command or in the editor).");
            }
            return RoomImages.Of(_game, Room);
        }

        // The room's state now: its fields, the backgrounds the command touches (held, else the file's), its masks
        private State Read(RoomImages images)
        {
            var state = new State
            {
                Width = Room.Width, Height = Room.Height, ColorDepth = Room.ColorDepth, Count = Room.BackgroundCount,
                Left = Room.LeftEdgeX, Right = Room.RightEdgeX, Top = Room.TopEdgeY, Bottom = Room.BottomEdgeY,
                Masks = RoomImages.MaskTypes.Select(images.MaskImage).ToArray(),
            };
            foreach (int number in _touched)
            {
                state.Backgrounds[number] = images.HeldOrFileBackground(number);
            }
            return state;
        }

        private void Apply(RoomImages images, State state)
        {
            Room.Width = state.Width;
            Room.Height = state.Height;
            Room.ColorDepth = state.ColorDepth;
            Room.BackgroundCount = state.Count;
            Room.LeftEdgeX = state.Left;
            Room.RightEdgeX = state.Right;
            Room.TopEdgeY = state.Top;
            Room.BottomEdgeY = state.Bottom;
            foreach (KeyValuePair<int, byte[]> background in state.Backgrounds)
            {
                images.SetBackground(background.Key, background.Value);
            }
            for (int i = 0; i < RoomImages.MaskTypes.Count; ++i)
            {
                if (state.Masks[i] != null && images.MaskImage(RoomImages.MaskTypes[i]) != state.Masks[i])
                {
                    images.Replace(RoomImages.MaskTypes[i], state.Masks[i]);
                }
            }
            Room.Modified = true;
        }

        private static State Copy(State state)
        {
            return new State
            {
                Width = state.Width, Height = state.Height, ColorDepth = state.ColorDepth, Count = state.Count,
                Left = state.Left, Right = state.Right, Top = state.Top, Bottom = state.Bottom,
                Backgrounds = new Dictionary<int, byte[]>(state.Backgrounds), Masks = state.Masks,
            };
        }

        // The masks at the room's new size (RoomImages.MaskSize at the room's mask resolution), as the adjustment says
        private static PaletteImage[] AdjustedMasks(Game game, RoomImages images, State before, int width, int height,
            MaskAdjustment adjustment, Point offset)
        {
            var masks = new PaletteImage[RoomImages.MaskTypes.Count];
            for (int i = 0; i < masks.Length; ++i)
            {
                RoomAreaMaskType type = RoomImages.MaskTypes[i];
                double scale = images.Room.GetMaskScale(type);
                int maskWidth = (int)(width * scale), maskHeight = (int)(height * scale);
                byte[] indices = new byte[maskWidth * maskHeight];
                PaletteImage old = before.Masks[i];
                if (adjustment != MaskAdjustment.Reset && old.Width > 0 && old.Height > 0)
                {
                    int drawWidth = adjustment == MaskAdjustment.Scale ? maskWidth : old.Width;
                    int drawHeight = adjustment == MaskAdjustment.Scale ? maskHeight : old.Height;
                    MaskDrawing.Resize(old.Indices, old.Width, old.Width, old.Height, indices, maskWidth, maskWidth, maskHeight,
                        drawWidth, drawHeight, (int)(offset.X * scale), (int)(offset.Y * scale));
                }
                Color[] palette = old != null ? old.Palette : game.Palette.Select(entry => Color.FromArgb(255, entry.Color)).ToArray();
                masks[i] = new PaletteImage(maskWidth, maskHeight, indices, palette);
            }
            return masks;
        }

        // The edges after a new size, as the room pane's OnRoomSizeChanged: reset, scaled in proportion, or kept
        private static void Edges(State after, State before, MaskAdjustment adjustment)
        {
            switch (adjustment)
            {
                case MaskAdjustment.Reset:
                    after.Left = 0;
                    after.Right = after.Width - 1;
                    after.Top = 0;
                    after.Bottom = after.Height - 1;
                    break;
                case MaskAdjustment.Scale:
                    float hfactor = (float)after.Width / before.Width;
                    float vfactor = (float)after.Height / before.Height;
                    after.Left = (int)Math.Round(before.Left * hfactor);
                    after.Right = (int)Math.Round(before.Right * hfactor);
                    after.Top = (int)Math.Round(before.Top * vfactor);
                    after.Bottom = (int)Math.Round(before.Bottom * vfactor);
                    break;
            }
        }

        private static byte[] Bytes(Action<Stream> write)
        {
            var stream = new MemoryStream();
            write(stream);
            return stream.ToArray();
        }
    }
}
