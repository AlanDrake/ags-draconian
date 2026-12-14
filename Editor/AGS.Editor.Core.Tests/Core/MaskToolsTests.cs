using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Linq;
using AGS.Types;
using NUnit.Framework;

namespace AGS.Editor
{
    /// <summary>
    /// The logic of the mask tools without a view, on the sample's room 1 made 8 by 6 (its masks missing, so empty
    /// and of that size at the mask's scale) in a folder of the test's own: each tool's stroke (MaskStroke) against
    /// pixels written by hand at the mask scales 1 and 1/2, the command it gives and its do, undo and redo, a
    /// stroke saved; the refusals of a stroke; the area at a point (RoomImages.AreaAt); a mask's import, with its
    /// refusals and its clearing, and its export; the mask resolution as a command (MaskResolutionCommand) and its
    /// undo.
    /// </summary>
    [TestFixture]
    public class MaskToolsTests
    {
        private Game _game;
        private Room _room;
        private RoomImages _images;
        private RoomLayer _hotspots;
        private string _oldDirectory;
        private string _testDir;

        [SetUp]
        public void SetUp()
        {
            _game = ProjectSamples.LoadGame();
            _oldDirectory = Directory.GetCurrentDirectory();
            _testDir = Path.Combine(Path.GetTempPath(), "ags-mask-tools-test-" + Path.GetRandomFileName());
            TestProject.CopySampleRoom(_testDir);
            Directory.SetCurrentDirectory(_testDir);
            _room = ProjectRooms.Open(_game, 1);
            _room.Width = 8;
            _room.Height = 6;
            _room.MaskResolution = 1;
        }

        [TearDown]
        public void TearDown()
        {
            Directory.SetCurrentDirectory(_oldDirectory);
            Directory.Delete(_testDir, true);
            ProjectSamples.ResetSharedState();
        }

        // The room's images and its hotspot layer, shown, at the resolution: the masks are read at the first use
        private void Open(int resolution)
        {
            _room.MaskResolution = resolution;
            _images = RoomImages.Of(_game, _room);
            _hotspots = RoomLayers.Of(_room, _game, _images).Single(layer => layer.Name == "Hotspots");
            _hotspots.Visible = true;
        }

        private byte[] Hotspots
        {
            get { return _images.MaskImage(RoomAreaMaskType.Hotspots).Indices; }
        }

        // A mask's rows as digits
        private static byte[] Rows(params string[] rows)
        {
            return rows.SelectMany(row => row.Select(c => (byte)(c - '0'))).ToArray();
        }

        private MaskStroke Begin(AreaDrawMode tool, int area, int x, int y)
        {
            return MaskStroke.Begin(_game, _images, _hotspots, tool, area, new Point(x, y));
        }

        // Finishes the stroke: the mask is as before it, and the command, run on the stack, gives the expected rows;
        // undo gives the mask before, redo the rows again
        private void FinishAndRun(MaskStroke stroke, byte[] before, byte[] expected)
        {
            MaskChangeCommand command = stroke.Finish();
            Assert.That(Hotspots, Is.EqualTo(before), "finished, not run");
            var stack = new CommandStack();
            stack.Execute(command);
            Assert.That(Hotspots, Is.EqualTo(expected));
            Assert.That(_images.MaskChanged(RoomAreaMaskType.Hotspots), Is.True);
            Assert.That(_room.Modified, Is.True);
            stack.Undo();
            Assert.That(Hotspots, Is.EqualTo(before));
            stack.Redo();
            Assert.That(Hotspots, Is.EqualTo(expected));
        }

        [Test]
        public void FreehandDrawsItsFirstPointAndALinePerMove()
        {
            Open(1);
            byte[] before = (byte[])Hotspots.Clone();
            MaskStroke stroke = Begin(AreaDrawMode.Freehand, 2, 1, 1);
            Assert.That(Hotspots, Is.EqualTo(Rows("00000000", "02000000", "00000000", "00000000", "00000000", "00000000")),
                "a press without a move draws its pixel");
            stroke.MoveTo(new Point(4, 1));
            stroke.MoveTo(new Point(4, 4));
            // and past the room's edge: clipped
            stroke.MoveTo(new Point(12, 4));
            FinishAndRun(stroke, before, Rows("00000000", "02222000", "00002000", "00002000", "00002222", "00000000"));
        }

