using NUnit.Framework;
using System;
using System.IO;

namespace AGS.Types
{
    /// <summary>
    /// The stamp of a file (FileStamp: its length and last write time) and the stamps that a script and
    /// a dialog's script record when they read or write their file. The write times are set by the test,
    /// not waited for.
    /// </summary>
    [TestFixture]
    public class FileStampTests
    {
        private string _oldDirectory;
        private string _dir;
        private static readonly DateTime Time = new DateTime(2020, 1, 2, 3, 4, 5, DateTimeKind.Utc);

        [SetUp]
        public void SetUp()
        {
            _oldDirectory = Directory.GetCurrentDirectory();
            _dir = Path.Combine(Path.GetTempPath(), "ags-stamp-test-" + Path.GetRandomFileName());
            Directory.CreateDirectory(_dir);
            Directory.SetCurrentDirectory(_dir);
        }

        [TearDown]
        public void TearDown()
        {
            Directory.SetCurrentDirectory(_oldDirectory);
            Directory.Delete(_dir, true);
        }

        private static void Write(string fileName, string text, DateTime time)
        {
            File.WriteAllText(fileName, text);
            File.SetLastWriteTimeUtc(fileName, time);
        }

        [Test]
        public void TheSameFileHasTheSameStamp()
        {
            Write("a.txt", "abc", Time);

            FileStamp stamp = FileStamp.Read("a.txt");

            Assert.That(stamp.IsRecorded, Is.True);
            Assert.That(stamp.Exists, Is.True);
            Assert.That(stamp.Length, Is.EqualTo(3));
            Assert.That(stamp.LastWriteTimeUtc, Is.EqualTo(Time));
            Assert.That(FileStamp.Read("a.txt") == stamp, Is.True);
            Assert.That(FileStamp.Read("a.txt").Equals((object)stamp), Is.True);
            Assert.That(FileStamp.Read("a.txt").GetHashCode(), Is.EqualTo(stamp.GetHashCode()));
        }

        [Test]
        public void AnotherLengthOrTimeIsAnotherStamp()
        {
            Write("a.txt", "abc", Time);
            FileStamp stamp = FileStamp.Read("a.txt");

            Write("a.txt", "abcd", Time);
            Assert.That(FileStamp.Read("a.txt") != stamp, Is.True, "the length");

            Write("a.txt", "abc", Time.AddSeconds(1));
            Assert.That(FileStamp.Read("a.txt") != stamp, Is.True, "the time");

            Write("a.txt", "xyz", Time);
            Assert.That(FileStamp.Read("a.txt") == stamp, Is.True, "the same length and time: the stamp cannot tell");
        }

        [Test]
        public void AMissingFileHasAStampOfItsOwn()
        {
            FileStamp missing = FileStamp.Read("missing.txt");
            Write("a.txt", "", Time);

            Assert.That(missing.IsRecorded, Is.True);
            Assert.That(missing.Exists, Is.False);
            Assert.That(missing == FileStamp.Read("other-missing.txt"), Is.True);
            Assert.That(missing != FileStamp.Read("a.txt"), Is.True, "not an empty file");
            Assert.That(missing != default(FileStamp), Is.True, "not the stamp of nothing recorded");
            Assert.That(default(FileStamp).IsRecorded, Is.False);
        }

        [Test]
        public void AScriptKnowsWhetherItsFileChangedSinceItReadOrWroteIt()
        {
            var script = new Script("a.asc", "", false);
            Assert.That(script.FileChangedOnDisk(), Is.False, "nothing read or written");
            Write("a.asc", "// one", Time);

            script.LoadFromDisk();
            Assert.That(script.FileChangedOnDisk(), Is.False);
            Write("a.asc", "// one", Time.AddSeconds(1));
            Assert.That(script.FileChangedOnDisk(), Is.True);

            script.Text = "// two, a longer text";
            script.SaveToDisk();
            Assert.That(script.FileChangedOnDisk(), Is.False, "its own write");
            File.Delete("a.asc");
            Assert.That(script.FileChangedOnDisk(), Is.True, "gone");
        }

        [Test]
        public void ADialogScriptKnowsWhetherItsFileChangedSinceItReadOrWroteIt()
        {
            var script = new DialogScript("a.dasc", "");
            Assert.That(script.FileChangedOnDisk(), Is.False, "nothing read or written");
            Write("a.dasc", "// one", Time);

            script.LoadFromDisk();
            Assert.That(script.FileChangedOnDisk(), Is.False);
            Write("a.dasc", "// one, longer", Time);
            Assert.That(script.FileChangedOnDisk(), Is.True);

            script.Text = "// two";
            script.SaveToDisk();
            Assert.That(script.FileChangedOnDisk(), Is.False, "its own write");
        }

        // LoadFromDisk empties a script whose file cannot be read; TryLoadFromDisk keeps its text
        [Test]
        public void AFileThatCannotBeReadKeepsTheTextOfTryLoad()
        {
            var script = new Script("missing.asc", "// kept", false);
            var dialogScript = new DialogScript("missing.dasc", "// kept");

            Assert.That(script.TryLoadFromDisk(), Is.False);
            Assert.That(dialogScript.TryLoadFromDisk(), Is.False);
            Assert.That(script.Text, Is.EqualTo("// kept"));
            Assert.That(dialogScript.Text, Is.EqualTo("// kept"));

            script.LoadFromDisk();
            Assert.That(script.Text, Is.Empty, "as LoadFromDisk always did");
        }
    }
}
