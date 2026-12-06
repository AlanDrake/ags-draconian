using AGS.Native;
using AGS.Types;
using NUnit.Framework;
using System;
using System.Drawing;
using System.Drawing.Imaging;
using System.IO;

namespace AGS.Editor
{
    /// <summary>
    /// The sprite file as the native library holds it (agsnative.cpp, reset_sprite_file): the editor reads
    /// sprites from acsprset.spr by the offsets of its load, so no other handle may write into the file while it
    /// is held; reading and copying it stay possible, the editor's own reader and save work, and a file the
    /// library no longer holds is free. A handle of this process is refused as another process's is.
    /// </summary>
    [TestFixture]
    public class NativeSpriteFileTests
    {
        private NativeMethods _native;
        private string _oldDirectory;
        private string _oldTemp;
        private string _dir;
        private string _project;

        private string ProjectSpriteFile
        {
            get { return Path.Combine(_project, ProjectFormat.SPRITE_FILE_NAME); }
        }

        [OneTimeSetUp]
        public void StartTheLibrary()
        {
            _oldDirectory = Directory.GetCurrentDirectory();
            _oldTemp = Environment.GetEnvironmentVariable("TMP");
            _dir = Path.Combine(Path.GetTempPath(), "ags-native-sprites-" + Path.GetRandomFileName());
            Directory.CreateDirectory(_dir);
            // The library opens the sprite file of the current directory when it starts, the editor's own
            File.Copy(Path.Combine(TestContext.CurrentContext.TestDirectory, ProjectFormat.SPRITE_FILE_NAME),
                Path.Combine(_dir, ProjectFormat.SPRITE_FILE_NAME));
            Directory.SetCurrentDirectory(_dir);
            _native = new NativeMethods(AGS.Types.Version.AGS_EDITOR_VERSION);
            _native.Initialize();
        }

        [OneTimeTearDown]
        public void StopTheLibrary()
        {
            _native.Shutdown();
            Directory.SetCurrentDirectory(_oldDirectory);
            Directory.Delete(_dir, true);
        }

        [SetUp]
        public void LoadAProject()
        {
            _project = MakeProject("project");
            LoadSpriteFileOf(_project);
        }

        [TearDown]
        public void LetTheProjectGo()
        {
            Environment.SetEnvironmentVariable("TMP", _oldTemp);
            LoadSpriteFileOf(_dir);
            Directory.Delete(_project, true);
        }

        // As the editor loads a project: the current directory and the library's folder are the project's
        private void LoadSpriteFileOf(string folder)
        {
            Directory.SetCurrentDirectory(folder);
            _native.NewWorkingDirSet(folder);
            _native.LoadNewSpriteFile();
        }

        private string MakeProject(string name)
        {
            string folder = Path.Combine(_dir, name + "-" + Path.GetRandomFileName());
            Directory.CreateDirectory(folder);
            WriteSpriteFile(Path.Combine(folder, ProjectFormat.SPRITE_FILE_NAME), Color.Red);
            return folder;
        }

        private static void WriteSpriteFile(string path, Color color)
        {
            using (var writer = new SpriteFileWriter(path))
            using (var bmp = new Bitmap(2, 2, PixelFormat.Format32bppArgb))
            {
                for (int y = 0; y < 2; ++y)
                    for (int x = 0; x < 2; ++x)
                        bmp.SetPixel(x, y, color);
                writer.Begin(0, SpriteCompression.None);
                writer.WriteBitmap(bmp);
                writer.End();
            }
        }

        private static FileStream OpenForWriting(string path)
        {
            return new FileStream(path, FileMode.Open, FileAccess.Write, FileShare.ReadWrite);
        }

        private static void AssertWriteIsRefused(string path)
        {
            Assert.Throws<IOException>(() => OpenForWriting(path).Dispose(), path);
        }

        [Test]
        public void NoOtherHandleWritesIntoTheHeldFile()
        {
            byte[] before = File.ReadAllBytes(ProjectSpriteFile);
            // A load of the same file again opens it beside the first handle, which the sprite set then closes
            _native.LoadNewSpriteFile();

            AssertWriteIsRefused(ProjectSpriteFile);
            Assert.Throws<IOException>(() => File.WriteAllBytes(ProjectSpriteFile, new byte[] { 1, 2, 3 }));
            Assert.That(File.ReadAllBytes(ProjectSpriteFile), Is.EqualTo(before));
        }

        [Test]
        public void TheHeldFileIsReadAndCopied()
        {
            // The editor's own second reader, as the recreation of the sprite file opens it
            using (var reader = new SpriteFileReader(ProjectSpriteFile))
            using (Bitmap sprite = reader.LoadSprite(0))
            {
                Assert.That(sprite, Is.Not.Null);
                Assert.That(sprite.GetPixel(1, 1).ToArgb() & 0xFFFFFF, Is.EqualTo(Color.Red.ToArgb() & 0xFFFFFF));
            }

            using (var stream = new FileStream(ProjectSpriteFile, FileMode.Open, FileAccess.Read, FileShare.ReadWrite))
            {
                Assert.That(stream.ReadByte(), Is.Not.EqualTo(-1));
            }
            string copy = Path.Combine(_project, "copy.spr");
            File.Copy(ProjectSpriteFile, copy);
            Assert.That(File.ReadAllBytes(copy), Is.EqualTo(File.ReadAllBytes(ProjectSpriteFile)));
        }

        [Test]
        public void AFileIsLetGoWhenAnotherIsLoaded()
        {
            string other = MakeProject("other");
            try
            {
                LoadSpriteFileOf(other);

                using (OpenForWriting(ProjectSpriteFile)) { }
                AssertWriteIsRefused(Path.Combine(other, ProjectFormat.SPRITE_FILE_NAME));
            }
            finally
            {
                LoadSpriteFileOf(_project);
                Directory.Delete(other, true);
            }
        }

