using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using AGS.Types;
using NUnit.Framework;

namespace AGS.Editor
{
    /// <summary>
    /// Rooms made and deleted through their list's row (RoomList, EntityPaths' Rooms, ListChangeCommand) on the
    /// sample project: a new room is blank, writes no file before the save, and a save writes its data.xml, its script,
    /// its background and its four masks of the sizes its mask resolution gives them (an 8-bit game's background a
    /// palette image); the refusals of a number; a delete gives the characters that start in the room no room, owes
    /// the room's files, and its undo gives everything back, a room's unsaved mask edits included.
    /// </summary>
    [TestFixture]
    public class RoomListTests
    {
        private string _oldDirectory;
        private string _testDir;
        private TestProject _project;

        [SetUp]
        public void SetUp()
        {
            _oldDirectory = Directory.GetCurrentDirectory();
            _testDir = Path.Combine(Path.GetTempPath(), "ags-room-list-test-" + Path.GetRandomFileName());
            _project = TestProject.Load(Path.Combine(_testDir, "Project"));
            _project.Enter();
        }

        [TearDown]
        public void TearDown()
        {
            Directory.SetCurrentDirectory(_oldDirectory);
            Directory.Delete(_testDir, true);
            ProjectSamples.ResetSharedState();
        }

        private static readonly IList<IList<KeyValuePair<string, object>>> One =
            new List<IList<KeyValuePair<string, object>>> { new List<KeyValuePair<string, object>>() };

        private string[] FilesOf(int number)
        {
            string folder = Path.Combine(_project.Directory, "Rooms", number.ToString());
            return Directory.Exists(folder) ? Directory.GetFiles(folder).Select(Path.GetFileName).OrderBy(f => f).ToArray() : new string[0];
        }

        [Test]
        public void ANewRoomIsBlankAndItsFilesAreTheSaves()
        {
            Game game = _project.Game;
            var stack = new CommandStack();
            int number = RoomList.FirstFreeNumber(game);
            Assert.That(number, Is.EqualTo(3), "the sample lists rooms 1 and 2");

            stack.Execute(ListChangeCommand.Create(game, "Rooms", null, null, One));
            Room room = game.HeldRooms[3];
            Assert.That(game.FindRoomByID(3), Is.Not.Null);
            Assert.That(new[] { room.Width, room.Height }, Is.EqualTo(new[] { game.Settings.CustomResolution.Width, game.Settings.CustomResolution.Height }));
            Assert.That(room.MaskResolution, Is.EqualTo(game.Settings.DefaultRoomMaskResolution));
            Assert.That(room.ColorDepth, Is.EqualTo((int)game.Settings.ColorDepth * 8));
            Assert.That(new[] { room.RightEdgeX, room.BottomEdgeY }, Is.EqualTo(new[] { room.Width - 1, room.Height - 1 }));
            Assert.That(room.GameID, Is.EqualTo(game.Settings.UniqueID));
            Assert.That(room.Script.Text, Is.EqualTo(RoomList.NEW_ROOM_SCRIPT));
            Assert.That(room.Modified, Is.True);
            Assert.That(stack.UnsavedDocuments, Does.Contain(ProjectDocument.Game).And.Contain(ProjectDocument.Room(3)));
            Assert.That(FilesOf(3), Is.Empty, "no file before the save");

            Assert.That(_project.Save(stack), Is.True);
            Assert.That(FilesOf(3), Is.EqualTo(new[] { "background0.png", "data.xml", "hotspots.png", "regions.png", "room3.asc",
                "walkableareas.png", "walkbehinds.png" }));
            Assert.That(File.ReadAllText(room.ScriptFileName), Is.EqualTo(RoomList.NEW_ROOM_SCRIPT));
            Assert.That(room.Modified, Is.False);
            foreach (RoomAreaMaskType type in RoomImages.MaskTypes)
            {
                PaletteImage mask = PaletteImage.Read(room.GetMaskFileName(type));
                Assert.That(new System.Drawing.Size(mask.Width, mask.Height), Is.EqualTo(RoomImages.MaskSize(room, type)), type.ToString());
                Assert.That(mask.Indices.All(i => i == 0), Is.True);
            }
            Assert.That(PaletteImage.IsPaletteImage(room.GetBackgroundFileName(0)), Is.False, "a true color game's background");
            SortedDictionary<string, byte[]> saved = _project.Files();

            // Undo, save: the folder is gone; redo, save: the same files
            stack.Undo();
            Assert.That(game.FindRoomByID(3), Is.Null);
            Assert.That(_project.Save(stack), Is.True);
            Assert.That(Directory.Exists(Path.Combine(_project.Directory, "Rooms", "3")), Is.False);
            stack.Redo();
            Assert.That(game.HeldRooms[3], Is.SameAs(room));
            Assert.That(_project.Save(stack), Is.True);
            Assert.That(TestProject.DifferentFiles(saved, _project.Files()).Where(f => !f.EndsWith(ProjectFormat.BACKUP_EXTENSION)), Is.Empty);
        }

