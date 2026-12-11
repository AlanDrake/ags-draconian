using AGS.Types;
using NUnit.Framework;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;

namespace AGS.Editor
{
    /// <summary>
    /// What the editor does to a project's files and its Game after a load, in the core: the dialogs'
    /// files (ProjectDialogs), the standard folders and the relative source paths (ProjectPaths), the
    /// legacy translation sources (ProjectTranslations) and the fonts (ProjectFonts).
    ///
    /// Each test works in a project folder of its own in the temporary directory, which it makes the
    /// current directory, as the editor does with a project's folder (these functions take paths
    /// relative to it); the TearDown restores the current directory and deletes the folder.
    /// </summary>
    [TestFixture]
    public class ProjectFilesTests
    {
        private string _oldDirectory;
        private string _projectDir;

        [SetUp]
        public void SetUp()
        {
            _oldDirectory = Directory.GetCurrentDirectory();
            _projectDir = Path.Combine(Path.GetTempPath(), "ags-core-test-" + Path.GetRandomFileName());
            Directory.CreateDirectory(_projectDir);
            Directory.SetCurrentDirectory(_projectDir);
        }

        [TearDown]
        public void TearDown()
        {
            Directory.SetCurrentDirectory(_oldDirectory);
            Directory.Delete(_projectDir, true);
            ProjectSamples.ResetSharedState();
        }

        // --- ProjectDialogs ---

        [Test]
        public void DialogFilesAreReadIntoTheDialogsOfALoadedGame()
        {
            Game saved = ProjectSamples.LoadGame();
            Directory.CreateDirectory(Dialog.DIALOG_FILES_DIRECTORY);
            saved.Dialogs[0].ShowTextParser = !saved.Dialogs[0].ShowTextParser;
            foreach (Dialog dialog in saved.Dialogs)
            {
                ProjectDialogs.SaveDialogToXml(dialog);
            }

            Game loaded = ProjectSamples.LoadGame();
            Assert.That(loaded.Dialogs[0].ShowTextParser, Is.Not.EqualTo(saved.Dialogs[0].ShowTextParser));
            foreach (Dialog dialog in loaded.Dialogs)
            {
                ProjectDialogs.LoadDialogFiles(dialog);
            }

            Assert.That(loaded.Dialogs.Select(d => d.ToXmlDocument().OuterXml),
                Is.EqualTo(saved.Dialogs.Select(d => d.ToXmlDocument().OuterXml)));
        }

        [Test]
        public void ADialogWithoutAFileIsLeftAsItIs()
        {
            Game game = ProjectSamples.LoadGame();
            Dialog dialog = game.Dialogs[0];
            string before = dialog.ToXmlDocument().OuterXml;

            ProjectDialogs.LoadDialogFiles(dialog);

            Assert.That(dialog.ToXmlDocument().OuterXml, Is.EqualTo(before));
        }

        // --- ProjectPaths ---

        [Test]
        public void TheStandardFoldersAreCreated()
        {
            ProjectPaths.EnsureStandardSubFoldersExist();

            Assert.That(Directory.Exists("Speech"), Is.True);
            Assert.That(Directory.Exists("AudioCache"), Is.True);
            Assert.That(Directory.Exists(Path.Combine("Compiled", "Data")), Is.True);
        }