        // A file that another program has open for writing at the load is read as before the hold, without it: a
        // failed load would make the editor replace the project's sprite file by an empty one
        [TestCase(FileShare.ReadWrite)]
        [TestCase(FileShare.ReadWrite | FileShare.Delete)]
        public void AFileOpenForWritingElsewhereIsLoadedWithoutTheHold(FileShare sharing)
        {
            string other = MakeProject("other");
            try
            {
                LoadSpriteFileOf(other);
                byte[] before = File.ReadAllBytes(ProjectSpriteFile);
                using (new FileStream(ProjectSpriteFile, FileMode.Open, FileAccess.Write, sharing))
                {
                    Assert.DoesNotThrow(() => LoadSpriteFileOf(_project));
                    using (Bitmap sprite = _native.GetSpriteBitmap(0))
                    {
                        Assert.That(sprite.Size, Is.EqualTo(new Size(2, 2)));
                    }
                }
                Assert.That(File.ReadAllBytes(ProjectSpriteFile), Is.EqualTo(before));
                Assert.That(Directory.GetFiles(_project, "backup_*"), Is.Empty);
            }
            finally
            {
                LoadSpriteFileOf(_project);
                Directory.Delete(other, true);
            }
        }

        // ReplaceSpriteFile lets the file go, moves it to the backup, moves the new one in and holds that
        [Test]
        public void TheEditorsSaveReplacesTheFileAndHoldsTheNewOne()
        {
            byte[] old = File.ReadAllBytes(ProjectSpriteFile);
            string saved = Path.Combine(_dir, "saved.spr");
            WriteSpriteFile(saved, Color.Blue);
            byte[] savedBytes = File.ReadAllBytes(saved);

            _native.ReplaceSpriteFile(saved, string.Empty);

            Assert.That(File.Exists(saved), Is.False, "moved");
            Assert.That(File.ReadAllBytes(ProjectSpriteFile), Is.EqualTo(savedBytes));
            string backup = Path.Combine(_project, "backup_" + ProjectFormat.SPRITE_FILE_NAME);
            Assert.That(File.ReadAllBytes(backup), Is.EqualTo(old));
            using (OpenForWriting(backup)) { }
            AssertWriteIsRefused(ProjectSpriteFile);
        }

        // A save that cannot move its file into the project (another handle holds the file without delete
        // sharing, as a second editor of the project does) goes on from the temporary file, which the library
        // opens by its full path and holds
        [Test]
        public void ASaveThatCannotReplaceTheFileGoesOnFromTheTemporaryFile()
        {
            byte[] before = File.ReadAllBytes(ProjectSpriteFile);
            // The save's temporary files go into the test's folder
            Environment.SetEnvironmentVariable("TMP", _dir);
            Game game = new Game();
            game.Settings.OptimizeSpriteStorage = true; // other storage than the file's: the save writes it
            AGSEditorException error;
            using (new FileStream(ProjectSpriteFile, FileMode.Open, FileAccess.Read, FileShare.Read))
            {
                error = Assert.Throws<AGSEditorException>(() => _native.SaveGame(game));
            }

            Assert.That(error.Message, Does.Contain("saved to a temporary location"));
            string[] lines = error.Message.Split(new[] { Environment.NewLine }, StringSplitOptions.None);
            string temporary = lines[lines.Length - 1];
            Assert.That(Path.GetDirectoryName(temporary), Is.EqualTo(_dir.TrimEnd(Path.DirectorySeparatorChar)));
            AssertWriteIsRefused(temporary);
            Assert.That(File.ReadAllBytes(ProjectSpriteFile), Is.EqualTo(before));
        }

        // A sprite file cut in the middle of its second sprite's data, as a file truncated while the editor was
        // closed: the save that copies that sprite from the file fails, the project's file is not touched and no
        // temporary file is left
        [Test]
        public void ASaveFromACutFileFailsAndLeavesNoTemporaryFile()
        {
            using (var writer = new SpriteFileWriter(ProjectSpriteFile + ".whole"))
            using (var bmp = new Bitmap(2, 2, PixelFormat.Format32bppArgb))
            {
                writer.Begin(0, SpriteCompression.None);
                writer.WriteBitmap(bmp);
                writer.WriteBitmap(bmp);
                writer.End();
            }
            byte[] whole = File.ReadAllBytes(ProjectSpriteFile + ".whole");
            File.Delete(ProjectSpriteFile + ".whole");
            byte[] cut = new byte[whole.Length - 8];
            Array.Copy(whole, cut, cut.Length);
            LoadSpriteFileOf(_dir);
            File.WriteAllBytes(ProjectSpriteFile, cut);
            LoadSpriteFileOf(_project);
            string temp = Path.Combine(_project, "temp");
            Directory.CreateDirectory(temp);
            Environment.SetEnvironmentVariable("TMP", temp);
            Game game = new Game();
            game.Settings.OptimizeSpriteStorage = false;
            game.Settings.CompressSpritesType = SpriteCompression.None; // the file's: the sprite's bytes are copied
            _native.DeleteSprite(0); // a change: the save writes the file

            AGSEditorException error = Assert.Throws<AGSEditorException>(() => _native.SaveGame(game));

            Assert.That(error.Message, Does.Contain("sprite 1"));
            Assert.That(File.ReadAllBytes(ProjectSpriteFile), Is.EqualTo(cut));
            Assert.That(Directory.GetFiles(temp), Is.Empty);
            Assert.That(Directory.GetFiles(_project, "backup_*"), Is.Empty);
        }
    }
}
