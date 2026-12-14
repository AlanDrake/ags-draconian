using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Runtime.CompilerServices;
using AGS.Types;

namespace AGS.Editor
{
    /// <summary>
    /// The game's list of rooms as EntityPaths' row Rooms changes it, for ListChangeCommand (the tools create and
    /// delete, the project tree's New room and Delete): an element is the room held in memory (Room), and the list holds
    /// its listed entry (UnloadedRoom). A new room is blank, as the WinForms editor's New room makes one, and holds its
    /// images until the save; a room taken out takes its held instance, its images, its script and its listed entry
    /// with the command, gives the characters that start in it no room, and owes the removal of its files, which its put
    /// back owes back. No file changes before the save.
    /// </summary>
    public static class RoomList
    {
        public const string NEW_ROOM_SCRIPT = "// room script file";

        // The listed entry of a room that is out of the list (a new one, a deleted one), by the held room
        private static readonly ConditionalWeakTable<Room, UnloadedRoom> Listed = new ConditionalWeakTable<Room, UnloadedRoom>();

        /// <summary>
        /// The first number from 1 that no room of the game has and whose folder holds no file (NewRoomDialog's first
        /// offer).
        /// </summary>
        public static int FirstFreeNumber(Game game)
        {
            for (int number = 1; ; ++number)
            {
                if (NumberRefusal(game, number) == null)
                {
                    return number;
                }
            }
        }

        /// <summary>
        /// Why a new room cannot take the number: outside 0 to 999, a room of the game has it, or the folder Rooms/&lt;n&gt;
        /// holds files (they are not overwritten); null when it can.
        /// </summary>
        public static string NumberRefusal(Game game, int number)
        {
            if (number < UnloadedRoom.FIRST_ROOM_NUMBER || number > UnloadedRoom.HIGHEST_ROOM_NUMBER_ALLOWED)
            {
                return "A room's number is " + UnloadedRoom.FIRST_ROOM_NUMBER + " to " + UnloadedRoom.HIGHEST_ROOM_NUMBER_ALLOWED + ", not " + number + ".";
            }
            if (game.FindRoomByID(number) != null)
            {
                return "The game has a room " + number + " already.";
            }
            string folder = new UnloadedRoom(number).Directory;
            if (Directory.Exists(folder) && Directory.EnumerateFileSystemEntries(folder).Any())
            {
                return "The folder " + folder + " holds files already: move them away or give the room another number.";
            }
            return null;
        }

        /// <summary>
        /// A blank room of the number (Blank), modified, with its images held (RoomImages): a
        /// black background (an 8-bit game's of index 0 with the game's palette, else true color) and the four masks
        /// empty, of the sizes the room gives them, all marked to be written. Not in the game's list: ListChangeCommand
        /// puts it there (the row Rooms). Throws an AGSEditorException with the NumberRefusal.
        /// </summary>
        public static Room NewRoom(Game game, int number)
        {
            string refusal = NumberRefusal(game, number);
            if (refusal != null)
            {
                throw new AGSEditorException(refusal);
            }
            Room room = Blank(game, number);
            room.Modified = true;
            Listed.Add(room, new UnloadedRoom(number) { Script = room.Script });

            RoomImages images = RoomImages.Of(game, room);
            images.SetBackground(0, BlackBackground(game, room.Width, room.Height));
            foreach (RoomAreaMaskType type in RoomImages.MaskTypes)
            {
                Size size = RoomImages.MaskSize(room, type);
                images.Replace(type, new PaletteImage(size.Width, size.Height, new byte[size.Width * size.Height],
                    game.Palette.Select(entry => Color.FromArgb(255, entry.Color)).ToArray()));
            }
            return room;
        }

        /// <summary>
        /// The data of a blank room of the number, as the editors' New room makes it: the game's ID, its resolution, its
        /// default mask resolution, its color depth, one background, the right and bottom edges at the size less one,
        /// the script "// room script file" (modified). No image, not held, not listed.
        /// </summary>
        public static Room Blank(Game game, int number)
        {
            var room = new Room(number);
            Settings settings = game.Settings;
            room.GameID = settings.UniqueID;
            room.Width = settings.CustomResolution.Width;
            room.Height = settings.CustomResolution.Height;
            room.MaskResolution = settings.DefaultRoomMaskResolution;
            room.ColorDepth = (int)settings.ColorDepth * 8; // from bytes to bits per pixel
            room.BackgroundCount = 1;
            room.RightEdgeX = room.Width - 1;
            room.BottomEdgeY = room.Height - 1;
            room.Script = new Script(room.ScriptFileName, NEW_ROOM_SCRIPT, false) { Modified = true };
            return room;
        }

