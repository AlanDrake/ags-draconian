using AGS.Native;
using AGS.Types;
using NUnit.Framework;
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Imaging;
using System.IO;
using System.Linq;
using System.Xml;

namespace AGS.Editor
{
    /// <summary>
    /// The drawing of the C++/CLI bridge (AGS.Native) against ags_editor_native's (docs/refactor/PLAN.md 6.7c), pixel
    /// by pixel: what the bridge draws at scale 1 into a 32-bit bitmap's DC, and what a front end shows of the library's
    /// image in the same DC (a GUI blended onto the bridge's magenta first). Compared are the fonts' tables and texts
    /// and metrics, and GUIs of every control type: of a made-up game in 8-, 16- and 32-bit colors, whose fonts are the
    /// editor's default WFN font, at two sizes, and a TTF font of the system (Windows' Arial), plain, with an automatic
    /// outline and with the WFN font as its outline; and of the projects that the environment variable
    /// AGS_NATIVE_COMPARE_PROJECTS names (folders, separated by ';'; each copied before it is read), whose sprites are
    /// compared too, as the bridge's sprite set and the library's reader read them. With the environment variable
    /// AGS_NATIVE_DRAWING_RECORD set to a folder, the bridge's drawings of the made-up game are written there as PNGs too,
    /// as a record of the bridge's drawing that a later change is compared with.
    /// </summary>
    [TestFixture]
    public class NativeDrawingComparisonTests
    {
        private const string RECORD_VARIABLE = "AGS_NATIVE_DRAWING_RECORD";
        private const string PROJECTS_VARIABLE = "AGS_NATIVE_COMPARE_PROJECTS";
        private const string TTF_FILE = @"C:\Windows\Fonts\arial.ttf";
        private const string TEXT = "Hello, World! \u00c4\u00f6\u00fc \u00e9\u00e8\nA second line, wrapped where the width ends";
        private const int MISSING_SPRITE = 7;
        // What the DC holds before the bridge draws
        private const int DC_BACKGROUND = 0x010203;
        private const int TABLE_WIDTH = 16 * 26 + 2;
        private const int TEXT_WIDTH = 320;
        private const int TEXT_HEIGHT = 90;

        private string _record;
        private NativeMethods _native;
        private string _oldDirectory;
        private string _dir;
        // Every case compared: its name, and "" or how the two differ
        private readonly SortedDictionary<string, string> _cases = new SortedDictionary<string, string>(StringComparer.Ordinal);
        // The fonts that both have loaded, which hold their files open
        private int _fontsLoaded;

        // Where the library is right and the bridge is not: no case. (The bridge draws every GUI into one GUIMain, whose
        // opacity, position and visibility a text window keeps from the GUI drawn before it; the preview reads none of
        // them.)
        private static readonly KnownDifference[] Known = new KnownDifference[0];

        [OneTimeSetUp]
        public void StartBoth()
        {
            _record = Environment.GetEnvironmentVariable(RECORD_VARIABLE);
            if (!string.IsNullOrEmpty(_record))
            {
                Directory.CreateDirectory(_record);
            }
            _oldDirectory = Directory.GetCurrentDirectory();
            _dir = Path.Combine(Path.GetTempPath(), "ags-native-drawing-" + Path.GetRandomFileName());
            Directory.CreateDirectory(Path.Combine(_dir, "Fonts"));
            File.Copy(Path.Combine(TestContext.CurrentContext.TestDirectory, ProjectFormat.SPRITE_FILE_NAME),
                Path.Combine(_dir, ProjectFormat.SPRITE_FILE_NAME));
            using (Stream wfn = typeof(ProjectFonts).Assembly.GetManifestResourceStream("AGS.Editor.Resources.AGSFNT0.WFN"))
            using (Stream copy = File.Create(Path.Combine(_dir, "Fonts", "agsfnt0.wfn")))
            {
                wfn.CopyTo(copy);
            }
            File.Copy(TTF_FILE, Path.Combine(_dir, "Fonts", "agsfnt1.ttf"));
            _native = TestBridge.Native;
        }

