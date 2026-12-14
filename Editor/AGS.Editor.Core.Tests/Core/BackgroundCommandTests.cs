using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Linq;
using AGS.Types;
using NUnit.Framework;

namespace AGS.Editor
{
    /// <summary>
    /// A room's backgrounds set, added and deleted by commands (BackgroundCommand) on the sample's room 1 (640 by 400,
    /// mask resolution 2, true color, no image on disk): do, undo, redo and saves between, the files read back after
    /// each save; a delete that moves the later backgrounds down; a main background of another size with each choice
    /// for the masks at mask resolutions 1 and 2; an 8-bit game's refusal of a true color picture and its remap of a
    /// palette image; a true color game given a palette image; the refusals.
    /// </summary>
    [TestFixture]
    public class BackgroundCommandTests
    {
        private string _oldDirectory;
        private string _testDir;
        private TestProject _project;
        private Room _room;
        private CommandStack _stack;

        [SetUp]
        public void SetUp()
        {
            _oldDirectory = Directory.GetCurrentDirectory();
            _testDir = Path.Combine(Path.GetTempPath(), "ags-backgrounds-test-" + Path.GetRandomFileName());
            _project = TestProject.Load(Path.Combine(_testDir, "Project"));
            _room = _project.Room(1);
            _stack = new CommandStack();
        }

        [TearDown]
        public void TearDown()
        {
            Directory.SetCurrentDirectory(_oldDirectory);
            Directory.Delete(_testDir, true);
            ProjectSamples.ResetSharedState();
        }

        private Game Game
        {
            get { return _project.Game; }
        }

        // An image of one color (red, green, blue), opaque
        private static byte[] Rgba(int width, int height, byte r, byte g, byte b)
        {
            byte[] rgba = new byte[width * height * 4];
            for (int i = 0; i < rgba.Length; i += 4)
            {
                rgba[i] = r;
                rgba[i + 1] = g;
                rgba[i + 2] = b;
                rgba[i + 3] = 255;
            }
            return rgba;
        }

        private BackgroundCommand SetColor(int number, byte r, MaskAdjustment masks = MaskAdjustment.Reset, int width = 640, int height = 400)
        {
            return BackgroundCommand.SetTrueColor(Game, _room, number, width, height, Rgba(width, height, r, 0, 0), masks, Point.Empty);
        }

        // The red of a background's first pixel, read from its file after a save; -1 without a file
        private int RedOfFile(int number)
        {
            string file = Path.Combine(_project.Directory, _room.GetBackgroundFileName(number));
            if (!File.Exists(file))
            {
                return -1;
            }
            List<KeyValuePair<string, byte[]>> chunks = PngFiles.Chunks(File.ReadAllBytes(file));
            byte[] rows = PngFiles.Inflate(chunks.Single(c => c.Key == "IDAT").Value);
            return rows[1];
        }

        private void Save()
        {
            Assert.That(_project.Save(_stack), Is.True);
        }

        // The sample's room counts two backgrounds and has no file of them
        [Test]
        public void SetAddAndDeleteWithUndoRedoAndSaves()
        {
            Assert.That(_room.BackgroundCount, Is.EqualTo(2));
            _stack.Execute(SetColor(0, 10));
            Assert.That(RedOfFile(0), Is.EqualTo(-1), "a command changes no file");
            Save();
            Assert.That(RedOfFile(0), Is.EqualTo(10));

            _stack.Execute(SetColor(1, 20));
            _stack.Execute(SetColor(2, 30));
            Assert.That(_room.BackgroundCount, Is.EqualTo(3));
            Assert.That(_stack.Done.Last().Description, Is.EqualTo("Add background 2 of room 1"));
            Save();
            Assert.That(new[] { RedOfFile(0), RedOfFile(1), RedOfFile(2) }, Is.EqualTo(new[] { 10, 20, 30 }));

            // A delete moves the later ones down; the save removes the last file
            _stack.Execute(BackgroundCommand.Delete(Game, _room, 1));
            Assert.That(_room.BackgroundCount, Is.EqualTo(2));
            Save();
            Assert.That(new[] { RedOfFile(0), RedOfFile(1), RedOfFile(2) }, Is.EqualTo(new[] { 10, 30, -1 }));

            // Undo, save: each number's own picture again
            _stack.Undo();
            Assert.That(_room.BackgroundCount, Is.EqualTo(3));
            Save();
            Assert.That(new[] { RedOfFile(0), RedOfFile(1), RedOfFile(2) }, Is.EqualTo(new[] { 10, 20, 30 }));
            Assert.That(_project.AllFilesCurrent(), Is.True);

            // Back to before the first set: no background file, as the sample had
            _stack.Undo();
            _stack.Undo();
            _stack.Undo();
            Save();
            Assert.That(new[] { RedOfFile(0), RedOfFile(1), RedOfFile(2) }, Is.EqualTo(new[] { -1, -1, -1 }));
            Assert.That(_room.BackgroundCount, Is.EqualTo(2));
            _stack.Redo();
            Save();
            Assert.That(RedOfFile(0), Is.EqualTo(10));
        }

