using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Runtime.CompilerServices;
using AGS.Types;

namespace AGS.Editor
{
    /// <summary>
    /// The images of a room held in memory, one object per Room instance (Of; a room let go takes its images
    /// with it): its four masks as PaletteImage, each read from its file at its first use, changed in place by
    /// the commands (MaskChangeCommand) and marked as differing from its file, which the room's save writes
    /// (ProjectRooms.SaveModifiedRooms); and the backgrounds that commands changed, as their PNG files' bytes until the
    /// save. A room's paths are relative to the project's folder, the current
    /// directory. A read changes nothing: a mask is held as its file has it, values above the mask's limit and
    /// another size than the room gives it included. The WinForms room pane holds the images of its room as
    /// its own Bitmaps and saves them itself.
    /// </summary>
    public sealed class RoomImages
    {
        /// <summary>
        /// The masks of a room, in the order of the room's layers.
        /// </summary>
        public static readonly IReadOnlyList<RoomAreaMaskType> MaskTypes = new[]
        {
            RoomAreaMaskType.Hotspots, RoomAreaMaskType.WalkableAreas, RoomAreaMaskType.WalkBehinds,
            RoomAreaMaskType.Regions,
        };

        private static readonly ConditionalWeakTable<Room, RoomImages> Held = new ConditionalWeakTable<Room, RoomImages>();

        private readonly Game _game;
        private readonly Dictionary<RoomAreaMaskType, Mask> _masks = new Dictionary<RoomAreaMaskType, Mask>();
        // The backgrounds that commands changed, as their PNG files' bytes, by number
        private readonly SortedDictionary<int, byte[]> _backgrounds = new SortedDictionary<int, byte[]>();

        // A mask as read (Image; null when its file is no palette PNG, then Refusal says why), its mark and the
        // count of its changes
        private sealed class Mask
        {
            public PaletteImage Image;
            public string Refusal;
            public bool Changed;
            public int Version;
        }

        private RoomImages(Game game, Room room)
        {
            _game = game;
            Room = room;
        }

        /// <summary>
        /// The images of the room, made at the first call for the Room instance and the same object after it.
        /// </summary>
        public static RoomImages Of(Game game, Room room)
        {
            return Held.GetValue(room, r => new RoomImages(game, r));
        }

        // The images of the room if a call of Of made them, else null: nothing is read
        internal static RoomImages IfMade(Room room)
        {
            RoomImages images;
            return Held.TryGetValue(room, out images) ? images : null;
        }

        public Room Room { get; }

        /// <summary>
        /// The size the room gives the mask, which a mask that the editor writes has: the room's size times
        /// Room.GetMaskScale, truncated (walk-behinds the room's size, the others the room's size divided by the
        /// mask resolution, as crmbuild reads them).
        /// </summary>
        public static Size MaskSize(Room room, RoomAreaMaskType type)
        {
            double scale = room.GetMaskScale(type);
            return new Size((int)(room.Width * scale), (int)(room.Height * scale));
        }

        /// <summary>
        /// The mask, read from its file at the first call: a missing file is an empty mask of the size the room
        /// gives it, with the game's palette; null when the file is no palette PNG or cannot be read
        /// (MaskRefusal says why). The commands change its indices in place.
        /// </summary>
        public PaletteImage MaskImage(RoomAreaMaskType type)
        {
            return Get(type).Image;
        }

        /// <summary>
        /// Why a tool cannot work on the mask, naming its file: it is no palette PNG or cannot be read; null when
        /// the mask is there.
        /// </summary>
        public string MaskRefusal(RoomAreaMaskType type)
        {
            return Get(type).Refusal;
        }

        /// <summary>
        /// Whether a command changed the mask since it was read or written: the save writes it.
        /// </summary>
        public bool MaskChanged(RoomAreaMaskType type)
        {
            Mask mask;
            return _masks.TryGetValue(type, out mask) && mask.Changed;
        }

        /// <summary>
        /// A count that grows whenever the mask's indices change (a command, a stroke being drawn): a view or a
        /// count made from the mask is made again when it differs.
        /// </summary>
        public int MaskVersion(RoomAreaMaskType type)
        {
            Mask mask;
            return _masks.TryGetValue(type, out mask) ? mask.Version : 0;
        }

