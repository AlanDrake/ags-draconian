using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using AGS.Types;
using NUnit.Framework;

namespace AGS.Editor
{
    /// <summary>
    /// A room's images held with the room (RoomImages) and the command that changes a mask (MaskChangeCommand), on
    /// the sample's room 1 (640 by 400, mask resolution 2) in a folder of the test's own, the current directory: a
    /// read changes nothing and shows a mask as its file has it; do, undo and redo give the same indices and mark
    /// the mask and the room; the room's save (ProjectRooms.SaveModifiedRooms) writes the marked masks and no other,
    /// into a folder made when missing, and a failed write leaves the room modified and its marks; after do and undo
    /// ClearModifiedWhereCurrent clears the room and its marks; an undo is refused when the mask changed since, and
    /// cut from the history when the room is no longer held.
    /// </summary>
    [TestFixture]
    public class RoomImagesTests
    {
        private Game _game;
        private Room _room;
        private string _oldDirectory;
        private string _testDir;

        [SetUp]
        public void SetUp()
        {
            _game = ProjectSamples.LoadGame();
            _oldDirectory = Directory.GetCurrentDirectory();
            _testDir = Path.Combine(Path.GetTempPath(), "ags-room-images-test-" + Path.GetRandomFileName());
            TestProject.CopySampleRoom(_testDir);
            Directory.SetCurrentDirectory(_testDir);
            _room = ProjectRooms.Open(_game, 1);
        }

        [TearDown]
        public void TearDown()
        {
            Directory.SetCurrentDirectory(_oldDirectory);
            foreach (string file in Directory.GetFiles(_testDir, "*", SearchOption.AllDirectories))
            {
                File.SetAttributes(file, FileAttributes.Normal);
            }
            Directory.Delete(_testDir, true);
            ProjectSamples.ResetSharedState();
        }

        private string MaskFile(RoomAreaMaskType type)
        {
            return _room.GetMaskFileName(type);
        }

        // A mask file of the size the room gives it, as another editor wrote it: its bytes are not the core's writer's
        private void WriteMaskFile(RoomAreaMaskType type, byte value)
        {
            System.Drawing.Size size = RoomImages.MaskSize(_room, type);
            File.WriteAllBytes(MaskFile(type), PngFiles.Palette(size.Width, size.Height, 8,
                Enumerable.Repeat(value, size.Width * size.Height).ToArray(), PngFiles.Colors(256), null, 1));
        }

        // The command that sets the mask's pixels of the rectangle (mask pixels) to the value
        private MaskChangeCommand Draw(RoomAreaMaskType type, System.Drawing.Rectangle rect, byte value)
        {
            PaletteImage mask = RoomImages.Of(_game, _room).MaskImage(type);
            byte[] after = (byte[])mask.Indices.Clone();
            for (int y = rect.Top; y < rect.Bottom; ++y)
            {
                for (int x = rect.Left; x < rect.Right; ++x)
                {
                    after[y * mask.Width + x] = value;
                }
            }
            return MaskChangeCommand.Between(_game, _room, type, mask.Indices, after, null, "Draw on " +
                MaskChangeCommand.MaskName(type) + " of room " + _room.Number);
        }

        private bool Save(TestProject.SaveHost host = null)
        {
            return ProjectRooms.SaveModifiedRooms(_game, host ?? new TestProject.SaveHost());
        }

        private Dictionary<string, byte[]> Files()
        {
            return Directory.GetFiles(_testDir, "*", SearchOption.AllDirectories).ToDictionary(f => f, File.ReadAllBytes);
        }

