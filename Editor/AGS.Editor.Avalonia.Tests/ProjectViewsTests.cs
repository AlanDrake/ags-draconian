using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using AGS.Editor.Panes.Room;
using AGS.Editor.ViewModels;
using AGS.Editor.Views;
using AGS.Types;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Headless;
using Avalonia.Headless.NUnit;
using Avalonia.LogicalTree;
using Avalonia.Media.Imaging;
using Avalonia.Platform;
using Avalonia.Threading;
using Avalonia.VisualTree;
using NUnit.Framework;

namespace AGS.Editor
{
    /// <summary>
    /// The project tree and the room document, without a display, on a copy of the sample project
    /// (Tools/test/data) with a room 2 made from its room 1, and in some tests images of room 1 (the sample has
    /// none): the tree shows the nodes of ProjectTreeNodes; "Edit room" opens a document, a second time brings
    /// it to the front, closing its tab takes it out; the room's picture has the room's size; a pixel of a
    /// hotspot has the mask's color with the hotspot layer shown and the background's without; a mask command and
    /// its undo show in the picture and the layer tree; a hidden item is not drawn; opening and closing a room
    /// changes no file of the project but the room's design data (room1.crm.user).
    /// </summary>
    [TestFixture]
    public partial class ProjectViewsTests
    {
        // A hotspot drawn in the room's mask (MaskResolution 2: half the room's size), and the background's color
        private static readonly Rectangle HotspotInRoom = new Rectangle(80, 60, 100, 50);
        private static readonly Color BackgroundColor = Color.FromArgb(10, 200, 30);

        private string _oldDirectory;
        private string _projectDir;
        private string _gameFile;
        private MainWindow _window;

        [SetUp]
        public void SetUp()
        {
            _oldDirectory = Directory.GetCurrentDirectory();
            _projectDir = Path.Combine(Path.GetTempPath(), "ags-avalonia-views-" + Path.GetRandomFileName());
            string source = Path.GetDirectoryName(ProjectSamples.FindFile(ProjectSamples.GameFile));
            foreach (string file in Directory.GetFiles(source, "*", SearchOption.AllDirectories))
            {
                string copy = Path.Combine(_projectDir, file.Substring(source.Length + 1));
                Directory.CreateDirectory(Path.GetDirectoryName(copy));
                File.Copy(file, copy);
            }
            string room2 = Path.Combine(_projectDir, "Rooms", "2", "data.xml");
            Directory.CreateDirectory(Path.GetDirectoryName(room2));
            File.WriteAllText(room2, File.ReadAllText(Path.Combine(_projectDir, "Rooms", "1", "data.xml"))
                .Replace("<Number>1</Number>", "<Number>2</Number>"));
            _gameFile = Path.Combine(_projectDir, ProjectFormat.GAME_FILE_NAME);
        }

        [TearDown]
        public void TearDown()
        {
            if (_window != null)
            {
                _window.Close();
                _window = null;
            }
            Directory.SetCurrentDirectory(_oldDirectory);
            DeleteFolder(_projectDir);
            ProjectSamples.ResetSharedState();
        }

        // Deletes the project's copy; a file that a process just ended still holds for a moment (the stand-in tool of a
        // build: agsbuild.exe) is tried again for a while
        private static void DeleteFolder(string folder)
        {
            for (int attempt = 0; ; ++attempt)
            {
                try
                {
                    Directory.Delete(folder, true);
                    return;
                }
                catch (Exception ex) when ((ex is IOException || ex is UnauthorizedAccessException) && attempt < 50)
                {
                    System.Threading.Thread.Sleep(100);
                }
            }
        }

        // The window on the project, its messages recorded
        private MainWindow Show()
        {
            MainWindowViewModel model = MainWindowViewModel.ForCommandLine(new[] { _gameFile });
            _dialogs = new RecordingDialogs();
            model.Dialogs = _dialogs;
            _window = new MainWindow { DataContext = model, Width = 1400, Height = 900 };
            _window.Show();
            Dispatcher.UIThread.RunJobs();
            return _window;
        }

        private MainWindowViewModel Model
        {
            get { return (MainWindowViewModel)_window.DataContext; }
        }

        private static void Settle()
        {
            Dispatcher.UIThread.RunJobs();
            AvaloniaHeadlessPlatform.ForceRenderTimerTick();
            Dispatcher.UIThread.RunJobs();
        }

