using System.Drawing;
using AGS.Types;
using NUnit.Framework;

namespace AGS.Editor
{
    /// <summary>
    /// The rectangles of a room's objects and characters (RoomItemBounds) with the sizes of the model's sprites:
    /// the anchor and the offset, a sprite the project does not list, a character without a frame.
    /// </summary>
    [TestFixture]
    public class RoomItemBoundsTests
    {
        private Game _game;

        [SetUp]
        public void SetUp()
        {
            _game = new Game();
            _game.RootSpriteFolder.Sprites.Add(new Sprite(5, 40, 30));
            var view = new View { ID = 2 };
            var loop = new ViewLoop(0);
            loop.Frames.Add(new ViewFrame(0) { Image = 5 });
            view.Loops.Add(loop);
            _game.RootViewFolder.Items.Add(view);
            _game.RootViewFolder.Items.Add(new View { ID = 3 });
        }

        [Test]
        public void TheBoxIsPlacedByItsAnchorAndOffset()
        {
            Assert.That(RoomItemBounds.BoundingBox(100, 200, 40, 30, new GraphicAnchor(0.5f, 1f), new Point(3, -4)),
                Is.EqualTo(new Rectangle(83, 166, 40, 30)));
            Assert.That(RoomItemBounds.BoundingBox(100, 200, 40, 30, new GraphicAnchor(0f, 0f), Point.Empty),
                Is.EqualTo(new Rectangle(100, 200, 40, 30)));
        }

        [Test]
        public void AnObjectHasItsSpritesSizeFromTheModel()
        {
            var room = new Room(1);
            var obj = new RoomObject(room) { Image = 5, StartX = 10, StartY = 50, GraphicAnchor = new GraphicAnchor(0f, 1f) };
            Assert.That(RoomItemBounds.Of(_game, obj), Is.EqualTo(new Rectangle(10, 20, 40, 30)));

            obj.Image = 99;
            Assert.That(RoomItemBounds.SpriteSize(_game, 99), Is.EqualTo(Size.Empty));
            Assert.That(RoomItemBounds.Of(_game, obj), Is.EqualTo(new Rectangle(10, 50, 0, 0)), "a sprite the project does not list");
        }

        [Test]
        public void ACharacterHasItsNormalViewsFirstFrameOrASmallBox()
        {
            var character = new Character { StartX = 160, StartY = 120, NormalView = 2, GraphicAnchor = new GraphicAnchor(0.5f, 1f) };
            Assert.That(RoomItemBounds.Of(_game, character), Is.EqualTo(new Rectangle(140, 90, 40, 30)));

            character.NormalView = 3;
            Assert.That(RoomItemBounds.Of(_game, character), Is.EqualTo(new Rectangle(155, 115, 10, 10)), "a view without frames");
            character.NormalView = 9;
            Assert.That(RoomItemBounds.Of(_game, character), Is.EqualTo(new Rectangle(155, 115, 10, 10)), "no such view");
        }
    }
}
