using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using AGS.Editor.Components;
using AGS.Editor.Panes.Room;
using AGS.Editor.ViewModels;
using AGS.Editor.Views;
using AGS.Types;
using Avalonia.Headless.NUnit;
using Avalonia.Input;
using NUnit.Framework;
using Color = System.Drawing.Color;
using Point = System.Drawing.Point;

namespace AGS.Editor
{
    /// <summary>
    /// The program's room editor through the room document's pointer and key calls (as the picture makes them, in
    /// room coordinates) on the sample's room 1 (640 by 400, mask resolution 2) with a background and a hotspot mask:
    /// each area tool's stroke with undo, redo and a save, the painted pixel in the rendered frame; a baseline dragged;
    /// an object dragged, moved by a key, made at a point and deleted; an edge dragged to and past its limit; the
    /// refusals of a locked layer and a locked area as the status line; the design data written at a save and a close
    /// and read again, a broken file; backgrounds imported, added, deleted, of another size, in an 8-bit game; the mask
    /// resolution in the grid; a room made from the tree, saved, deleted and undone; a command and its undo leave the
    /// room unmodified.
    /// </summary>
    public partial class ProjectViewsTests
    {
        private static Point P(int x, int y)
        {
            return new Point(x, y);
        }

        // Room 1 open with its images, the window shown
        private RoomDocumentViewModel OpenRoomOne()
        {
            WriteRoomImages();
            Show();
            RoomDocumentViewModel document = Model.OpenRoom(1);
            ViewOf(document);
            return document;
        }

        private static void Click(RoomDocumentViewModel document, Point at, Point to, MouseButton button = MouseButton.Left)
        {
            document.PointerPressed(at, button, KeyModifiers.None);
            document.PointerMoved(to);
            document.PointerReleased(to, button);
        }

        private string RoomFile(string name)
        {
            return Path.Combine(_projectDir, "Rooms", "1", name);
        }

        [AvaloniaTest]
        public void EachAreaToolDrawsOneCommandThatUndoRedoAndASaveFollow()
        {
            RoomDocumentViewModel document = OpenRoomOne();
            document.MaskTransparency = 0;
            document.SelectedNode = document.LayerTree.Find("Hotspots/0002");
            PaletteImage mask = document.Images.MaskImage(RoomAreaMaskType.Hotspots);
            Func<int, int, byte> at = (x, y) => mask.Indices[(y / 2) * mask.Width + x / 2];

            // a rectangle: its preview while dragged, nothing written before the release
            document.Tool = AreaDrawMode.Rectangle;
            document.PointerPressed(P(300, 200), MouseButton.Left, KeyModifiers.None);
            document.PointerMoved(P(340, 240));
            Assert.That(document.StrokePreview, Is.Not.Null);
            Assert.That(at(320, 220), Is.EqualTo(0));
            document.PointerReleased(P(340, 240), MouseButton.Left);
            Assert.That(at(320, 220), Is.EqualTo(2));
            Assert.That(Model.UndoText, Does.Contain("Draw on hotspots of room 1"));
            Assert.That(PixelOfRoom(ViewOf(document).Picture, 320, 220).ToArgb(), Is.EqualTo(document.Game.Palette[2].Color.ToArgb()),
                "the painted area in the mask's color");
            Model.Undo();
            Assert.That(at(320, 220), Is.EqualTo(0));
            Model.Redo();
            Assert.That(at(320, 220), Is.EqualTo(2));

            // freehand, a line, a fill of area 1 with area 2, an erase with the right button
            document.Tool = AreaDrawMode.Freehand;
            Click(document, P(10, 300), P(60, 300));
            Assert.That(at(40, 300), Is.EqualTo(2));
            document.Tool = AreaDrawMode.Line;
            Click(document, P(10, 350), P(100, 350));
            Assert.That(at(90, 350), Is.EqualTo(2));
            document.Tool = AreaDrawMode.Fill;
            Click(document, P(HotspotInRoom.X + 10, HotspotInRoom.Y + 10), P(HotspotInRoom.X + 10, HotspotInRoom.Y + 10));
            Assert.That(at(HotspotInRoom.Right - 4, HotspotInRoom.Bottom - 4), Is.EqualTo(2));
            document.Tool = AreaDrawMode.Rectangle;
            Click(document, P(300, 200), P(340, 240), MouseButton.Right);
            Assert.That(at(320, 220), Is.EqualTo(0));
            Assert.That(Model.UndoText, Does.Contain("Erase on hotspots"));

            Assert.That(Model.Save(), Is.True);
            Assert.That(PaletteImage.Read(RoomFile("hotspots.png")).Indices, Is.EqualTo(mask.Indices));
            Assert.That(document.Room.Modified, Is.False);
        }

