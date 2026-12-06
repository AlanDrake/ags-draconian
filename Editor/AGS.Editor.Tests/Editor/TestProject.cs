using AGS.Types;
using NUnit.Framework;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Xml;

namespace AGS.Editor
{
    /// <summary>
    /// A copy of the sample project (Game.agf and the data.xml of room 1) in a folder of a test's own,
    /// loaded with ProjectFile.Load and saved once, as the editor would have it after its first save, with
    /// the static state that the editor's components fill when a game is loaded: the converters' lists and
    /// the cursors' interaction schema.
    /// The project's folder is the current directory of a load, a save and the tests of the files
    /// (Enter), as in the editor; two projects of one test take turns.
    /// </summary>
    internal sealed class TestProject
    {
        public readonly string Directory;
        public readonly Game Game;

        private TestProject(string directory, Game game)
        {
            Directory = directory;
            Game = game;
        }

        // The sample has gaps in its lists, which the load fills and reports (ObjectIDRepair)
        private class LoadHost : IProjectLoadHost
        {
            public void ShowMessage(string message, MessageBoxIconType icon)
            {
            }

            public bool Confirm(string message, MessageBoxIconType icon)
            {
                Assert.Fail("A question at the load: " + message);
                return false;
            }

            public void UserDataLoaded(XmlNode rootNode)
            {
            }

            public void GameFileLoaded(XmlNode rootNode)
            {
            }

            public bool UpgradeGame(Game game, CompileMessages errors, out bool forceSave)
            {
                forceSave = false;
                return true;
            }

            public void LoadSpriteFile(Game game, CompileMessages errors)
            {
            }

            public void GameLoaded(Game game)
            {
            }
        }

        // The save's host without sections of components; the messages go into Messages
        public class SaveHost : IProjectSaveHost
        {
            public readonly List<string> Messages = new List<string>();

            public virtual void ShowMessage(string message, MessageBoxIconType icon)
            {
                Messages.Add(message);
            }

            public virtual bool Confirm(string message, MessageBoxIconType icon)
            {
                Messages.Add(message);
                return true;
            }

            public bool BeforeSave(Game game)
            {
                return true;
            }

            public IEnumerable<ProjectFileSection> UserDataSections
            {
                get { return new ProjectFileSection[0]; }
            }

            public IEnumerable<ProjectFileSection> GameFileSections
            {
                get { return new ProjectFileSection[0]; }
            }

            public bool SpriteFileModified
            {
                get { return false; }
            }

            public void SaveSpriteFile(Game game)
            {
            }

            public bool WriteFiles(Func<bool> write)
            {
                return write();
            }

            // The room that BeforeSave writes, as the editor's for the room in its pane; none here
            public Room RoomOfBeforeSave;

            public bool SavesRoom(Room room)
            {
                return room == RoomOfBeforeSave;
            }
        }

        // The sample's room files: the data.xml of room 1 (Game.agf lists rooms 1 and 2; the repository has
        // no file of room 2, nor a room's script or images)
        private const string SampleRoomFile = @"Rooms\1\data.xml";

        // Copies the sample's room 1 into the project's folder
        public static void CopySampleRoom(string directory)
        {
            string roomFile = Path.Combine(directory, SampleRoomFile);
            System.IO.Directory.CreateDirectory(Path.GetDirectoryName(roomFile));
            File.Copy(ProjectSamples.FindFile(Path.Combine(Path.GetDirectoryName(ProjectSamples.GameFile), SampleRoomFile)), roomFile);
        }

        // Copies the sample into the folder, loads it, fills the static state and saves it once
        public static TestProject Load(string directory)
        {
            System.IO.Directory.CreateDirectory(directory);
            File.Copy(ProjectSamples.FindFile(ProjectSamples.GameFile), Path.Combine(directory, ProjectFormat.GAME_FILE_NAME));
            CopySampleRoom(directory);
            TestProject project = LoadFolder(directory);
            Assert.That(project.Save(null), Is.True, "the first save");
            return project;
        }

