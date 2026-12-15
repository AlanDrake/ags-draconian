using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using AGS.Types;
using NUnit.Framework;

namespace AGS.Editor
{
    /// <summary>
    /// The fonts and the GUI preview through the wrapper (NativeFonts, NativeGUIPreview), with the editor's default
    /// WFN font in a project folder whose name is not ASCII: a font set from the model's Font has its metrics, its
    /// characters, its table and its text; a font that is not set is an error with the library's text; a GUI of the
    /// model is drawn with the sprites given, which the call holds, and a disposed sprite is refused.
    /// </summary>
    [TestFixture]
    public class EditorNativeDrawingTests
    {
        private string _dir;

        // The library is checked before each test: a runner may not report the tests of a fixture whose one-time setup
        // failed
        [SetUp]
        public void MakeAProject()
        {
            _dir = null;
            NativeLibraryCheck.Require();
            _dir = Path.Combine(Path.GetTempPath(), "ags-native-fönts-" + Path.GetRandomFileName());
            Directory.CreateDirectory(Path.Combine(_dir, "Fonts"));
            using (Stream wfn = typeof(ProjectFonts).Assembly.GetManifestResourceStream("AGS.Editor.Resources.AGSFNT0.WFN"))
            using (Stream copy = File.Create(Path.Combine(_dir, "Fonts", "agsfnt0.wfn")))
            {
                wfn.CopyTo(copy);
            }
        }

        [TearDown]
        public void RemoveTheProject()
        {
            if (_dir != null)
            {
                Directory.Delete(_dir, true);
            }
        }

        private static Game MakeGame(GameColorDepth depth)
        {
            var game = new Game();
            game.Settings.ColorDepth = depth;
            game.Fonts.Add(new AGS.Types.Font(0, "Wfn") { FontFileName = "agsfnt0.wfn", PointSize = 0, SizeMultiplier = 1 });
            return game;
        }

        private void SetUpGame(GameColorDepth depth)
        {
            Game game = MakeGame(depth);
            NativeFonts.Setup(_dir, game);
            NativeFonts.Set(game.Fonts[0], false);
        }

        [Test]
        public void AFontOfTheModelIsDrawn()
        {
            SetUpGame(GameColorDepth.TrueColor);
            NativeFontMetrics metrics = NativeFonts.GetMetrics(0);
            Assert.That(metrics.IsBitmapFont, Is.True);
            Assert.That(metrics.RealHeight, Is.GreaterThan(0));
            Assert.That(metrics.TopmostChar, Is.GreaterThan(32));
            int[] codes = NativeFonts.GetCharCodes(0);
            Assert.That(codes, Does.Contain((int)'A'));
            using (NativeImage table = NativeFonts.DrawTable(0, false, 0, 0, 20, 20, 2, 2, 4, 2, 64))
            {
                Assert.That(table.Format, Is.EqualTo(NativePixelFormat.A8R8G8B8));
                byte[] argb = table.CopyArgb();
                Assert.That(Enumerable.Range(0, argb.Length / 4).All(i => argb[i * 4 + 3] == 255), Is.True, "opaque");
                Assert.That(Enumerable.Range(0, argb.Length / 4).Any(i => argb[i * 4] != 0), Is.True, "characters");
            }
            using (NativeImage text = NativeFonts.DrawText(0, "Hello\nWörld", 100, 30, 2, 2, 96, false, false))
            {
                Assert.That(text.Width, Is.EqualTo(100));
                Assert.That(text.Height, Is.EqualTo(30));
            }
        }

        [Test]
        public void AFontThatIsNotSetIsAnError()
        {
            SetUpGame(GameColorDepth.Palette);
            var e = Assert.Throws<AGSEditorException>(() => NativeFonts.GetMetrics(3));
            Assert.That(e.Message, Is.EqualTo("Font 3 is not set."));
            var missing = new AGS.Types.Font(1, "Missing") { FontFileName = "nöne.ttf", PointSize = 10 };
            e = Assert.Throws<AGSEditorException>(() => NativeFonts.Set(missing, false));
            Assert.That(e.Message, Does.Contain("nöne.ttf"));
            NativeFonts.Unload(0);
            Assert.Throws<AGSEditorException>(() => NativeFonts.GetMetrics(0));
        }

        private static NativeImage Solid(byte b, byte g, byte r, int width, int height)
        {
            var pixels = new byte[width * height * 4];
            for (int i = 0; i < width * height; ++i)
            {
                pixels[i * 4] = b;
                pixels[i * 4 + 1] = g;
                pixels[i * 4 + 2] = r;
                pixels[i * 4 + 3] = 255;
            }
            return NativeImage.Create(width, height, NativePixelFormat.A8R8G8B8, pixels, width * 4);
        }

        [Test]
        public void AGuiOfTheModelIsDrawnWithItsSprites()
        {
            SetUpGame(GameColorDepth.TrueColor);
            var gui = new NormalGUI(20, 10) { BackgroundColor = 0, BorderColor = 0 };
            gui.Controls.Add(new GUIButton(2, 2, 4, 4) { ID = 0, Image = 5, Text = "" });
            gui.Controls.Add(new GUILabel(8, 0, 12, 10) { ID = 1, Text = "Ä\\n", Font = 0, TextColor = 15 });
            Assert.That(NativeGUIPreview.SpritesOf(gui), Is.EqualTo(new[] { 0, 5 }));
            NativeImage sprite = Solid(10, 20, 200, 4, 4);
            using (NativeImage zero = Solid(1, 1, 1, 1, 1))
            {
                var sprites = new Dictionary<int, NativeImage> { { 0, zero }, { 5, sprite } };
                using (NativeImage image = NativeGUIPreview.Draw(gui, sprites, -1, 255))
                {
                    Assert.That(image.Width, Is.EqualTo(20));
                    byte[] argb = image.CopyArgb();
                    int at = (3 * 20 + 3) * 4;
                    Assert.That(argb.Skip(at).Take(4), Is.EqualTo(new byte[] { 10, 20, 200, 255 }));
                    Assert.That(argb[3], Is.EqualTo(0), "the GUI's background of color 0 is transparent");
                }
                sprite.Dispose();
                Assert.Throws<ObjectDisposedException>(() => NativeGUIPreview.Draw(gui, sprites, -1, 255));
            }
        }
    }
}