        [Test]
        public void FreehandAtHalfScale()
        {
            Open(2);
            Assert.That(Hotspots.Length, Is.EqualTo(4 * 3));
            byte[] before = (byte[])Hotspots.Clone();
            MaskStroke stroke = Begin(AreaDrawMode.Freehand, 3, 1, 5);
            stroke.MoveTo(new Point(7, 5));
            FinishAndRun(stroke, before, Rows("0000", "0000", "3333"));
        }

        [Test]
        public void APressOfFreehandWithoutAMoveIsOneCommand()
        {
            Open(1);
            byte[] before = (byte[])Hotspots.Clone();
            FinishAndRun(Begin(AreaDrawMode.Freehand, 1, 7, 5), before,
                Rows("00000000", "00000000", "00000000", "00000000", "00000000", "00000001"));
        }

        [Test]
        public void ALineDrawsAtTheEndAndGivesItsPreview()
        {
            Open(1);
            byte[] before = (byte[])Hotspots.Clone();
            MaskStroke stroke = Begin(AreaDrawMode.Line, 4, 0, 0);
            stroke.MoveTo(new Point(3, 5));
            stroke.MoveTo(new Point(7, 2));
            Assert.That(Hotspots, Is.EqualTo(before), "nothing drawn before the end");
            Assert.That(new[] { stroke.From, stroke.To }, Is.EqualTo(new[] { new Point(0, 0), new Point(7, 2) }));
            FinishAndRun(stroke, before, Rows("44000000", "00444400", "00000044", "00000000", "00000000", "00000000"));
        }

        [Test]
        public void ARectangleDrawsAtTheEndAtEitherScale()
        {
            Open(1);
            byte[] before = (byte[])Hotspots.Clone();
            MaskStroke stroke = Begin(AreaDrawMode.Rectangle, 5, 6, 4);
            stroke.MoveTo(new Point(2, 1));
            Assert.That(Hotspots, Is.EqualTo(before));
            FinishAndRun(stroke, before, Rows("00000000", "00555550", "00555550", "00555550", "00555550", "00000000"));

            TearDown();
            SetUp();
            Open(2);
            before = (byte[])Hotspots.Clone();
            stroke = Begin(AreaDrawMode.Rectangle, 5, 6, 4);
            stroke.MoveTo(new Point(2, 1));
            // origin (2, 1) at 1/2 is (1, 0), size (4, 3) is (2, 1)
            FinishAndRun(stroke, before, Rows("0555", "0555", "0000"));
        }

        [Test]
        public void AFillDrawsAtTheStartAndErasesWithAreaZero()
        {
            Open(1);
            var stack = new CommandStack();
            MaskStroke frame = Begin(AreaDrawMode.Rectangle, 1, 1, 1);
            frame.MoveTo(new Point(4, 4));
            stack.Execute(frame.Finish());
            MaskStroke hole = Begin(AreaDrawMode.Rectangle, 0, 2, 2);
            hole.MoveTo(new Point(3, 3));
            MaskChangeCommand erase = hole.Finish();
            Assert.That(erase.Description, Is.EqualTo("Erase on hotspots of room 1"));
            stack.Execute(erase);
            byte[] before = (byte[])Hotspots.Clone();
            Assert.That(before, Is.EqualTo(Rows("00000000", "01111000", "01001000", "01001000", "01111000", "00000000")));

            MaskStroke fill = Begin(AreaDrawMode.Fill, 6, 2, 3);
            Assert.That(Hotspots, Is.EqualTo(Rows("00000000", "01111000", "01661000", "01661000", "01111000", "00000000")),
                "drawn at the start");
            FinishAndRun(fill, before, Rows("00000000", "01111000", "01661000", "01661000", "01111000", "00000000"));
        }

        [Test]
        public void AStrokeThatChangesNothingGivesNoCommandAndACancelPutsTheMaskBack()
        {
            Open(1);
            byte[] before = (byte[])Hotspots.Clone();
            Assert.That(Begin(AreaDrawMode.Fill, 0, 3, 3).Finish(), Is.Null, "the fill of area 0 on area 0");
            Assert.That(Begin(AreaDrawMode.Fill, 1, 30, 30).Finish(), Is.Null, "a fill outside the room");

            MaskStroke stroke = Begin(AreaDrawMode.Freehand, 3, 0, 0);
            stroke.MoveTo(new Point(7, 5));
            Assert.That(Hotspots, Is.Not.EqualTo(before));
            stroke.Cancel();
            Assert.That(Hotspots, Is.EqualTo(before));
            Assert.That(_images.MaskChanged(RoomAreaMaskType.Hotspots), Is.False);
            Assert.That(_room.Modified, Is.False);
            Assert.Throws<System.InvalidOperationException>(() => stroke.MoveTo(new Point(1, 1)));
        }