        [OneTimeTearDown]
        public void LetGo()
        {
            ReleaseFonts();
            TestBridge.Release();
            Directory.SetCurrentDirectory(_oldDirectory);
            Directory.Delete(_dir, true);
        }

        // The library is checked before each test: a runner may not report the tests of a fixture whose one-time setup
        // failed
        [SetUp]
        public void Clear()
        {
            NativeComparison.RequireTheLibrary();
            _cases.Clear();
        }

        private void AssertTheCases(string what)
        {
            List<string> failures = KnownDifference.Failures(_cases, Known);
            int differing = _cases.Count(c => c.Value.Length > 0);
            TestContext.WriteLine("{0}: {1} cases compared, {2} differing, {3} failures", what, _cases.Count, differing,
                failures.Count);
            foreach (KeyValuePair<string, string> c in _cases.Where(c => c.Value.Length > 0))
            {
                TestContext.WriteLine("  differs: {0}: {1}", c.Key, c.Value);
            }
            Assert.That(failures, Is.Empty);
        }

        // Loads a folder's game into both: the bridge's working folder, sprite set and game; the library's game and
        // fonts, the fonts that the library refuses as cases
        private void LoadIntoBoth(string dir, Game game, string label)
        {
            Directory.SetCurrentDirectory(dir);
            _native.NewWorkingDirSet(dir);
            _native.LoadNewSpriteFile();
            _native.GameSettingsChanged(game);
            _native.PaletteColorsUpdated(game);
            // the game's fonts as the editor loads a game: each loaded again, also where a font of the same file and
            // size was loaded before
            for (int f = 0; f < game.Fonts.Count; ++f)
            {
                _native.OnGameFontUpdated(game, f, true);
            }
            _fontsLoaded = game.Fonts.Count;
            NativeFonts.Setup(dir, game);
            foreach (AGS.Types.Font font in game.Fonts)
            {
                string refused = string.Empty;
                try
                {
                    NativeFonts.Set(font, false);
                }
                catch (AGSEditorException e)
                {
                    refused = "the library refuses it: " + e.Message;
                }
                _cases.Add(label + "/font" + font.ID + " set", refused);
            }
        }

        // Unloads the fonts of both, whose files they hold open
        private void ReleaseFonts()
        {
            if (_fontsLoaded == 0)
            {
                return;
            }
            for (int f = 0; f < _fontsLoaded; ++f)
            {
                _native.UnloadFont(f);
            }
            _fontsLoaded = 0;
            NativeFonts.Setup(Path.GetTempPath(), new Game());
        }

        private delegate void DrawOnDC(IntPtr hdc);

        // What the bridge draws into a DC of the size; written to the record as name, when one is made
        private int[] BridgeDrawing(int width, int height, string recordName, DrawOnDC draw)
        {
            using (var bitmap = new Bitmap(width, height, PixelFormat.Format32bppArgb))
            {
                using (Graphics graphics = Graphics.FromImage(bitmap))
                {
                    graphics.Clear(Color.FromArgb(255, Color.FromArgb(DC_BACKGROUND)));
                    IntPtr hdc = graphics.GetHdc();
                    draw(hdc);
                    graphics.ReleaseHdc(hdc);
                }
                if (recordName != null && !string.IsNullOrEmpty(_record))
                {
                    bitmap.Save(Path.Combine(_record, recordName + ".png"), ImageFormat.Png);
                }
                return NativeComparison.Rgb(bitmap);
            }
        }

        private void Compare(string name, int width, int height, int[] bridge, Func<NativeImage> library, bool onMagenta)
        {
            string difference;
            try
            {
                using (NativeImage image = library())
                {
                    difference = NativeComparison.Difference(bridge,
                        NativeComparison.OnDc(image, width, height, DC_BACKGROUND, onMagenta), width);
                }
            }
            catch (AGSEditorException e)
            {
                bool bridgeDrewNothing = bridge.All(p => p == DC_BACKGROUND);
                difference = bridgeDrewNothing ? string.Empty : "the library refuses it: " + e.Message;
            }
            _cases.Add(name, difference);
        }

