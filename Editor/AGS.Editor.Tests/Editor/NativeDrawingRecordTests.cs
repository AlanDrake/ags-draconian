using AGS.Native;
using AGS.Types;
using NUnit.Framework;
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Imaging;
using System.IO;

namespace AGS.Editor
{
    /// <summary>
    /// A record of what the C++/CLI bridge draws at scale 1 into a 32-bit bitmap's DC: the fonts' table and text, and
    /// GUIs of every control type, in 8-, 16- and 32-bit games. The PNGs go to the folder that the environment
    /// variable AGS_NATIVE_DRAWING_RECORD names; the fixture does nothing without it. Two records, before and after a
    /// change of the drawing code, are compared pixel by pixel (docs/refactor/PLAN.md 6.7c). The fonts are the
    /// editor's default WFN font, at two sizes, and a TTF font of the system (Windows' Arial), plain, with an
    /// automatic outline and with the WFN font as its outline. Run it alone (a filter of its name): the bridge starts once
    /// in a process, and another fixture that starts it after this one fails.
    /// </summary>
    [TestFixture]
    public class NativeDrawingRecordTests
    {
        private const string RECORD_VARIABLE = "AGS_NATIVE_DRAWING_RECORD";
        private const string TTF_FILE = @"C:\Windows\Fonts\arial.ttf";
        private const string TEXT = "Hello, World! \u00c4\u00f6\u00fc \u00e9\u00e8\nA second line, wrapped where the width ends";
        private const int MISSING_SPRITE = 7;

        private string _record;
        private NativeMethods _native;
        private string _oldDirectory;
        private string _dir;

        [OneTimeSetUp]
        public void StartTheLibrary()
        {
            _record = Environment.GetEnvironmentVariable(RECORD_VARIABLE);
            if (string.IsNullOrEmpty(_record))
            {
                Assert.Ignore("Set " + RECORD_VARIABLE + " to a folder to record the bridge's drawing.");
            }
            Directory.CreateDirectory(_record);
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
            Directory.SetCurrentDirectory(_dir);
            _native = new NativeMethods(AGS.Types.Version.AGS_EDITOR_VERSION);
            _native.Initialize();
            _native.NewWorkingDirSet(_dir);
            _native.LoadNewSpriteFile();
        }

        [OneTimeTearDown]
        public void StopTheLibrary()
        {
            if (_native == null)
                return;
            _native.Shutdown();
            Directory.SetCurrentDirectory(_oldDirectory);
            Directory.Delete(_dir, true);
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

        private static IEnumerable<NormalGUI> MakeNormalGUIs()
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

            var bgimage = new NormalGUI(64, 48) { BackgroundImage = 0, BackgroundColor = 0, BorderColor = 0, Opacity = 128, Name = "gImage" };
            yield return bgimage;
        }

        private static TextWindowGUI MakeTextWindow()
        {
            var gui = new TextWindowGUI { BackgroundColor = 3, TextColor = 15, Padding = 3, Name = "gText" };
            foreach (GUIControl edge in gui.Controls)
                ((GUITextWindowEdge)edge).Image = 0;
            return gui;
        }

        private void Save(Bitmap bitmap, string name)
        {
            bitmap.Save(Path.Combine(_record, name + ".png"), ImageFormat.Png);
        }

        private delegate void DrawOnDC(IntPtr hdc);

        private void Record(int width, int height, string name, DrawOnDC draw)
        {
            using (var bitmap = new Bitmap(width, height, PixelFormat.Format32bppArgb))
            {
                using (Graphics graphics = Graphics.FromImage(bitmap))
                {
                    graphics.Clear(Color.FromArgb(255, 1, 2, 3));
                    IntPtr hdc = graphics.GetHdc();
                    draw(hdc);
                    graphics.ReleaseHdc(hdc);
                }
                Save(bitmap, name);
            }
        }

        [TestCase(GameColorDepth.Palette)]
#pragma warning disable CS0612 // HighColor is obsolete for new games, and still a depth that games have
        [TestCase(GameColorDepth.HighColor)]
#pragma warning restore CS0612
        [TestCase(GameColorDepth.TrueColor)]
        public void RecordFontsAndGUIs(GameColorDepth depth)
        {
            Game game = MakeGame(depth);
            int bits = (int)depth * 8;
            _native.GameSettingsChanged(game);
            _native.PaletteColorsUpdated(game);

            for (int font = 0; font < game.Fonts.Count; ++font)
            {
                int f = font;
                Record(16 * 26 + 2, 8 * 30 + 2, string.Format("{0}-font{1}-table", bits, f), hdc =>
                    _native.DrawFont((int)hdc, f, false, 0, 0, 0, 0, 24, 28, 2, 2, 16, 8, 0, 1f));
                Record(16 * 26 + 2, 4 * 30 + 2, string.Format("{0}-font{1}-table-valid", bits, f), hdc =>
                    _native.DrawFont((int)hdc, f, true, 0, 0, 0, 0, 24, 28, 2, 2, 16, 4, 30, 1f));
                Record(320, 90, string.Format("{0}-font{1}-text", bits, f), hdc =>
                    _native.DrawTextUsingFont((int)hdc, TEXT, f, false, false, 0, 0, 320, 90, 4, 2, 300, 1f));
                Record(320, 90, string.Format("{0}-font{1}-text-outline-rtl", bits, f), hdc =>
                    _native.DrawTextUsingFont((int)hdc, TEXT, f, true, true, 0, 0, 320, 90, 4, 2, 300, 1f));
                AGS.Types.FontMetrics metrics = _native.GetFontMetrics(f);
                File.WriteAllText(Path.Combine(_record, string.Format("{0}-font{1}-metrics.txt", bits, f)),
                    string.Format("{0} {1} {2} {3}\n", game.Fonts[f].FamilyName, game.Fonts[f].Height,
                        metrics.LastCharCode, metrics.CharBBox));
            }

            foreach (NormalGUI gui in MakeNormalGUIs())
            {
                Record(gui.Width, gui.Height, string.Format("{0}-{1}", bits, gui.Name), hdc =>
                    _native.DrawGUI((int)hdc, 0, 0, gui, 1, 1f, 0, -1));
                Record(gui.Width, gui.Height, string.Format("{0}-{1}-highlight-trans", bits, gui.Name), hdc =>
                    _native.DrawGUI((int)hdc, 0, 0, gui, 1, 1f, 50, 1));
            }
            TextWindowGUI window = MakeTextWindow();
            Record(window.EditorWidth, window.EditorHeight, string.Format("{0}-{1}", bits, window.Name), hdc =>
                _native.DrawGUI((int)hdc, 0, 0, window, 1, 1f, 0, -1));
        }
    }
}
