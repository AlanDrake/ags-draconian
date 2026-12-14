using AGS.Types;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Xml;

namespace AGS.Editor
{
    /// <summary>
    /// The project's rooms in memory and their files: the whole rooms held by the game (Game.HeldRooms), one
    /// instance per room number, read from the room's data.xml at its first use and fixed up as the editor's
    /// load of a room does; the model part of a room's save (the checks, the fix-ups, data.xml and its stamp);
    /// a room's file against what a save would write, and against what the editor read or wrote (another
    /// program's edit). The WinForms room pane works on the held instance with images and a palette of its own;
    /// the core holds a room's images as RoomImages, which a room's save writes. A room's paths are relative to
    /// the project's folder, the current directory.
    /// </summary>
    public static class ProjectRooms
    {
        /// <summary>
        /// The room of the number held in memory; the first time, read from its data.xml with the game's
        /// room's script and Debug only (which data.xml does not hold), upgraded to the current version and
        /// its custom properties synced with the schema, its file's stamp recorded, and held. It is not
        /// modified, whatever the fix-ups did and whatever form the file has (an older version, the name of
        /// a cursor's event since changed): a read never makes a room unsaved nor a save write it. Throws an
        /// AGSEditorException, and holds nothing, when the game has no room of the number or its data.xml is
        /// missing or cannot be read.
        /// </summary>
        public static Room Open(Game game, int number)
        {
            Room held;
            if (game.HeldRooms.TryGetValue(number, out held))
            {
                return held;
            }
            UnloadedRoom listed = game.FindRoomByID(number);
            if (listed == null)
            {
                throw new AGSEditorException("The game has no room " + number + ".");
            }

            if (!File.Exists(listed.DataFileName))
            {
                throw new AGSEditorException("Room " + number + " cannot be opened: its data file " + listed.DataFileName + " is missing.");
            }
            // Before the read: a change during it is seen by the next comparison
            FileStamp stamp = FileStamp.Read(listed.DataFileName);
            Room room;
            try
            {
                XmlNode node = FileOperations.LoadXml(listed.DataFileName)?.SelectSingleNode("Room");
                if (node == null)
                {
                    throw new AGSEditorException("Room " + number + " cannot be opened: its data file " + listed.DataFileName + " holds no room.");
                }
                room = new Room(node) { Script = listed.Script, DebugOnly = listed.DebugOnly };
            }
            catch (Exception ex) when (ex is XmlException || ex is IOException || ex is UnauthorizedAccessException ||
                ex is Types.InvalidDataException)
            {
                throw new AGSEditorException("Room " + number + " cannot be opened: its data file " + listed.DataFileName +
                    " cannot be read: " + ex.Message, ex);
            }
            room.DataFileStamp = stamp;
            // A read never makes the room unsaved: the fix-ups are made again at each read, and reach the file
            // when the room is saved for another reason (a change of a command or of the room pane)
            UpgradeRoomFeatures(room);
            SyncCustomProperties(room);
            // Its saved state, whatever form the file has
            room.DataHash = Hash(DataBytes(room));
            game.HeldRooms[number] = room;
            return room;
        }

        /// <summary>
        /// The rooms' pass of the game texts (TextProcessingHelper.ProcessAllGameText's processRooms) for a front end
        /// without the WinForms editor's: each room of the game, held in memory (Open) with its script (read when it is
        /// not: UnloadedRoom.LoadScript, a missing file an empty script), passed with
        /// TextProcessingHelper.ProcessRoom. For a processor that makes changes each room is marked modified and so is a
        /// script whose text changed, so that the next save writes them: the pass saves nothing itself. A room that was
        /// not held before is let go again after a processor that makes none. A room that cannot be read is an error, and
        /// the others are passed.
        /// </summary>
        public static void ProcessAllRoomTexts(Game game, IGameTextProcessor processor, CompileMessages errors)
        {
            foreach (UnloadedRoom listed in game.RootRoomFolder.AllItemsFlat.ToList())
            {
                bool wasHeld = game.HeldRooms.ContainsKey(listed.Number);
                Room room;
                try
                {
                    room = Open(game, listed.Number);
                }
                catch (AGSEditorException ex)
                {
                    errors.Add(new CompileError(ex.Message));
                    continue;
                }
                if (listed.Script == null)
                {
                    listed.LoadScript();
                }
                room.Script = listed.Script;

                TextProcessingHelper.ProcessRoom(game, room, processor, errors);

                if (processor.MakesChanges)
                {
                    room.Modified = true;
                }
                else if (!wasHeld)
                {
                    Drop(game, listed.Number);
                }
            }
        }

        /// <summary>
        /// Lets go of the room held in memory, if any: its next use reads its file again. What it held that
        /// was not saved is lost; the commands that changed it hold it still (CommandStack.ForgetHistory).
        /// </summary>
        public static void Drop(Game game, int number)
        {
            game.HeldRooms.Remove(number);
        }