        private void CompareFonts(Game game, string label, string recordPrefix)
        {
            for (int f = 0; f < game.Fonts.Count; ++f)
            {
                int font = f;
                string record = recordPrefix != null ? recordPrefix + "-font" + f : null;
                Compare(label + "/font" + f + " table", TABLE_WIDTH, 8 * 30 + 2,
                    BridgeDrawing(TABLE_WIDTH, 8 * 30 + 2, record != null ? record + "-table" : null, hdc =>
                        _native.DrawFont((int)hdc, font, false, 0, 0, 0, 0, 24, 28, 2, 2, 16, 8, 0, 1f)),
                    () => NativeFonts.DrawTable(font, false, 0, 0, 24, 28, 2, 2, 16, 8, 0), false);
                Compare(label + "/font" + f + " table of valid characters", TABLE_WIDTH, 4 * 30 + 2,
                    BridgeDrawing(TABLE_WIDTH, 4 * 30 + 2, record != null ? record + "-table-valid" : null, hdc =>
                        _native.DrawFont((int)hdc, font, true, 0, 0, 0, 0, 24, 28, 2, 2, 16, 4, 30, 1f)),
                    () => NativeFonts.DrawTable(font, true, 0, 0, 24, 28, 2, 2, 16, 4, 30), false);
                Compare(label + "/font" + f + " text", TEXT_WIDTH, TEXT_HEIGHT,
                    BridgeDrawing(TEXT_WIDTH, TEXT_HEIGHT, record != null ? record + "-text" : null, hdc =>
                        _native.DrawTextUsingFont((int)hdc, TEXT, font, false, false, 0, 0, TEXT_WIDTH, TEXT_HEIGHT, 4, 2, 300, 1f)),
                    () => NativeFonts.DrawText(font, TEXT, TEXT_WIDTH, TEXT_HEIGHT, 4, 2, 300, false, false), false);
                Compare(label + "/font" + f + " text outlined right to left", TEXT_WIDTH, TEXT_HEIGHT,
                    BridgeDrawing(TEXT_WIDTH, TEXT_HEIGHT, record != null ? record + "-text-outline-rtl" : null, hdc =>
                        _native.DrawTextUsingFont((int)hdc, TEXT, font, true, true, 0, 0, TEXT_WIDTH, TEXT_HEIGHT, 4, 2, 300, 1f)),
                    () => NativeFonts.DrawText(font, TEXT, TEXT_WIDTH, TEXT_HEIGHT, 4, 2, 300, true, true), false);

                AGS.Types.FontMetrics metrics = _native.GetFontMetrics(f);
                if (record != null && !string.IsNullOrEmpty(_record))
                {
                    File.WriteAllText(Path.Combine(_record, record + "-metrics.txt"), string.Format("{0} {1} {2} {3}\n",
                        game.Fonts[f].FamilyName, game.Fonts[f].Height, metrics.LastCharCode, metrics.CharBBox));
                }
                string bridgeMetrics = string.Format("{0} {1} {2} {3} [{4}]", game.Fonts[f].FamilyName, game.Fonts[f].Height,
                    metrics.LastCharCode, metrics.CharBBox, string.Join(",", _native.GetFontValidCharacters(f)));
                string libraryMetrics;
                try
                {
                    NativeFontMetrics native = NativeFonts.GetMetrics(f);
                    libraryMetrics = string.Format("{0} {1} {2} {3} [{4}]", native.Name, native.RealHeight,
                        native.TopmostChar, native.CharBBox, string.Join(",", NativeFonts.GetCharCodes(f)));
                }
                catch (AGSEditorException e)
                {
                    libraryMetrics = "refused: " + e.Message;
                }
                _cases.Add(label + "/font" + f + " metrics",
                    bridgeMetrics == libraryMetrics ? string.Empty : "bridge " + bridgeMetrics + ", library " + libraryMetrics);
            }
        }