        // Writes room 1's first background (one color) and its hotspot mask (area 1 in HotspotInRoom)
        private void WriteRoomImages()
        {
            string folder = Path.Combine(_projectDir, "Rooms", "1");
            Color[] palette = PngFiles.Colors(256);
            palette[5] = BackgroundColor;
            File.WriteAllBytes(Path.Combine(folder, "background0.png"),
                PngFiles.Palette(640, 400, 8, Enumerable.Repeat((byte)5, 640 * 400).ToArray(), palette, null, 0));
            byte[] mask = new byte[320 * 200];
            for (int y = HotspotInRoom.Top / 2; y < HotspotInRoom.Bottom / 2; ++y)
            {
                for (int x = HotspotInRoom.Left / 2; x < HotspotInRoom.Right / 2; ++x)
                {
                    mask[y * 320 + x] = 1;
                }
            }
            File.WriteAllBytes(Path.Combine(folder, "hotspots.png"), PngFiles.Palette(320, 200, 8, mask, PngFiles.Colors(256), null, 0));
        }

        // The tree's nodes as the view shows them, every one expanded: depth and label, in order
        private static List<string> ShownTree(ItemsControl parent, int depth, List<string> lines)
        {
            for (int i = 0; i < parent.ItemCount; ++i)
            {
                var item = (TreeViewItem)parent.ContainerFromIndex(i);
                TextBlock label = item.GetVisualDescendants().OfType<TextBlock>().First(text => text.Name == "Label");
                lines.Add(new string(' ', depth * 2) + label.Text);
                item.IsExpanded = true;
                Settle();
                ShownTree(item, depth + 1, lines);
            }
            return lines;
        }

        private static List<string> Listing(IEnumerable<ProjectTreeNode> nodes, int depth, List<string> lines)
        {
            foreach (ProjectTreeNode node in nodes)
            {
                lines.Add(new string(' ', depth * 2) + node.Label);
                Listing(node.Children, depth + 1, lines);
            }
            return lines;
        }

        private ProjectTreeNode EditRoomNode(int number)
        {
            return Model.TreeRoots.Single(root => root.Label == "Rooms").Children
                .Single(node => ((IRoom)node.Item).Number == number).Children.Single(node => node.Label == "Edit room");
        }

        private RoomDocumentView ViewOf(RoomDocumentViewModel document)
        {
            Settle();
            return _window.GetVisualDescendants().OfType<RoomDocumentView>().Single(view => view.DataContext == document);
        }

        private static Dictionary<string, string> FilesWithHashes(string folder)
        {
            var files = new Dictionary<string, string>();
            using (SHA256 sha = SHA256.Create())
            {
                // the lock of the open project is no file of the project, and cannot be read while it is held
                foreach (string file in Directory.GetFiles(folder, "*", SearchOption.AllDirectories)
                    .Where(file => Path.GetFileName(file) != ProjectFormat.LOCK_FILE_NAME))
                {
                    files[file.Substring(folder.Length + 1).Replace('\\', '/')] = Convert.ToHexString(sha.ComputeHash(File.ReadAllBytes(file)));
                }
            }
            return files;
        }

        // The color of a point of the room in the rendered window, read from the picture's area
        private Color PixelOfRoom(RoomPicture picture, int x, int y)
        {
            Settle();
            double scale = picture.Document.Scale;
            var inWindow = picture.TranslatePoint(new Avalonia.Point((x + 0.5) * scale, (y + 0.5) * scale), _window).Value;
            using (WriteableBitmap frame = _window.CaptureRenderedFrame())
            using (ILockedFramebuffer buffer = frame.Lock())
            {
                // the bytes of a pixel: blue, green, red, alpha, or red first (Skia gives each, by system)
                Assert.That(buffer.Format, Is.EqualTo(PixelFormat.Bgra8888).Or.EqualTo(PixelFormat.Rgba8888));
                IntPtr at = buffer.Address + (int)inWindow.Y * buffer.RowBytes + (int)inWindow.X * 4;
                byte first = Marshal.ReadByte(at), green = Marshal.ReadByte(at, 1), third = Marshal.ReadByte(at, 2), alpha = Marshal.ReadByte(at, 3);
                return buffer.Format == PixelFormat.Rgba8888 ? Color.FromArgb(alpha, first, green, third) : Color.FromArgb(alpha, third, green, first);
            }
        }

        [AvaloniaTest]
        public void TheTreeShowsTheNodesOfTheCore()
        {
            Show();
            List<string> expected = Listing(ProjectTreeNodes.Roots(Model.Project.Game, null), 0, new List<string>());

            Assert.That(ShownTree(_window.ProjectTree.Tree, 0, new List<string>()), Is.EqualTo(expected));
            Assert.That(expected.Count, Is.GreaterThan(60));
        }

