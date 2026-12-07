using AGS.Types;
using NUnit.Framework;
using System.Collections.Generic;

namespace AGS.Editor
{
    /// <summary>
    /// ScriptNames.GetFirstAvailableScriptName: the name that the editor gives a new object, a prefix
    /// with the first number that no script name of the game (and of the room) has. Its game is the
    /// sample game (Tools/test/data/Game.agf), whose inventory items include iDummy1.
    /// </summary>
    [TestFixture]
    public class ScriptNamesTests
    {
        private Game _game;

        [SetUp]
        public void SetUp()
        {
            _game = ProjectSamples.LoadGame();
        }

        [TearDown]
        public void TearDown()
        {
            ProjectSamples.ResetSharedState();
        }

        [Test]
        public void NumbersFromOne()
        {
            Assert.That(ScriptNames.GetFirstAvailableScriptName(_game, "oFree"), Is.EqualTo("oFree1"));
        }

        [Test]
        public void NumbersFromTheStartIndex()
        {
            Assert.That(ScriptNames.GetFirstAvailableScriptName(_game, "oFree", 0), Is.EqualTo("oFree0"));
        }

        [Test]
        public void SkipsANameTheGameUses()
        {
            Assert.That(ScriptNames.GetFirstAvailableScriptName(_game, "iDummy"), Is.EqualTo("iDummy2"));
        }

        [Test]
        public void SkipsANameTheRoomUses()
        {
            var room = new Room(1);
            var obj = new RoomObject(room);
            obj.ScriptName = "oObject0";
            room.Objects.Add(obj);

            Assert.That(ScriptNames.GetFirstAvailableScriptName(_game, "oObject", 0, room), Is.EqualTo("oObject1"));
            Assert.That(ScriptNames.GetFirstAvailableScriptName(_game, "oObject", 0), Is.EqualTo("oObject0"),
                "without the room");
        }

        [Test]
        public void SkipsTheNumbersGivenAndAddsTheOneItTakes()
        {
            var skipIDs = new List<int> { 1, 2 };

            Assert.That(ScriptNames.GetFirstAvailableScriptName(_game, "oFree", 1, null, skipIDs), Is.EqualTo("oFree3"));
            Assert.That(skipIDs, Is.EqualTo(new[] { 1, 2, 3 }));
        }

        [Test]
        public void ANumberTheGameUsesIsNotAddedToTheSkippedOnes()
        {
            var skipIDs = new List<int>();

            Assert.That(ScriptNames.GetFirstAvailableScriptName(_game, "iDummy", skipIDs), Is.EqualTo("iDummy2"));
            Assert.That(skipIDs, Is.EqualTo(new[] { 2 }));
        }

        [Test]
        public void TheOverloadWithSkippedNumbersSearchesTheGameItIsGiven()
        {
            // AGSEditor's overload of the same signature searched the editor's current game instead
            // (it took its game parameter for nothing); this one is ObjectIDRepair's
            var other = new Game();

            Assert.That(ScriptNames.GetFirstAvailableScriptName(other, "iDummy", new List<int>()), Is.EqualTo("iDummy1"));
            Assert.That(ScriptNames.GetFirstAvailableScriptName(_game, "iDummy", new List<int>()), Is.EqualTo("iDummy2"));
        }
    }
}