        [Test]
        public void TheImagesAreOnePerRoomAndAReadChangesNothing()
        {
            // A hotspot mask with values above its limit and of another size than the room gives it
            File.WriteAllBytes(MaskFile(RoomAreaMaskType.Hotspots), PngFiles.Palette(7, 5, 8,
                Enumerable.Range(0, 35).Select(i => (byte)(i * 7)).ToArray(), PngFiles.Colors(256), null, 0));
            Dictionary<string, byte[]> before = Files();
            RoomImages images = RoomImages.Of(_game, _room);

            Assert.That(RoomImages.Of(_game, _room), Is.SameAs(images));
            PaletteImage hotspots = images.MaskImage(RoomAreaMaskType.Hotspots);
            Assert.That(new[] { hotspots.Width, hotspots.Height }, Is.EqualTo(new[] { 7, 5 }), "shown as it is");
            Assert.That(hotspots.Indices[34], Is.EqualTo(238));
            PaletteImage regions = images.MaskImage(RoomAreaMaskType.Regions);
            Assert.That(new[] { regions.Width, regions.Height }, Is.EqualTo(new[] { 320, 200 }), "a missing file: empty, of the room's size");
            Assert.That(regions.Indices.All(i => i == 0), Is.True);
            Assert.That(regions.Palette, Is.EqualTo(_game.Palette.Select(e => e.Color).ToArray()));
            Assert.That(images.MaskImage(RoomAreaMaskType.WalkBehinds).Width, Is.EqualTo(640));
            Assert.That(RoomImages.MaskTypes.Where(images.MaskChanged), Is.Empty);
            Assert.That(images.ChangedFiles, Is.Empty);
            Assert.That(_room.Modified, Is.False);
            Assert.That(Files().Keys, Is.EquivalentTo(before.Keys));

            // Another instance of the room has images of its own
            ProjectRooms.Drop(_game, 1);
            Assert.That(RoomImages.Of(_game, ProjectRooms.Open(_game, 1)), Is.Not.SameAs(images));
        }

        // The size of a mask is crmbuild's: the room's size divided by the resolution, for every size and resolution
        [Test]
        public void TheMaskSizeIsTheRoomsDividedByTheResolution()
        {
            for (int resolution = 1; resolution <= 4; ++resolution)
            {
                _room.MaskResolution = resolution;
                for (int width = 1; width <= 5000; ++width)
                {
                    _room.Width = width;
                    _room.Height = width + 1;
                    System.Drawing.Size size = RoomImages.MaskSize(_room, RoomAreaMaskType.Regions);
                    if (size.Width != width / resolution || size.Height != (width + 1) / resolution)
                    {
                        Assert.Fail(width + " at " + resolution + " is " + size);
                    }
                    Assert.That(RoomImages.MaskSize(_room, RoomAreaMaskType.WalkBehinds).Width, Is.EqualTo(width));
                }
            }
        }

        [Test]
        public void DoUndoAndRedoGiveTheSameIndicesAndMarkTheMaskAndTheRoom()
        {
            RoomImages images = RoomImages.Of(_game, _room);
            byte[] start = (byte[])images.MaskImage(RoomAreaMaskType.Hotspots).Indices.Clone();
            MaskChangeCommand command = Draw(RoomAreaMaskType.Hotspots, new System.Drawing.Rectangle(10, 20, 5, 3), 4);
            Assert.That(command.Changed, Is.EqualTo(new System.Drawing.Rectangle(10, 20, 5, 3)));
            Assert.That(command.Description, Is.EqualTo("Draw on hotspots of room 1"));
            Assert.That(command.Documents, Is.EqualTo(new[] { ProjectDocument.Room(1) }));
            Assert.That(images.MaskImage(RoomAreaMaskType.Hotspots).Indices, Is.EqualTo(start), "made, not done");
            Assert.That(Draw(RoomAreaMaskType.Hotspots, System.Drawing.Rectangle.Empty, 4), Is.Null, "no difference");

            var stack = new CommandStack();
            int version = images.MaskVersion(RoomAreaMaskType.Hotspots);
            stack.Execute(command);
            byte[] drawn = (byte[])images.MaskImage(RoomAreaMaskType.Hotspots).Indices.Clone();
            Assert.That(drawn.Count(i => i == 4), Is.EqualTo(15));
            Assert.That(drawn[21 * 320 + 14], Is.EqualTo(4));
            Assert.That(images.MaskChanged(RoomAreaMaskType.Hotspots), Is.True);
            Assert.That(images.MaskChanged(RoomAreaMaskType.Regions), Is.False);
            Assert.That(images.MaskVersion(RoomAreaMaskType.Hotspots), Is.GreaterThan(version));
            Assert.That(_room.Modified, Is.True);
            Assert.That(images.ChangedFiles, Is.EqualTo(new[] { MaskFile(RoomAreaMaskType.Hotspots) }));

            _room.Modified = false;
            stack.Undo();
            Assert.That(images.MaskImage(RoomAreaMaskType.Hotspots).Indices, Is.EqualTo(start));
            Assert.That(_room.Modified, Is.True, "an undo marks the room");
            stack.Redo();
            Assert.That(images.MaskImage(RoomAreaMaskType.Hotspots).Indices, Is.EqualTo(drawn));
        }