        [AvaloniaTest]
        public void SelectPicksTheAreaAndEscapeCancelsAStroke()
        {
            RoomDocumentViewModel document = OpenRoomOne();
            document.SelectedNode = document.LayerTree.Find("Hotspots");
            document.Tool = AreaDrawMode.Select;
            Click(document, P(HotspotInRoom.X + 4, HotspotInRoom.Y + 4), P(HotspotInRoom.X + 4, HotspotInRoom.Y + 4));
            Assert.That(document.SelectedNode, Is.SameAs(document.LayerTree.Find("Hotspots/0001")));
            Click(document, P(5, 5), P(5, 5));
            Assert.That(document.SelectedNode, Is.SameAs(document.LayerTree.Find("Hotspots/0000")), "no area: the eraser");
            Assert.That(document.MenuAt(P(5, 5)).Select(e => e.Header), Is.EqualTo(new[] { RoomDocumentViewModel.COPY_MOUSE_COORDINATES }));

            // Ctrl with a drawing tool picks too
            document.Tool = AreaDrawMode.Freehand;
            Assert.That(document.MenuAt(P(5, 5)), Is.Empty, "the right button erases: no menu after it");
            document.PointerPressed(P(HotspotInRoom.X + 4, HotspotInRoom.Y + 4), MouseButton.Left, KeyModifiers.Control);
            Assert.That(document.SelectedNode, Is.SameAs(document.LayerTree.Find("Hotspots/0001")));

            byte[] before = (byte[])document.Images.MaskImage(RoomAreaMaskType.Hotspots).Indices.Clone();
            document.PointerPressed(P(400, 300), MouseButton.Left, KeyModifiers.None);
            document.PointerMoved(P(450, 300));
            Assert.That(document.KeyPressed(Key.Escape, KeyModifiers.None), Is.True);
            document.PointerReleased(P(450, 300), MouseButton.Left);
            Assert.That(document.Images.MaskImage(RoomAreaMaskType.Hotspots).Indices, Is.EqualTo(before));
            Assert.That(Model.Project.Changes.CanUndo, Is.False);
        }

        [AvaloniaTest]
        public void ALockedLayerOrAreaRefusesWithTheStatusLine()
        {
            RoomDocumentViewModel document = OpenRoomOne();
            document.Tool = AreaDrawMode.Rectangle;
            document.SelectedNode = document.LayerTree.Find("Hotspots/0002");
            Assert.That(document.SetLocked(document.LayerTree.Find("Hotspots"), true), Is.True);
            Click(document, P(300, 200), P(340, 240));
            Assert.That(document.StatusText, Is.EqualTo("Hotspots are locked."));
            Assert.That(ViewOf(document).StatusLine.Text, Is.EqualTo(document.StatusText));

            document.SetLocked(document.LayerTree.Find("Hotspots"), false);
            document.SetLocked(document.LayerTree.Find("Hotspots/0002"), true);
            Click(document, P(300, 200), P(340, 240));
            Assert.That(document.StatusText, Does.EndWith("is locked."));
            Click(document, P(300, 200), P(340, 240), MouseButton.Right);
            Assert.That(document.StatusText, Does.EndWith("is locked."), "an erase while the selected area is locked");
            Assert.That(Model.Project.Changes.CanUndo, Is.False);
            Assert.That(_dialogs.Shown, Is.Empty, "no message box");

            document.PointerMoved(P(12, 34));
            Assert.That(document.PointerText, Is.EqualTo("12, 34"));
            document.PointerMoved(P(700, 34));
            Assert.That(document.PointerText, Is.EqualTo("?"));
        }

