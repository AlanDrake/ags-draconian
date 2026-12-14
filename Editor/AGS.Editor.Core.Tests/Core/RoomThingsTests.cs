using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Linq;
using AGS.Types;
using NUnit.Framework;

namespace AGS.Editor
{
    /// <summary>
    /// The things of the sample's room 1 as a front end points at and moves them (RoomThings), with sprites of 10 by
    /// 20 and the anchor at the bottom middle: the object and the character at a point (the topmost by baseline, the
    /// later of two, hidden items left out), the edge at a point (one room pixel each side, in its order, a locked or
    /// hidden edge or layer left out), a walk-behind's baseline; the moves as commands, with no command when nothing
    /// changes, the edges kept in their limits and the refusals of locked and hidden items; a new object at a point
    /// and the delete of an object, a locked one refused.
    /// </summary>
    [TestFixture]
    public class RoomThingsTests
    {
        private static readonly System.Func<int, Size> TenByTwenty = number => new Size(10, 20);

        private Game _game;
        private Room _room;
        private IReadOnlyList<RoomLayer> _layers;
        private string _oldDirectory;
        private string _testDir;

        [SetUp]
        public void SetUp()
        {
            _game = ProjectSamples.LoadGame();
            GameStatics.Fill(_game);
            _oldDirectory = Directory.GetCurrentDirectory();
            _testDir = Path.Combine(Path.GetTempPath(), "ags-room-things-test-" + Path.GetRandomFileName());
            TestProject.CopySampleRoom(_testDir);
            Directory.SetCurrentDirectory(_testDir);
            _room = ProjectRooms.Open(_game, 1);
            _layers = RoomLayers.Of(_room, _game, RoomImages.Of(_game, _room));
            foreach (RoomObject obj in _room.Objects)
            {
                obj.BaselineOverridden = false;
                obj.GraphicAnchor = new GraphicAnchor(0.5f, 1.0f);
                obj.GraphicOffset = Point.Empty;
            }
        }

        [TearDown]
        public void TearDown()
        {
            Directory.SetCurrentDirectory(_oldDirectory);
            Directory.Delete(_testDir, true);
            ProjectSamples.ResetSharedState();
        }

        private RoomLayer Layer(string name)
        {
            return _layers.Single(layer => layer.Name == name);
        }

        private void Place(RoomObject obj, int x, int y)
        {
            obj.StartX = x;
            obj.StartY = y;
        }

        [Test]
        public void TheObjectAtAPointIsTheTopmostShown()
        {
            RoomObject door = _room.Objects[0], key = _room.Objects[1];
            // the door's box is 95..104 by 80..99, the key's 100..109 by 85..104
            Place(door, 100, 100);
            Place(key, 105, 105);
            RoomLayer objects = Layer("Objects");

            Assert.That(RoomThings.ObjectAt(_room, objects, new Point(96, 82), TenByTwenty), Is.SameAs(door));
            Assert.That(RoomThings.ObjectAt(_room, objects, new Point(102, 90), TenByTwenty), Is.SameAs(key), "the lower baseline is behind");
            Assert.That(RoomThings.ObjectAt(_room, objects, new Point(105, 100), TenByTwenty), Is.SameAs(key), "the box's last row");
            Assert.That(RoomThings.ObjectAt(_room, objects, new Point(110, 90), TenByTwenty), Is.Null, "past the box");
            key.StartY = 100;
            Assert.That(RoomThings.ObjectAt(_room, objects, new Point(102, 90), TenByTwenty), Is.SameAs(key), "the same baseline: the later");
            door.BaselineOverridden = true;
            door.Baseline = 150;
            Assert.That(RoomThings.ObjectAt(_room, objects, new Point(102, 90), TenByTwenty), Is.SameAs(door));
            objects.DesignItems["0000"].Visible = false;
            Assert.That(RoomThings.ObjectAt(_room, objects, new Point(102, 90), TenByTwenty), Is.SameAs(key), "a hidden item is not hit");
        }