        /// <summary>
        /// The room whose data.xml holds the object: the room itself, or the room of an object, a hotspot, a
        /// region, a walkable area or a walk-behind; null for anything else.
        /// </summary>
        public static Room RoomOf(object target)
        {
            if (target is Room)
            {
                return (Room)target;
            }
            if (target is RoomObject)
            {
                return ((RoomObject)target).Room;
            }
            if (target is RoomHotspot)
            {
                return ((RoomHotspot)target).Room;
            }
            if (target is RoomRegion)
            {
                return ((RoomRegion)target).Room;
            }
            if (target is RoomWalkableArea)
            {
                return ((RoomWalkableArea)target).Room;
            }
            if (target is RoomWalkBehind)
            {
                return ((RoomWalkBehind)target).Room;
            }
            return null;
        }

        /// <summary>
        /// The upgrade of a room of an older version, done when it is read: the value ranges of a region's
        /// light and tint, which 4.0.0.34 widened. Returns whether it changed the room.
        /// </summary>
        public static bool UpgradeRoomFeatures(Room room)
        {
#pragma warning disable 0612
            bool modified = false;
            // Add operations here as necessary

            if (room.SavedXmlVersion != null && room.SavedXmlVersion < new System.Version(Room.XML_VERSION_VALUE_RANGES))
            {
                // Region light level was 0-200 (100 = normal), tint saturation
                // and luminance were 0-100; now they all use the full 0-255 range,
                // and the light level is -255 to 255 (0 = normal).
                // NOTE: RoomObject.Transparency is converted on deserialization.
                foreach (RoomRegion r in room.Regions)
                {
                    r.LightLevel = (r.LightLevel - 100) * 255 / 100;
                    r.TintSaturation = r.TintSaturation * 255 / 100;
                    r.TintLuminance = r.TintLuminance * 255 / 100;
                }
                modified = true;
            }

            return modified;
#pragma warning restore 0612
        }

        /// <summary>
        /// Syncs the custom properties of the room and of its contents with the game's schema. Returns
        /// whether it changed one.
        /// </summary>
        public static bool SyncCustomProperties(Room room)
        {
            bool wasModified = room.Properties.SyncWithSchema();
            foreach (var h in room.Hotspots)
                wasModified |= h.Properties.SyncWithSchema();
            foreach (var o in room.Objects)
                wasModified |= o.Properties.SyncWithSchema();
            foreach (var r in room.Regions)
                wasModified |= r.Properties.SyncWithSchema();
            foreach (var wa in room.WalkableAreas)
                wasModified |= wa.Properties.SyncWithSchema();
            return wasModified;
        }

        /// <summary>
        /// The fix-ups of a room's save that raise no error: the custom properties synced with the schema, a
        /// walkable area's continuous scaling in its order, the game's ID. Returns the count of fix-ups made.
        /// </summary>
        public static int PerformPreSaveChecks(Game game, Room room)
        {
            int fixups = 0;

            if (SyncCustomProperties(room))
                fixups++;

            foreach (RoomWalkableArea area in room.WalkableAreas)
            {
                if (area.UseContinuousScaling)
                {
                    if (area.MaxScalingLevel < area.MinScalingLevel)
                    {
                        int temp = area.MaxScalingLevel;
                        area.MaxScalingLevel = area.MinScalingLevel;
                        area.MinScalingLevel = temp;
                        fixups++;
                    }
                }
            }

            if (room.GameID != game.Settings.UniqueID)
            {
                room.GameID = game.Settings.UniqueID;
                fixups++;
            }

            return fixups;
        }

        /// <summary>
        /// The check of a room's save: the script name of each hotspot and object that another item of the
        /// game or the room uses is an error. Returns whether there is none.
        /// </summary>
        public static bool CheckScriptNames(Game game, Room room, CompileMessages errors)
        {
            bool unique = true;
            foreach (RoomHotspot hotspot in room.Hotspots)
            {
                if (string.IsNullOrEmpty(hotspot.ScriptName))
                    continue;
                if (game.IsScriptNameAlreadyUsed(hotspot.ScriptName, hotspot) ||
                    room.IsScriptNameAlreadyUsed(hotspot.ScriptName, hotspot))
                {
                    errors.Add(new CompileError("Hotspot '" + hotspot.ScriptName + "' script name conflicts with other game item"));
                    unique = false;
                }
            }
            foreach (RoomObject obj in room.Objects)
            {
                if (string.IsNullOrEmpty(obj.ScriptName))
                    continue;
                if (game.IsScriptNameAlreadyUsed(obj.ScriptName, obj) ||
                    room.IsScriptNameAlreadyUsed(obj.ScriptName, obj))
                {
                    errors.Add(new CompileError("Object '" + obj.ScriptName + "' script name conflicts with other game item"));
                    unique = false;
                }
            }
            return unique;
        }