        [Test]
        public void AnUndoBeforeTheSaveLeavesTheFilesAndTheMarksClear()
        {
            _stack.Execute(SetColor(0, 10));
            Save();
            SortedDictionary<string, byte[]> saved = _project.Files();
            _stack.Execute(SetColor(0, 50));
            _stack.Undo();
            Assert.That(ProjectRooms.ClearModifiedWhereCurrent(Game, _stack, r => false), Is.EqualTo(new[] { 1 }));
            Assert.That(RoomImages.Of(Game, _room).ChangedFiles, Is.Empty);
            Save();
            Assert.That(TestProject.DifferentFiles(saved, _project.Files()).Where(f => !f.EndsWith(ProjectFormat.BACKUP_EXTENSION)), Is.Empty);
        }

        [TestCase(1, MaskAdjustment.Reset)]
        [TestCase(1, MaskAdjustment.KeepWithOffset)]
        [TestCase(1, MaskAdjustment.Scale)]
        [TestCase(2, MaskAdjustment.Reset)]
        [TestCase(2, MaskAdjustment.KeepWithOffset)]
        [TestCase(2, MaskAdjustment.Scale)]
        public void AMainBackgroundOfAnotherSizeAdjustsTheMasksAndTheEdges(int resolution, MaskAdjustment adjustment)
        {
            _room.MaskResolution = resolution;
            RoomImages images = RoomImages.Of(Game, _room);
            PaletteImage hotspots = images.MaskImage(RoomAreaMaskType.Hotspots);
            Assert.That(hotspots.Width, Is.EqualTo(640 / resolution));
            // area 3 at the mask's pixel (2, 2) of 640 / resolution
            hotspots.Indices[2 * hotspots.Width + 2] = 3;
            _room.LeftEdgeX = 100;
            _room.RightEdgeX = 500;
            _stack.Execute(SetColor(1, 20));
            PaletteImage[] masksBefore = RoomImages.MaskTypes.Select(images.MaskImage).ToArray();

            _stack.Execute(BackgroundCommand.SetTrueColor(Game, _room, 0, 320, 200, Rgba(320, 200, 1, 2, 3), adjustment, new Point(4, 6)));

            Assert.That(new[] { _room.Width, _room.Height, _room.BackgroundCount }, Is.EqualTo(new[] { 320, 200, 1 }));
            PaletteImage after = images.MaskImage(RoomAreaMaskType.Hotspots);
            Assert.That(new[] { after.Width, after.Height }, Is.EqualTo(new[] { 320 / resolution, 200 / resolution }));
            Assert.That(images.MaskImage(RoomAreaMaskType.WalkBehinds).Width, Is.EqualTo(320));
            int x, y;
            switch (adjustment)
            {
                case MaskAdjustment.Reset:
                    Assert.That(after.Indices.All(i => i == 0), Is.True);
                    Assert.That(new[] { _room.LeftEdgeX, _room.RightEdgeX }, Is.EqualTo(new[] { 0, 319 }));
                    break;
                case MaskAdjustment.KeepWithOffset:
                    // at the offset in mask pixels, the same index
                    x = 2 + 4 / resolution;
                    y = 2 + 6 / resolution;
                    Assert.That(after.Indices[y * after.Width + x], Is.EqualTo(3));
                    Assert.That(after.Indices.Count(i => i == 3), Is.EqualTo(1));
                    Assert.That(new[] { _room.LeftEdgeX, _room.RightEdgeX }, Is.EqualTo(new[] { 100, 500 }), "kept");
                    break;
                default:
                    // half the size: the pixel (2, 2) is at (1, 1) after the offset
                    x = 1 + 4 / resolution;
                    y = 1 + 6 / resolution;
                    Assert.That(after.Indices[y * after.Width + x], Is.EqualTo(3));
                    Assert.That(new[] { _room.LeftEdgeX, _room.RightEdgeX }, Is.EqualTo(new[] { 50, 250 }), "in proportion");
                    break;
            }

            _stack.Undo();
            Assert.That(new[] { _room.Width, _room.Height, _room.BackgroundCount }, Is.EqualTo(new[] { 640, 400, 2 }));
            Assert.That(RoomImages.MaskTypes.Select(images.MaskImage), Is.EqualTo(masksBefore), "the masks whole");
            Assert.That(new[] { _room.LeftEdgeX, _room.RightEdgeX }, Is.EqualTo(new[] { 100, 500 }));
            _stack.Redo();
            Assert.That(images.MaskImage(RoomAreaMaskType.Hotspots), Is.SameAs(after));
            Save();
            Assert.That(PaletteImage.Read(Path.Combine(_project.Directory, _room.GetMaskFileName(RoomAreaMaskType.Hotspots))).Width,
                Is.EqualTo(320 / resolution));
            Assert.That(RedOfFile(1), Is.EqualTo(-1), "the other backgrounds deleted");
        }