        [AvaloniaTest]
        public void EditRoomOpensADocumentOnceAndClosingItsTabTakesItOut()
        {
            Show();
            TreeView tree = _window.ProjectTree.Tree;
            tree.SelectedItem = Model.TreeRoots.Single(root => root.Label == "Rooms");
            Assert.That(_window.ProjectTree.OpenSelected(), Is.Null, "a node that opens nothing");

            tree.SelectedItem = EditRoomNode(1);
            DocumentViewModel first = _window.ProjectTree.OpenSelected();
            Model.OpenNode(EditRoomNode(2));
            Assert.That(Model.ActiveDocument, Is.InstanceOf<RoomDocumentViewModel>().And.Property("Number").EqualTo(2));

            Assert.That(Model.OpenNode(EditRoomNode(1)), Is.SameAs(first));
            Assert.That(Model.Documents.Count, Is.EqualTo(2));
            Assert.That(Model.ActiveDocument, Is.SameAs(first));
            Assert.That(_window.Docking.TabTitles, Is.EqualTo(new[] { first.Title, Model.Documents[1].Title }));
            Assert.That(_window.Docking.ActiveTabTitle, Is.EqualTo(first.Title));
            // the open rooms have the open room's icon
            Assert.That(Model.TreeRoots.Single(root => root.Label == "Rooms").Children.Select(node => node.IconKey),
                Is.EqualTo(new[] { "RoomColorIconSaving", "RoomColorIconSaving" }));

            _window.Docking.CloseTab(first);
            Settle();

            Assert.That(Model.Documents.Select(document => ((RoomDocumentViewModel)document).Number), Is.EqualTo(new[] { 2 }));
            Assert.That(_window.Docking.TabTitles, Is.EqualTo(new[] { Model.Documents[0].Title }));
            Assert.That(Model.ActiveDocument, Is.SameAs(Model.Documents[0]));
            Assert.That(Model.TreeRoots.Single(root => root.Label == "Rooms").Children.Select(node => node.IconKey),
                Is.EqualTo(new[] { "RoomIconSaving", "RoomColorIconSaving" }));
        }

        [AvaloniaTest]
        public void TheTreeKeepsWhatWasExpandedWhenTheOpenRoomsChange()
        {
            Show();
            TreeView tree = _window.ProjectTree.Tree;
            Settle();
            var rooms = (TreeViewItem)tree.ContainerFromIndex(Model.TreeRoots.ToList().FindIndex(root => root.Label == "Rooms"));
            rooms.IsExpanded = true;
            Settle();

            Model.OpenRoom(1);
            Settle();

            var roomsAgain = (TreeViewItem)tree.ContainerFromIndex(Model.TreeRoots.ToList().FindIndex(root => root.Label == "Rooms"));
            Assert.That(((ProjectTreeNode)roomsAgain.DataContext).Children[0].IconKey, Is.EqualTo("RoomColorIconSaving"));
            Assert.That(roomsAgain.IsExpanded, Is.True);
        }

        [AvaloniaTest]
        public void TheRoomsPictureHasTheRoomsSize()
        {
            Show();
            RoomDocumentViewModel document = Model.OpenRoom(1);
            RoomDocumentView view = ViewOf(document);

            Assert.That(document.ZoomSteps * RoomDocumentViewModel.ZOOM_STEP_PERCENT, Is.EqualTo(100), "a room wider than 320");
            Assert.That(view.Picture.Bounds.Size, Is.EqualTo(new Avalonia.Size(document.Room.Width, document.Room.Height)));
            Assert.That(document.MissingFiles, Has.Count.EqualTo(6), "two backgrounds and four masks, shown empty");

            document.ZoomSteps = 8;
            Settle();
            Assert.That(view.Picture.Bounds.Size, Is.EqualTo(new Avalonia.Size(document.Room.Width * 2, document.Room.Height * 2)));

            // the zoom's slider is bound to the document both ways
            Slider zoom = view.GetVisualDescendants().OfType<Slider>().First();
            Assert.That(zoom.Value, Is.EqualTo(8));
            zoom.Value = 12;
            Assert.That(document.ZoomSteps, Is.EqualTo(12));
            Assert.That(document.ZoomText, Is.EqualTo("300%"));
        }