        [AvaloniaTest]
        public void ABaselineIsDraggedAsOneCommand()
        {
            RoomDocumentViewModel document = OpenRoomOne();
            Room room = document.Room;
            room.WalkBehinds[1].Baseline = 100;
            document.SelectedNode = document.LayerTree.Find("WalkBehinds/0001");
            Assert.That(document.ShownBaseline, Is.EqualTo(100));
            Click(document, P(50, 100), P(50, 180));
            Assert.That(room.WalkBehinds[1].Baseline, Is.EqualTo(180));
            Click(document, P(50, 180), P(50, 900));
            Assert.That(room.WalkBehinds[1].Baseline, Is.EqualTo(399), "kept in the room");
            Model.Undo();
            Assert.That(room.WalkBehinds[1].Baseline, Is.EqualTo(180));
        }

        [AvaloniaTest]
        public void AnObjectIsDraggedMovedByAKeyMadeAtAPointAndDeleted()
        {
            RoomDocumentViewModel document = OpenRoomOne();
            Game game = document.Game;
            Room room = document.Room;
            RoomObject door = room.Objects[0];
            Sprite sprite = game.RootSpriteFolder.GetAllSpritesFromAllSubFolders().First(s => s.Width > 0 && s.Height > 0);
            door.Image = sprite.Number;
            door.StartX = 200;
            door.StartY = 300;
            document.SelectedNode = document.LayerTree.Find("Objects");
            System.Drawing.Rectangle bounds = RoomItemBounds.Of(game, door);
            Point inside = P(bounds.X + bounds.Width / 2, bounds.Y + bounds.Height / 2);

            document.PointerPressed(inside, MouseButton.Left, KeyModifiers.None);
            document.PointerMoved(P(inside.X + 10, inside.Y + 5));
            Assert.That(document.Outlines().Single(o => o.ItemID == "0000").Bounds.X, Is.EqualTo(bounds.X + 10), "shown at the pointer");
            Assert.That(door.StartX, Is.EqualTo(200), "nothing written during the drag");
            document.PointerReleased(P(inside.X + 10, inside.Y + 5), MouseButton.Left);
            Assert.That(new[] { door.StartX, door.StartY }, Is.EqualTo(new[] { 210, 305 }));
            Assert.That(document.SelectedNode, Is.SameAs(document.LayerTree.Find("Objects/0000")));
            Assert.That(document.Outlines().Single(o => o.ItemID == "0000").Selected, Is.True);

            Assert.That(document.KeyPressed(Key.Right, KeyModifiers.None), Is.True);
            Assert.That(door.StartX, Is.EqualTo(211));

            // the menu: a new object at the point, the door's coordinates
            IReadOnlyList<TreeMenuEntry> menu = document.MenuAt(P(50, 60));
            Assert.That(menu.Where(e => !e.IsSeparator).Select(e => e.Header), Is.EqualTo(new[]
            {
                RoomDocumentViewModel.PLACE_NEW_OBJECT, RoomDocumentViewModel.DELETE_OBJECT, RoomDocumentViewModel.COPY_OBJECT_COORDINATES,
                RoomDocumentViewModel.COPY_MOUSE_COORDINATES,
            }));
            menu.Single(e => e.Header == RoomDocumentViewModel.COPY_OBJECT_COORDINATES).Run();
            Assert.That(_dialogs.Clipboard.Last(), Is.EqualTo("211, 305"));
            int count = room.Objects.Count;
            menu.Single(e => e.Header == RoomDocumentViewModel.PLACE_NEW_OBJECT).Run();
            Assert.That(room.Objects.Count, Is.EqualTo(count + 1));
            Assert.That(new[] { room.Objects.Last().StartX, room.Objects.Last().StartY }, Is.EqualTo(new[] { 50, 60 }));

            // Del deletes the selected door without a question; undo puts it back
            document.SelectedNode = document.LayerTree.Find("Objects/0000");
            Assert.That(document.KeyPressed(Key.Delete, KeyModifiers.None), Is.True);
            Assert.That(room.Objects, Does.Not.Contain(door));
            Assert.That(_dialogs.Shown, Is.Empty);
            Model.Undo();
            Assert.That(room.Objects[0], Is.SameAs(door));

            // a locked object is selected and not moved
            document.SetLocked(document.LayerTree.Find("Objects/0000"), true);
            Click(document, P(inside.X + 11, inside.Y + 5), P(inside.X + 40, inside.Y + 40));
            Assert.That(door.StartX, Is.EqualTo(211));
            Assert.That(document.StatusText, Does.EndWith("is locked."));
        }