        [TestCase(1)]
        [TestCase(2)]
        [TestCase(3)]
        [TestCase(4)]
        public void ANewRoomsMasksHaveTheSizesOfItsMaskResolution(int resolution)
        {
            _project.Game.Settings.DefaultRoomMaskResolution = resolution;
            Room room = RoomList.NewRoom(_project.Game, 7);
            RoomImages images = RoomImages.Of(_project.Game, room);
            Assert.That(images.MaskImage(RoomAreaMaskType.Hotspots).Width, Is.EqualTo(room.Width / resolution));
            Assert.That(images.MaskImage(RoomAreaMaskType.WalkBehinds).Width, Is.EqualTo(room.Width));
            Assert.That(images.ChangedFiles.Count, Is.EqualTo(5), "the background and the four masks");
            Assert.That(File.Exists(room.GetMaskFileName(RoomAreaMaskType.Hotspots)), Is.False);
        }

        [Test]
        public void An8BitGamesNewRoomHasAPaletteBackground()
        {
            _project.Game.Settings.ColorDepth = GameColorDepth.Palette;
            var stack = new CommandStack();
            stack.Execute(ListChangeCommand.Create(_project.Game, "Rooms", null, null, One));
            Room room = _project.Game.HeldRooms[3];
            Assert.That(room.ColorDepth, Is.EqualTo(8));
            Assert.That(_project.Save(stack), Is.True);
            PaletteImage background = PaletteImage.Read(room.GetBackgroundFileName(0));
            Assert.That(background.Indices.All(i => i == 0), Is.True);
            Assert.That(background.Width, Is.EqualTo(room.Width));
        }

        [Test]
        public void ANumberIsRefusedOutsideTheRangeTakenOrWithFilesInItsFolder()
        {
            Game game = _project.Game;
            Assert.That(RoomList.NumberRefusal(game, -1), Does.Contain("0 to 999"));
            Assert.That(RoomList.NumberRefusal(game, 1000), Does.Contain("0 to 999"));
            Assert.That(RoomList.NumberRefusal(game, 1), Does.Contain("room 1"));
            Directory.CreateDirectory(Path.Combine("Rooms", "5"));
            Assert.That(RoomList.NumberRefusal(game, 5), Is.Null, "an empty folder");
            File.WriteAllText(Path.Combine("Rooms", "5", "notes.txt"), "mine");
            Assert.That(RoomList.NumberRefusal(game, 5), Does.Contain(Path.Combine("Rooms", "5")));
            Assert.Throws<AGSEditorException>(() => RoomList.NewRoom(game, 5));
            Assert.That(RoomList.NumberRefusal(game, 999), Is.Null);
        }

        [Test]
        public void ADeleteGivesItsCharactersNoRoomOwesItsFilesAndItsUndoGivesAllBack()
        {
            Game game = _project.Game;
            Room room = _project.Room(1);
            // An unsaved mask edit, which the delete and its undo keep
            PaletteImage mask = RoomImages.Of(game, room).MaskImage(RoomAreaMaskType.Regions);
            byte[] after = (byte[])mask.Indices.Clone();
            after[0] = 2;
            var stack = new CommandStack();
            stack.Execute(MaskChangeCommand.Between(game, room, RoomAreaMaskType.Regions, mask.Indices, after, null, "Draw"));
            Character[] starting = game.Characters.Where(c => c.StartingRoom == 1).ToArray();
            Assert.That(starting, Is.Not.Empty);
            SortedDictionary<string, byte[]> before = _project.Files();

            ListChangeCommand delete = ListChangeCommand.Delete(game, "Rooms/1");
            stack.Execute(delete);
            Assert.That(game.FindRoomByID(1), Is.Null);
            Assert.That(game.HeldRooms.ContainsKey(1), Is.False);
            Assert.That(starting.All(c => c.StartingRoom == -1), Is.True);
            Assert.That(delete.CharactersWithoutRoom, Is.EquivalentTo(starting));
            Assert.That(TestProject.DifferentFiles(before, _project.Files()), Is.Empty, "a command changes no file");

            stack.Undo();
            Assert.That(game.HeldRooms[1], Is.SameAs(room));
            Assert.That(starting.All(c => c.StartingRoom == 1), Is.True);
            Assert.That(RoomImages.Of(game, room).MaskImage(RoomAreaMaskType.Regions).Indices[0], Is.EqualTo(2));
            Assert.That(room.Modified, Is.True);

            // Delete, save: the room's folder is gone with its files; undo, save: they are back, the mask edit written
            stack.Redo();
            Assert.That(_project.Save(stack), Is.True);
            Assert.That(Directory.Exists(Path.Combine(_project.Directory, "Rooms", "1")), Is.False);
            stack.Undo();
            Assert.That(_project.Save(stack), Is.True);
            Assert.That(File.Exists(room.DataFileName), Is.True);
            Assert.That(PaletteImage.Read(room.GetMaskFileName(RoomAreaMaskType.Regions)).Indices[0], Is.EqualTo(2));
        }

        // A file the editor does not know stays, and so does the folder
        [Test]
        public void AFileTheEditorDoesNotKnowStaysWithTheFolder()
        {
            File.WriteAllText(Path.Combine("Rooms", "1", "notes.txt"), "mine");
            var stack = new CommandStack();
            stack.Execute(ListChangeCommand.Delete(_project.Game, "Rooms/1"));
            Assert.That(_project.Save(stack), Is.True);
            Assert.That(FilesOf(1), Is.EqualTo(new[] { "notes.txt" }));
        }
    }
}