        [Test]
        public void AStrokeIsRefusedOnAHiddenOrLockedLayerALockedItemAndAnAreaOutsideTheMask()
        {
            Open(1);
            _hotspots.Visible = false;
            Assert.That(Assert.Throws<AGSEditorException>(() => Begin(AreaDrawMode.Line, 1, 0, 0)).Message, Does.Contain("hidden"));
            _hotspots.Visible = true;
            _hotspots.Locked = true;
            Assert.That(MaskStroke.Refusal(_images, _hotspots, 1), Does.Contain("locked"));
            _hotspots.Locked = false;
            _hotspots.DesignItems[RoomLayers.ItemID(2)].Locked = true;
            Assert.That(Assert.Throws<AGSEditorException>(() => Begin(AreaDrawMode.Fill, 2, 0, 0)).Message,
                Is.EqualTo(RoomLayers.AreaItemName(_room, RoomAreaMaskType.Hotspots, 2) + " is locked."));
            Assert.That(MaskStroke.Refusal(_images, _hotspots, 1), Is.Null, "another area");
            Assert.That(MaskStroke.Refusal(_images, _hotspots, Room.MAX_HOTSPOTS), Does.Contain("no area 50"));
            Assert.That(MaskStroke.Refusal(_images, _hotspots, Room.MAX_HOTSPOTS - 1), Is.Null);
            Assert.That(Hotspots.All(i => i == 0), Is.True, "nothing drawn");
            Assert.Throws<System.ArgumentException>(() => Begin(AreaDrawMode.Select, 1, 0, 0));

            RoomLayer regions = RoomLayers.Of(_room, _game, _images).Single(layer => layer.Name == "Regions");
            regions.Visible = true;
            Assert.That(MaskStroke.Refusal(_images, regions, Room.MAX_REGIONS), Does.Contain("no area 16"));
        }

        [Test]
        public void AStrokeOnAMaskThatIsNoPalettePngIsRefusedWithTheFile()
        {
            File.WriteAllText(_room.GetMaskFileName(RoomAreaMaskType.Hotspots), "not a picture");
            Open(1);
            Assert.That(Assert.Throws<AGSEditorException>(() => Begin(AreaDrawMode.Line, 1, 0, 0)).Message,
                Does.Contain(_room.GetMaskFileName(RoomAreaMaskType.Hotspots)));
            Assert.That(_images.AreaAt(RoomAreaMaskType.Hotspots, new Point(0, 0)), Is.EqualTo(0));
        }

        [Test]
        public void AStrokeSavedIsInTheFileAndTheOtherMasksKeepTheirBytes()
        {
            foreach (RoomAreaMaskType type in new[] { RoomAreaMaskType.WalkableAreas, RoomAreaMaskType.WalkBehinds, RoomAreaMaskType.Regions })
            {
                File.WriteAllBytes(_room.GetMaskFileName(type), PngFiles.Palette(8, 6, 8, new byte[48], PngFiles.Colors(256), null, 2));
            }
            Dictionary<string, byte[]> before = RoomImages.MaskTypes.Where(t => t != RoomAreaMaskType.Hotspots)
                .ToDictionary(t => _room.GetMaskFileName(t), t => File.ReadAllBytes(_room.GetMaskFileName(t)));
            Open(1);
            MaskStroke stroke = Begin(AreaDrawMode.Line, 9, 0, 5);
            stroke.MoveTo(new Point(7, 5));
            new CommandStack().Execute(stroke.Finish());

            Assert.That(ProjectRooms.SaveModifiedRooms(_game, new TestProject.SaveHost()), Is.True);
            Assert.That(PaletteImage.Read(_room.GetMaskFileName(RoomAreaMaskType.Hotspots)).Indices.Skip(40), Is.All.EqualTo(9));
            foreach (KeyValuePair<string, byte[]> file in before)
            {
                Assert.That(File.ReadAllBytes(file.Key), Is.EqualTo(file.Value), file.Key);
            }
        }