        // Loads the project of the folder as it is, and fills the static state; no save
        public static TestProject LoadFolder(string directory)
        {
            var game = new Game();
            bool needToSave;
            Assert.That(ProjectFile.Load(Path.Combine(directory, ProjectFormat.GAME_FILE_NAME), game, new LoadHost(), new CompileMessages(),
                out needToSave), Is.True);
            var project = new TestProject(directory, game);
            project.FillStaticState();
            return project;
        }

        // What the editor's components set when a game is loaded (AudioComponent, FontsComponent,
        // GuiComponent, RoomsComponent, ScriptsComponent, TranslationsComponent, SettingsComponent,
        // CursorsComponent); the statics hold one game's lists for the whole process
        public void FillStaticState()
        {
            AudioClipTypeConverter.SetAudioClipList(Game.RootAudioClipFolder.GetAllAudioClipsFromAllSubFolders());
            AudioClipTypeTypeConverter.SetAudioClipTypeList(Game.AudioClipTypes);
            FontFileTypeConverter.SetFontFileList(Game.FontFiles);
            FontTypeConverter.SetFontList(Game.Fonts);
            GUIIndexTypeConverter.SetGUIList(Game.GUIs);
            RoomListTypeConverter.SetRoomList(Game.Rooms);
            RoomMaskResolutionTypeConverter.SetResolutionRange(1, 4);
            ScriptListTypeConverter.SetScriptList(Game.ScriptsAndHeaders);
            TranslationListTypeConverter.SetTranslationsList(Game.Translations);
            CustomColorConverter.ColorMode = Game.Settings.ColorDepth;
            AGSColor.ColorMapper = new GameColorMapper(Game);
            EditRules.SyncCursorsWithInteractionSchema(Game.Cursors, InteractionSchema.Instance);
        }

        public void Enter()
        {
            System.IO.Directory.SetCurrentDirectory(Directory);
        }

        public bool Save(CommandStack changes)
        {
            Enter();
            List<Room> modified = Game.HeldRooms.Values.Where(r => r.Modified).ToList();
            var host = new SaveHost();
            bool saved = ProjectFile.Save(Game, host, changes);
            Assert.That(host.Messages, Is.Empty, "messages of the save");
            // The rooms the save wrote: their file holds what memory holds
            foreach (Room room in modified.Where(r => !r.Modified))
            {
                _roomsAsRead[room] = ProjectRooms.DataBytes(room);
            }
            return saved;
        }

        // What each room held in memory would have been written as right after it was read (the fix-ups of Open
        // done) or written: a room that is not modified must still be written so. Recorded when the project opens
        // a room (Room, AllObjects) and when its save writes one; a room opened past the project (a command's
        // path) has its file as the reference, which for the sample's room is in the current form
        private readonly Dictionary<Room, byte[]> _roomsAsRead = new Dictionary<Room, byte[]>();

        private void RecordNewlyHeldRooms(ICollection<Room> heldBefore)
        {
            foreach (Room room in Game.HeldRooms.Values.Where(r => !heldBefore.Contains(r)))
            {
                _roomsAsRead[room] = ProjectRooms.DataBytes(room);
            }
        }

        public bool GameFileIsCurrent()
        {
            Enter();
            return ProjectFile.GameFileIsCurrent(Game, new ProjectFileSection[0]);
        }

        public bool DialogIsCurrent(Dialog dialog)
        {
            Enter();
            return ProjectDialogs.DialogFileIsCurrent(dialog) && !dialog.Script.Modified;
        }

        // A room held in memory would be written as it would have been right after it was read or written (a
        // room that is not held has the file it had: only a held room may differ from it)
        public bool RoomIsCurrent(Room room)
        {
            Enter();
            byte[] asRead;
            if (!_roomsAsRead.TryGetValue(room, out asRead))
            {
                return ProjectRooms.DataFileIsCurrent(room);
            }
            return ProjectRooms.DataBytes(room).SequenceEqual(asRead);
        }

        public bool AllFilesCurrent()
        {
            return GameFileIsCurrent() && Game.Dialogs.All(DialogIsCurrent) && Game.HeldRooms.Values.All(RoomIsCurrent);
        }