        [AvaloniaTest]
        public void AHotspotsPixelHasTheMasksColorWithItsLayerShown()
        {
            WriteRoomImages();
            Show();
            RoomDocumentViewModel document = Model.OpenRoom(1);
            document.MaskTransparency = 0;
            document.ZoomSteps = 4;
            RoomPicture picture = ViewOf(document).Picture;
            int x = HotspotInRoom.X + 10, y = HotspotInRoom.Y + 10;

            Assert.That(document.ShownMask, Is.EqualTo(RoomAreaMaskType.None));
            Assert.That(PixelOfRoom(picture, x, y).ToArgb(), Is.EqualTo(BackgroundColor.ToArgb()), "no mask shown");

            // selecting the layer shows it, by the tree's rule
            document.SelectedNode = document.LayerTree.Find("Hotspots");
            Color gray = RoomMaskColors.Of(new Color[0], document.Game.Palette, 0, true)[1];
            Assert.That(document.ShownMask, Is.EqualTo(RoomAreaMaskType.Hotspots));
            Assert.That(PixelOfRoom(picture, x, y).ToArgb(), Is.EqualTo(gray.ToArgb()), "the hotspot in the mask's color");
            Assert.That(PixelOfRoom(picture, 10, 10).ToArgb(), Is.EqualTo(BackgroundColor.ToArgb()), "no area: the background");

            // its item selected, the hotspot is bright
            document.SelectedNode = document.LayerTree.Find("Hotspots/0001");
            Assert.That(PixelOfRoom(picture, x, y).ToArgb(), Is.EqualTo(document.Game.Palette[1].Color.ToArgb()));
            // the layer tree shows the selected item: its layer expanded, the item selected
            Assert.That(document.LayerRoots[0].Find(document.LayerTree.Find("Hotspots")).IsExpanded, Is.True);
            Assert.That(ViewOf(document).LayerTree.SelectedItem, Is.SameAs(document.SelectedLayerNode));
            Assert.That(document.SelectedLayerNode.Node, Is.SameAs(document.LayerTree.Find("Hotspots/0001")));

            // the room's node selected, the layer is hidden again
            document.SelectedNode = document.LayerTree.Root;
            Assert.That(PixelOfRoom(picture, x, y).ToArgb(), Is.EqualTo(BackgroundColor.ToArgb()));
        }

        // The picture and the layer tree show what a command did to a mask (the room's images are the core's,
        // RoomImages), and its undo takes it back
        [AvaloniaTest]
        public void AMaskCommandShowsInThePictureAndTheLayerTree()
        {
            WriteRoomImages();
            Show();
            RoomDocumentViewModel document = Model.OpenRoom(1);
            document.MaskTransparency = 0;
            document.ZoomSteps = 4;
            document.SelectedNode = document.LayerTree.Find("Hotspots");
            RoomPicture picture = ViewOf(document).Picture;
            Assert.That(PixelOfRoom(picture, 10, 10).ToArgb(), Is.EqualTo(BackgroundColor.ToArgb()));
            Assert.That(document.LayerTree.Find("Hotspots/0040").Parent.Kind, Is.EqualTo(RoomLayerNodeKind.UnusedGroup));

            // area 40 in the mask pixels (2, 2) to (9, 9): the room's (4, 4) to (19, 19)
            PaletteImage mask = document.Images.MaskImage(RoomAreaMaskType.Hotspots);
            byte[] after = (byte[])mask.Indices.Clone();
            for (int y = 2; y < 10; ++y)
            {
                for (int x = 2; x < 10; ++x)
                {
                    after[y * mask.Width + x] = 40;
                }
            }
            Model.Project.Changes.Execute(MaskChangeCommand.Between(Model.Project.Game, document.Room, RoomAreaMaskType.Hotspots,
                mask.Indices, after, null, "Draw on hotspots of room 1"));
            Color gray = RoomMaskColors.Of(new Color[0], document.Game.Palette, 0, true)[40];
            Assert.That(PixelOfRoom(picture, 10, 10).ToArgb(), Is.EqualTo(gray.ToArgb()));
            Assert.That(document.LayerTree.Find("Hotspots/0040").Parent.Kind, Is.EqualTo(RoomLayerNodeKind.Layer));

            Model.Undo();
            Assert.That(PixelOfRoom(picture, 10, 10).ToArgb(), Is.EqualTo(BackgroundColor.ToArgb()));
            Assert.That(document.LayerTree.Find("Hotspots/0040").Parent.Kind, Is.EqualTo(RoomLayerNodeKind.UnusedGroup));
        }