        // The sprites of the GUI, from the sprite file of the folder, as the front end would hold them
        private static Dictionary<int, NativeImage> SpritesOf(GUI gui, NativeSpriteFile file)
        {
            var sprites = new Dictionary<int, NativeImage>();
            foreach (int number in NativeGUIPreview.SpritesOf(gui))
            {
                NativeImage image = number <= file.Topmost ? file.Load(number) : null;
                if (image != null)
                {
                    sprites.Add(number, image);
                }
            }
            return sprites;
        }

        private void CompareGUI(GUI gui, string label, NativeSpriteFile file, string recordPrefix)
        {
            int width = gui.EditorWidth;
            int height = gui.EditorHeight;
            var normal = gui as NormalGUI;
            Dictionary<int, NativeImage> sprites = SpritesOf(gui, file);
            try
            {
                string name = label + "/" + (normal != null ? "GUI " : "text window ") + gui.Name;
                Compare(name, width, height,
                    BridgeDrawing(width, height, recordPrefix != null ? recordPrefix + "-" + gui.Name : null, hdc =>
                        _native.DrawGUI((int)hdc, 0, 0, gui, 1, 1f, 0, -1)),
                    () => NativeGUIPreview.Draw(gui, sprites, -1, 255), true);
                if (normal != null)
                {
                    int highlight = Math.Min(1, gui.Controls.Count - 1);
                    Compare(name + " highlighted, controls at transparency 50", width, height,
                        BridgeDrawing(width, height, recordPrefix != null ? recordPrefix + "-" + gui.Name + "-highlight-trans" : null,
                            hdc => _native.DrawGUI((int)hdc, 0, 0, gui, 1, 1f, 50, highlight)),
                        () => NativeGUIPreview.Draw(gui, sprites, highlight, (100 - 50) * 255 / 100), true);
                }
            }
            finally
            {
                foreach (NativeImage image in sprites.Values)
                {
                    image.Dispose();
                }
            }
        }

        private static Game MakeGame(GameColorDepth depth)
        {
            var game = new Game();
            game.Settings.ColorDepth = depth;
            game.Settings.AntiAliasFonts = true;
            game.Settings.ClipGUIControls = true;
            game.Fonts.Add(new AGS.Types.Font(0, "Wfn") { FontFileName = "agsfnt0.wfn", PointSize = 0, SizeMultiplier = 1 });
            game.Fonts.Add(new AGS.Types.Font(1, "WfnDouble") { FontFileName = "agsfnt0.wfn", PointSize = 0, SizeMultiplier = 2 });
            game.Fonts.Add(new AGS.Types.Font(2, "Ttf") { FontFileName = "agsfnt1.ttf", PointSize = 14 });
            game.Fonts.Add(new AGS.Types.Font(3, "TtfAutoOutline")
            {
                FontFileName = "agsfnt1.ttf", PointSize = 16, OutlineStyle = FontOutlineStyle.Automatic,
                AutoOutlineThickness = 2, AutoOutlineStyle = FontAutoOutlineStyle.Rounded, LineSpacing = 22,
            });
            game.Fonts.Add(new AGS.Types.Font(4, "TtfWfnOutline")
            {
                FontFileName = "agsfnt1.ttf", PointSize = 12, OutlineStyle = FontOutlineStyle.UseOutlineFont,
                OutlineFont = 0, VerticalOffset = 2, CharacterSpacing = 1,
            });
            return game;
        }