        [Test]
        public void ASaveWritesTheChangedMaskAndNoOther()
        {
            WriteMaskFile(RoomAreaMaskType.Hotspots, 0);
            WriteMaskFile(RoomAreaMaskType.WalkableAreas, 1);
            WriteMaskFile(RoomAreaMaskType.WalkBehinds, 2);
            Dictionary<string, byte[]> before = Files();
            var stack = new CommandStack();
            stack.Execute(Draw(RoomAreaMaskType.Hotspots, new System.Drawing.Rectangle(0, 0, 2, 2), 3));

            Assert.That(Files().Keys.Where(f => !before[f].SequenceEqual(File.ReadAllBytes(f))), Is.Empty, "a command changes no file");
            Assert.That(Save(), Is.True);

            PaletteImage written = PaletteImage.Read(MaskFile(RoomAreaMaskType.Hotspots));
            Assert.That(written.Indices, Is.EqualTo(RoomImages.Of(_game, _room).MaskImage(RoomAreaMaskType.Hotspots).Indices));
            Assert.That(written.Indices.Count(i => i == 3), Is.EqualTo(4));
            Assert.That(written.Palette, Is.EqualTo(_game.Palette.Select(e => System.Drawing.Color.FromArgb(255, e.Color)).ToArray()),
                "the game's palette, opaque");
            Assert.That(written.Transparency, Is.Null);
            foreach (RoomAreaMaskType other in new[] { RoomAreaMaskType.WalkableAreas, RoomAreaMaskType.WalkBehinds })
            {
                Assert.That(File.ReadAllBytes(MaskFile(other)), Is.EqualTo(before[Path.Combine(_testDir, MaskFile(other))]), other.ToString());
            }
            Assert.That(File.Exists(MaskFile(RoomAreaMaskType.Regions)), Is.False, "a mask that no command changed is never written");
            Assert.That(_room.Modified, Is.False);
            Assert.That(RoomImages.Of(_game, _room).ChangedFiles, Is.Empty);

            // Undo after the save, save again: the file holds the old indices
            stack.Undo();
            Assert.That(Save(), Is.True);
            Assert.That(PaletteImage.Read(MaskFile(RoomAreaMaskType.Hotspots)).Indices.All(i => i == 0), Is.True);
        }

        // A room modified for another reason writes its data.xml and no mask; a mask changed by a command whose room's
        // folder is gone: the folder is made again
        [Test]
        public void ASaveWritesNoMaskForAnotherChangeAndMakesTheFolder()
        {
            _room.Description = "Changed";
            _room.Modified = true;
            Assert.That(Save(), Is.True);
            Assert.That(Directory.GetFiles(_room.Directory).Select(Path.GetFileName), Is.EqualTo(new[] { "data.xml" }));

            new CommandStack().Execute(Draw(RoomAreaMaskType.WalkBehinds, new System.Drawing.Rectangle(5, 5, 1, 1), 1));
            Directory.Delete(_room.Directory, true);
            Assert.That(Save(), Is.True);
            Assert.That(Directory.GetFiles(_room.Directory).Select(Path.GetFileName), Is.EquivalentTo(new[] { "data.xml", "walkbehinds.png" }));
            Assert.That(PaletteImage.Read(MaskFile(RoomAreaMaskType.WalkBehinds)).Indices[5 * 640 + 5], Is.EqualTo(1));
        }

        [Test]
        public void AFailedWriteLeavesTheRoomModifiedAndTheMarks()
        {
            WriteMaskFile(RoomAreaMaskType.Hotspots, 0);
            byte[] old = File.ReadAllBytes(MaskFile(RoomAreaMaskType.Hotspots));
            File.SetAttributes(MaskFile(RoomAreaMaskType.Hotspots), FileAttributes.ReadOnly);
            new CommandStack().Execute(Draw(RoomAreaMaskType.Hotspots, new System.Drawing.Rectangle(0, 0, 1, 1), 2));
            var host = new TestProject.SaveHost();

            Assert.That(Save(host), Is.False);
            Assert.That(host.Messages, Is.Not.Empty, "the read-only file is reported");
            Assert.That(_room.Modified, Is.True);
            Assert.That(RoomImages.Of(_game, _room).MaskChanged(RoomAreaMaskType.Hotspots), Is.True);
            Assert.That(File.ReadAllBytes(MaskFile(RoomAreaMaskType.Hotspots)), Is.EqualTo(old));

            // A write that fails (a folder where the file would be)
            File.SetAttributes(MaskFile(RoomAreaMaskType.Hotspots), FileAttributes.Normal);
            File.Delete(MaskFile(RoomAreaMaskType.Hotspots));
            Directory.CreateDirectory(MaskFile(RoomAreaMaskType.Hotspots));
            host = new TestProject.SaveHost();
            Assert.That(Save(host), Is.False);
            Assert.That(host.Messages.Single(), Does.Contain("Room 1 was not saved"));
            Assert.That(_room.Modified, Is.True);
            Assert.That(RoomImages.Of(_game, _room).MaskChanged(RoomAreaMaskType.Hotspots), Is.True);

            Directory.Delete(MaskFile(RoomAreaMaskType.Hotspots));
            Assert.That(Save(), Is.True);
            Assert.That(PaletteImage.Read(MaskFile(RoomAreaMaskType.Hotspots)).Indices[0], Is.EqualTo(2));
        }