        // The documents whose files differ from what a save would write, as ProjectDocument names them
        public List<string> ChangedDocuments()
        {
            var changed = new List<string>();
            if (!GameFileIsCurrent())
            {
                changed.Add(ProjectDocument.Game.ToString());
            }
            changed.AddRange(Game.Dialogs.Where(d => !DialogIsCurrent(d)).Select(d => ProjectDocument.Dialog(d.ID).ToString()));
            changed.AddRange(Game.HeldRooms.Values.Where(r => !RoomIsCurrent(r)).Select(r => ProjectDocument.Room(r.Number).ToString()));
            return changed;
        }

        // The documents that differ from their files although they are not called unsaved: by the stack, or
        // for a room by its Modified flag, as get_state calls them
        public List<string> UnsavedButNotSaid(CommandStack changes)
        {
            var found = new List<string>();
            if (!changes.IsUnsaved(ProjectDocument.Game) && !GameFileIsCurrent())
            {
                found.Add(ProjectDocument.Game.ToString());
            }
            foreach (Dialog dialog in Game.Dialogs)
            {
                if (!changes.IsUnsaved(ProjectDocument.Dialog(dialog.ID)) && !DialogIsCurrent(dialog))
                {
                    found.Add(ProjectDocument.Dialog(dialog.ID).ToString());
                }
            }
            foreach (Room room in Game.HeldRooms.Values)
            {
                if (!changes.IsUnsaved(ProjectDocument.Room(room.Number)) && !room.Modified && !RoomIsCurrent(room))
                {
                    found.Add(ProjectDocument.Room(room.Number).ToString());
                }
            }
            return found;
        }

        // The room of the number held in memory (ProjectRooms.Open), read from the project's folder; what it
        // would be written as is recorded when this opens it
        public Room Room(int number)
        {
            Enter();
            var heldBefore = new HashSet<Room>(Game.HeldRooms.Values);
            Room room = ProjectRooms.Open(Game, number);
            RecordNewlyHeldRooms(heldBefore);
            return room;
        }

        // The data.xml of a room of the game that the sample has no file for (room 2), made from room 1's
        // with the number changed
        public void AddRoomFromTheFirst(int number)
        {
            AddRoomFromTheFirst(Directory, number);
        }

        public static void AddRoomFromTheFirst(string directory, int number)
        {
            Room room = ReadRoom(Path.Combine(directory, SampleRoomFile));
            room.Number = number;
            string file = Path.Combine(directory, "Rooms", number.ToString(System.Globalization.CultureInfo.InvariantCulture), "data.xml");
            System.IO.Directory.CreateDirectory(Path.GetDirectoryName(file));
            ProjectRooms.WriteDataXml(file, room.ToXmlDocument().Save);
        }

        private static Room ReadRoom(string file)
        {
            var document = new XmlDocument();
            document.Load(file);
            return new Room(document.SelectSingleNode("Room"));
        }

        // Writes a room's data.xml as another program would: the file read into a room of its own, the change
        // made to it, written in the editor's format, with a time of its own so that its stamp differs from any
        // write of the test
        public void EditRoomOutside(int number, Action<Room> change, bool anotherForm = false)
        {
            string file = Path.Combine(Directory, "Rooms", number.ToString(System.Globalization.CultureInfo.InvariantCulture), "data.xml");
            Room room = ReadRoom(file);
            change(room);
            ProjectRooms.WriteDataXml(file, room.ToXmlDocument().Save);
            if (anotherForm)
            {
                // Not an older version: its upgrade at each read would grow the regions' values without end
                WriteInAnotherForm(file, olderVersion: false);
            }
            File.SetLastWriteTimeUtc(file, new DateTime(2021, 6, 7, 8, 9, 10, DateTimeKind.Utc).AddMinutes(++_outsideEdits));
        }

        // The room's file in a form that a save does not write, which the editor reads all the same: an older
        // XML version (the region ranges of before 4.0.0.34, which a read upgrades), a cursor event under a
        // name that the cursor no longer has, and an event entry without a function
        public static void WriteInAnotherForm(string file, bool olderVersion = true)
        {
            string text = File.ReadAllText(file);
            Assert.That(text, Does.Contain("<Room Version=\"" + Types.Room.LATEST_XML_VERSION + "\""));
            if (olderVersion)
            {
                text = text.Replace("<Room Version=\"" + Types.Room.LATEST_XML_VERSION + "\"", "<Room Version=\"4.0.0.27\"");
            }
            // The look cursor's event (UID Curs0002), under whatever name the cursor has now
            text = System.Text.RegularExpressions.Regex.Replace(text, "Name=\"[^\"]*\" UID=\"Curs0002\"", "Name=\"Look_old\" UID=\"Curs0002\"")
                .Replace("</Interactions>", "  <Event Index=\"9\" Name=\"Nothing\" UID=\"Curs0099\"></Event>\r\n      </Interactions>");
            File.WriteAllText(file, text);
        }