        // The replace of a path's base, relative to the project's folder (the WinForms editor's "Replace source paths")
        [Test]
        public void APathsBaseIsReplacedRelativeToTheProject()
        {
            string newPath;
            Assert.That(ProjectPaths.ReplacePathBaseProjectRelative("Sounds/door.ogg", "Sounds", "Moved/Audio", _projectDir, out newPath), Is.True);
            Assert.That(newPath, Is.EqualTo("Moved/Audio/door.ogg"));
            Assert.That(ProjectPaths.ReplacePathBaseProjectRelative(Path.Combine(_projectDir, "Sounds", "b.ogg"), Path.Combine(_projectDir, "Sounds"),
                "Other", _projectDir, out newPath), Is.True);
            Assert.That(newPath, Is.EqualTo("Other/b.ogg"), "an absolute path in the project");
            Assert.That(ProjectPaths.ReplacePathBaseProjectRelative("Sounds/a/b.ogg", "Sounds", "Other", _projectDir, out newPath), Is.True);
            Assert.That(newPath, Is.EqualTo("Other/a/b.ogg"), "the folders below the old base kept");
            Assert.That(ProjectPaths.ReplacePathBaseProjectRelative("Sounds/a/b.ogg", "Sounds/", "Other/", _projectDir, out newPath), Is.True);
            Assert.That(newPath, Is.EqualTo("Other/a/b.ogg"), "bases with a separator at their end");
            Assert.That(ProjectPaths.ReplacePathBaseProjectRelative("My Sounds/la mer/vague 1.ogg", "My Sounds", "New Sounds", _projectDir, out newPath),
                Is.True);
            Assert.That(newPath, Is.EqualTo("New Sounds/la mer/vague 1.ogg"), "spaces");
            Assert.That(ProjectPaths.ReplacePathBaseProjectRelative("Sons/été/clé.ogg", "Sons", "Bruits", _projectDir, out newPath), Is.True);
            Assert.That(newPath, Is.EqualTo("Bruits/été/clé.ogg"), "non-ASCII characters");
            Assert.That(ProjectPaths.ReplacePathBaseProjectRelative("SoundsExtra/b.ogg", "Sounds", "Other", _projectDir, out newPath), Is.False,
                "a folder whose name starts with the base's is not under it");
            Assert.That(newPath, Is.EqualTo("SoundsExtra/b.ogg"));
            Assert.That(ProjectPaths.ReplacePathBaseProjectRelative("Music/theme.ogg", "Sounds", "Moved", _projectDir, out newPath), Is.False);
            Assert.That(newPath, Is.EqualTo("Music/theme.ogg"), "a path not under the old base stays");
            string outside = Path.Combine(Path.GetTempPath(), "elsewhere");
            Assert.That(ProjectPaths.ReplacePathBaseProjectRelative("Sounds/door.ogg", "Sounds", outside, _projectDir, out newPath), Is.True);
            Assert.That(newPath, Is.EqualTo(Path.Combine(outside, "door.ogg")), "a new base outside the project stays absolute");
        }

        [Test]
        public void SourcePathsInTheProjectFolderBecomeRelative()
        {
            Game game = ProjectSamples.LoadGame();
            game.DirectoryPath = _projectDir;
            Sprite sprite = game.RootSpriteFolder.GetAllSpritesFromAllSubFolders().First();
            sprite.SourceFile = Path.Combine(_projectDir, "Art", "hero.png");
            AudioClip clip = game.RootAudioClipFolder.GetAllAudioClipsFromAllSubFolders().First();
            clip.SourceFileName = Path.Combine(_projectDir, "Music", "theme.ogg");
            string outside = Path.Combine(Path.GetTempPath(), "elsewhere", "song.ogg");
            AudioClip other = game.RootAudioClipFolder.GetAllAudioClipsFromAllSubFolders().Last();
            other.SourceFileName = outside;

            ProjectPaths.MakeSourcePathsRelative(game);

            Assert.That(sprite.SourceFile, Is.EqualTo("Art/hero.png"));
            Assert.That(clip.SourceFileName, Is.EqualTo("Music/theme.ogg"));
            Assert.That(other.SourceFileName, Is.EqualTo(outside), "a path outside the project stays absolute");
            Assert.That(clip.CacheFileName, Is.EqualTo(Path.Combine("AudioCache", string.Format("au{0:X6}.ogg", clip.Index))));
        }

        // The answers of Path::MakeStoredPath (Common/test/path_test.cpp), the same on every system
        [TestCase(@"Music\theme.ogg", "Music/theme.ogg")]
        [TestCase("Music/theme.ogg", "Music/theme.ogg")]
        [TestCase(@"..\shared/Art\hero.png", "../shared/Art/hero.png")]
        [TestCase("theme.ogg", "theme.ogg")]
        [TestCase("", "")]
        [TestCase(null, null)]
        [TestCase(@"C:\Fonts\arial.ttf", @"C:\Fonts\arial.ttf")]
        [TestCase(@"c:Fonts\arial.ttf", @"c:Fonts\arial.ttf")]
        [TestCase(@"\\server\share\a.png", @"\\server\share\a.png")]
        [TestCase(@"\Art\a.png", @"\Art\a.png")]
        [TestCase(@"/home/ags/Art\a.png", @"/home/ags/Art\a.png")]
        public void AStoredPathHasSlashesUnlessItIsAbsoluteOnSomeSystem(string path, string stored)
        {
            Assert.That(ProjectPaths.MakeStoredPath(path), Is.EqualTo(stored));
        }