        // An object deleted by a command: the layer follows, and the object that stays keeps its hidden state under
        // its new ID; the undo lists the deleted one again
        [AvaloniaTest]
        public void TheLayersFollowACommandAndItemsKeepTheirState()
        {
            Show();
            RoomDocumentViewModel document = Model.OpenRoom(1);
            document.SelectedNode = document.LayerTree.Find("Objects");
            Assert.That(document.SetVisible(document.LayerTree.Find("Objects/0001"), false), Is.True);

            Model.Project.Changes.Execute(ListChangeCommand.Delete(Model.Project.Game, "Rooms/1/Objects/oDoor"));
            Settle();
            RoomLayer objects = document.Layers.Single(layer => layer.Name == "Objects");
            Assert.That(objects.Items.Keys, Is.EqualTo(new[] { "0000" }));
            Assert.That(objects.DesignItems["0000"].Visible, Is.False, "oKey, now ID 0, stays hidden");
            Assert.That(document.Outlines(), Is.Empty);

            Model.Undo();
            Settle();
            Assert.That(objects.Items.Keys, Is.EqualTo(new[] { "0000", "0001" }));
            Assert.That(objects.DesignItems["0001"].Visible, Is.False);
            Assert.That(document.Outlines().Select(outline => outline.Name), Is.EqualTo(new[] { "oDoor, A door (ID 0)" }));
        }

        // A room made by a command is in the tree and opens; its delete closes its document, and the undo does not
        // open it again
        [AvaloniaTest]
        public void ARoomMadeAndDeletedByACommandIsInTheTreeAndItsDocumentCloses()
        {
            Show();
            Model.Project.Changes.Execute(ListChangeCommand.Create(Model.Project.Game, "Rooms", null, null,
                new List<IList<KeyValuePair<string, object>>> { new List<KeyValuePair<string, object>>() }));
            Settle();
            int number = Model.Project.Game.Rooms.Max(r => r.Number);
            Assert.That(EditRoomNode(number), Is.Not.Null);
            RoomDocumentViewModel document = Model.OpenRoom(number);
            Assert.That(Model.Documents, Does.Contain(document));
            Assert.That(document.Images.ChangedFiles.Count, Is.EqualTo(5), "its background and masks, until the save");

            Model.Project.Changes.Execute(ListChangeCommand.Delete(Model.Project.Game, "Rooms/" + number));
            Settle();
            Assert.That(Model.Documents, Does.Not.Contain(document));
            Model.Undo();
            Settle();
            Assert.That(Model.Documents, Does.Not.Contain(document));
            Assert.That(EditRoomNode(number), Is.Not.Null);
        }

        [AvaloniaTest]
        public void AHiddenItemIsNotDrawn()
        {
            Show();
            RoomDocumentViewModel document = Model.OpenRoom(1);
            Assert.That(document.Outlines(), Is.Empty, "every layer hidden at first");

            document.SelectedNode = document.LayerTree.Find("Objects");
            Assert.That(document.Outlines().Select(outline => outline.Name), Is.EqualTo(new[] { "oDoor, A door (ID 0)", "oKey, Key (ID 1)" }));
            RoomOutline door = document.Outlines()[0];
            Assert.That(door.Bounds, Is.EqualTo(RoomItemBounds.Of(document.Game, document.Room.Objects[0])));

            Assert.That(document.SetVisible(document.LayerTree.Find("Objects/0000"), false), Is.True);
            Assert.That(document.Outlines().Select(outline => outline.ItemID), Is.EqualTo(new[] { "0001" }));
        }

        [AvaloniaTest]
        public void OpeningAndClosingARoomChangesNoFileButItsDesignData()
        {
            WriteRoomImages();
            Dictionary<string, string> before = FilesWithHashes(_projectDir);
            Show();
            RoomDocumentViewModel document = Model.OpenRoom(1);
            ViewOf(document);
            document.SelectedNode = document.LayerTree.Find("Hotspots");
            Settle();
            _window.Docking.CloseTab(document);
            Assert.That(document.Room.Modified, Is.False);
            _window.Close();
            _window = null;

            // the selected layer is design data, which the close writes to the room's user file, and nothing else
            Dictionary<string, string> after = FilesWithHashes(_projectDir);
            Assert.That(after.Remove("Rooms/1/room1.crm.user"), Is.True);
            Assert.That(after, Is.EqualTo(before));
            string[] standard = { "AudioCache", "Compiled", "Compiled/Data", "Fonts", "Speech" };
            string[] folders = Directory.GetDirectories(_projectDir, "*", SearchOption.AllDirectories)
                .Select(folder => folder.Substring(_projectDir.Length + 1).Replace('\\', '/')).ToArray();
            Assert.That(folders.Except(new[] { "Rooms", "Rooms/1", "Rooms/2" }), Is.EquivalentTo(standard), "the folders a load makes");
        }
    }
}