        [Test]
        public void AnEightBitGameTakesAPaletteImageAndRemapsIt()
        {
            Game.Settings.ColorDepth = GameColorDepth.Palette;
            Assert.That(Assert.Throws<AGSEditorException>(() => SetColor(0, 10)).Message, Does.Contain("8-bit PNG"));

            // Colors in the image's slots 1 and 2; the game's background slots take them from 255 down
            Color[] colors = { Color.Black, Color.FromArgb(200, 10, 10), Color.FromArgb(10, 200, 10) };
            byte[] indices = Enumerable.Range(0, 640 * 400).Select(i => (byte)(i % 3)).ToArray();
            var image = new PaletteImage(640, 400, indices, colors);
            string message;
            _stack.Execute(BackgroundCommand.SetPalette(Game, _room, 0, image, false, MaskAdjustment.Reset, Point.Empty, out message));
            Assert.That(message, Is.Null);
            Assert.That(_room.ColorDepth, Is.EqualTo(8));
            Save();
            PaletteImage written = PaletteImage.Read(Path.Combine(_project.Directory, _room.GetBackgroundFileName(0)));
            int[] expected = { 0, 0, 0 };
            byte[] remapped = (byte[])indices.Clone();
            Color[] palette = BackgroundPalette.Remap(remapped, colors, Game.Palette, out expected[0], out expected[1]);
            Assert.That(written.Indices, Is.EqualTo(remapped));
            Assert.That(written.Palette, Is.EqualTo(palette));
            Assert.That(written.Indices[1], Is.Not.EqualTo(1), "a background slot of the game");

            // Exact: the indices kept, the game-wide slots the game's colors
            _stack.Execute(BackgroundCommand.SetPalette(Game, _room, 0, image, true, MaskAdjustment.Reset, Point.Empty, out message));
            Save();
            written = PaletteImage.Read(Path.Combine(_project.Directory, _room.GetBackgroundFileName(0)));
            Assert.That(written.Indices, Is.EqualTo(indices));

            // More colors than background slots: the message
            int backgroundSlots = Game.Palette.Count(p => p.ColorType != PaletteColorType.Gamewide);
            Color[] many = Enumerable.Range(0, 256).Select(i => Color.FromArgb(i, 255 - i, (i * 7) & 255)).ToArray();
            var rich = new PaletteImage(640, 400, Enumerable.Range(0, 640 * 400).Select(i => (byte)(i % 256)).ToArray(), many);
            _stack.Execute(BackgroundCommand.SetPalette(Game, _room, 0, rich, false, MaskAdjustment.Reset, Point.Empty, out message));
            Assert.That(message, Does.Contain("(" + backgroundSlots + ")").And.Contain("Some colors will be lost"));
        }

        [Test]
        public void ATrueColorGameStoresAPaletteImageAsTrueColor()
        {
            Color[] colors = { Color.FromArgb(5, 6, 7), Color.FromArgb(200, 100, 50) };
            var image = new PaletteImage(640, 400, Enumerable.Range(0, 640 * 400).Select(i => (byte)(i % 2)).ToArray(), colors);
            string message;
            _stack.Execute(BackgroundCommand.SetPalette(Game, _room, 0, image, false, MaskAdjustment.Reset, Point.Empty, out message));
            Assert.That(_room.ColorDepth, Is.EqualTo(32));
            Save();
            string file = Path.Combine(_project.Directory, _room.GetBackgroundFileName(0));
            Assert.That(PaletteImage.IsPaletteImage(file), Is.False);
            byte[] rows = PngFiles.Inflate(PngFiles.Chunks(File.ReadAllBytes(file)).Single(c => c.Key == "IDAT").Value);
            Assert.That(rows.Skip(1).Take(8), Is.EqualTo(new byte[] { 5, 6, 7, 255, 200, 100, 50, 255 }));
        }

        [Test]
        public void TheRefusals()
        {
            Assert.Throws<AGSEditorException>(() => SetColor(3, 1), "past the next one");
            Assert.That(Assert.Throws<AGSEditorException>(() => SetColor(1, 1, MaskAdjustment.Reset, 320, 200)).Message,
                Does.Contain("640 x 400").And.Contain("320 x 200"));
            Assert.Throws<AGSEditorException>(() => BackgroundCommand.Delete(Game, _room, 0));
            Assert.Throws<AGSEditorException>(() => BackgroundCommand.Delete(Game, _room, 2));
            _room.BackgroundCount = Room.MAX_BACKGROUNDS;
            Assert.Throws<AGSEditorException>(() => SetColor(Room.MAX_BACKGROUNDS, 1), "the limit");
            Assert.That(_room.Modified, Is.False);
        }
    }
}