        [Test]
        public void TheAreaAtAPointIsTheMasksValueAndZeroOutsideIt()
        {
            Open(2);
            Hotspots[1 * 4 + 3] = 7;
            Assert.That(_images.AreaAt(RoomAreaMaskType.Hotspots, new Point(7, 3)), Is.EqualTo(7));
            Assert.That(_images.AreaAt(RoomAreaMaskType.Hotspots, new Point(6, 2)), Is.EqualTo(7));
            Assert.That(_images.AreaAt(RoomAreaMaskType.Hotspots, new Point(5, 3)), Is.EqualTo(0));
            // The mask is 4 by 3: the room's x 8 is the mask's 4, past its last column (which the WinForms editor read)
            Assert.That(_images.AreaAt(RoomAreaMaskType.Hotspots, new Point(8, 3)), Is.EqualTo(0));
            Assert.That(_images.AreaAt(RoomAreaMaskType.Hotspots, new Point(0, 6)), Is.EqualTo(0));
            Assert.That(_images.AreaAt(RoomAreaMaskType.Hotspots, new Point(-1, 0)), Is.EqualTo(0));
        }

        // Import: a palette PNG of any bit depth and of the mask's size; its values at or above the limit cleared
        [TestCase(1)]
        [TestCase(2)]
        [TestCase(4)]
        [TestCase(8)]
        public void AnImportTakesAPalettePngOfAnyBitDepth(int bitDepth)
        {
            Open(1);
            byte[] indices = Enumerable.Range(0, 48).Select(i => (byte)(i % (1 << bitDepth))).ToArray();
            string file = Path.Combine(_testDir, "import.png");
            File.WriteAllBytes(file, PngFiles.Palette(8, 6, bitDepth, indices, PngFiles.Colors(1 << bitDepth), null, 0));
            int cleared;
            MaskChangeCommand command = _images.ImportMask(RoomAreaMaskType.WalkableAreas, file, out cleared);
            int max = Room.GetMaskMaxColor(RoomAreaMaskType.WalkableAreas);
            Assert.That(cleared, Is.EqualTo(indices.Count(i => i >= max)));
            Assert.That(command.Description, Is.EqualTo("Import walkable areas of room 1 from import.png"));
            Assert.That(_images.MaskImage(RoomAreaMaskType.WalkableAreas).Indices.All(i => i == 0), Is.True, "made, not done");

            var stack = new CommandStack();
            stack.Execute(command);
            Assert.That(_images.MaskImage(RoomAreaMaskType.WalkableAreas).Indices, Is.EqualTo(indices.Select(i => i >= max ? (byte)0 : i).ToArray()));
            stack.Undo();
            Assert.That(_images.MaskImage(RoomAreaMaskType.WalkableAreas).Indices.All(i => i == 0), Is.True);
        }

        [Test]
        public void AnImportIsRefusedForAnotherSizeOrAFileThatIsNoPalettePng()
        {
            Open(2);
            int cleared;
            string other = Path.Combine(_testDir, "other.png");
            File.WriteAllBytes(other, PngFiles.Palette(8, 6, 8, new byte[48], PngFiles.Colors(256), null, 0));
            string message = Assert.Throws<AGSEditorException>(() => _images.ImportMask(RoomAreaMaskType.Hotspots, other, out cleared)).Message;
            Assert.That(message, Does.Contain("8 x 6").And.Contain("4 x 3"));

            string rgb = Path.Combine(_testDir, "rgb.png");
            File.WriteAllBytes(rgb, PngFiles.HeaderOnly(4, 3, 8, 2, 0));
            Assert.That(Assert.Throws<AGSEditorException>(() => _images.ImportMask(RoomAreaMaskType.Hotspots, rgb, out cleared)).Message,
                Does.Contain("color type 2").And.Contain("palette PNG"));
            Assert.That(_room.Modified, Is.False);

            // The same indices: no command
            File.WriteAllBytes(other, PngFiles.Palette(4, 3, 8, new byte[12], PngFiles.Colors(256), null, 0));
            Assert.That(_images.ImportMask(RoomAreaMaskType.Hotspots, other, out cleared), Is.Null);
        }

        [Test]
        public void AnExportWritesTheMaskAsItIs()
        {
            Open(1);
            Hotspots[5] = 33;
            string file = Path.Combine(_testDir, "export.png");
            _images.ExportMask(RoomAreaMaskType.Hotspots, file);

            PaletteImage exported = PaletteImage.Read(file);
            Assert.That(exported.Indices, Is.EqualTo(Hotspots));
            Assert.That(exported.Palette.Select(c => c.ToArgb() & 0xFFFFFF),
                Is.EqualTo(_images.MaskImage(RoomAreaMaskType.Hotspots).Palette.Select(c => c.ToArgb() & 0xFFFFFF)));
            Assert.That(_images.MaskChanged(RoomAreaMaskType.Hotspots), Is.False);
        }

