using AGS.Editor.Utils;
using AGS.Native;
using AGS.Types;
using NUnit.Framework;
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Imaging;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Runtime.Serialization;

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

        [Test]
        public void ALoadedFileHasNoUnsavedChange()
        {
            _native.DeleteSprite(0);
            Assert.That(_native.HaveSpritesBeenModified(), Is.True);

            LoadSpriteFileOf(_project);

            Assert.That(_native.HaveSpritesBeenModified(), Is.False);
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

        // --- the MCP server's sprite store over the library (EditorSpriteStore), in this fixture since the library
        // starts once in a process ---

        private EditorSpriteStore Store()
        {
            return new EditorSpriteStore(new NativeProxy(_native), _editor);
        }

        // The game of the store's import, replace and put
        private Game _game;
        private AGSEditor _editor;

        // SpriteTools, which the store calls as the editor's sprite manager does, reaches the library and the game
        // through the editor's singletons (Factory.NativeProxy, Factory.AGSEditor.CurrentGame): they get the fixture's
        // library and a game of 32-bit colors in the project's folder, with the model's sprites 0 and 1 of
        // LoadTwoSprites, and the library the game's settings, as the editor gives them at a load. AGSEditor is made
        // without its constructor, which starts the editor; SpriteTools reads only its game
        private Game LoadTheEditorsGame()
        {
            _game = new Game();
            _game.DirectoryPath = _project;
            _game.Settings.ColorDepth = GameColorDepth.TrueColor;
            _game.RootSpriteFolder.Sprites.Add(new Sprite(0, 2, 2, 32, false));
            _game.RootSpriteFolder.Sprites.Add(new Sprite(1, 3, 5, 32, false));
            AGSEditor editor = _editor = (AGSEditor)FormatterServices.GetUninitializedObject(typeof(AGSEditor));
            typeof(AGSEditor).GetField("_game", BindingFlags.NonPublic | BindingFlags.Instance).SetValue(editor, _game);
            SetEditorSingletons(editor, new NativeProxy(_native));
            _native.GameSettingsChanged(_game);
            return _game;
        }

        private static void SetEditorSingletons(AGSEditor editor, NativeProxy native)
        {
            typeof(AGSEditor).GetField("_instance", BindingFlags.NonPublic | BindingFlags.Static).SetValue(null, editor);
            typeof(NativeProxy).GetField("_instance", BindingFlags.NonPublic | BindingFlags.Static).SetValue(null, native);
        }

        [TearDown]
        public void LetTheEditorsGameGo()
        {
            SetEditorSingletons(null, null);
            _game = null;
            _editor = null;
        }

        // A picture of 2 by 2 cells of 3 by 2 pixels, each cell of one color of CellColors, row by row
        private static readonly Color[] CellColors =
        {
            Color.FromArgb(255, 200, 10, 10), Color.FromArgb(255, 10, 200, 10), Color.FromArgb(255, 10, 10, 200), Color.FromArgb(255, 200, 200, 10),
        };

        private string WriteSheet()
        {
            string file = Path.Combine(_project, "sheet.png");
            using (var image = new Bitmap(6, 4, PixelFormat.Format32bppArgb))
            {
                for (int y = 0; y < 4; ++y)
                    for (int x = 0; x < 6; ++x)
                        image.SetPixel(x, y, CellColors[(y / 2) * 2 + x / 3]);
                image.Save(file, ImageFormat.Png);
            }
            return file;
        }

        private static readonly Rectangle[] SheetCells = new SpriteSheet(new Point(0, 0), new Size(3, 2), new Size(0, 0),
            SpriteImportTilingDirection.Right, 4).GetSpriteSelections(new Size(6, 4)).ToArray();

        // The sprite of the slot is of the size and of one color
        private void AssertSprite(int number, int width, int height, Color color)
        {
            Assert.That(_native.DoesSpriteExist(number), Is.True, "sprite " + number);
            using (Bitmap sprite = _native.GetSpriteBitmap(number))
            {
                Assert.That(sprite.Size, Is.EqualTo(new Size(width, height)), "sprite " + number);
                for (int y = 0; y < height; ++y)
                    for (int x = 0; x < width; ++x)
                        Assert.That(sprite.GetPixel(x, y).ToArgb(), Is.EqualTo(color.ToArgb()), "sprite " + number + " at " + x + "," + y);
            }
        }

        // The sheet's four cells into a new folder; undo empties their slots, and the redo puts the same pixels into the
        // same slots (ISpriteStore.Put into a slot that Remove emptied), with the same Sprite objects
        [Test]
        public void AnImportOfASheetIsUndoneAndMadeAgainWithTheSamePixels()
        {
            LoadTwoSprites();
            Game game = LoadTheEditorsGame();
            string sheet = WriteSheet();
            var changes = new CommandStack();
            var command = new ImportSpritesCommand(game, Store(), "Sheet", sheet, SheetCells, new[] { "spr_a", null, null, null },
                SpriteImportTransparency.LeaveAsIs);

            changes.Execute(command);

            Sprite[] made = command.Sprites.ToArray();
            Assert.That(made.Select(s => s.Number), Is.EqualTo(new[] { 2, 3, 4, 5 }));
            for (int i = 0; i < 4; ++i)
            {
                AssertSprite(2 + i, 3, 2, CellColors[i]);
                Assert.That(new[] { made[i].Width, made[i].Height, made[i].ColorDepth }, Is.EqualTo(new[] { 3, 2, 32 }));
            }
            // A file inside the project's folder is stored relative to it, as the editor's import stores it
            Assert.That(made[3].SourceFile, Is.EqualTo("sheet.png"));
            Assert.That(new[] { made[3].OffsetX, made[3].OffsetY, made[3].ImportWidth, made[3].ImportHeight }, Is.EqualTo(new[] { 3, 2, 3, 2 }));
            Assert.That(made[3].ImportAsTile, Is.True);
            Assert.That(made[0].ScriptName, Is.EqualTo("SPR_A"));
            Assert.That(game.RootSpriteFolder.SubFolders.Cast<SpriteFolder>().Single(f => f.Name == "Sheet").Sprites, Is.EqualTo(made));

            changes.Undo();
            Assert.That(Enumerable.Range(2, 4).Select(n => _native.DoesSpriteExist(n)), Is.All.False);
            Assert.That(game.RootSpriteFolder.SubFolders.Cast<SpriteFolder>().Any(f => f.Name == "Sheet"), Is.False);
            AssertSprite(1, 3, 5, Color.Blue);

            changes.Redo();
            for (int i = 0; i < 4; ++i)
            {
                AssertSprite(2 + i, 3, 2, CellColors[i]);
                Assert.That(game.RootSpriteFolder.FindSpriteByID(2 + i, true), Is.SameAs(made[i]));
                Assert.That(new[] { made[i].Width, made[i].Height, made[i].ColorDepth }, Is.EqualTo(new[] { 3, 2, 32 }));
            }
            Assert.That(made[3].SourceFile, Is.EqualTo("sheet.png"));
        }

        // The whole picture without a sheet: not a tile; a rectangle outside the picture is refused and makes nothing
        [Test]
        public void TheStoreImportsAWholePictureAndRefusesARectangleOutsideIt()
        {
            LoadTwoSprites();
            Game game = LoadTheEditorsGame();
            string sheet = WriteSheet();
            EditorSpriteStore store = Store();

            IList<Sprite> whole = store.Import(game.RootSpriteFolder, sheet, new[] { new Rectangle(0, 0, 6, 4) }, SpriteImportTransparency.LeaveAsIs);
            Assert.That(whole.Single().ImportAsTile, Is.False);
            Assert.That(new[] { whole[0].Width, whole[0].Height }, Is.EqualTo(new[] { 6, 4 }));
            Assert.That(game.RootSpriteFolder.Sprites.Last(), Is.SameAs(whole[0]));

            int count = game.RootSpriteFolder.Sprites.Count;
            Assert.That(Assert.Throws<AGSEditorException>(() => store.Import(game.RootSpriteFolder, sheet,
                new[] { new Rectangle(0, 0, 3, 2), new Rectangle(4, 0, 3, 2) }, SpriteImportTransparency.LeaveAsIs)).Message, Does.Contain("sheet.png"));
            Assert.That(game.RootSpriteFolder.Sprites.Count, Is.EqualTo(count));
            Assert.That(_native.DoesSpriteExist(3), Is.False);
        }

        // Sprite 1 (blue, 3 by 5) replaced with the sheet's last cell: its pixels and the fields of the import; undo puts
        // back the old pixels and fields, a redo the new ones
        [Test]
        public void AReplaceIsUndoneWithTheOldPixels()
        {
            LoadTwoSprites();
            Game game = LoadTheEditorsGame();
            string sheet = WriteSheet();
            Sprite one = game.RootSpriteFolder.FindSpriteByID(1, false);
            var changes = new CommandStack();

            changes.Execute(new ReplaceSpritesCommand(game, Store(), new[] { one }, sheet, new[] { SheetCells[3] }, SpriteImportTransparency.LeaveAsIs));

            AssertSprite(1, 3, 2, CellColors[3]);
            Assert.That(new[] { one.Width, one.Height, one.OffsetX, one.OffsetY }, Is.EqualTo(new[] { 3, 2, 3, 2 }));
            Assert.That(one.SourceFile, Is.EqualTo("sheet.png"));
            Assert.That(one.ImportAsTile, Is.True);

            changes.Undo();
            AssertSprite(1, 3, 5, Color.Blue);
            Assert.That(new[] { one.Width, one.Height, one.OffsetX, one.OffsetY }, Is.EqualTo(new[] { 3, 5, 0, 0 }));
            Assert.That(one.SourceFile, Is.EqualTo(string.Empty));
            Assert.That(one.ImportAsTile, Is.False);
            AssertSprite(0, 2, 2, Color.Red);

            changes.Redo();
            AssertSprite(1, 3, 2, CellColors[3]);
            Assert.That(one.SourceFile, Is.EqualTo("sheet.png"));
        }

        // The editor's save after an import and its undo writes the file it wrote before the import, but its ID
        [Test]
        public void AnUndoneImportLeavesTheSavedSpriteFileAsBefore()
        {
            LoadTwoSprites();
            Game game = LoadTheEditorsGame();
            string sheet = WriteSheet();
            Environment.SetEnvironmentVariable("TMP", _dir);
            game.Settings.OptimizeSpriteStorage = true; // other storage than the file's: the first save writes it
            _native.SaveGame(game);
            byte[] before = File.ReadAllBytes(ProjectSpriteFile);
            var changes = new CommandStack();

            changes.Execute(new ImportSpritesCommand(game, Store(), "Sheet", sheet, SheetCells, null, SpriteImportTransparency.LeaveAsIs));
            changes.Undo();
            _native.SaveGame(game);

            byte[] after = File.ReadAllBytes(ProjectSpriteFile);
            Assert.That(after.Length, Is.EqualTo(before.Length));
            Assert.That(after.Take(16).Concat(after.Skip(20)), Is.EqualTo(before.Take(16).Concat(before.Skip(20))));
        }

        private static Bitmap Solid(int width, int height, Color color)
        {
            var image = new Bitmap(width, height, PixelFormat.Format32bppArgb);
            for (int y = 0; y < height; ++y)
                for (int x = 0; x < width; ++x)
                    image.SetPixel(x, y, color);
            return image;
        }

        // The project's sprite file with two sprites: 0 red, 2 by 2, and 1 blue, 3 by 5
        private void LoadTwoSprites()
        {
            LoadSpriteFileOf(_dir);
            using (var writer = new SpriteFileWriter(ProjectSpriteFile))
            using (Bitmap red = Solid(2, 2, Color.Red))
            using (Bitmap blue = Solid(3, 5, Color.Blue))
            {
                writer.Begin(0, SpriteCompression.None);
                writer.WriteBitmap(red);
                writer.WriteBitmap(blue);
                writer.End();
            }
            LoadSpriteFileOf(_project);
        }

        [Test]
        public void TheStoreKeepsACopyOfASpritesPixels()
        {
            LoadTwoSprites();
            EditorSpriteStore store = Store();
            // The library's flag of a change outlives the load of another sprite file (LoadNewSpriteFile keeps it): a test
            // that changed the sprites before this one leaves it set
            bool modified = store.Modified;

            using (ISpritePixels kept = store.Keep(1))
            {
                Bitmap image = ((EditorSpriteStore.KeptPixels)kept).Image;
                Assert.That(image.Size, Is.EqualTo(new Size(3, 5)));
                Assert.That(image.GetPixel(2, 4).ToArgb(), Is.EqualTo(Color.Blue.ToArgb()));
                image.SetPixel(0, 0, Color.Lime);
            }
            using (Bitmap sprite = _native.GetSpriteBitmap(1))
            {
                Assert.That(sprite.GetPixel(0, 0).ToArgb(), Is.EqualTo(Color.Blue.ToArgb()), "a copy");
            }
            Assert.That(Assert.Throws<AGSEditorException>(() => store.Keep(7)).Message, Does.Contain("7"));
            Assert.That(store.Modified, Is.EqualTo(modified), "a keep changes nothing");
            Assert.That(store.MaxSprites, Is.EqualTo(90000));
        }

        [Test]
        public void TheStoresPictureIsAPngOfTheLayoutsSize()
        {
            LoadTwoSprites();

            SpritePicture picture = Store().Picture(new[] { 0, 1 }, 0, 1);

            SpriteSheetPicture.PageLayout layout = SpriteSheetPicture.LayoutPage(new[] { new Size(2, 2), new Size(3, 5) }, 0, 200, 0);
            Assert.That(picture.Png.Take(8), Is.EqualTo(new byte[] { 0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A }));
            Assert.That(new[] { picture.Width, picture.Height }, Is.EqualTo(new[] { layout.Width, layout.Height }));
            using (var sheet = new Bitmap(new MemoryStream(picture.Png)))
            {
                Assert.That(sheet.Size, Is.EqualTo(new Size(layout.Width, layout.Height)));
                int top = 2 + SpriteSheetPicture.LABEL_HEIGHT;
                Assert.That(sheet.GetPixel(2, top).ToArgb(), Is.EqualTo(Color.Red.ToArgb()));
                Assert.That(sheet.GetPixel(2 + layout.OuterWidth + 2, top).ToArgb(), Is.EqualTo(Color.Blue.ToArgb()));
            }
            Assert.That(picture.Numbers, Is.EqualTo(new[] { 0, 1 }));
            Assert.That(picture.Scale, Is.EqualTo(layout.Scale));
        }

        [Test]
        public void TheStoreRemovesASpriteAndSaysTheSpritesAreModified()
        {
            LoadTwoSprites();
            EditorSpriteStore store = Store();

            store.Remove(new Sprite(1, 3, 5));

            Assert.That(_native.DoesSpriteExist(1), Is.False);
            Assert.That(_native.DoesSpriteExist(0), Is.True);
            Assert.That(store.Modified, Is.True);
        }

        [Test]
        public void TheStoreReadsTheSizeOfAPictureFile()
        {
            string png = Path.Combine(_project, "seven.png");
            using (Bitmap image = Solid(7, 3, Color.Red))
            {
                image.Save(png, ImageFormat.Png);
            }
            string text = Path.Combine(_project, "not-a-picture.png");
            File.WriteAllText(text, "text");

            Assert.That(Store().ImageSize(png), Is.EqualTo(new Size(7, 3)));
            Assert.That(Assert.Throws<AGSEditorException>(() => Store().ImageSize(text)).Message, Does.Contain("not-a-picture.png"));
            Assert.That(Assert.Throws<AGSEditorException>(() => Store().ImageSize(Path.Combine(_project, "none.png"))).Message,
                Does.Contain("none.png"));
        }
    }
}