        [AvaloniaTest]
        public void AnEdgeIsDraggedWithinItsLimitsAndMovedByAKey()
        {
            RoomDocumentViewModel document = OpenRoomOne();
            Room room = document.Room;
            room.LeftEdgeX = 20;
            room.RightEdgeX = 600;
            document.SelectedNode = document.LayerTree.Find("Edges");
            Click(document, P(21, 100), P(80, 100));
            Assert.That(room.LeftEdgeX, Is.EqualTo(80));
            Click(document, P(80, 100), P(900, 100));
            Assert.That(room.LeftEdgeX, Is.EqualTo(599), "past the right edge: the right edge less one");
            Assert.That(document.KeyPressed(Key.Left, KeyModifiers.None), Is.True);
            Assert.That(room.LeftEdgeX, Is.EqualTo(598));
            Model.Undo();
            Model.Undo();
            Model.Undo();
            Assert.That(room.LeftEdgeX, Is.EqualTo(20));
        }

        // A command and its undo leave the room unmodified (AfterCommand clears it): a save writes nothing of it
        [AvaloniaTest]
        public void ACommandAndItsUndoLeaveTheRoomUnmodified()
        {
            RoomDocumentViewModel document = OpenRoomOne();
            document.SelectedNode = document.LayerTree.Find("Hotspots/0002");
            document.Tool = AreaDrawMode.Rectangle;
            Click(document, P(300, 200), P(340, 240));
            Assert.That(document.Room.Modified, Is.True);
            Model.Undo();
            Assert.That(document.Room.Modified, Is.False);
            Assert.That(document.Images.ChangedFiles, Is.Empty);
            Dictionary<string, string> before = FilesWithHashes(Path.Combine(_projectDir, "Rooms"));
            Assert.That(Model.Save(), Is.True);
            Dictionary<string, string> after = FilesWithHashes(Path.Combine(_projectDir, "Rooms"));
            after.Remove("1/room1.crm.user");
            Assert.That(after, Is.EqualTo(before));
        }

        [AvaloniaTest]
        public void TheDesignDataIsWrittenAtASaveAndAtACloseAndReadAgain()
        {
            RoomDocumentViewModel document = OpenRoomOne();
            document.SetVisible(document.LayerTree.Find("Objects"), true);
            document.SetLocked(document.LayerTree.Find("Objects/0001"), true);
            document.SetVisible(document.LayerTree.Find("Objects/0000"), false);
            document.SelectedNode = document.LayerTree.Find("Hotspots/0001");
            Assert.That(document.DesignModified, Is.True);
            Assert.That(document.Room.Modified, Is.False, "the design is no change of the room");
            Assert.That(Model.Save(), Is.True);
            Assert.That(File.Exists(RoomFile("room1.crm.user")), Is.True);
            Assert.That(document.DesignModified, Is.False);

            // a close writes a change without a question
            document.SetLocked(document.LayerTree.Find("Edges"), true);
            Model.CloseDocument(document);
            Assert.That(_dialogs.Shown, Is.Empty);
            RoomDocumentViewModel again = Model.OpenRoom(1);
            Assert.That(again, Is.Not.SameAs(document));
            Assert.That(again.LayerTree.IsLocked(again.LayerTree.Find("Objects/0001")), Is.True);
            Assert.That(again.LayerTree.IsVisible(again.LayerTree.Find("Objects/0000")), Is.False);
            Assert.That(again.LayerTree.IsLocked(again.LayerTree.Find("Edges")), Is.True);
            Assert.That(again.SelectedNode, Is.SameAs(again.LayerTree.Find("Hotspots/0001")));
            Assert.That(again.HasDesignWarning, Is.False);
            Assert.That(again.DesignModified, Is.False);

            // a broken file: the warning and the defaults
            Model.CloseDocument(again);
            File.WriteAllText(RoomFile("room1.crm.user"), "not XML");
            RoomDocumentViewModel broken = Model.OpenRoom(1);
            Assert.That(broken.DesignWarning, Does.StartWith(RoomDesignData.READ_FAILED));
            Assert.That(broken.LayerTree.IsLocked(broken.LayerTree.Find("Edges")), Is.False);
        }