        private static IEnumerable<GUI> MakeGUIs()
        {
            var gui = new NormalGUI(320, 200) { BackgroundColor = 7, BorderColor = 4, Name = "gMain" };
            gui.Controls.Add(new GUIButton(10, 10, 80, 24) { ID = 0, Text = "A button", Font = 0, TextColor = 15 });
            gui.Controls.Add(new GUIButton(100, 10, 60, 40) { ID = 1, Image = 0, Text = "img", Font = 2, TextColor = 14 });
            gui.Controls.Add(new GUIButton(170, 10, 40, 40) { ID = 2, Image = MISSING_SPRITE });
            gui.Controls.Add(new GUILabel(10, 60, 200, 40)
            {
                ID = 3, Text = "A label \\[ bracket\\nand \\\"quotes\\\"", Font = 3, TextColor = 12,
                TextAlignment = FrameAlignment.TopCenter,
            });
            gui.Controls.Add(new GUITextBox(10, 110, 140, 20) { ID = 4, Font = 4, TextColor = 2, ShowBorder = true });
            gui.Controls.Add(new GUIListBox(160, 110, 150, 60) { ID = 5, Font = 2, TextColor = 15, SelectedTextColor = 0, SelectedBackgroundColor = 14 });
            gui.Controls.Add(new GUISlider(10, 140, 140, 12) { ID = 6, MinValue = 0, MaxValue = 10, Value = 3 });
            gui.Controls.Add(new GUISlider(10, 160, 140, 16) { ID = 7, HandleImage = 0, BackgroundImage = 0, Value = 70 });
            gui.Controls.Add(new GUIInventory(220, 10, 90, 90) { ID = 8, ItemWidth = 30, ItemHeight = 25 });
            gui.Controls.Add(new GUILabel(10, 180, 300, 18) { ID = 9, Text = TEXT, Font = 0, TextColor = 11, SolidBackground = true, BackgroundColor = 1, ShowBorder = true, BorderColor = 13, BorderWidth = 2 });
            foreach (GUIControl control in gui.Controls)
                control.Parent = gui;
            yield return gui;

            yield return new NormalGUI(64, 48) { BackgroundImage = 0, BackgroundColor = 0, BorderColor = 0, Opacity = 128, Name = "gImage" };

            var window = new TextWindowGUI { BackgroundColor = 3, TextColor = 15, Padding = 3, Name = "gText" };
            foreach (GUIControl edge in window.Controls)
                ((GUITextWindowEdge)edge).Image = 0;
            yield return window;
        }

        [TestCase(GameColorDepth.Palette)]
#pragma warning disable CS0612 // HighColor is obsolete for new games, and still a depth that games have
        [TestCase(GameColorDepth.HighColor)]
#pragma warning restore CS0612
        [TestCase(GameColorDepth.TrueColor)]
        public void FontsAndGUIsOfAMadeUpGame(GameColorDepth depth)
        {
            Game game = MakeGame(depth);
            string bits = ((int)depth * 8).ToString();
            LoadIntoBoth(_dir, game, bits + "-bit");
            CompareFonts(game, bits + "-bit", bits);
            using (NativeSpriteFile file = NativeSpriteFile.Open(Path.Combine(_dir, ProjectFormat.SPRITE_FILE_NAME)))
            {
                foreach (GUI gui in MakeGUIs())
                {
                    CompareGUI(gui, bits + "-bit", file, bits);
                }
            }
            AssertTheCases(bits + "-bit made-up game");
        }

        // The files of a project that its fonts, GUIs and sprites need, copied into a new folder
        private static string CopyProject(string project)
        {
            string copy = Path.Combine(Path.GetTempPath(), "ags-native-project-" + Path.GetRandomFileName());
            Directory.CreateDirectory(copy);
            foreach (string file in Directory.GetFiles(project))
            {
                string name = Path.GetFileName(file).ToLowerInvariant();
                if (name == "game.agf" || name == "acsprset.spr" || name == "sprindex.dat" || name.EndsWith(".ttf")
                    || name.EndsWith(".wfn") || name.EndsWith(".otf"))
                {
                    File.Copy(file, Path.Combine(copy, Path.GetFileName(file)));
                }
            }
            string fonts = Path.Combine(project, "Fonts");
            if (Directory.Exists(fonts))
            {
                Directory.CreateDirectory(Path.Combine(copy, "Fonts"));
                foreach (string file in Directory.GetFiles(fonts))
                {
                    File.Copy(file, Path.Combine(copy, "Fonts", Path.GetFileName(file)));
                }
            }
            return copy;
        }

