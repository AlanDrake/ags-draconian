using NUnit.Framework;
using System;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Text;
using System.Xml;

namespace AGS.Types
{
    /// <summary>
    /// Contract C5 (docs/refactor/PLAN.md): the format of a room's data.xml, the room counterpart of
    /// GameXmlRoundTripTests. A room that was saved by an editor of this format must load and save
    /// again as the same XML.
    ///
    /// The sample Tools/test/data/Rooms/1/data.xml is room 1 of the sample game (Game.agf), written by
    /// Room.ToXmlDocument as RoomsComponent saves a room. It holds every kind of entity, each with
    /// values that are not the defaults of its properties: two objects, the 50 hotspots, 16 walkable
    /// areas, 16 walk-behinds and 16 regions of a room (the first ones set, the others as a new room
    /// has them), custom properties, room and entity events and cursor interactions. The events of the
    /// interactions are those of the sample game's cursors, so this test loads the game first, as the
    /// editor does. What it leaves out: what the editor does to a room after loading it (the upgrade of
    /// an older room format, the sync with the game's custom property schema and mask resolution), and
    /// the room's images and script.
    ///
    /// If the editor writes rooms differently on purpose (a new property, a new format version),
    /// regenerate the sample: run this test with AGS_UPDATE_ROOM_SAMPLE=1 in the environment, and
    /// review the diff. The C++ test RoomXmlSample (Tools/test) then has to read the new sample.
    /// </summary>
    [TestFixture]
    public class RoomXmlRoundTripTests
    {
        private const int SampleRoomNumber = 1;
        private const string SampleFile = @"Tools\test\data\Rooms\1\data.xml";
        private const string UpdateVariable = "AGS_UPDATE_ROOM_SAMPLE";

        [SetUp]
        public void SetUp()
        {
            // the interaction schema of the sample game
            ProjectSamples.LoadGame();
        }

        [TearDown]
        public void TearDown()
        {
            ProjectSamples.ResetSharedState();
        }

        // Loads the sample as RoomsComponent.LoadData does
        private static Room LoadRoom(XmlDocument doc)
        {
            return new Room(doc.SelectSingleNode("Room"));
        }

        // Writes the room as RoomsComponent.SaveRoomData does: the whole file, with its declaration
        private static string SaveRoom(Room room)
        {
            var stream = new MemoryStream();
            using (var writer = new XmlTextWriter(stream, Utilities.UTF8))
            {
                writer.Formatting = Formatting.Indented;
                room.ToXmlDocument().Save(writer);
            }
            return Utilities.UTF8.GetString(stream.ToArray());
        }

        [Test]
        public void SampleIsInTheCurrentFormat()
        {
            XmlDocument doc = ProjectSamples.LoadDocument(ProjectSamples.FindFile(SampleFile));
            Assert.AreEqual("Room", doc.DocumentElement.Name);
            Assert.AreEqual(Room.LATEST_XML_VERSION, doc.DocumentElement.GetAttribute("Version"),
                "The room format version changed. Regenerate the sample (see the summary of this class).");
        }

        [Test]
        public void SampleIsARoomOfTheSampleGame()
        {
            Game game = ProjectSamples.LoadGame();
            Room room = LoadRoom(ProjectSamples.LoadDocument(ProjectSamples.FindFile(SampleFile)));
            Assert.AreEqual(SampleRoomNumber, room.Number);
            IRoom listed = game.Rooms.SingleOrDefault(r => r.Number == SampleRoomNumber);
            Assert.IsNotNull(listed, "Game.agf does not list room " + SampleRoomNumber);
            Assert.AreEqual(listed.Description, room.Description);
            // The editor gives a room of another game the game's default mask resolution on load
            Assert.AreEqual(game.Settings.UniqueID, room.GameID);
        }

        [Test]
        public void SampleLoadsAndSavesAsTheSameXml()
        {
            string path = ProjectSamples.FindFile(SampleFile);
            Room room = LoadRoom(ProjectSamples.LoadDocument(path));
            string saved = SaveRoom(room);

            if (Environment.GetEnvironmentVariable(UpdateVariable) == "1")
            {
                File.WriteAllText(path, saved, Utilities.UTF8);
                Assert.Inconclusive(SampleFile + " was rewritten.");
            }

            // A checkout may have either line ending
            string expected = File.ReadAllText(path, Encoding.UTF8).Replace("\r\n", "\n");
            saved = saved.Replace("\r\n", "\n");
            if (expected != saved)
            {
                Assert.Fail("The editor does not save the sample as it loaded it. If the new XML is intended, "
                    + "regenerate the sample: run this test with " + UpdateVariable + "=1.\n"
                    + ProjectSamples.FirstDifferences(expected, saved));
            }
        }