        // A picture file of one color, 640 by 400 unless said
        private string TrueColorFile(string name, byte red, int width = 640, int height = 400)
        {
            byte[] rgba = new byte[width * height * 4];
            for (int i = 0; i < rgba.Length; i += 4)
            {
                rgba[i] = red;
                rgba[i + 3] = 255;
            }
            string file = Path.Combine(_projectDir, name);
            TrueColorPng.Write(file, width, height, rgba);
            return file;
        }

        [AvaloniaTest]
        public void BackgroundsAreImportedAddedAndDeleted()
        {
            RoomDocumentViewModel document = OpenRoomOne();
            Room room = document.Room;
            Assert.That(document.BackgroundNames, Is.EqualTo(new[] { RoomDocumentViewModel.MAIN_BACKGROUND, "Background 1" }));

            _dialogs.FilesAnswer = new[] { TrueColorFile("red.png", 200) };
            document.ImportBackground().GetAwaiter().GetResult();
            Assert.That(document.Images.BackgroundBytes(0), Is.Not.Null);
            Assert.That(PixelOfRoom(ViewOf(document).Picture, 10, 10).ToArgb(), Is.EqualTo(Color.FromArgb(200, 0, 0).ToArgb()));

            _dialogs.FilesAnswer = new[] { TrueColorFile("green.png", 50) };
            document.AddBackground().GetAwaiter().GetResult();
            Assert.That(room.BackgroundCount, Is.EqualTo(3));
            Assert.That(document.BackgroundNumber, Is.EqualTo(2));
            Assert.That(document.CanDeleteBackground, Is.True);
            document.DeleteBackground();
            Assert.That(room.BackgroundCount, Is.EqualTo(2));
            Assert.That(document.BackgroundNames.Count, Is.EqualTo(2));
            Model.Undo();
            Assert.That(room.BackgroundCount, Is.EqualTo(3));
            Assert.That(Model.Save(), Is.True);
            Assert.That(File.Exists(RoomFile("background2.png")), Is.True);

            _dialogs.SaveAnswer = Path.Combine(_projectDir, "exported.png");
            document.BackgroundNumber = 0;
            document.ExportBackground().GetAwaiter().GetResult();
            Assert.That(File.ReadAllBytes(_dialogs.SaveAnswer), Is.EqualTo(File.ReadAllBytes(RoomFile("background0.png"))));

            // another size: the masks' question (scale), the other backgrounds deleted
            _dialogs.FilesAnswer = new[] { TrueColorFile("small.png", 90, 320, 200) };
            _dialogs.Answer = RoomDocumentViewModel.SCALE_MASKS;
            document.ImportBackground().GetAwaiter().GetResult();
            Assert.That(new[] { room.Width, room.Height, room.BackgroundCount }, Is.EqualTo(new[] { 320, 200, 1 }));
            Assert.That(_dialogs.Shown.Last(), Does.Contain("other backgrounds are deleted"));
            Assert.That(document.Images.MaskImage(RoomAreaMaskType.Hotspots).Width, Is.EqualTo(160));
            _dialogs.Answer = RoomDocumentViewModel.CANCEL;
            _dialogs.FilesAnswer = new[] { TrueColorFile("big.png", 90, 800, 600) };
            document.ImportBackground().GetAwaiter().GetResult();
            Assert.That(room.Width, Is.EqualTo(320), "Cancel");
            Model.Undo();
            Assert.That(new[] { room.Width, room.BackgroundCount }, Is.EqualTo(new[] { 640, 3 }));
        }

