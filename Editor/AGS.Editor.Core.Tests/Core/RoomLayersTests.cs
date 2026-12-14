using System.Collections.Generic;
using System.IO;
using System.Linq;
using AGS.Editor.Panes.Room;
using AGS.Types;
using NUnit.Framework;

namespace AGS.Editor
{
    /// <summary>
    /// The layers of the sample's room 1 (RoomLayers) as the room pane has them: their names, order and masks,
    /// their items, names and states, the masks read from the room's files (a missing one empty), the start of
    /// their visibility, and the layer tree over them. The current directory is a folder of the test's own with
    /// the sample's room.
    /// </summary>
    [TestFixture]
    public class RoomLayersTests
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
            _testDir = Path.Combine(Path.GetTempPath(), "ags-room-layers-test-" + Path.GetRandomFileName());
            TestProject.CopySampleRoom(_testDir);
            Directory.SetCurrentDirectory(_testDir);
            _room = ProjectRooms.Open(_game, 1);
        }

        [TearDown]
        public void TearDown()
        {
            Directory.SetCurrentDirectory(_oldDirectory);
            Directory.Delete(_testDir, true);
            ProjectSamples.ResetSharedState();
        }

        private static RoomLayer Layer(IEnumerable<RoomLayer> layers, string name)
        {
            return layers.Single(layer => layer.Name == name);
        }

        [Test]
        public void TheLayersAreThePanesInItsOrder()
        {
            IReadOnlyList<RoomLayer> layers = RoomLayers.Of(_room, _game, RoomImages.Of(_game, _room));

            Assert.That(layers.Select(layer => layer.Name), Is.EqualTo(new[]
                { "Edges", "Characters", "Objects", "Hotspots", "WalkableAreas", "WalkBehinds", "Regions" }));
            Assert.That(layers.Select(layer => layer.DisplayName), Is.EqualTo(new[]
                { "Edges", "Characters", "Objects", "Hotspots", "Walkable areas", "Walk-behinds", "Regions" }));
            Assert.That(layers.Select(layer => layer.MaskToDraw), Is.EqualTo(new[]
            {
                RoomAreaMaskType.None, RoomAreaMaskType.None, RoomAreaMaskType.None, RoomAreaMaskType.Hotspots,
                RoomAreaMaskType.WalkableAreas, RoomAreaMaskType.WalkBehinds, RoomAreaMaskType.Regions
            }));
            Assert.That(layers.Select(layer => layer.SupportVisibleItems), Is.EqualTo(new[] { true, true, true, false, false, false, false }));
            Assert.That(layers.All(layer => !layer.Visible && !layer.Locked && !layer.Modified), Is.True);
            Assert.That(layers.SelectMany(layer => layer.DesignItems.Values).All(item => item.Visible && !item.Locked), Is.True);
            Assert.That(layers.All(layer => layer.DesignItems.Keys.SequenceEqual(layer.Items.Keys)), Is.True);
        }

        [Test]
        public void TheEdgesObjectsAndCharactersHaveTheirItems()
        {
            IReadOnlyList<RoomLayer> layers = RoomLayers.Of(_room, _game, RoomImages.Of(_game, _room));

            RoomLayer edges = Layer(layers, "Edges");
            Assert.That(edges.Items.Keys.Select(edges.GetItemName), Is.EquivalentTo(new[] { "Left", "Right", "Top", "Bottom" }));

            RoomLayer objects = Layer(layers, "Objects");
            Assert.That(objects.Items.Keys, Is.EqualTo(new[] { "0000", "0001" }));
            Assert.That(objects.Items.Keys.Select(objects.GetItemName), Is.EqualTo(new[] { "oDoor, A door (ID 0)", "oKey, Key (ID 1)" }));
            Assert.That(objects.Items["0001"], Is.SameAs(_room.Objects[1]));

            RoomLayer characters = Layer(layers, "Characters");
            Assert.That(characters.Items.Keys, Is.EqualTo(new[] { "0000" }), "the characters that start in the room");
            Assert.That(characters.GetItemName("0000"), Is.EqualTo(RoomLayers.CharacterItemName(_game.FindCharacterByID(0))));
            Assert.That(layers.SelectMany(layer => layer.Items.Keys.Select(layer.GetItemState)).Take(7),
                Is.All.EqualTo(RoomLayerItemState.Normal));
        }

        // What a view selects for an item: the model object the room pane shows in the property grid
        [Test]
        public void AnItemGivesItsModelObject()
        {
            IReadOnlyList<RoomLayer> layers = RoomLayers.Of(_room, _game, RoomImages.Of(_game, _room));

            Assert.That(Layer(layers, "Objects").GetItemObject("0001"), Is.SameAs(_room.Objects[1]));
            Assert.That(Layer(layers, "Characters").GetItemObject("0000"), Is.SameAs(_game.FindCharacterByID(0)));
            Assert.That(Layer(layers, "Hotspots").GetItemObject("0002"), Is.SameAs(_room.Hotspots[2]));
            Assert.That(Layer(layers, "Hotspots").GetItemObject("0000"), Is.SameAs(_room.Hotspots[0]), "the eraser, as the pane selects it");
            Assert.That(Layer(layers, "WalkableAreas").GetItemObject("0001"), Is.SameAs(_room.WalkableAreas[1]));
            Assert.That(Layer(layers, "WalkBehinds").GetItemObject("0003"), Is.SameAs(_room.WalkBehinds[3]));
            Assert.That(Layer(layers, "Regions").GetItemObject("0004"), Is.SameAs(_room.Regions[4]));
            Assert.That(Layer(layers, "Edges").GetItemObject("Left"), Is.Null, "an edge is no object");
            Assert.That(Layer(layers, "Objects").GetItemObject("0099"), Is.Null);
            Assert.That(Layer(layers, "Objects").GetItemObject(null), Is.Null);
        }

        [Test]
        public void AreasAreListedByWhatTheirMaskHolds()
        {
            // No mask file: an empty mask, so every area but 0 is unused or, with properties, nothing drawn
            RoomImages images = RoomImages.Of(_game, _room);
            Assert.That(images.MaskImage(RoomAreaMaskType.Hotspots).Width, Is.EqualTo((int)(_room.Width * _room.GetMaskScale(RoomAreaMaskType.Hotspots))));
            Assert.That(images.MaskImage(RoomAreaMaskType.WalkBehinds).Height, Is.EqualTo(_room.Height));
            RoomLayer hotspots = Layer(RoomLayers.Of(_room, _game, images), "Hotspots");

            Assert.That(hotspots.Items.Count, Is.EqualTo(Room.MAX_HOTSPOTS));
            Assert.That(hotspots.GetItemName("0000"), Is.EqualTo(RoomLayers.ERASER));
            Assert.That(hotspots.Items["0002"], Is.EqualTo(2));
            Assert.That(hotspots.GetItemState("0000"), Is.EqualTo(RoomLayerItemState.Normal));
            Assert.That(hotspots.GetItemState("0001"), Is.EqualTo(RoomLayerItemState.NothingDrawn), _room.Hotspots[1].ScriptName);
            Assert.That(hotspots.GetItemState("0040"), Is.EqualTo(RoomLayerItemState.Unused));

            // A mask with area 1 drawn, read by the room read again; and a regions file that is no palette PNG: its
            // areas are all listed, and a tool is refused with the file's name
            PaletteImage empty = images.MaskImage(RoomAreaMaskType.Hotspots);
            byte[] indices = new byte[empty.Width * empty.Height];
            indices[5] = 1;
            File.WriteAllBytes(_room.GetMaskFileName(RoomAreaMaskType.Hotspots),
                PngFiles.Palette(empty.Width, empty.Height, 8, indices, PngFiles.Colors(256), null, 0));
            File.WriteAllText(_room.GetMaskFileName(RoomAreaMaskType.Regions), "not a picture");
            ProjectRooms.Drop(_game, 1);
            _room = ProjectRooms.Open(_game, 1);
            images = RoomImages.Of(_game, _room);
            IReadOnlyList<RoomLayer> layers = RoomLayers.Of(_room, _game, images);
            hotspots = Layer(layers, "Hotspots");
            Assert.That(hotspots.GetItemState("0001"), Is.EqualTo(RoomLayerItemState.Normal));
            Assert.That(hotspots.GetItemName("0001"), Is.EqualTo(RoomLayers.AreaItemName(_room, RoomAreaMaskType.Hotspots, 1)));
            RoomLayer regions = Layer(layers, "Regions");
            Assert.That(regions.Items.Keys.Select(regions.GetItemState), Is.All.EqualTo(RoomLayerItemState.Normal));
            Assert.That(images.MaskImage(RoomAreaMaskType.Regions), Is.Null);
            Assert.That(images.MaskRefusal(RoomAreaMaskType.Regions), Does.Contain(_room.GetMaskFileName(RoomAreaMaskType.Regions)));
            Assert.That(_room.Modified, Is.False, "a read changes nothing");
        }

        // After a command changed a mask the layers list an area drawn for the first time, and one emptied as unused,
        // when the tree asks again; the layers are not made again
        [Test]
        public void AreasFollowTheMaskAfterACommand()
        {
            RoomImages images = RoomImages.Of(_game, _room);
            IReadOnlyList<RoomLayer> layers = RoomLayers.Of(_room, _game, images);
            var tree = new RoomLayerTree(layers);
            RoomLayer hotspots = Layer(layers, "Hotspots");
            Assert.That(hotspots.GetItemState("0040"), Is.EqualTo(RoomLayerItemState.Unused));
            Assert.That(tree.Find("Hotspots/0040").Parent.Kind, Is.EqualTo(RoomLayerNodeKind.UnusedGroup));

            PaletteImage mask = images.MaskImage(RoomAreaMaskType.Hotspots);
            byte[] after = (byte[])mask.Indices.Clone();
            after[3] = 40;
            var stack = new CommandStack();
            stack.Execute(MaskChangeCommand.Between(_game, _room, RoomAreaMaskType.Hotspots, mask.Indices, after, null, "Draw"));
            tree.Rebuild();
            Assert.That(hotspots.GetItemState("0040"), Is.EqualTo(RoomLayerItemState.Normal));
            Assert.That(tree.Find("Hotspots/0040").Parent.Kind, Is.EqualTo(RoomLayerNodeKind.Layer));

            stack.Undo();
            tree.Rebuild();
            Assert.That(hotspots.GetItemState("0040"), Is.EqualTo(RoomLayerItemState.Unused));
            Assert.That(tree.Find("Hotspots/0040").Parent.Kind, Is.EqualTo(RoomLayerNodeKind.UnusedGroup));
        }

        [Test]
        public void TheLayerTreeListsTheLayers()
        {
            IReadOnlyList<RoomLayer> layers = RoomLayers.Of(_room, _game, RoomImages.Of(_game, _room));
            var tree = new RoomLayerTree(layers);

            Assert.That(tree.Root.Children.Select(node => node.Text), Is.EqualTo(layers.Select(layer => layer.DisplayName)));
            RoomLayerNode hotspots = tree.Find("Hotspots");
            RoomLayerNode unused = hotspots.Children.Last();
            Assert.That(unused.Kind, Is.EqualTo(RoomLayerNodeKind.UnusedGroup));
            Assert.That(hotspots.Children.Count - 1 + unused.Children.Count, Is.EqualTo(Room.MAX_HOTSPOTS));
            Assert.That(tree.Find("Objects/0000").Text, Is.EqualTo("oDoor, A door (ID 0)"));

            // Showing one layer with a mask hides another
            tree.SetVisible(tree.Find("Hotspots"), true);
            tree.SetVisible(tree.Find("Regions"), true);
            Assert.That(Layer(layers, "Hotspots").Visible, Is.False);
            Assert.That(Layer(layers, "Regions").Visible, Is.True);
        }
    }
}