        [Test]
        public void TheCharacterAtAPointIsTheTopmostByBaseline()
        {
            Character first = _game.Characters.Single(c => c.StartingRoom == 1);
            Character second = _game.Characters.First(c => c != first);
            second.StartingRoom = 1;
            foreach (Character c in new[] { first, second })
            {
                c.NormalView = 0; // no view: a box of 10 around the position
                c.BaselineOverridden = false;
            }
            first.StartX = 50;
            first.StartY = 50;
            second.StartX = 53;
            second.StartY = 52;
            Layer("Characters").FollowModel();

            // the higher baseline is in front, whatever the list's order
            Assert.That(RoomThings.CharacterAt(_game, _room, Layer("Characters"), new Point(51, 51), TenByTwenty), Is.SameAs(second));
            first.StartY = 54;
            Assert.That(RoomThings.CharacterAt(_game, _room, Layer("Characters"), new Point(51, 51), TenByTwenty), Is.SameAs(first));
            Assert.That(RoomThings.CharacterAt(_game, _room, Layer("Characters"), new Point(70, 70), TenByTwenty), Is.Null);
        }

        [Test]
        public void TheEdgeAtAPointIsWithinOnePixelInItsOrder()
        {
            RoomLayer edges = Layer("Edges");
            _room.LeftEdgeX = 10;
            _room.RightEdgeX = 12;
            _room.TopEdgeY = 30;
            _room.BottomEdgeY = 300;

            Assert.That(RoomThings.EdgeAt(_room, edges, new Point(9, 200)), Is.EqualTo(RoomThings.LEFT));
            Assert.That(RoomThings.EdgeAt(_room, edges, new Point(11, 200)), Is.EqualTo(RoomThings.LEFT), "the left first");
            Assert.That(RoomThings.EdgeAt(_room, edges, new Point(13, 200)), Is.EqualTo(RoomThings.RIGHT));
            Assert.That(RoomThings.EdgeAt(_room, edges, new Point(200, 31)), Is.EqualTo(RoomThings.TOP));
            Assert.That(RoomThings.EdgeAt(_room, edges, new Point(200, 302)), Is.Null);
            edges.DesignItems[RoomThings.LEFT].Locked = true;
            Assert.That(RoomThings.EdgeAt(_room, edges, new Point(11, 200)), Is.EqualTo(RoomThings.RIGHT), "a locked edge is passed");
            edges.DesignItems[RoomThings.RIGHT].Visible = false;
            Assert.That(RoomThings.EdgeAt(_room, edges, new Point(11, 200)), Is.Null);
            edges.Locked = true;
            Assert.That(RoomThings.EdgeAt(_room, edges, new Point(200, 31)), Is.Null);
        }

        [Test]
        public void ABaselineIsHitWithinTheToleranceAndNeverForAreaZero()
        {
            _room.WalkBehinds[2].Baseline = 100;
            _room.WalkBehinds[0].Baseline = 100;
            Assert.That(RoomThings.IsOnBaseline(_room, 2, new Point(5, 102), 2), Is.True);
            Assert.That(RoomThings.IsOnBaseline(_room, 2, new Point(5, 103), 2), Is.False);
            Assert.That(RoomThings.IsOnBaseline(_room, 0, new Point(5, 100), 2), Is.False);
        }

        [Test]
        public void AMoveIsOneCommandAndNoneWhenNothingChanges()
        {
            RoomObject door = _room.Objects[0];
            Place(door, 100, 100);
            var stack = new CommandStack();
            Assert.That(RoomThings.Move(_game, Layer("Objects"), door, new Point(100, 100)), Is.Null);
            stack.Execute(RoomThings.Move(_game, Layer("Objects"), door, new Point(120, 130)));
            Assert.That(new[] { door.StartX, door.StartY }, Is.EqualTo(new[] { 120, 130 }));
            Assert.That(stack.UnsavedDocuments, Is.EqualTo(new[] { ProjectDocument.Room(1) }));
            stack.Undo();
            Assert.That(new[] { door.StartX, door.StartY }, Is.EqualTo(new[] { 100, 100 }));

            Character character = _game.Characters.Single(c => c.StartingRoom == 1);
            stack.Execute(RoomThings.Move(_game, Layer("Characters"), character, new Point(character.StartX + 1, character.StartY)));
            Assert.That(stack.Done.Last().Documents, Is.EqualTo(new[] { ProjectDocument.Game }), "a character is the game's");
        }