        /// <summary>
        /// The data.xml half of a room's save: the check of the script names (an error writes nothing and
        /// returns false), the fix-ups, the file, its stamp and hash (WriteData); the room is no longer
        /// modified. The room pane's save writes the images first, and asks for the file's write access.
        /// Throws what the write throws.
        /// </summary>
        public static bool SaveData(Game game, Room room, CompileMessages errors)
        {
            if (!CheckScriptNames(game, room, errors))
            {
                return false;
            }
            PerformPreSaveChecks(game, room);
            WriteData(room);
            room.Modified = false;
            return true;
        }

        /// <summary>
        /// Writes the room's data.xml as it is in memory (DataBytes), and records the file's stamp and the hash
        /// of what it holds (Room.DataFileStamp, DataHash): the room's saved state. No check, no fix-up, and the
        /// modified flag is left. Throws what the write throws.
        /// </summary>
        public static void WriteData(Room room)
        {
            byte[] bytes = DataBytes(room);
            // What XmlTextWriter(fileName, encoding) opens: FileMode.Create, FileShare.Read
            using (var file = new FileStream(room.DataFileName, FileMode.Create, FileAccess.Write, FileShare.Read))
            {
                file.Write(bytes, 0, bytes.Length);
            }
            room.DataFileStamp = FileStamp.Read(room.DataFileName);
            room.DataHash = Hash(bytes);
        }

        /// <summary>
        /// Writes each held room that is modified, but the rooms that the host writes in its BeforeSave (the room
        /// of its pane, with its images): the room's folder made when it is missing, its images that commands
        /// changed (RoomImages.ChangedFiles; each one's mark cleared once it is written), its script when it is
        /// modified (a new room's: a front end writes the scripts of its panes before), then its data.xml. A
        /// read-only file, a refused name or a failed write is reported and the room stays modified, with the
        /// marks of the images not written. Returns false when a room was not written.
        /// </summary>
        public static bool SaveModifiedRooms(Game game, IProjectSaveHost host)
        {
            bool saved = true;
            foreach (Room room in game.HeldRooms.Values.Where(r => r.Modified && !host.SavesRoom(r)).OrderBy(r => r.Number).ToList())
            {
                RoomImages images = RoomImages.IfMade(room);
                var files = new List<string>();
                if (images != null)
                {
                    files.AddRange(images.ChangedFiles);
                }
                files.Add(room.DataFileName);
                bool script = room.Script != null && room.Script.Modified;
                if (script)
                {
                    files.Add(room.Script.FileName);
                }
                if (!FileOperations.CanWriteFiles(files, host))
                {
                    saved = false;
                    continue;
                }
                var errors = new CompileMessages();
                try
                {
                    // A refused name writes nothing (SaveData checks the names again)
                    if (CheckScriptNames(game, room, errors))
                    {
                        Directory.CreateDirectory(room.Directory);
                        if (images != null)
                        {
                            images.WriteChanged();
                        }
                        if (script)
                        {
                            room.Script.SaveToDisk();
                        }
                        ProjectRooms.SaveData(game, room, errors);
                    }
                }
                catch (Exception ex) when (ex is IOException || ex is UnauthorizedAccessException)
                {
                    errors.Add(new CompileError(ex.Message, ex));
                }
                if (errors.HasErrors)
                {
                    host.ShowMessage("Room " + room.Number + " was not saved to " + (files.Count > 1 ? room.Directory : room.DataFileName) + ": " +
                        string.Join(" ", errors.Select(e => e.Message)), MessageBoxIconType.Warning);
                    saved = false;
                }
            }
            return saved;
        }

        /// <summary>
        /// Tells whether the room's data.xml exists and holds exactly the bytes that SaveData would write
        /// without its fix-ups. Writes nothing; reads the file (an exception when it cannot be read).
        /// </summary>
        public static bool DataFileIsCurrent(Room room)
        {
            if (!File.Exists(room.DataFileName))
            {
                return false;
            }
            return File.ReadAllBytes(room.DataFileName).SequenceEqual(DataBytes(room));
        }

        /// <summary>
        /// The bytes of the room's data.xml as SaveData would write them, without its fix-ups.
        /// </summary>
        public static byte[] DataBytes(Room room)
        {
            var stream = new MemoryStream();
            WriteXml(stream, room.ToXmlDocument().Save);
            return stream.ToArray();
        }