        // The sample is a true color game: the test makes its game an 8-bit one, which takes a palette PNG only
        [AvaloniaTest]
        public void AnEightBitGameTakesAPalettePngOnly()
        {
            RoomDocumentViewModel document = OpenRoomOne();
            document.Game.Settings.ColorDepth = GameColorDepth.Palette;
            _dialogs.FilesAnswer = new[] { TrueColorFile("red.png", 200) };
            Assert.That(document.ImportBackground().GetAwaiter().GetResult(), Is.False);
            Assert.That(document.StatusText, Does.Contain("8-bit PNG"));

            string palette = Path.Combine(_projectDir, "palette.png");
            File.WriteAllBytes(palette, PngFiles.Palette(640, 400, 8, Enumerable.Repeat((byte)3, 640 * 400).ToArray(), PngFiles.Colors(256), null, 0));
            _dialogs.FilesAnswer = new[] { palette };
            Assert.That(document.ImportBackground().GetAwaiter().GetResult(), Is.True);
            Assert.That(document.Room.ColorDepth, Is.EqualTo(8));
        }

        [AvaloniaTest]
        public void TheMaskResolutionIsChangedInTheGridAndUndone()
        {
            RoomDocumentViewModel document = OpenRoomOne();
            document.SelectedNode = document.LayerTree.Root;
            Settle();
            PropertyRowViewModel row = Model.Properties.FindRow("MaskResolution");
            Assert.That(row.IsReadOnly, Is.False);
            row.Commit("1:1");
            Settle();
            Assert.That(document.Room.MaskResolution, Is.EqualTo(1));
            Assert.That(document.Images.MaskImage(RoomAreaMaskType.Hotspots).Width, Is.EqualTo(640));
            Assert.That(_dialogs.Shown, Is.Empty, "a finer resolution asks nothing");
            Model.Undo();
            Assert.That(document.Room.MaskResolution, Is.EqualTo(2));

            Model.Properties.FindRow("MaskResolution").Commit("1:4");
            Settle();
            Assert.That(_dialogs.Shown.Last(), Is.EqualTo(MainWindowViewModel.COARSER_MASKS_QUESTION));
            Assert.That(document.Room.MaskResolution, Is.EqualTo(4));
        }

        [AvaloniaTest]
        public void ARoomMadeFromTheTreeIsSavedDeletedAndUndone()
        {
            Show();
            int number = RoomList.FirstFreeNumber(Model.Project.Game);
            _dialogs.PromptAnswer = "42";
            TreeNewEntry entry = ProjectTreeCommands.NewEntries(Model.Project.Game, Node("Rooms")).Single();
            Assert.That(entry.Label, Is.EqualTo("New room"));
            RoomDocumentViewModel document = Model.NewRoomInTree(entry).GetAwaiter().GetResult();
            Assert.That(_dialogs.Shown.Last(), Is.EqualTo(MainWindowViewModel.NEW_ROOM_NUMBER));
            Assert.That(document.Number, Is.EqualTo(42));
            Assert.That(Model.ActiveDocument, Is.SameAs(document));
            Assert.That(Model.Save(), Is.True);
            Assert.That(Directory.GetFiles(Path.Combine(_projectDir, "Rooms", "42")).Select(Path.GetFileName).OrderBy(f => f),
                Is.EqualTo(new[] { "background0.png", "data.xml", "hotspots.png", "regions.png", "room42.asc", "walkableareas.png", "walkbehinds.png" }));

            Assert.That(Model.DeleteTreeNodes(new[] { Node("Rooms").Children.Single(n => n.Item is IRoom room && room.Number == 42) }), Is.True);
            Assert.That(Model.Documents, Does.Not.Contain(document));
            Model.Undo();
            Assert.That(Model.Project.Game.FindRoomByID(42), Is.Not.Null);
            Assert.That(Model.Documents, Does.Not.Contain(document), "an undo opens nothing");
            Assert.That(number, Is.Not.EqualTo(42));
        }