        [Test]
        public void AMoveOfALockedOrHiddenItemOrOfALockedLayerIsRefused()
        {
            RoomObject door = _room.Objects[0];
            RoomLayer objects = Layer("Objects");
            objects.DesignItems["0000"].Locked = true;
            Assert.That(Assert.Throws<AGSEditorException>(() => RoomThings.Move(_game, objects, door, new Point(1, 1))).Message,
                Does.Contain("is locked"));
            objects.DesignItems["0000"].Locked = false;
            objects.DesignItems["0000"].Visible = false;
            Assert.That(Assert.Throws<AGSEditorException>(() => RoomThings.Move(_game, objects, door, new Point(1, 1))).Message,
                Does.Contain("is hidden"));
            objects.DesignItems["0000"].Visible = true;
            objects.Locked = true;
            Assert.That(Assert.Throws<AGSEditorException>(() => RoomThings.Move(_game, objects, door, new Point(1, 1))).Message,
                Is.EqualTo("Objects are locked."));

            RoomLayer edges = Layer("Edges");
            edges.DesignItems[RoomThings.TOP].Locked = true;
            Assert.Throws<AGSEditorException>(() => RoomThings.MoveEdge(_game, _room, edges, RoomThings.TOP, 5));
            RoomLayer walkBehinds = Layer("WalkBehinds");
            walkBehinds.DesignItems["0003"].Locked = true;
            Assert.Throws<AGSEditorException>(() => RoomThings.MoveBaseline(_game, _room, walkBehinds, 3, 5));
            Assert.Throws<AGSEditorException>(() => RoomThings.MoveBaseline(_game, _room, walkBehinds, 0, 5));
            Assert.That(_room.Modified, Is.False);
        }

        [Test]
        public void EdgesKeepTheirLimitsAndABaselineTheRoom()
        {
            RoomLayer edges = Layer("Edges");
            _room.LeftEdgeX = 10;
            _room.RightEdgeX = 600;
            _room.TopEdgeY = 20;
            _room.BottomEdgeY = 380;
            var stack = new CommandStack();
            stack.Execute(RoomThings.MoveEdge(_game, _room, edges, RoomThings.LEFT, 700));
            Assert.That(_room.LeftEdgeX, Is.EqualTo(599));
            Assert.That(RoomThings.MoveEdge(_game, _room, edges, RoomThings.RIGHT, 2), Is.Null, "kept at the left edge and one");
            stack.Execute(RoomThings.MoveEdge(_game, _room, edges, RoomThings.RIGHT, 1000));
            Assert.That(_room.RightEdgeX, Is.EqualTo(639));
            stack.Execute(RoomThings.MoveEdge(_game, _room, edges, RoomThings.TOP, -5));
            Assert.That(_room.TopEdgeY, Is.EqualTo(0));
            stack.Execute(RoomThings.MoveEdge(_game, _room, edges, RoomThings.BOTTOM, 500));
            Assert.That(_room.BottomEdgeY, Is.EqualTo(399));
            Assert.That(RoomThings.MoveEdge(_game, _room, edges, RoomThings.BOTTOM, 450), Is.Null, "kept where it is");

            stack.Execute(RoomThings.MoveBaseline(_game, _room, Layer("WalkBehinds"), 3, 900));
            Assert.That(_room.WalkBehinds[3].Baseline, Is.EqualTo(399));
            stack.Undo();
            Assert.That(_room.WalkBehinds[3].Baseline, Is.Not.EqualTo(399));
        }

        [Test]
        public void ANewObjectAtAPointIsOneStepAndADeleteRefusesALockedOne()
        {
            var stack = new CommandStack();
            int count = _room.Objects.Count;
            stack.Execute(RoomThings.NewObjectAt(_game, _room, new Point(33, 44)));
            RoomObject made = _room.Objects.Last();
            Assert.That(_room.Objects.Count, Is.EqualTo(count + 1));
            Assert.That(new[] { made.StartX, made.StartY, made.ID }, Is.EqualTo(new[] { 33, 44, count }));
            Assert.That(made.ScriptName, Does.StartWith("oObject"));
            stack.Undo();
            Assert.That(_room.Objects.Count, Is.EqualTo(count));
            stack.Redo();
            Assert.That(_room.Objects.Last(), Is.SameAs(made));

            RoomLayer objects = Layer("Objects");
            objects.FollowModel();
            objects.DesignItems["0000"].Locked = true;
            Assert.That(Assert.Throws<AGSEditorException>(() => RoomThings.DeleteObject(_game, objects, _room.Objects[0])).Message,
                Does.Contain("is locked"));
            stack.Execute(RoomThings.DeleteObject(_game, objects, made));
            Assert.That(_room.Objects, Does.Not.Contain(made));
        }
    }
}