        /// <summary>
        /// Drops each held room that is not modified and whose data.xml changed since it was read or written
        /// (it is read again at its next use), and cuts the history of the commands when one names it
        /// (CommandStack.ForgetHistory; historyCut). A file put back, that holds what the room would write, has
        /// not changed (FileChanged). A modified room whose file changed is a conflict (Conflicts) and is left
        /// as it is. Returns the numbers of the rooms dropped; the editor reads again the room of its pane.
        /// </summary>
        public static IReadOnlyList<int> RefreshFromDisk(Game game, CommandStack changes, out bool historyCut)
        {
            historyCut = false;
            var dropped = new List<int>();
            foreach (Room room in game.HeldRooms.Values.Where(r => !r.Modified && FileChanged(r)).OrderBy(r => r.Number).ToList())
            {
                Drop(game, room.Number);
                historyCut |= changes.ForgetHistory(ProjectDocument.Room(room.Number));
                dropped.Add(room.Number);
            }
            return dropped.AsReadOnly();
        }

        /// <summary>
        /// After a command ran, was undone or redone (a command marks its room modified at Do and at Undo): each
        /// held room that is modified, that the stack does not call unsaved and that is back at its saved state
        /// (it would be written as right after its data.xml was last read or written: Room.DataHash, whatever
        /// form the file has) is not modified any more, but a room that keepModified keeps (the room pane's,
        /// whose own changes are not commands: the flag is all that tells them). Reads no file. Returns the
        /// numbers of the rooms no longer modified. Their images' marks are cleared with the flag (RoomImages).
        /// </summary>
        public static IReadOnlyList<int> ClearModifiedWhereCurrent(Game game, CommandStack changes, Func<Room, bool> keepModified)
        {
            var cleared = new List<int>();
            foreach (Room room in game.HeldRooms.Values.Where(r => r.Modified).OrderBy(r => r.Number).ToList())
            {
                if (keepModified(room) || changes.IsUnsaved(ProjectDocument.Room(room.Number)))
                {
                    continue;
                }
                if (room.DataHash != null && Hash(DataBytes(room)).SequenceEqual(room.DataHash))
                {
                    room.Modified = false;
                    // Every change of an image is a command: the images are at their saved state too
                    RoomImages images = RoomImages.IfMade(room);
                    if (images != null)
                    {
                        images.ClearMarks();
                    }
                    cleared.Add(room.Number);
                }
            }
            return cleared.AsReadOnly();
        }

        /// <summary>
        /// The data.xml of each held room that is modified and whose file changed since it was read or
        /// written: a save would write over the other program's edit. A file that holds what the room would
        /// write is no conflict (FileChanged).
        /// </summary>
        public static IReadOnlyList<string> Conflicts(Game game)
        {
            return game.HeldRooms.Values.Where(r => r.Modified && FileChanged(r)).OrderBy(r => r.Number)
                .Select(r => r.DataFileName).ToList().AsReadOnly();
        }

        /// <summary>
        /// What a save would write of the held rooms, as a short reason, or null: a room that is modified.
        /// </summary>
        public static string FindUnsavedChange(Game game)
        {
            Room modified = game.HeldRooms.Values.Where(r => r.Modified).OrderBy(r => r.Number).FirstOrDefault();
            return modified != null ? "Room " + modified.Number + " is modified." : null;
        }

        // The room's file is not the one it read or wrote, and does not hold what the room would write now; a file
        // that holds it (put back, or written with what memory holds) has its stamp recorded again, and is the
        // room's saved state (FileStamp.ChangedSince)
        private static bool FileChanged(Room room)
        {
            byte[] wouldWrite = null;
            return FileStamp.ChangedSince(room.DataFileStamp, room.DataFileName,
                () => File.ReadAllBytes(room.DataFileName).SequenceEqual(wouldWrite = DataBytes(room)),
                stamp =>
                {
                    room.DataFileStamp = stamp;
                    room.DataHash = Hash(wouldWrite);
                });
        }

        // The hash of a room's data.xml as DataBytes gives it (Room.DataHash)
        private static byte[] Hash(byte[] bytes)
        {
            using (var sha = System.Security.Cryptography.SHA256.Create())
            {
                return sha.ComputeHash(bytes);
            }
        }

        /// <summary>
        /// Writes a room's data.xml, creating or replacing the file: save writes the document into the
        /// writer (Room.ToXmlDocument().Save, or the Save of a document read and changed), which makes it
        /// UTF-8 without a byte order mark and indented, as every editor of this format wrote it (C5).
        /// </summary>
        public static void WriteDataXml(string fileName, Action<XmlWriter> save)
        {
            // What XmlTextWriter(fileName, encoding) opens: FileMode.Create, FileShare.Read
            WriteXml(new FileStream(fileName, FileMode.Create, FileAccess.Write, FileShare.Read), save);
        }

        // Writes the document into the stream and closes it
        private static void WriteXml(Stream stream, Action<XmlWriter> save)
        {
            using (var writer = new XmlTextWriter(stream, Types.Utilities.UTF8))
            {
                writer.Formatting = Formatting.Indented;
                save(writer);
            }
        }
    }
}