        // Not run unless AGS_KEEP_ROOM_PROJECT names a folder: a room made in a copy of the project of AGS_TEST_PROJECT
        // (else the sample), its four masks painted, two objects placed, its edges moved, a walk-behind's baseline set,
        // a second background added, saved, and the project left in that folder for a build and a run of the engine
        [AvaloniaTest]
        public void AnEditedRoomIsKeptForABuild()
        {
            string keep = Environment.GetEnvironmentVariable("AGS_KEEP_ROOM_PROJECT");
            if (string.IsNullOrEmpty(keep))
            {
                Assert.Ignore("AGS_KEEP_ROOM_PROJECT names no folder");
            }
            string source = Environment.GetEnvironmentVariable("AGS_TEST_PROJECT");
            if (!string.IsNullOrEmpty(source))
            {
                Directory.Delete(_projectDir, true);
                foreach (string file in Directory.GetFiles(source, "*", SearchOption.AllDirectories))
                {
                    string copy = Path.Combine(_projectDir, file.Substring(source.Length + 1));
                    Directory.CreateDirectory(Path.GetDirectoryName(copy));
                    File.Copy(file, copy);
                }
            }
            Show();
            Game game = Model.Project.Game;
            _dialogs.PromptAnswer = RoomList.FirstFreeNumber(game).ToString();
            RoomDocumentViewModel document = Model.NewRoomInTree(ProjectTreeCommands.NewEntries(game, Node("Rooms")).Single()).GetAwaiter().GetResult();
            Room room = document.Room;
            int w = room.Width, h = room.Height;
            foreach (string layer in new[] { "Hotspots", "WalkableAreas", "WalkBehinds", "Regions" })
            {
                document.SelectedNode = document.LayerTree.Find(layer + "/0001");
                document.Tool = AreaDrawMode.Rectangle;
                Click(document, P(w / 8, h / 2), P(w / 2, h - 2));
            }
            document.SelectedNode = document.LayerTree.Find("WalkBehinds/0001");
            room.WalkBehinds[1].Baseline = 0;
            Click(document, P(5, 0), P(5, h * 3 / 4));
            document.SelectedNode = document.LayerTree.Find("Objects");
            document.MenuAt(P(w / 4, h / 2)).Single(e => e.Header == RoomDocumentViewModel.PLACE_NEW_OBJECT).Run();
            document.MenuAt(P(w * 3 / 4, h / 2)).Single(e => e.Header == RoomDocumentViewModel.PLACE_NEW_OBJECT).Run();
            document.SelectedNode = document.LayerTree.Find("Edges");
            Click(document, P(0, h / 2), P(w / 10, h / 2));
            Click(document, P(w - 1, h / 2), P(w - w / 10, h / 2));
            _dialogs.FilesAnswer = new[] { TrueColorFile("second.png", 120, w, h) };
            if (game.Settings.ColorDepth != GameColorDepth.Palette)
            {
                document.AddBackground().GetAwaiter().GetResult();
            }
            Assert.That(Model.Save(), Is.True);
            Model.Dispose();
            Directory.SetCurrentDirectory(_oldDirectory);
            if (Directory.Exists(keep))
            {
                Directory.Delete(keep, true);
            }
            foreach (string file in Directory.GetFiles(_projectDir, "*", SearchOption.AllDirectories))
            {
                string copy = Path.Combine(keep, file.Substring(_projectDir.Length + 1));
                Directory.CreateDirectory(Path.GetDirectoryName(copy));
                File.Copy(file, copy);
            }
            TestContext.Progress.WriteLine("room " + room.Number + " kept in " + keep);
        }
    }
}
