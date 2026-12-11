using AGS.Types;
using NUnit.Framework;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// The paths of the game's objects (EntityPaths) on the sample project: the roots, the elements of
    /// each collection by script name and by ID, the nested collections, the message of a path that
    /// names nothing, a list cut by offset and limit, and the documents that a change of an object names.
    /// A room's path opens the room from its data.xml (ProjectRooms.Open): the current directory is a
    /// folder of the test's own with the sample's room 1 and a room 2 made from it.
    /// </summary>
    [TestFixture]
    public class EntityPathsTests
    {
        private Game _game;
        private string _oldDirectory;
        private string _testDir;

        [SetUp]
        public void SetUp()
        {
            _game = ProjectSamples.LoadGame();
            _oldDirectory = Directory.GetCurrentDirectory();
            _testDir = Path.Combine(Path.GetTempPath(), "ags-paths-test-" + Path.GetRandomFileName());
            TestProject.CopySampleRoom(_testDir);
            TestProject.AddRoomFromTheFirst(_testDir, 2);
            Directory.SetCurrentDirectory(_testDir);
        }

        [TearDown]
        public void TearDown()
        {
            Directory.SetCurrentDirectory(_oldDirectory);
            Directory.Delete(_testDir, true);
            ProjectSamples.ResetSharedState();
        }

        private static readonly string[] Roots = { "Settings", "DefaultSetup", "LipSync", "Characters", "InventoryItems", "GUIs",
            "Views", "Dialogs", "Cursors", "Fonts", "AudioClips", "AudioClipTypes", "Sprites", "Palette", "TextParser", "GlobalVariables",
            "PropertySchema", "Translations", "Rooms", "Scripts", "ScriptModules", "Folders" };

        private static string Message(TestDelegate code)
        {
            return Assert.Throws<AGSEditorException>(code).Message;
        }

        [Test]
        public void TheEmptyPathListsTheRoots()
        {
            EntityChildren roots = EntityPaths.Children(_game, "", 0, 100);

            Assert.That(roots.Entries.Select(e => e.Path), Is.EqualTo(Roots));
            Assert.That(roots.Total, Is.EqualTo(Roots.Length));
            Assert.That(roots.Cut, Is.False);
            Assert.That(roots.Entries[0].TypeName, Is.EqualTo("Settings"), "a singleton is its object's type");
            Assert.That(roots.Entries[3].TypeName, Is.EqualTo(EntityPaths.COLLECTION_TYPE_NAME));
            Assert.That(roots.Entries.All(e => e.ID == null), Is.True);
        }

        // Folders/<list> is a list's root folder, a folder below it is named by the names of the folders down to it (as
        // list gives an element's folder); a folder's children are its subfolders; a folder is held whatever its name
        [Test]
        public void TheFoldersHavePaths()
        {
            Assert.That(EntityPaths.Children(_game, "Folders", 0, 100).Entries.Select(e => e.Path), Is.EqualTo(new[]
            {
                "Folders/Characters", "Folders/InventoryItems", "Folders/GUIs", "Folders/Views", "Folders/Dialogs", "Folders/AudioClips",
                "Folders/Rooms", "Folders/ScriptModules",
            }));
            Assert.That(EntityPaths.Resolve(_game, "Folders/AudioClips"), Is.SameAs(_game.RootAudioClipFolder));
            AudioClipFolder free = _game.RootAudioClipFolder.SubFolders[0];
            Assert.That(EntityPaths.Resolve(_game, "Folders/AudioClips/SoundsTypeFree"), Is.SameAs(free));
            EntityEntry[] below = EntityPaths.Children(_game, "Folders/AudioClips", 0, 100).Entries.ToArray();
            Assert.That(below.Select(e => e.Path).First(), Is.EqualTo("Folders/AudioClips/SoundsTypeFree"));
            Assert.That(below.Select(e => e.TypeName).Distinct(), Is.EqualTo(new[] { "AudioClipFolder" }));
            Assert.That(below[0].Folder, Is.EqualTo(""));
            Assert.That(EntityPaths.PathOf(_game, free), Is.EqualTo("Folders/AudioClips/SoundsTypeFree"));
            Assert.That(EntityPaths.PathOf(_game, _game.RootScriptFolder), Is.EqualTo("Folders/ScriptModules"));

            free.Name = "Renamed";
            Assert.That(EntityPaths.Holds(_game, "Folders/AudioClips/SoundsTypeFree", free), Is.True, "held whatever its name");
            Assert.That(EntityPaths.Holds(_game, "Folders/Characters", free), Is.False, "another list's");

            // A second folder of a name: the first is meant, and the second has no path
            AudioClipFolder twin = _game.RootAudioClipFolder.CreateChildFolder("Renamed");
            _game.RootAudioClipFolder.SubFolders.Add(twin);
            Assert.That(EntityPaths.Resolve(_game, "Folders/AudioClips/Renamed"), Is.SameAs(free));
            Assert.That(EntityPaths.PathOf(_game, twin), Is.Null);

            Assert.That(Message(() => EntityPaths.Resolve(_game, "Folders")), Does.Contain("is a list"));
            Assert.That(Message(() => EntityPaths.Resolve(_game, "Folders/Sprites")), Does.Contain("Characters, InventoryItems"));
            Assert.That(Message(() => EntityPaths.Resolve(_game, "Folders/ScriptModules/nothing")), Does.Contain("Folders/ScriptModules has no nothing"));
        }

        // A folder's properties through describe and set: the name (not the root's), an audio folder's defaults, a room
        // folder's Debug only
        [Test]
        public void AFoldersPropertiesAreSet()
        {
            Assert.That(PropertyAccess.Describe(_game.RootCharacterFolder).Single(p => p.Name == "Name").Refusal, Does.Contain("root folder"));
            Assert.That(PropertyAccess.Describe(_game.RootAudioClipFolder).Where(p => p.Settable).Select(p => p.Name), Is.EquivalentTo(new[]
            {
                "DefaultVolume", "DefaultPriority", "DefaultRepeat", "DefaultBundlingType", "DefaultType",
            }));
            Assert.That(PropertyAccess.Describe(_game.RootRoomFolder).Where(p => p.Settable).Select(p => p.Name), Is.EquivalentTo(new[] { "DebugOnly" }));
            var stack = new CommandStack();
            Assert.That(Message(() => SetPropertiesCommand.Create(_game, "Folders/AudioClips/SoundsTypeFree", new[]
                { new KeyValuePair<string, object>("Name", "a/b") })), Does.Contain("/"));
            stack.Execute(SetPropertiesCommand.Create(_game, "Folders/AudioClips/SoundsTypeFree", new[]
                { new KeyValuePair<string, object>("Name", "Free"), new KeyValuePair<string, object>("DefaultVolume", 50) }));
            Assert.That(_game.RootAudioClipFolder.SubFolders[0].Name, Is.EqualTo("Free"));
            Assert.That(stack.UnsavedDocuments, Is.EqualTo(new[] { ProjectDocument.Game }));
            stack.Undo();
            Assert.That(_game.RootAudioClipFolder.SubFolders[0].Name, Is.EqualTo("SoundsTypeFree"));
        }

        [Test]
        public void TheSingletonsAreTheGamesObjects()
        {
            Assert.That(EntityPaths.Resolve(_game, "Settings"), Is.SameAs(_game.Settings));
            Assert.That(EntityPaths.Resolve(_game, "DefaultSetup"), Is.SameAs(_game.DefaultSetup));
            Assert.That(EntityPaths.Resolve(_game, "LipSync"), Is.SameAs(_game.LipSync));
            Assert.That(EntityPaths.Resolve(_game, "/Settings/"), Is.SameAs(_game.Settings), "slashes around the path");
            Assert.That(EntityPaths.Children(_game, "Settings", 0, 10).Entries, Is.Empty);
        }

        [Test]
        public void AnElementIsFoundByScriptNameAndByID()
        {
            Character one = _game.Characters.Single(c => c.ScriptName == "cOne");
            Assert.That(EntityPaths.Resolve(_game, "Characters/cOne"), Is.SameAs(one));
            Assert.That(EntityPaths.Resolve(_game, "Characters/" + one.ID), Is.SameAs(one));
            Assert.That(EntityPaths.Resolve(_game, "Dialogs/dDialog1"), Is.SameAs(_game.Dialogs[0]));
            Assert.That(EntityPaths.Resolve(_game, "Dialogs/1"), Is.SameAs(_game.Dialogs[1]));
            Assert.That(EntityPaths.Resolve(_game, "Views/VIEW1"), Is.SameAs(_game.FindViewByID(1)));
            Assert.That(EntityPaths.Resolve(_game, "Cursors/2"), Is.SameAs(_game.Cursors[2]));
            Assert.That(EntityPaths.Resolve(_game, "Fonts/1"), Is.SameAs(_game.Fonts[1]));
            Assert.That(EntityPaths.Resolve(_game, "AudioClipTypes/2"), Is.SameAs(_game.AudioClipTypes.Single(t => t.TypeID == 2)));
            Assert.That(EntityPaths.Resolve(_game, "Sprites/SPR_CIRCLE"), Is.SameAs(
                _game.RootSpriteFolder.GetAllSpritesFromAllSubFolders().Single(s => s.ScriptName == "SPR_CIRCLE")));
            Assert.That(EntityPaths.Resolve(_game, "Sprites/3"), Is.SameAs(
                _game.RootSpriteFolder.GetAllSpritesFromAllSubFolders().Single(s => s.Number == 3)));
            Assert.That(EntityPaths.Resolve(_game, "Palette/17"), Is.SameAs(_game.Palette[17]));
            Assert.That(EntityPaths.Resolve(_game, "TextParser/2"), Is.SameAs(_game.TextParser.Words[2]));
            Assert.That(EntityPaths.Resolve(_game, "Rooms/2"), Is.SameAs(ProjectRooms.Open(_game, 2)));
        }

        // A room's path is the whole room, held in memory (ProjectRooms.Open); its lists are its objects,
        // hotspots, regions, walkable areas and walk-behinds, each element by its script name or its ID
        [Test]
        public void ARoomAndItsContentsAreFoundByScriptNameAndByID()
        {
            object room = EntityPaths.Resolve(_game, "Rooms/1");
            Assert.That(room, Is.InstanceOf<Room>());
            Assert.That(room, Is.SameAs(_game.HeldRooms[1]));
            Room held = (Room)room;

            Assert.That(EntityPaths.Resolve(_game, "Rooms/1/Objects/oDoor"), Is.SameAs(held.Objects.Single(o => o.ScriptName == "oDoor")));
            Assert.That(EntityPaths.Resolve(_game, "Rooms/1/Objects/1"), Is.SameAs(held.Objects[1]));
            Assert.That(EntityPaths.Resolve(_game, "Rooms/1/Hotspots/hWindow"), Is.SameAs(held.Hotspots.Single(h => h.ScriptName == "hWindow")));
            Assert.That(EntityPaths.Resolve(_game, "Rooms/1/Hotspots/0"), Is.SameAs(held.Hotspots[0]));
            Assert.That(EntityPaths.Resolve(_game, "Rooms/1/Regions/1"), Is.SameAs(held.Regions[1]));
            Assert.That(EntityPaths.Resolve(_game, "Rooms/1/WalkableAreas/waFloor"), Is.SameAs(held.WalkableAreas[1]));
            Assert.That(EntityPaths.Resolve(_game, "Rooms/1/WalkableAreas/1"), Is.SameAs(held.WalkableAreas[1]));
            Assert.That(EntityPaths.Resolve(_game, "Rooms/1/WalkBehinds/2"), Is.SameAs(held.WalkBehinds[2]));
            Assert.That(EntityPaths.Children(_game, "Rooms/1", 0, 10).Entries.Select(e => e.Path), Is.EqualTo(new[]
            {
                "Rooms/1/Objects", "Rooms/1/Hotspots", "Rooms/1/Regions", "Rooms/1/WalkableAreas", "Rooms/1/WalkBehinds", "Rooms/1/Properties"
            }));
            EntityEntry[] objects = EntityPaths.Children(_game, "Rooms/1/Objects", 0, 10).Entries.ToArray();
            Assert.That(objects.Take(2).Select(e => e.Path), Is.EqualTo(new[] { "Rooms/1/Objects/oDoor", "Rooms/1/Objects/oKey" }));
            Assert.That(objects[0].TypeName, Is.EqualTo("RoomObject"));
            Assert.That(EntityPaths.Children(_game, "Rooms/1/Hotspots", 0, 100).Total, Is.EqualTo(Room.MAX_HOTSPOTS));
        }

        // list Rooms gives the game's list of rooms and reads no file; a room's own path opens it
        [Test]
        public void TheListOfRoomsOpensNoRoom()
        {
            EntityEntry[] rooms = EntityPaths.Children(_game, "Rooms", 0, 10).Entries.ToArray();

            Assert.That(rooms.Select(e => e.TypeName), Is.All.EqualTo("Room"), "the type its path resolves to");
            Assert.That(_game.HeldRooms, Is.Empty);
            EntityPaths.Children(_game, "Rooms/2", 0, 10);
            Assert.That(_game.HeldRooms.Keys, Is.EqualTo(new[] { 2 }));
        }

        [Test]
        public void ARoomWithoutItsFileNamesTheFile()
        {
            File.Delete(Path.Combine(_testDir, "Rooms", "2", "data.xml"));

            Assert.That(Message(() => EntityPaths.Resolve(_game, "Rooms/2/Objects/0")), Does.Contain(_game.FindRoomByID(2).DataFileName));
            Assert.That(EntityPaths.Children(_game, "Rooms", 0, 10).Total, Is.EqualTo(2), "listed all the same");
        }

        // The names that scripts use: a view's name in upper case, a font's, a cursor's and an audio type's
        // script ID; exactly, and the canonical path stays the script name or the ID
        [Test]
        public void AnElementIsFoundByTheNameItsScriptsUse()
        {
            View view = _game.FindViewByID(1);
            view.ScriptName = "vKeithWalk";
            Font font = _game.Fonts[1];
            MouseCursor walk = _game.Cursors[0];
            AudioClipType type = _game.AudioClipTypes.Single(t => t.TypeID == 2);

            Assert.That(EntityPaths.Resolve(_game, "Views/VKEITHWALK"), Is.SameAs(view));
            Assert.That(EntityPaths.Resolve(_game, "Views/vKeithWalk"), Is.SameAs(view));
            Assert.That(EntityPaths.Resolve(_game, "Fonts/" + font.ScriptID), Is.SameAs(font));
            Assert.That(EntityPaths.Resolve(_game, "Cursors/eModeWalkto"), Is.SameAs(walk));
            Assert.That(EntityPaths.Resolve(_game, "AudioClipTypes/" + type.ScriptID), Is.SameAs(type));
            Assert.Throws<AGSEditorException>(() => EntityPaths.Resolve(_game, "Views/vkeithwalk"), "exactly");
            Assert.Throws<AGSEditorException>(() => EntityPaths.Resolve(_game, "Cursors/emodewalkto"), "exactly");
            Assert.That(EntityPaths.Children(_game, "Cursors", 0, 1).Entries[0].Path, Is.EqualTo("Cursors/0"), "the canonical path stays");
            Assert.That(EntityPaths.Children(_game, "Views", 0, 1).Entries[0].Path, Is.EqualTo("Views/vKeithWalk"));
        }

        // A name that two elements use resolves as before: here not at all
        [Test]
        public void AScriptNameThatTwoElementsUseIsNotTaken()
        {
            _game.Fonts[0].Name = "Same";
            _game.Fonts[1].Name = "Same";
            Assert.That(_game.Fonts[0].ScriptID, Is.EqualTo(_game.Fonts[1].ScriptID));

            Assert.Throws<AGSEditorException>(() => EntityPaths.Resolve(_game, "Fonts/" + _game.Fonts[1].ScriptID));
        }

        // A script is named by its file name, which compares without case as file names do on Windows
        [Test]
        public void AScriptIsFoundByItsFileName()
        {
            Script global = _game.RootScriptFolder.AllScriptsFlat.Single(s => s.FileName == Script.GLOBAL_SCRIPT_FILE_NAME);

            Assert.That(EntityPaths.Resolve(_game, "Scripts/" + Script.GLOBAL_SCRIPT_FILE_NAME), Is.SameAs(global));
            Assert.That(EntityPaths.Resolve(_game, "Scripts/" + Script.GLOBAL_SCRIPT_FILE_NAME.ToUpperInvariant()), Is.SameAs(global));
        }

        // Every element that a list gives is found again by its path, which is the canonical one: the
        // script name where the type has one and the element has it set, else the ID
        [Test]
        public void EveryListedElementIsFoundByItsCanonicalPath()
        {
            int elements = 0;
            var pending = new Queue<string>(Roots);
            while (pending.Count > 0)
            {
                string path = pending.Dequeue();
                foreach (EntityEntry entry in EntityPaths.Children(_game, path, 0, int.MaxValue).Entries)
                {
                    Assert.That(entry.Path, Does.StartWith(path + "/"));
                    if (entry.TypeName != EntityPaths.COLLECTION_TYPE_NAME)
                    {
                        object element = EntityPaths.Resolve(_game, entry.Path);
                        Assert.That(element.GetType().Name, Is.EqualTo(entry.TypeName), entry.Path);
                        Assert.That(EntityPaths.Holds(_game, entry.Path, element), Is.True, entry.Path);
                        Assert.That(EntityPaths.Holds(_game, entry.Path, new object()), Is.False, entry.Path);
                        if (entry.ID != null && !entry.Path.EndsWith("/" + entry.ID))
                        {
                            string byID = entry.Path.Substring(0, entry.Path.LastIndexOf('/') + 1) + entry.ID;
                            Assert.That(EntityPaths.Resolve(_game, byID), Is.SameAs(element), byID);
                        }
                        elements++;
                    }
                    pending.Enqueue(entry.Path);
                }
            }
            Assert.That(elements, Is.GreaterThan(256 + 3 + 3 + 2), "the palette and the sample's entities");
        }

        // The game holds an object while it is an element of the lists its path went through, by reference: a
        // rename leaves the path's names behind and the object is held; an element taken out of its list is not,
        // nor what was below it; a room that is not in memory is not read for the question
        [Test]
        public void TheGameHoldsAnObjectUntilItLeavesItsList()
        {
            Character character = _game.Characters.Single(c => c.ScriptName == "cOne");
            object properties = EntityPaths.Resolve(_game, "Characters/cOne/Properties");
            GUI gui = _game.GUIs.First(g => g.Controls.Count > 0);
            GUIControl control = gui.Controls[0];
            string controlPath = "GUIs/" + gui.ScriptName + "/Controls/" + control.ScriptName;
            Assert.That(EntityPaths.Resolve(_game, controlPath), Is.SameAs(control));
            View view = _game.ViewFlatList.First(v => v.Loops.Count > 0 && v.Loops[0].Frames.Count > 0);
            ViewFrame frame = view.Loops[0].Frames[0];
            string framePath = "Views/" + view.ID + "/Loops/0/Frames/0";
            var door = (RoomObject)EntityPaths.Resolve(_game, "Rooms/1/Objects/oDoor");
            object doorProperties = EntityPaths.Resolve(_game, "Rooms/1/Objects/oDoor/Properties");
            Room room = _game.HeldRooms[1];

            character.ScriptName = "cRenamed";
            control.ScriptName = control.ScriptName + "Renamed";
            door.ScriptName = "oGate";

            Assert.That(EntityPaths.Holds(_game, "Characters/cOne", character), Is.True);
            Assert.That(EntityPaths.Holds(_game, "Characters/cOne/Properties", properties), Is.True);
            Assert.That(EntityPaths.Holds(_game, "Characters/cOne", properties), Is.False, "not an element of the list");
            Assert.That(EntityPaths.Holds(_game, controlPath, control), Is.True);
            Assert.That(EntityPaths.Holds(_game, framePath, frame), Is.True);
            Assert.That(EntityPaths.Holds(_game, "Rooms/1", room), Is.True);
            Assert.That(EntityPaths.Holds(_game, "Rooms/1/Objects/oDoor", door), Is.True);
            Assert.That(EntityPaths.Holds(_game, "Rooms/1/Objects/oDoor/Properties", doorProperties), Is.True);
            Assert.That(EntityPaths.Holds(_game, "Rooms/2/Objects/oDoor", door), Is.True, "found in the lists, whatever the names");
            Assert.That(_game.HeldRooms.Keys, Is.EqualTo(new[] { 1 }), "room 2 was not read");

            _game.Characters.Remove(character);
            gui.Controls.Remove(control);
            view.Loops[0].Frames.Remove(frame);
            room.Objects.Remove(door);

            Assert.That(EntityPaths.Holds(_game, "Characters/cOne", character), Is.False);
            Assert.That(EntityPaths.Holds(_game, "Characters/cOne/Properties", properties), Is.False);
            Assert.That(EntityPaths.Holds(_game, controlPath, control), Is.False);
            Assert.That(EntityPaths.Holds(_game, framePath, frame), Is.False);
            Assert.That(EntityPaths.Holds(_game, "Rooms/1/Objects/oDoor", door), Is.False);
            Assert.That(EntityPaths.Holds(_game, "Rooms/1/Objects/oDoor/Properties", doorProperties), Is.False);
            Assert.That(EntityPaths.Holds(_game, "Rooms/1", room), Is.True);

            _game.HeldRooms.Remove(1);
            Assert.That(EntityPaths.Holds(_game, "Rooms/1", room), Is.False, "a room dropped from memory");
            Assert.That(_game.HeldRooms, Is.Empty);
        }

        // Each object that a path reaches has that path, the canonical one, and the path leads back to it
        [Test]
        public void EveryObjectHasItsCanonicalPath()
        {
            TestProject project = TestProject.Load(Path.Combine(_testDir, "Project"));
            List<KeyValuePair<string, object>> objects = project.AllObjects();

            foreach (KeyValuePair<string, object> pair in objects)
            {
                string path = EntityPaths.PathOf(project.Game, pair.Value);
                Assert.That(path, Is.EqualTo(pair.Key));
                Assert.That(EntityPaths.Resolve(project.Game, path), Is.SameAs(pair.Value), path);
            }
            Assert.That(objects.Select(o => o.Value).OfType<CustomProperties>().Count(), Is.GreaterThan(3), "custom properties");
            Assert.That(objects.Count(o => o.Key.StartsWith("Rooms/1/")), Is.GreaterThan(3), "a room's contents");
        }

        [Test]
        public void AnObjectOutsideTheGameHasNoPath()
        {
            Character character = _game.Characters.Single(c => c.ScriptName == "cOne");
            object properties = EntityPaths.Resolve(_game, "Characters/cOne/Properties");
            _game.Characters.Remove(character);

            Assert.That(EntityPaths.PathOf(_game, character), Is.Null);
            Assert.That(EntityPaths.PathOf(_game, properties), Is.Null);
            Assert.That(EntityPaths.PathOf(_game, new Character()), Is.Null);
            Assert.That(EntityPaths.PathOf(_game, new object()), Is.Null);
            Assert.That(EntityPaths.PathOf(_game, null), Is.Null);
        }

        // A room's contents are looked for in the rooms held in memory: one dropped from it is not read again
        [Test]
        public void TheContentsOfARoomThatIsNotHeldHaveNoPath()
        {
            var door = (RoomObject)EntityPaths.Resolve(_game, "Rooms/1/Objects/oDoor");
            Room room = _game.HeldRooms[1];
            Assert.That(EntityPaths.PathOf(_game, door), Is.EqualTo("Rooms/1/Objects/oDoor"));
            Assert.That(EntityPaths.PathOf(_game, room), Is.EqualTo("Rooms/1"));

            _game.HeldRooms.Remove(1);

            Assert.That(EntityPaths.PathOf(_game, door), Is.Null);
            Assert.That(EntityPaths.PathOf(_game, room), Is.Null);
            Assert.That(EntityPaths.PathOf(_game, _game.Rooms[0]), Is.Null, "the game's list holds no room's object");
            Assert.That(_game.HeldRooms, Is.Empty, "no room was read");
        }

        private static void RemoveSprite(ISpriteFolder folder, Sprite sprite)
        {
            folder.Sprites.Remove(sprite);
            foreach (ISpriteFolder subFolder in folder.SubFolders)
            {
                RemoveSprite(subFolder, sprite);
            }
        }

        // Elements with IDs come in ID order, whatever their folders: here the lowest sprite moved into a
        // folder of its own, after the other folders
        [Test]
        public void TheElementsOfAListComeInIDOrderAcrossFolders()
        {
            SpriteFolder root = _game.RootSpriteFolder;
            Sprite lowest = root.GetAllSpritesFromAllSubFolders().OrderBy(s => s.Number).First();
            RemoveSprite(root, lowest);
            var folder = new SpriteFolder("Moved");
            folder.Sprites.Add(lowest);
            root.SubFolders.Add(folder);

            foreach (string path in Roots)
            {
                int?[] ids = EntityPaths.Children(_game, path, 0, int.MaxValue).Entries.Select(e => e.ID).ToArray();
                if (ids.Length == 0 || ids.Any(id => id == null))
                {
                    continue;
                }
                Assert.That(ids, Is.Ordered, path);
            }
            Assert.That(EntityPaths.Children(_game, "Sprites", 0, 1).Entries[0].ID, Is.EqualTo(lowest.Number));
        }

        [Test]
        public void TheCanonicalPathIsTheScriptNameElseTheID()
        {
            EntityEntry[] characters = EntityPaths.Children(_game, "Characters", 0, 10).Entries.ToArray();
            Assert.That(characters.Select(e => e.Path), Is.EqualTo(new[] { "Characters/cZero", "Characters/cOne", "Characters/cInteractive" }));
            Assert.That(characters.Select(e => e.ID), Is.EqualTo(new int?[] { 0, 1, 7 }));
            Assert.That(characters.Select(e => e.Name), Is.EqualTo(new[] { "cZero", "cOne", "cInteractive" }));
            Assert.That(characters[0].TypeName, Is.EqualTo("Character"));

            EntityEntry[] cursors = EntityPaths.Children(_game, "Cursors", 0, 10).Entries.ToArray();
            Assert.That(cursors.Select(e => e.Path), Is.EqualTo(new[] { "Cursors/0", "Cursors/1", "Cursors/2" }));
            Assert.That(cursors[0].Name, Is.EqualTo("Walk to"));

            EntityEntry[] sprites = EntityPaths.Children(_game, "Sprites", 0, 10).Entries.ToArray();
            Assert.That(sprites.Select(e => e.Path), Does.Contain("Sprites/SPR_CIRCLE").And.Contain("Sprites/2"), "a sprite without a name");

            EntityEntry[] rooms = EntityPaths.Children(_game, "Rooms", 0, 10).Entries.ToArray();
            Assert.That(rooms.Select(e => e.Path), Is.EqualTo(new[] { "Rooms/1", "Rooms/2" }));
            Assert.That(rooms.Select(e => e.Name), Is.EqualTo(new[] { "run test stage 1", "run test stage 2" }), "a room's description");
        }

        private string FolderOf(string listPath, string elementPath)
        {
            return EntityPaths.Children(_game, listPath, 0, int.MaxValue).Entries.Single(e => e.Path == elementPath).Folder;
        }

        // An element's folder: the names of its folders from the root down, without the root's own name;
        // empty in the root. The sample has its sprites and audio clips in folders, and scripts in folders
        // and in the root; the other places are made here
        [Test]
        public void AnElementOfAFolderBasedKindHasItsFolder()
        {
            Assert.That(FolderOf("Sprites", "Sprites/SPR_CIRCLE"), Is.EqualTo("DrawingSurfaceTests"));
            ISpriteFolder drawing = _game.RootSpriteFolder.SubFolders.Single(f => f.Name == "DrawingSurfaceTests");
            Sprite nested = drawing.Sprites[1];
            drawing.Sprites.Remove(nested);
            _game.RootSpriteFolder.SubFolders.Single(f => f.Name == "GUITests").SubFolders.Single(f => f.Name == "GUIColored363").Sprites.Add(nested);
            Sprite top = drawing.Sprites[1];
            drawing.Sprites.Remove(top);
            _game.RootSpriteFolder.Sprites.Add(top);
            Assert.That(FolderOf("Sprites", "Sprites/" + nested.Number), Is.EqualTo("GUITests/GUIColored363"));
            Assert.That(FolderOf("Sprites", "Sprites/" + top.Number), Is.EqualTo(""));
            ScriptAndHeader module = _game.RootScriptFolder.SubFolders.Single(f => f.Name == "modules").Items[0];
            Assert.That(FolderOf("Scripts", "Scripts/" + module.Script.FileName), Is.EqualTo("modules"));
            Assert.That(FolderOf("Scripts", "Scripts/" + module.Header.FileName), Is.EqualTo("modules"), "a header is in its script's folder");

            CharacterFolder people = _game.RootCharacterFolder.CreateChildFolder("People");
            CharacterFolder heroes = people.CreateChildFolder("Heroes");
            _game.RootCharacterFolder.SubFolders.Add(people);
            people.SubFolders.Add(heroes);
            Character one = _game.Characters.Single(c => c.ScriptName == "cOne");
            _game.RootCharacterFolder.Items.Remove(one);
            heroes.Items.Add(one);
            DialogFolder talks = _game.RootDialogFolder.CreateChildFolder("Talks");
            _game.RootDialogFolder.SubFolders.Add(talks);
            DialogRef dialog = _game.DialogFlatList[1];
            _game.RootDialogFolder.Items.Remove(dialog);
            talks.Items.Add(dialog);
            UnloadedRoomFolder stages = _game.RootRoomFolder.CreateChildFolder("Stages");
            _game.RootRoomFolder.SubFolders.Add(stages);
            IRoom room = _game.Rooms.Single(r => r.Number == 2);
            _game.RootRoomFolder.Items.Remove(room);
            stages.Items.Add(room);

            Assert.That(FolderOf("Characters", "Characters/cOne"), Is.EqualTo("People/Heroes"));
            Assert.That(FolderOf("Characters", "Characters/cZero"), Is.EqualTo(""));
            Assert.That(FolderOf("Dialogs", "Dialogs/" + dialog.Dialog.ScriptName), Is.EqualTo("Talks"), "a dialog through its reference");
            Assert.That(FolderOf("Rooms", "Rooms/2"), Is.EqualTo("Stages"));
            Assert.That(FolderOf("Rooms", "Rooms/1"), Is.EqualTo(""));
            Assert.That(FolderOf("AudioClips", "AudioClips/aSilence_1sec_02"), Is.EqualTo("SoundsType1Chan"));
            foreach (string list in new[] { "InventoryItems", "GUIs", "Views" })
            {
                Assert.That(EntityPaths.Children(_game, list, 0, int.MaxValue).Entries.Select(e => e.Folder), Is.All.EqualTo(""), list);
            }
        }

        [Test]
        public void AnElementOfAKindWithoutFoldersHasNone()
        {
            foreach (string list in new[] { "", "Cursors", "Fonts", "AudioClipTypes", "Palette", "TextParser", "GUIs/gGui2/Controls",
                "Views/VIEW1/Loops", "Views/VIEW1/Loops/0/Frames", "GUIs/gGui2", "Rooms/1", "Rooms/1/Objects", "Rooms/1/Hotspots",
                "Rooms/1/Regions", "Rooms/1/WalkableAreas", "Rooms/1/WalkBehinds" })
            {
                Assert.That(EntityPaths.Children(_game, list, 0, int.MaxValue).Entries.Select(e => e.Folder), Is.All.Null, list);
            }
        }

        [Test]
        public void TheNestedCollectionsOfAGUIAndAView()
        {
            Assert.That(EntityPaths.Children(_game, "GUIs/gGui2", 0, 10).Entries.Select(e => e.Path),
                Is.EqualTo(new[] { "GUIs/gGui2/Controls", "GUIs/gGui2/Properties" }));
            GUI gui = _game.GUIs.Single(g => g.ScriptName == "gGui2");
            Assert.That(EntityPaths.Resolve(_game, "GUIs/gGui2/Controls/Button2"), Is.SameAs(gui.Controls.Single(c => c.ScriptName == "Button2")));
            GUIControl label = gui.Controls.Single(c => c.ScriptName == "Label1");
            Assert.That(EntityPaths.Resolve(_game, "GUIs/" + gui.ID + "/Controls/" + label.ID), Is.SameAs(label));

            View view = _game.FindViewByID(1);
            Assert.That(EntityPaths.Children(_game, "Views/VIEW1", 0, 10).Entries.Select(e => e.Path), Is.EqualTo(new[] { "Views/VIEW1/Loops" }));
            Assert.That(EntityPaths.Resolve(_game, "Views/VIEW1/Loops/0"), Is.SameAs(view.Loops[0]));
            Assert.That(EntityPaths.Resolve(_game, "Views/1/Loops/0/Frames/0"), Is.SameAs(view.Loops[0].Frames[0]));
            Assert.That(EntityPaths.Children(_game, "Views/VIEW1/Loops/0", 0, 10).Entries.Select(e => e.Path),
                Is.EqualTo(new[] { "Views/VIEW1/Loops/0/Frames" }));
        }

        // The custom properties of each kind of object that has them are its child object Properties, which list
        // gives after its lists and which has no children; the documents of a change of them are the owner's
        [Test]
        public void TheCustomPropertiesOfAnObjectAreItsChildProperties()
        {
            var owners = new Dictionary<string, object>
            {
                { "Characters/cOne", _game.Characters.Single(c => c.ScriptName == "cOne") },
                { "InventoryItems/iDummy1", _game.InventoryItems.Single(i => i.ScriptName == "iDummy1") },
                { "Dialogs/dDialog1", _game.Dialogs[0] },
                { "GUIs/gGui2", _game.GUIs.Single(g => g.ScriptName == "gGui2") },
                { "GUIs/gGui2/Controls/Button2", _game.GUIs.Single(g => g.ScriptName == "gGui2").Controls.Single(c => c.ScriptName == "Button2") },
                { "AudioClips/aSilence_1sec_01", _game.AudioClips.First(a => a.ID == 0) },
                { "Rooms/1", null },
                { "Rooms/1/Objects/oDoor", null },
                { "Rooms/1/Hotspots/hWindow", null },
                { "Rooms/1/Regions/rShadow", null },
                { "Rooms/1/WalkableAreas/waFloor", null },
            };
            foreach (KeyValuePair<string, object> owner in owners)
            {
                object ownerObject = EntityPaths.Resolve(_game, owner.Key);
                Assert.That(ownerObject, Is.SameAs(owner.Value ?? ownerObject));
                EntityEntry child = EntityPaths.Children(_game, owner.Key, 0, 100).Entries.Last();
                Assert.That(child.Path, Is.EqualTo(owner.Key + "/Properties"));
                Assert.That(child.TypeName, Is.EqualTo("CustomProperties"));
                object properties = EntityPaths.Resolve(_game, owner.Key + "/Properties");
                Assert.That(properties, Is.SameAs(PropertyAccess.Named(ownerObject, "Properties").GetValue(ownerObject)), owner.Key);
                Assert.That(EntityPaths.Children(_game, owner.Key + "/Properties", 0, 100).Entries, Is.Empty);
                Assert.That(EntityPaths.DocumentsOf(_game, ownerObject, new[] { "Properties" }), Is.EqualTo(
                    owner.Key.StartsWith("Rooms") ? new[] { ProjectDocument.Room(1) } :
                    owner.Key.StartsWith("Dialogs") ? new[] { ProjectDocument.Dialog(0) } : new[] { ProjectDocument.Game }), owner.Key);
            }
            Assert.That(EntityPaths.Children(_game, "Views/VIEW1", 0, 10).Entries.Select(e => e.Path), Does.Not.Contain("Views/VIEW1/Properties"));
            Assert.That(Message(() => EntityPaths.Resolve(_game, "Characters/cOne/Properties/Weight")), Does.Contain("Weight"));
            Assert.That(Message(() => EntityPaths.Resolve(_game, "Views/VIEW1/Properties")), Does.Contain("Properties"));
        }

        [Test]
        public void APathThatNamesNothingNamesTheSegment()
        {
            Assert.That(Message(() => EntityPaths.Resolve(_game, "Characters/cNobody")), Does.Contain("cNobody").And.Contain("Characters"));
            Assert.That(Message(() => EntityPaths.Resolve(_game, "Nothing/1")), Does.Contain("Nothing"));
            Assert.That(Message(() => EntityPaths.Resolve(_game, "GUIs/gGui2/Controls/NoControl")), Does.Contain("NoControl").And.Contain("GUIs/gGui2/Controls"));
            Assert.That(Message(() => EntityPaths.Resolve(_game, "GUIs/gGui2/Buttons/Button2")), Does.Contain("Buttons"));
            Assert.That(Message(() => EntityPaths.Resolve(_game, "Settings/GameName")), Does.Contain("GameName"));
            Assert.That(Message(() => EntityPaths.Resolve(_game, "Characters/99")), Does.Contain("99"));
            Assert.That(Message(() => EntityPaths.Children(_game, "Characters/cNobody", 0, 10)), Does.Contain("cNobody"));
        }

        [Test]
        public void ACollectionIsNotAnObject()
        {
            Assert.That(Message(() => EntityPaths.Resolve(_game, "Characters")), Does.Contain("Characters"));
            Assert.That(Message(() => EntityPaths.Resolve(_game, "")), Is.Not.Empty);
        }

        [Test]
        public void AListIsCutByOffsetAndLimit()
        {
            EntityChildren first = EntityPaths.Children(_game, "Palette", 0, 10);
            Assert.That(first.Entries.Count, Is.EqualTo(10));
            Assert.That(first.Total, Is.EqualTo(256));
            Assert.That(first.Cut, Is.True);
            Assert.That(first.Entries[0].Path, Is.EqualTo("Palette/0"));

            EntityChildren last = EntityPaths.Children(_game, "Palette", 250, 10);
            Assert.That(last.Entries.Select(e => e.Path), Is.EqualTo(Enumerable.Range(250, 6).Select(i => "Palette/" + i)));
            Assert.That(last.Cut, Is.False);

            EntityChildren beyond = EntityPaths.Children(_game, "Palette", 300, 10);
            Assert.That(beyond.Entries, Is.Empty);
            Assert.That(beyond.Total, Is.EqualTo(256));
        }

        // A dialog's ID and script name are also in Game.agf (DialogRef); its other properties are in its
        // own files only
        [Test]
        public void TheDocumentsOfAChange()
        {
            Dialog dialog = _game.Dialogs[1];
            Assert.That(EntityPaths.DocumentsOf(_game, dialog, new[] { "ShowTextParser" }), Is.EqualTo(new[] { ProjectDocument.Dialog(1) }));
            Assert.That(EntityPaths.DocumentsOf(_game, dialog, new[] { "ScriptName" }), Is.EquivalentTo(new[] { ProjectDocument.Game, ProjectDocument.Dialog(1) }));
            Assert.That(EntityPaths.DocumentsOf(_game, _game.Characters[0], new[] { "SpeechColor" }), Is.EqualTo(new[] { ProjectDocument.Game }));
            Assert.That(EntityPaths.DocumentsOf(_game, _game.Settings, new[] { "GameName" }), Is.EqualTo(new[] { ProjectDocument.Game }));
            Script global = _game.RootScriptFolder.AllScriptsFlat.First();
            Assert.That(EntityPaths.DocumentsOf(_game, global, new[] { "Name" }), Is.EqualTo(new[] { ProjectDocument.Script(global.FileName) }));
        }

        // A room's description is in Game.agf and in its data.xml, Debug only in Game.agf only, everything else
        // of a room and of its contents in its data.xml
        [Test]
        public void TheDocumentsOfAChangeOfARoom()
        {
            Room room = (Room)EntityPaths.Resolve(_game, "Rooms/2");
            ProjectDocument file = ProjectDocument.Room(2);

            Assert.That(EntityPaths.DocumentsOf(_game, room, new[] { "Description" }), Is.EquivalentTo(new[] { ProjectDocument.Game, file }));
            Assert.That(EntityPaths.DocumentsOf(_game, room, new[] { "DebugOnly" }), Is.EqualTo(new[] { ProjectDocument.Game }));
            Assert.That(EntityPaths.DocumentsOf(_game, room, new[] { "BackgroundAnimationDelay" }), Is.EqualTo(new[] { file }));
            Assert.That(EntityPaths.DocumentsOf(_game, room, new[] { "DebugOnly", "ShowPlayerCharacter" }), Is.EquivalentTo(new[] { ProjectDocument.Game, file }));
            Assert.That(EntityPaths.DocumentsOf(_game, room.Objects[0], new[] { "ScriptName" }), Is.EqualTo(new[] { file }));
            Assert.That(EntityPaths.DocumentsOf(_game, room.Hotspots[1], new[] { "DisplayName" }), Is.EqualTo(new[] { file }));
            Assert.That(EntityPaths.DocumentsOf(_game, room.Regions[1], new[] { "LightLevel" }), Is.EqualTo(new[] { file }));
            Assert.That(EntityPaths.DocumentsOf(_game, room.WalkableAreas[1], new[] { "ScalingLevel" }), Is.EqualTo(new[] { file }));
            Assert.That(EntityPaths.DocumentsOf(_game, room.WalkBehinds[1], new[] { "Baseline" }), Is.EqualTo(new[] { file }));
        }
    }
}