        [Test]
        public void SampleKeepsWhatItHolds()
        {
            // The round trip would also pass for a sample that lost its contents on load and save
            // alike; so check that the data of every kind of entity is in the loaded room.
            Room room = LoadRoom(ProjectSamples.LoadDocument(ProjectSamples.FindFile(SampleFile)));

            Assert.AreEqual(2, room.MaskResolution);
            Assert.AreEqual(2, room.BackgroundCount);
            Assert.AreEqual(640, room.Width);
            Assert.AreEqual(1.5f, room.FaceDirectionRatio);
            Assert.IsFalse(room.BackgroundAnimationEnabled);
            Assert.AreEqual(630, room.RightEdgeX);
            Assert.AreEqual("room_Load", room.OnLoad);
            Assert.AreEqual("room_RepExec", room.OnRepExec);
            Assert.AreEqual("5", room.Properties.PropertyValues["Weight"].Value);

            Assert.AreEqual(2, room.Objects.Count, "objects");
            RoomObject door = room.Objects[0];
            Assert.AreEqual("oDoor", door.ScriptName);
            Assert.AreEqual(BlendMode.Screen, door.BlendMode);
            Assert.AreEqual(200, door.Opacity);
            Assert.AreEqual(0.75f, door.GraphicAnchor.Y);
            Assert.AreEqual(new Rectangle(-5, -2, 10, 4), door.BlockingRectangle);
            Assert.IsFalse(door.Visible);
            Assert.AreEqual("oDoor_AnyClick", door.OnAnyClick);
            Assert.AreEqual("oDoor_Look", door.Interactions.ScriptFunctionNames["Curs0002"]);
            Assert.AreEqual("True", door.Properties.PropertyValues["Fragile"].Value);
            Assert.AreEqual(1, room.Objects[1].ID);

            Assert.AreEqual(Room.MAX_HOTSPOTS, room.Hotspots.Count, "hotspots");
            RoomHotspot window = room.Hotspots[1];
            Assert.AreEqual("hWindow", window.ScriptName);
            Assert.AreEqual(new Point(50, 160), window.WalkToPoint);
            Assert.AreEqual("hWindow_WalkOn", window.OnWalkOn);
            Assert.AreEqual("hWindow_Look", window.Interactions.ScriptFunctionNames["Curs0002"]);
            Assert.AreEqual("the window", window.Properties.PropertyValues["Comment"].Value);

            Assert.AreEqual(Room.MAX_WALKABLE_AREAS, room.WalkableAreas.Count, "walkable areas");
            RoomWalkableArea floor = room.WalkableAreas[1];
            Assert.AreEqual("waFloor", floor.ScriptName);
            Assert.IsTrue(floor.UseContinuousScaling);
            Assert.AreEqual(50, floor.MinScalingLevel);
            Assert.AreEqual(120, floor.MaxScalingLevel);
            Assert.AreEqual("2", floor.Properties.PropertyValues["Weight"].Value);

            Assert.AreEqual(Room.MAX_WALK_BEHINDS, room.WalkBehinds.Count, "walk-behinds");
            Assert.AreEqual("wbPillar", room.WalkBehinds[1].ScriptName);
            Assert.AreEqual(170, room.WalkBehinds[1].Baseline);

            Assert.AreEqual(Room.MAX_REGIONS, room.Regions.Count, "regions");
            RoomRegion shadow = room.Regions[1];
            Assert.AreEqual("rShadow", shadow.ScriptName);
            Assert.IsTrue(shadow.UseColourTint);
            Assert.AreEqual(-40, shadow.LightLevel);
            Assert.AreEqual(200, shadow.TintSaturation);
            Assert.AreEqual("rShadow_WalksOff", shadow.OnWalksOff);
            Assert.AreEqual("a dark corner", shadow.Properties.PropertyValues["Comment"].Value);
        }
    }
}
