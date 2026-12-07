using NUnit.Framework;
using System.Xml;

namespace AGS.Types
{
    [TestFixture]
    public class UnloadedRoomFolderTests
    {
        // Main
        //   Tests (marked)
        //     Deeper: room 11
        //   room 10 in Tests
        //   Shipped: room 2
        //   room 1
        private UnloadedRoomFolder _main;
        private UnloadedRoomFolder _tests;
        private UnloadedRoomFolder _deeper;
        private UnloadedRoomFolder _shipped;
        private UnloadedRoom _room1, _room2, _room10, _room11;

        [SetUp]
        public void SetUp()
        {
            _main = new UnloadedRoomFolder(UnloadedRoomFolder.MAIN_UNLOADED_ROOM_FOLDER_NAME);
            _tests = _main.CreateChildFolder("Tests");
            _tests.DebugOnly = true;
            _deeper = _tests.CreateChildFolder("Deeper");
            _shipped = _main.CreateChildFolder("Shipped");
            _main.SubFolders.Add(_tests);
            _main.SubFolders.Add(_shipped);
            _tests.SubFolders.Add(_deeper);
            _room1 = new UnloadedRoom(1);
            _room2 = new UnloadedRoom(2);
            _room10 = new UnloadedRoom(10);
            _room11 = new UnloadedRoom(11);
            _main.Items.Add(_room1);
            _shipped.Items.Add(_room2);
            _tests.Items.Add(_room10);
            _deeper.Items.Add(_room11);
        }

        [Test]
        public void FindsTheMarkedFolderThatHoldsARoom()
        {
            Assert.That(_main.FindDebugOnlyFolderOf(_room1), Is.Null);
            Assert.That(_main.FindDebugOnlyFolderOf(_room2), Is.Null);
            Assert.That(_main.FindDebugOnlyFolderOf(_room10), Is.SameAs(_tests));
            Assert.That(_main.FindDebugOnlyFolderOf(_room11), Is.SameAs(_tests));
            Assert.That(_main.FindDebugOnlyFolderOf(new UnloadedRoom(99)), Is.Null);
        }

        [Test]
        public void FindsTheOutermostMarkedFolder()
        {
            _deeper.DebugOnly = true;
            Assert.That(_main.FindDebugOnlyFolderOf(_room11), Is.SameAs(_tests));
            Assert.That(_main.FindDebugOnlyFolderOf(_deeper), Is.SameAs(_tests));
            _tests.DebugOnly = false;
            Assert.That(_main.FindDebugOnlyFolderOf(_room11), Is.SameAs(_deeper));
            Assert.That(_main.FindDebugOnlyFolderOf(_room10), Is.Null);
        }

        [Test]
        public void FindsTheMarkedFolderOfAFolder()
        {
            Assert.That(_main.FindDebugOnlyFolderOf(_tests), Is.SameAs(_tests));
            Assert.That(_main.FindDebugOnlyFolderOf(_deeper), Is.SameAs(_tests));
            Assert.That(_main.FindDebugOnlyFolderOf(_shipped), Is.Null);
            Assert.That(_main.FindDebugOnlyFolderOf(_main), Is.Null);
        }

        [Test]
        public void WritesDebugOnlyAttributeOnlyWhenSetAndReadsItBack()
        {
            XmlDocument doc = _main.ToXmlDocument();
            XmlNodeList marked = doc.SelectNodes("//UnloadedRoomFolder[@DebugOnly]");
            Assert.That(marked.Count, Is.EqualTo(1));
            Assert.That(marked[0].Attributes["Name"].Value, Is.EqualTo("Tests"));
            Assert.That(marked[0].Attributes["DebugOnly"].Value, Is.EqualTo("True"));

            UnloadedRoomFolder read = new UnloadedRoomFolder(doc.SelectSingleNode("UnloadedRoomFolder"), null);
            Assert.That(read.DebugOnly, Is.False);
            Assert.That(read.SubFolders[0].Name, Is.EqualTo("Tests"));
            Assert.That(read.SubFolders[0].DebugOnly, Is.True);
            Assert.That(read.SubFolders[0].SubFolders[0].DebugOnly, Is.False);
            Assert.That(read.SubFolders[1].DebugOnly, Is.False);
            Assert.That(read.FindDebugOnlyFolderOf(read.SubFolders[0].SubFolders[0].Items[0]), Is.SameAs(read.SubFolders[0]));
        }
    }
}