        private void CompareSprites(string dir, string label)
        {
            string index = Path.Combine(dir, "sprindex.dat");
            using (NativeSpriteFile file = NativeSpriteFile.Open(Path.Combine(dir, ProjectFormat.SPRITE_FILE_NAME),
                File.Exists(index) ? index : null))
            {
                int differing = 0, count = 0;
                string first = string.Empty;
                for (int i = 0; i <= file.Topmost; ++i)
                {
                    string difference = SpriteDifference(file, i);
                    count += file.GetInfo(i).Exists ? 1 : 0;
                    if (difference.Length > 0)
                    {
                        if (differing++ == 0)
                        {
                            first = "sprite " + i + ": " + difference;
                        }
                    }
                }
                _cases.Add(label + "/sprites (" + count + ")", differing == 0 ? string.Empty : differing + " sprites, " + first);
            }
        }

        private string SpriteDifference(NativeSpriteFile file, int number)
        {
            bool bridgeHas = _native.DoesSpriteExist(number);
            using (NativeImage image = file.Load(number))
            {
                if (!bridgeHas || image == null)
                {
                    return bridgeHas == (image != null) ? string.Empty : "in one of the two only";
                }
                using (Bitmap bitmap = _native.GetSpriteBitmap(number))
                {
                    int bytesPerPixel = System.Drawing.Image.GetPixelFormatSize(bitmap.PixelFormat) / 8;
                    if (bitmap.Width != image.Width || bitmap.Height != image.Height || bytesPerPixel * image.Width != image.RowBytes)
                    {
                        return string.Format("bridge {0}x{1} {2}, library {3}x{4} {5}", bitmap.Width, bitmap.Height,
                            bitmap.PixelFormat, image.Width, image.Height, image.Format);
                    }
                    return NativeComparison.PackedPixels(bitmap, bytesPerPixel).SequenceEqual(image.CopyPixels())
                        ? string.Empty : "other pixels";
                }
            }
        }

        [Test]
        public void TheProjectsOfTheVariable()
        {
            string projects = Environment.GetEnvironmentVariable(PROJECTS_VARIABLE);
            if (string.IsNullOrEmpty(projects))
            {
                Assert.Ignore("Set " + PROJECTS_VARIABLE + " to project folders, separated by ';', to compare their fonts, GUIs and sprites.");
            }
            string[] folders = projects.Split(new[] { ';' }, StringSplitOptions.RemoveEmptyEntries);
            for (int p = 0; p < folders.Length; ++p)
            {
                string label = "project " + (p + 1);
                string copy = CopyProject(folders[p]);
                try
                {
                    Game game = ProjectSamples.LoadGame(ProjectSamples.LoadDocument(Path.Combine(copy, "Game.agf")));
                    LoadIntoBoth(copy, game, label);
                    CompareFonts(game, label, null);
                    using (NativeSpriteFile file = NativeSpriteFile.Open(Path.Combine(copy, ProjectFormat.SPRITE_FILE_NAME)))
                    {
                        foreach (GUI gui in game.GUIs)
                        {
                            CompareGUI(gui, label, file, null);
                        }
                    }
                    CompareSprites(copy, label);
                    string[] mine = _cases.Keys.Where(k => k.StartsWith(label + "/")).ToArray();
                    TestContext.WriteLine("{0}: {1} fonts ({2} drawings), {3} GUIs ({4} drawings), {5}", label,
                        game.Fonts.Count, mine.Count(k => k.Contains(" table") || k.Contains(" text")), game.GUIs.Count,
                        mine.Count(k => k.Contains("/GUI ") || k.Contains("/text window ")), mine.Single(k => k.Contains("/sprites (")));
                }
                finally
                {
                    ReleaseFonts();
                    ProjectSamples.ResetSharedState();
                    TestBridge.Release();
                    Directory.SetCurrentDirectory(_dir);
                    Directory.Delete(copy, true);
                }
            }
            AssertTheCases("projects");
        }
    }
}