        // A black background as a PNG file's bytes: an 8-bit game's a palette image of index 0, else true color
        private static byte[] BlackBackground(Game game, int width, int height)
        {
            var stream = new MemoryStream();
            if (game.Settings.ColorDepth == GameColorDepth.Palette)
            {
                new PaletteImage(width, height, new byte[width * height],
                    game.Palette.Select(entry => Color.FromArgb(255, entry.Color)).ToArray()).Write(stream);
            }
            else
            {
                byte[] rgba = new byte[width * height * 4];
                for (int i = 3; i < rgba.Length; i += 4)
                {
                    rgba[i] = 255;
                }
                TrueColorPng.Write(stream, width, height, rgba);
            }
            return stream.ToArray();
        }

        // The row's Insert: the room's listed entry into its folder at the place, the room held again, its files owed
        // back, the characters it took the room from given it again where they still have none
        internal static ListPlace Insert(Game game, Room room, ListPlace place)
        {
            UnloadedRoom listed;
            if (!Listed.TryGetValue(room, out listed))
            {
                listed = new UnloadedRoom(room.Number) { Description = room.Description, Script = room.Script, DebugOnly = room.DebugOnly };
            }
            Listed.Remove(room);
            var folder = (UnloadedRoomFolder)place.Folder;
            int index = Math.Min(place.Index, folder.Items.Count);
            folder.Items.Insert(index, listed);
            game.HeldRooms[room.Number] = room;
            foreach (string file in Files(room))
            {
                ProjectFileChanges.Restore(game, file);
            }
            foreach (Character character in place.CharactersWithoutRoom.Where(c => c.StartingRoom == -1))
            {
                character.StartingRoom = room.Number;
            }
            return new ListPlace(folder, index, room.Number);
        }

        // The row's Remove: the room's listed entry out of its folder, kept with the held room, which is let go; its
        // files owed removed; the characters that start in it given no room (-1)
        internal static ListPlace Remove(Game game, Room room)
        {
            UnloadedRoom listed = game.FindRoomByID(room.Number);
            var folder = (UnloadedRoomFolder)FolderOf(game.RootRoomFolder, listed);
            int index = folder.Items.IndexOf(listed);
            List<Character> characters = game.RootCharacterFolder.AllItemsFlat.Where(c => c.StartingRoom == room.Number).ToList();
            foreach (Character character in characters)
            {
                character.StartingRoom = -1;
            }
            foreach (string file in Files(room))
            {
                ProjectFileChanges.Remove(game, file);
            }
            folder.Items.RemoveAt(index);
            game.HeldRooms.Remove(room.Number);
            Listed.Remove(room);
            Listed.Add(room, listed);
            return new ListPlace(folder, index, room.Number, null, false, 0, charactersWithoutRoom: characters);
        }

        private static UnloadedRoomFolder FolderOf(UnloadedRoomFolder folder, IRoom room)
        {
            if (folder.Items.Contains(room))
            {
                return folder;
            }
            return folder.SubFolders.Select(sub => FolderOf(sub, room)).FirstOrDefault(found => found != null);
        }

        /// <summary>
        /// The files of a room that its delete removes: data.xml, its backgrounds (those the room counts and those on
        /// disk), its four masks, its script, its user file, and a compiled room&lt;n&gt;.crm in the project's folder. A
        /// file the editor does not know stays, and so does the folder then.
        /// </summary>
        public static IReadOnlyList<string> Files(Room room)
        {
            var files = new List<string> { room.DataFileName };
            for (int i = 0; i < Room.MAX_BACKGROUNDS; ++i)
            {
                if (i < room.BackgroundCount || File.Exists(room.GetBackgroundFileName(i)))
                {
                    files.Add(room.GetBackgroundFileName(i));
                }
            }
            files.AddRange(RoomImages.MaskTypes.Select(room.GetMaskFileName));
            files.Add(room.ScriptFileName);
            files.Add(room.UserFileName);
            files.Add(room.FileName);
            return files.AsReadOnly();
        }
    }
}
