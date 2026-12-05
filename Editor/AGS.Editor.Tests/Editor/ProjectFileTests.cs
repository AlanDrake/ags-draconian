using AGS.Types;
using NUnit.Framework;
using System.IO;
using System.Text;
using System.Xml;

namespace AGS.Editor
{
    /// <summary>
    /// ProjectFile.ReadUserData, the reader of the project's user data file (Game.agf.user): what it
    /// accepts and refuses. The editor resets the file when it is refused (AGSEditor.LoadUserDataFile).
    /// </summary>
    [TestFixture]
    public class ProjectFileTests
    {
        private string _file;

        [SetUp]
        public void SetUp()
        {
            _file = Path.GetTempFileName();
        }

        [TearDown]
        public void TearDown()
        {
            File.Delete(_file);
        }

        private XmlNode Read(string text)
        {
            File.WriteAllText(_file, text, new UTF8Encoding(false));
            return ProjectFile.ReadUserData(_file);
        }

        private static string UserData(string attributes, string content = "")
        {
            return "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<AGSEditorUserData " + attributes + ">" + content + "</AGSEditorUserData>";
        }

        [Test]
        public void ReadsTheCurrentVersionAndReturnsTheRoot()
        {
            XmlNode root = Read(UserData("Version=\"" + ProjectFormat.LATEST_USER_DATA_VERSION + "\" EditorVersion=\"4.0.0.34\"",
                "<WorkspaceState />"));

            Assert.That(root.Name, Is.EqualTo(ProjectFormat.XML_USER_DATA_ROOT_NODE_NAME));
            Assert.That(root.SelectSingleNode("WorkspaceState"), Is.Not.Null);
        }

        [TestCase("4.0.0.20")]
        [TestCase("3.6.3.13")]
        [TestCase("3.0.2.1")]
        public void ReadsAnOlderVersion(string version)
        {
            Assert.That(Read(UserData("Version=\"" + version + "\"")), Is.Not.Null);
        }

        [TestCase("3.0.2.1", 1)]
        [TestCase("3.5.1.0", 4)]
        public void ReadsAVersionIndexInItsRange(string version, int index)
        {
            Assert.That(Read(UserData("Version=\"" + version + "\" VersionIndex=\"" + index + "\"")), Is.Not.Null);
        }

        [Test]
        public void RefusesAnotherRoot()
        {
            var ex = Assert.Throws<AGSEditorException>(() => Read("<AGSEditorDocument Version=\"4.0.0.34\" />"));
            Assert.That(ex.Message, Does.Contain("not a valid AGS user data file"));
        }

        [Test]
        public void RefusesAnInvalidVersion()
        {
            var ex = Assert.Throws<AGSEditorException>(() => Read(UserData("Version=\"four\"")));
            Assert.That(ex.Message, Does.Contain("invalid version identifier"));
        }

        [Test]
        public void RefusesANewerVersion()
        {
            var ex = Assert.Throws<AGSEditorException>(() => Read(UserData("Version=\"99.0.0.0\"")));
            Assert.That(ex.Message, Does.Contain("from a newer version of AGS"));
        }

        [Test]
        public void RefusesANewerVersionNamingTheEditorThatWroteIt()
        {
            var ex = Assert.Throws<AGSEditorException>(() => Read(UserData("Version=\"99.0.0.0\" EditorVersion=\"99.1.2.3\"")));
            Assert.That(ex.Message, Does.Contain("from version 99.1.2.3 of AGS"));
        }

        [TestCase(0)]
        [TestCase(5)]
        public void RefusesAVersionIndexOutsideItsRange(int index)
        {
            // the version indexes were written from 3.0.2.1 to 4.0.0.19; 4 was the last one
            var ex = Assert.Throws<AGSEditorException>(() => Read(UserData("Version=\"3.5.1.0\" VersionIndex=\"" + index + "\"")));
            Assert.That(ex.Message, Does.Contain("from a newer version of AGS"));
        }

        [Test]
        public void IgnoresAVersionIndexFromVersion4_0_0_20On()
        {
            Assert.That(Read(UserData("Version=\"4.0.0.20\" VersionIndex=\"99\"")), Is.Not.Null);
        }

        [Test]
        public void RefusesAVersionOlderThan3_0_2_1()
        {
            var ex = Assert.Throws<AGSEditorException>(() => Read(UserData("Version=\"3.0.2.0\" EditorVersion=\"3.0.2\"")));
            Assert.That(ex.Message, Does.Contain("from version 3.0.2 of AGS"));
            Assert.That(ex.Message, Does.Contain("cannot be loaded"));
        }

        [Test]
        public void ADamagedFileThrows()
        {
            Assert.Throws<XmlException>(() => Read("<AGSEditorUserData Version=\"4.0.0.33\"><WorkspaceState>"));
        }

        [Test]
        public void AFileWithoutAVersionThrows()
        {
            // not an AGSEditorException: the reader takes the attribute's value without a check
            Assert.That(() => Read(UserData("")), Throws.Exception);
        }
    }
}