        /// <summary>
        /// The area at a room point, as the pick tool selects it: the mask's value at the point times the mask's
        /// scale (Room.GetMaskScale); 0 outside the mask and for a mask that is not there.
        /// </summary>
        public int AreaAt(RoomAreaMaskType type, Point roomPoint)
        {
            PaletteImage image = MaskImage(type);
            double scale = Room.GetMaskScale(type);
            int x = (int)(roomPoint.X * scale), y = (int)(roomPoint.Y * scale);
            if (image == null || x < 0 || y < 0 || x >= image.Width || y >= image.Height)
            {
                return 0;
            }
            return image.Indices[y * image.Width + x];
        }

        /// <summary>
        /// The command that puts the indices of a palette PNG file (any bit depth: PaletteImage.Read) into the
        /// mask, its values at or above the mask's limit (Room.GetMaskMaxColor) cleared to 0, whose count is
        /// cleared; null when the mask already holds them. Its palette is not taken: a mask is written with the
        /// game's. Throws an AGSEditorException, the mask unchanged, for a file that is no palette PNG or cannot be
        /// read, or of another size than the mask's (both sizes in the text), and for a mask that is not there.
        /// </summary>
        public MaskChangeCommand ImportMask(RoomAreaMaskType type, string file, out int cleared)
        {
            cleared = 0;
            PaletteImage mask = MaskImage(type);
            if (mask == null)
            {
                throw new AGSEditorException(MaskRefusal(type));
            }
            PaletteImage imported;
            try
            {
                imported = PaletteImage.Read(file);
            }
            catch (System.Exception ex) when (ex is System.IO.InvalidDataException || ex is IOException || ex is System.UnauthorizedAccessException)
            {
                throw new AGSEditorException("The " + MaskChangeCommand.MaskName(type) + " mask cannot be imported: " +
                    ex.Message + (ex is System.IO.InvalidDataException ? " (a mask is a palette PNG: an image of 8 bits or fewer with a palette)" : ""), ex);
            }
            if (imported.Width != mask.Width || imported.Height != mask.Height)
            {
                throw new AGSEditorException(string.Format("{0} cannot be imported as the {1} mask of room {2}: it is {3} x {4}, " +
                    "and the mask is {5} x {6} (the room's size at its mask resolution).", file, MaskChangeCommand.MaskName(type),
                    Room.Number, imported.Width, imported.Height, mask.Width, mask.Height));
            }
            int max = Room.GetMaskMaxColor(type);
            byte[] indices = imported.Indices;
            for (int i = 0; i < indices.Length; ++i)
            {
                if (indices[i] >= max)
                {
                    indices[i] = 0;
                    cleared++;
                }
            }
            return MaskChangeCommand.Between(_game, Room, type, mask.Indices, indices, null, "Import " +
                MaskChangeCommand.MaskName(type) + " of room " + Room.Number + " from " + Path.GetFileName(file));
        }

        /// <summary>
        /// Writes the mask as it is held, its palette included, to a palette PNG file (PaletteImage.Write). Throws
        /// an AGSEditorException for a mask that is not there, and what the write throws.
        /// </summary>
        public void ExportMask(RoomAreaMaskType type, string file)
        {
            PaletteImage mask = MaskImage(type);
            if (mask == null)
            {
                throw new AGSEditorException(MaskRefusal(type));
            }
            mask.Write(file);
        }

        /// <summary>
        /// The files that the room's save writes: those of the marked masks.
        /// </summary>
        public IReadOnlyList<string> ChangedFiles
        {
            get
            {
                return _backgrounds.Keys.Select(Room.GetBackgroundFileName).Concat(MaskTypes.Where(MaskChanged).Select(type => Room.GetMaskFileName(type)))
                    .ToList().AsReadOnly();
            }
        }

        /// <summary>
        /// The background of the number as the bytes of its PNG file, when a command changed it (held until the save,
        /// which writes them); null when its file has it, or when it is to have no file.
        /// </summary>
        public byte[] BackgroundBytes(int number)
        {
            byte[] bytes;
            return _backgrounds.TryGetValue(number, out bytes) && bytes.Length > 0 ? bytes : null;
        }

        /// <summary>
        /// Writes the background of the number to a file: the bytes a command gave it, else a copy of its file. Throws
        /// an AGSEditorException when it has neither, and what the write throws.
        /// </summary>
        public void ExportBackground(int number, string file)
        {
            byte[] bytes = BackgroundBytes(number);
            if (bytes == null && !File.Exists(Room.GetBackgroundFileName(number)))
            {
                throw new AGSEditorException("Background " + number + " of room " + Room.Number + " has no picture: its file " +
                    Room.GetBackgroundFileName(number) + " is missing.");
            }
            File.WriteAllBytes(file, bytes ?? File.ReadAllBytes(Room.GetBackgroundFileName(number)));
        }