        // --- ProjectTranslations ---

        private static Game GameWithTranslation(int versionIndex)
        {
            var game = new Game();
            game.SavedXmlVersionIndex = versionIndex;
            game.Translations.Add(new Translation("French", "en_US"));
            File.WriteAllText("French.trs", "//#NormalFont=2\nHello\nBonjour\n", new UTF8Encoding(false));
            return game;
        }

        [Test]
        public void ALegacyTranslationSourceBecomesAPoFile()
        {
            // 3999907: the version index from which projects keep PO sources
            Game game = GameWithTranslation(3999906);

            ProjectTranslations.ConvertTranslationsToPOFormat(game);

            Translation translation = game.Translations[0];
            Assert.That(translation.TranslatedEntries["Hello"].Value, Is.EqualTo("Bonjour"));
            Assert.That(translation.NormalFont, Is.EqualTo(2));
            Assert.That(File.Exists("French.trs"), Is.False);
            Assert.That(File.ReadAllText("French.po"), Does.Contain("msgstr \"Bonjour\""));
        }

        [Test]
        public void APoProjectKeepsItsLegacySources()
        {
            Game game = GameWithTranslation(3999907);

            ProjectTranslations.ConvertTranslationsToPOFormat(game);

            Assert.That(File.Exists("French.trs"), Is.True);
            Assert.That(File.Exists("French.po"), Is.False);
            Assert.That(game.Translations[0].TranslatedEntries, Is.Empty);
        }

        // --- ProjectFonts ---

        // The default font file as the repository has it, which the core embeds
        internal static byte[] DefaultFontFile()
        {
            return File.ReadAllBytes(ProjectSamples.FindFile(Path.Combine("Editor", "AGS.Editor.Core", "Resources", "AGSFNT0.WFN")));
        }

        [Test]
        public void AGameWithoutFontsGetsTheDefaultFont()
        {
            var game = new Game();

            ProjectFonts.PostGameLoadInit(game);

            byte[] written = File.ReadAllBytes(Path.Combine("Fonts", "AGSFNT0.WFN"));
            Assert.That(written, Is.Not.Empty);
            Assert.That(written, Is.EqualTo(DefaultFontFile()));
            Assert.That(game.FontFiles.Select(ff => ff.FileName + " " + ff.FileFormat), Is.EqualTo(new[] { "AGSFNT0.WFN WFN" }));
            Assert.That(game.Fonts.Count, Is.EqualTo(1));
            Assert.That(game.Fonts[0].Name, Is.EqualTo("Default"));
            Assert.That(game.Fonts[0].FontFile, Is.SameAs(game.FontFiles[0]));
        }

        [Test]
        public void TheDefaultFontFileIsNotWrittenAgainWhenItIsThere()
        {
            Directory.CreateDirectory("Fonts");
            File.WriteAllBytes(Path.Combine("Fonts", "AGSFNT0.WFN"), new byte[] { 1 });
            var game = new Game();

            ProjectFonts.PostGameLoadInit(game);

            Assert.That(File.ReadAllBytes(Path.Combine("Fonts", "AGSFNT0.WFN")), Is.EqualTo(new byte[] { 1 }));
            Assert.That(game.FontFiles.Count, Is.EqualTo(1));
        }

        [Test]
        public void TheFontsOfALoadedGameAreBoundToTheirFiles()
        {
            Game game = ProjectSamples.LoadGame();
            Assume.That(game.FontFiles, Is.Not.Empty);

            ProjectFonts.PostGameLoadInit(game);

            Assert.That(File.Exists(Path.Combine("Fonts", "AGSFNT0.WFN")), Is.False, "a game with fonts got the default font file");

            foreach (AGS.Types.Font font in game.Fonts)
            {
                Assert.That(font.FontFile, Is.SameAs(game.FontFiles.FirstOrDefault(ff => ff.FileName == font.FontFileName)), font.Name);
            }
            Assert.That(game.FontFiles.All(ff => ff.FileFormat == FontFileFormat.WFN || ff.FileFormat == FontFileFormat.TTF), Is.True);
        }
    }
}