        private int _outsideEdits;

        // Every file of the project's folder by its relative path, with its bytes
        public SortedDictionary<string, byte[]> Files()
        {
            var files = new SortedDictionary<string, byte[]>(StringComparer.OrdinalIgnoreCase);
            foreach (string file in System.IO.Directory.GetFiles(Directory, "*", SearchOption.AllDirectories))
            {
                files[file.Substring(Directory.Length + 1)] = File.ReadAllBytes(file);
            }
            return files;
        }

        // The files of two projects that differ, or that only one has
        public static List<string> DifferentFiles(SortedDictionary<string, byte[]> a, SortedDictionary<string, byte[]> b)
        {
            return a.Keys.Union(b.Keys, StringComparer.OrdinalIgnoreCase)
                .Where(name => !a.ContainsKey(name) || !b.ContainsKey(name) || !a[name].SequenceEqual(b[name]))
                .OrderBy(name => name, StringComparer.OrdinalIgnoreCase)
                .ToList();
        }

        // Every object that the paths reach from the roots, with its path, the roots first; byID: the
        // path names each element by its ID where it has one, so that it stays when a script name changes
        public List<KeyValuePair<string, object>> AllObjects(bool byID = false)
        {
            // A room's path opens the room, from the project's folder
            Enter();
            var heldBefore = new HashSet<Room>(Game.HeldRooms.Values);
            var objects = new List<KeyValuePair<string, object>>();
            var pending = new Queue<string>();
            pending.Enqueue("");
            while (pending.Count > 0)
            {
                string parent = pending.Dequeue();
                foreach (EntityEntry entry in EntityPaths.Children(Game, parent, 0, int.MaxValue).Entries)
                {
                    string path = entry.Path;
                    if (byID)
                    {
                        string last = entry.ID.HasValue ? entry.ID.ToString() : path.Substring(path.LastIndexOf('/') + 1);
                        path = parent.Length == 0 ? last : parent + "/" + last;
                    }
                    if (parent == "Rooms" && !File.Exists(Path.Combine(Directory, Game.FindRoomByID(entry.ID.Value).DataFileName)))
                    {
                        continue; // the sample has no data.xml of room 2: the room cannot be opened (AddRoomFromTheFirst)
                    }
                    if (entry.TypeName != EntityPaths.COLLECTION_TYPE_NAME)
                    {
                        objects.Add(new KeyValuePair<string, object>(path, EntityPaths.Resolve(Game, path)));
                    }
                    pending.Enqueue(path);
                }
            }
            RecordNewlyHeldRooms(heldBefore);
            return objects;
        }
    }

    /// <summary>
    /// The editor's ColorMapper on a game of the test's own (the editor's reads AGSEditor.CurrentGame).
    /// </summary>
    internal sealed class GameColorMapper : IColorMapper
    {
        private readonly Game _game;

        public GameColorMapper(Game game)
        {
            _game = game;
        }

        public int MapRgbColorToAgsColorNumber(System.Drawing.Color rgbColor)
        {
            if (_game.Settings.ColorDepth == GameColorDepth.Palette)
            {
                return ColorMapper.FindNearestColorInGamePalette(rgbColor, _game.Palette);
            }
            return GameColors.ColorToAgsColorNumberDirect(rgbColor);
        }

        public System.Drawing.Color MapAgsColorNumberToRgbColor(int agsColorNumber)
        {
            if (_game.Settings.ColorDepth == GameColorDepth.Palette)
            {
                return agsColorNumber < 0 || agsColorNumber >= _game.Palette.Length ?
                    System.Drawing.Color.FromArgb(0) : _game.Palette[agsColorNumber].Color;
            }
            return ColorMapper.AgsColorNumberToColorDirect(agsColorNumber);
        }
    }
}