        // From 1 to 2: the three masks it applies to are scaled to half the room by the nearest pixel, the walk-behinds
        // are not; undo puts back the old masks whole, redo the scaled ones; saved, the files have the new size
        [Test]
        public void TheMaskResolutionIsACommandThatScalesTheMasks()
        {
            Open(1);
            for (int i = 0; i < 48; ++i)
            {
                Hotspots[i] = (byte)i;
            }
            PaletteImage oldHotspots = _images.MaskImage(RoomAreaMaskType.Hotspots);
            PaletteImage walkBehinds = _images.MaskImage(RoomAreaMaskType.WalkBehinds);
            Assert.That(MaskResolutionCommand.Create(_game, _room, 1), Is.Null, "the room has it");
            Assert.Throws<AGSEditorException>(() => MaskResolutionCommand.Create(_game, _room, 5));
            Assert.Throws<AGSEditorException>(() => MaskResolutionCommand.Create(_game, _room, 0));

            var stack = new CommandStack();
            stack.Execute(MaskResolutionCommand.Create(_game, _room, 2));
            Assert.That(_room.MaskResolution, Is.EqualTo(2));
            PaletteImage scaled = _images.MaskImage(RoomAreaMaskType.Hotspots);
            Assert.That(new[] { scaled.Width, scaled.Height }, Is.EqualTo(new[] { 4, 3 }));
            Assert.That(scaled.Indices, Is.EqualTo(new byte[] { 0, 2, 4, 6, 16, 18, 20, 22, 32, 34, 36, 38 }));
            Assert.That(_images.MaskImage(RoomAreaMaskType.Regions).Width, Is.EqualTo(4));
            Assert.That(_images.MaskImage(RoomAreaMaskType.WalkBehinds), Is.SameAs(walkBehinds));
            Assert.That(_images.ChangedFiles.Count, Is.EqualTo(3));
            Assert.That(_room.Modified, Is.True);

            stack.Undo();
            Assert.That(_room.MaskResolution, Is.EqualTo(1));
            Assert.That(_images.MaskImage(RoomAreaMaskType.Hotspots), Is.SameAs(oldHotspots), "the old mask whole");
            Assert.That(oldHotspots.Indices.Take(4), Is.EqualTo(new byte[] { 0, 1, 2, 3 }));
            stack.Redo();
            Assert.That(_images.MaskImage(RoomAreaMaskType.Hotspots), Is.SameAs(scaled));

            Assert.That(ProjectRooms.SaveModifiedRooms(_game, new TestProject.SaveHost()), Is.True);
            PaletteImage written = PaletteImage.Read(_room.GetMaskFileName(RoomAreaMaskType.Hotspots));
            Assert.That(new[] { written.Width, written.Height }, Is.EqualTo(new[] { 4, 3 }));
            Assert.That(File.Exists(_room.GetMaskFileName(RoomAreaMaskType.WalkBehinds)), Is.False);
            Assert.That(File.ReadAllText(_room.DataFileName), Does.Contain("<MaskResolution>2</MaskResolution>"));

            // A command on a scaled mask, undone after the resolution's undo: in its order, each finds what it left
            MaskStroke stroke = Begin(AreaDrawMode.Fill, 1, 0, 0);
            stack.Execute(stroke.Finish());
            stack.Undo();
            stack.Undo();
            Assert.That(_images.MaskImage(RoomAreaMaskType.Hotspots), Is.SameAs(oldHotspots));
        }

        // Scaled up, from 2 to 1, each pixel takes the nearest of the smaller mask, as crmbuild's ScaleMask takes it
        [Test]
        public void AFinerResolutionTakesTheNearestPixel()
        {
            Open(2);
            for (int i = 0; i < 12; ++i)
            {
                Hotspots[i] = (byte)(i + 1);
            }
            new CommandStack().Execute(MaskResolutionCommand.Create(_game, _room, 1));
            Assert.That(Hotspots, Is.EqualTo(new byte[]
            {
                1, 1, 2, 2, 3, 3, 4, 4,
                1, 1, 2, 2, 3, 3, 4, 4,
                5, 5, 6, 6, 7, 7, 8, 8,
                5, 5, 6, 6, 7, 7, 8, 8,
                9, 9, 10, 10, 11, 11, 12, 12,
                9, 9, 10, 10, 11, 11, 12, 12,
            }));
        }
    }
}