        // What a background held by a command means: no file (the save removes it)
        internal static readonly byte[] NoFile = new byte[0];

        // The background of the number as a command keeps it: the held bytes (NoFile included), else its file's, else NoFile
        internal byte[] HeldOrFileBackground(int number)
        {
            byte[] bytes;
            if (_backgrounds.TryGetValue(number, out bytes))
            {
                return bytes;
            }
            string file = Room.GetBackgroundFileName(number);
            return File.Exists(file) ? File.ReadAllBytes(file) : NoFile;
        }

        // A command gave the background of the number these PNG file's bytes (NoFile: no file); null: its file has it again
        internal void SetBackground(int number, byte[] png)
        {
            if (png == null)
            {
                _backgrounds.Remove(number);
            }
            else
            {
                _backgrounds[number] = png;
            }
        }

        // A command changed the mask: marked, and its version grows
        internal void MarkChanged(RoomAreaMaskType type)
        {
            Mask mask = Get(type);
            mask.Changed = true;
            mask.Version++;
        }

        // The mask's indices changed for a view, not for the file (a stroke drawn, not yet a command)
        internal void MarkShown(RoomAreaMaskType type)
        {
            Get(type).Version++;
        }

        // Another image in place of the mask (a new mask resolution and its undo), marked
        internal void Replace(RoomAreaMaskType type, PaletteImage image)
        {
            Mask mask = Get(type);
            mask.Image = image;
            mask.Refusal = null;
            MarkChanged(type);
        }

        // The files hold what memory holds (the stack says the room is at its saved state)
        internal void ClearMarks()
        {
            foreach (Mask mask in _masks.Values)
            {
                mask.Changed = false;
            }
            _backgrounds.Clear();
        }

        // Writes each held background (or removes its file) and the files at and above the room's count, then each marked
        // mask with the game's palette (every entry opaque, as the WinForms editor writes a
        // mask) and clears its mark; throws what a write throws, and the masks not yet written stay marked
        internal void WriteChanged()
        {
            foreach (int number in _backgrounds.Keys.ToList())
            {
                string file = Room.GetBackgroundFileName(number);
                if (_backgrounds[number].Length > 0)
                {
                    File.WriteAllBytes(file, _backgrounds[number]);
                }
                else if (File.Exists(file))
                {
                    File.Delete(file);
                }
                _backgrounds.Remove(number);
            }
            // The files at and above the count are no backgrounds of the room
            for (int number = Room.BackgroundCount; number < Room.MAX_BACKGROUNDS; ++number)
            {
                if (File.Exists(Room.GetBackgroundFileName(number)))
                {
                    File.Delete(Room.GetBackgroundFileName(number));
                }
            }
            Color[] palette = _game.Palette.Select(entry => Color.FromArgb(255, entry.Color)).ToArray();
            foreach (RoomAreaMaskType type in MaskTypes.Where(MaskChanged))
            {
                PaletteImage image = _masks[type].Image;
                new PaletteImage(image.Width, image.Height, image.Indices, palette).Write(Room.GetMaskFileName(type));
                _masks[type].Changed = false;
            }
        }

        private Mask Get(RoomAreaMaskType type)
        {
            Mask mask;
            if (!_masks.TryGetValue(type, out mask))
            {
                mask = Read(type);
                _masks.Add(type, mask);
            }
            return mask;
        }

        private Mask Read(RoomAreaMaskType type)
        {
            string file = Room.GetMaskFileName(type);
            if (!File.Exists(file))
            {
                Size size = MaskSize(Room, type);
                return new Mask
                {
                    Image = new PaletteImage(size.Width, size.Height, new byte[size.Width * size.Height],
                        _game.Palette.Select(entry => entry.Color).ToArray()),
                };
            }
            try
            {
                if (!PaletteImage.IsPaletteImage(file))
                {
                    return new Mask { Refusal = file + " is not a palette PNG (an 8-bit image with a palette): no tool works on it." };
                }
                return new Mask { Image = PaletteImage.Read(file) };
            }
            catch (System.Exception ex) when (ex is System.IO.InvalidDataException || ex is IOException || ex is System.UnauthorizedAccessException)
            {
                return new Mask { Refusal = file + " cannot be read, and no tool works on it: " + ex.Message };
            }
        }
    }
}