        [Test]
        public void AfterDoAndUndoTheRoomAndItsMarksAreClearedAndASaveWritesNothing()
        {
            WriteMaskFile(RoomAreaMaskType.Regions, 1);
            Dictionary<string, byte[]> before = Files();
            var stack = new CommandStack();
            stack.Execute(Draw(RoomAreaMaskType.Regions, new System.Drawing.Rectangle(3, 4, 10, 10), 5));
            stack.Undo();
            RoomImages images = RoomImages.Of(_game, _room);
            Assert.That(images.MaskChanged(RoomAreaMaskType.Regions), Is.True, "the undo marks it");

            Assert.That(ProjectRooms.ClearModifiedWhereCurrent(_game, stack, r => false), Is.EqualTo(new[] { 1 }));
            Assert.That(_room.Modified, Is.False);
            Assert.That(images.MaskChanged(RoomAreaMaskType.Regions), Is.False);
            Assert.That(Save(), Is.True);
            Dictionary<string, byte[]> after = Files();
            Assert.That(after.Keys, Is.EquivalentTo(before.Keys));
            Assert.That(after.Keys.Where(f => !after[f].SequenceEqual(before[f])), Is.Empty);

            // Done again, the room is unsaved: nothing is cleared
            stack.Redo();
            Assert.That(ProjectRooms.ClearModifiedWhereCurrent(_game, stack, r => false), Is.Empty);
            Assert.That(images.MaskChanged(RoomAreaMaskType.Regions), Is.True);
        }

        [Test]
        public void AnUndoIsRefusedWhenTheMaskChangedSince()
        {
            var stack = new CommandStack();
            stack.Execute(Draw(RoomAreaMaskType.Hotspots, new System.Drawing.Rectangle(0, 0, 3, 1), 7));
            PaletteImage mask = RoomImages.Of(_game, _room).MaskImage(RoomAreaMaskType.Hotspots);
            mask.Indices[1] = 9;

            Assert.That(Assert.Throws<AGSEditorException>(stack.Undo).Message, Does.Contain("is refused, and nothing was changed"));
            Assert.That(mask.Indices.Take(3), Is.EqualTo(new byte[] { 7, 9, 7 }));
            Assert.That(stack.CanUndo, Is.True, "the history stays");
        }

        [Test]
        public void AnUndoOfARoomNoLongerHeldCutsTheHistory()
        {
            var stack = new CommandStack();
            stack.Execute(Draw(RoomAreaMaskType.Hotspots, new System.Drawing.Rectangle(0, 0, 3, 1), 7));
            ProjectRooms.Drop(_game, 1);

            AGSEditorException error = Assert.Throws<AGSEditorException>(stack.Undo);
            Assert.That(error.Message, Does.Contain("room 1 is no longer held").And.Contain(CommandStack.HISTORY_CUT));
            Assert.That(stack.CanUndo, Is.False);
        }

        // A mask that is no palette PNG: no command is made, and the text names the file
        [Test]
        public void AMaskThatIsNoPalettePngTakesNoCommand()
        {
            File.WriteAllText(MaskFile(RoomAreaMaskType.Hotspots), "not a picture");
            RoomImages images = RoomImages.Of(_game, _room);
            Assert.That(images.MaskImage(RoomAreaMaskType.Hotspots), Is.Null);

            AGSEditorException error = Assert.Throws<AGSEditorException>(() =>
                MaskChangeCommand.Between(_game, _room, RoomAreaMaskType.Hotspots, new byte[0], new byte[0], null, "Draw"));
            Assert.That(error.Message, Does.Contain(MaskFile(RoomAreaMaskType.Hotspots)));
        }
    }
}
