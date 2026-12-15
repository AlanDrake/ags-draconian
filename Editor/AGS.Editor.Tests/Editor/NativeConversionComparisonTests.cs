using AGS.Native;
using AGS.Types;
using NUnit.Framework;
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Imaging;
using System.IO;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// The import's conversion of the C++/CLI bridge (CreateNativeBitmap, through ReplaceSpriteWithBitmap) against
    /// ags_editor_native's (DataUtil::ConvertSpriteForGame, through NativeSpriteImport), byte by byte, over the matrix
    /// of the source's format (1-, 4- and 8-bit indexed, an 8-bit PNG with alpha in its palette, an 8-bit BMP of 16
    /// colors, 15-, 16-, 24-bit, 32-bit without and with alpha), the game's color depth (8, 16, 32), the target depth
    /// (the game's, 8 in a 16- or 32-bit game), the transparency method (all eight), the remap (none, to the game's
    /// palette, to the room's) and the alpha channel (off, on): the depth, the size and the pixels of the sprite, or
    /// both refusing the image. And the sprite files of both writers, byte by byte. A difference fails unless the list
    /// Known has it, with the reason why the library is right there.
    /// </summary>
    [TestFixture]
    public class NativeConversionComparisonTests
    {
        private const int WIDTH = 8;
        private const int HEIGHT = 4;
        private const int SLOT = 50;
        private const int TRANSPARENT_INDEX = 7;

        private NativeMethods _native;
        private string _oldDirectory;
        private string _dir;

        // Where the library is right and the bridge is not; a case's name is
        // "source/N-bit game/target T/transparency/remap/alpha A"
        private static readonly KnownDifference[] Known =
        {
            new KnownDifference("an image that is not indexed is no 8-bit sprite of a 16- or 32-bit game: the library "
                + "refuses it, the bridge reduces it through whatever palette Allegro selected last",
                name => name.Contains("/target 8/") && NotIndexedSources.Any(s => name.StartsWith(s + "/"))),
            new KnownDifference("no transparency in a 32-bit game: the bridge makes a magenta pixel without alpha, which "
                + "is the mask color, and remove_transparency then makes it 0x00FF00FE; the library keeps it opaque magenta",
                name => name.Contains("/32-bit game/target 0/NoTransparency/") && MagentaSources.Any(s => name.StartsWith(s + "/"))
                    // its alpha imported, the image's magenta has alpha 255 in the bridge too
                    && !(name.StartsWith("8-bit with palette alpha/") && name.EndsWith("/alpha on"))),
            new KnownDifference("the chosen palette index in a 32-bit game: the bridge looks for its color without alpha "
                + "among opaque pixels, so nothing becomes transparent, and gives index 0's pixels alpha 0; the library "
                + "makes the index transparent and index 0's pixels opaque, or, where the alpha channel is imported and "
                + "the entry has alpha 0, black of alpha 0",
                name => name.Contains("/32-bit game/target 0/PaletteIndex/") && IndexedSources.Any(s => name.StartsWith(s + "/"))),
            new KnownDifference("a corner's color made transparent in a 32-bit game, the alpha channel imported: the "
                + "pixels of the palette entry of alpha 0 stay invisible in both; only their color differs, the entry's in "
                + "the bridge, black in the library (MakeColorTransparent's replacement)",
                name => CornerWithPaletteAlpha(name) && name.EndsWith("/alpha on")),
            new KnownDifference("a corner's color made transparent in a 32-bit game, the alpha channel not imported: the "
                + "pixels of the palette entry of alpha 0 show its color, with alpha 0 in the bridge, which builds the "
                + "color without alpha, and 255 in the library; a sprite without an alpha channel shows both alike",
                name => CornerWithPaletteAlpha(name) && name.EndsWith("/alpha off")),
            new KnownDifference("1- and 4-bit images are indexed, which the bridge does not see (it tests for 8 bits): "
                + "the chosen palette index is not the one that it makes transparent",
                name => (name.StartsWith("1-bit/") || name.StartsWith("4-bit/")) && name.Contains("/PaletteIndex/")),
        };

        [OneTimeSetUp]
        public void StartBoth()
        {
            _oldDirectory = Directory.GetCurrentDirectory();
            _dir = Path.Combine(Path.GetTempPath(), "ags-native-conversion-" + Path.GetRandomFileName());
            Directory.CreateDirectory(_dir);
            File.Copy(Path.Combine(TestContext.CurrentContext.TestDirectory, ProjectFormat.SPRITE_FILE_NAME),
                Path.Combine(_dir, ProjectFormat.SPRITE_FILE_NAME));
            Directory.SetCurrentDirectory(_dir);
            _native = TestBridge.Native;
            _native.NewWorkingDirSet(_dir);
            _native.LoadNewSpriteFile();
        }

        // The library is checked before each test: a runner may not report the tests of a fixture whose one-time setup
        // failed
        [SetUp]
        public void RequireTheLibrary()
        {
            NativeComparison.RequireTheLibrary();
        }

        [OneTimeTearDown]
        public void LetGo()
        {
            TestBridge.Release();
            Directory.SetCurrentDirectory(_oldDirectory);
            Directory.Delete(_dir, true);
        }

        // --- the sources ---

        // The colors of the indexed sources: 0 a dark blue, 1 magenta, 2 to 5 the corners' colors, 6 near magenta, 7 the
        // chosen transparent index, 8 black, 9 a color of the game's palette, the others a ramp
        private static Color[] SourcePalette(int count)
        {
            var palette = new Color[count];
            for (int i = 0; i < count; ++i)
            {
                palette[i] = Color.FromArgb(255, i, 255 - i, (i * 3) % 256);
            }
            Color[] fixedColors =
            {
                Color.FromArgb(10, 20, 30), Color.FromArgb(255, 0, 255), Color.FromArgb(200, 10, 10), Color.FromArgb(10, 200, 10),
                Color.FromArgb(10, 10, 200), Color.FromArgb(200, 200, 10), Color.FromArgb(255, 1, 255), Color.FromArgb(40, 50, 60),
                Color.FromArgb(0, 0, 0), GamePaletteColor(20),
            };
            for (int i = 0; i < count && i < fixedColors.Length; ++i)
            {
                palette[i] = fixedColors[i];
            }
            return palette;
        }

        // The indices of an indexed source of that many colors: the corners 2 to 5, the others every index
        private static byte[] SourceIndices(int colors)
        {
            var indices = new byte[WIDTH * HEIGHT];
            for (int i = 0; i < indices.Length; ++i)
            {
                indices[i] = (byte)((i * 5 + 1) % colors);
            }
            if (colors > 5)
            {
                indices[0] = 2;
                indices[WIDTH - 1] = 3;
                indices[WIDTH * (HEIGHT - 1)] = 4;
                indices[WIDTH * HEIGHT - 1] = 5;
                indices[9] = 0;
                indices[10] = 1;
                indices[11] = TRANSPARENT_INDEX;
            }
            return indices;
        }

        private static Bitmap Indexed(PixelFormat format, int colors)
        {
            var bitmap = new Bitmap(WIDTH, HEIGHT, format);
            ColorPalette palette = bitmap.Palette;
            Color[] source = SourcePalette(colors);
            for (int i = 0; i < palette.Entries.Length; ++i)
            {
                palette.Entries[i] = source[i];
            }
            bitmap.Palette = palette;
            byte[] indices = SourceIndices(colors);
            int bits = System.Drawing.Image.GetPixelFormatSize(format);
            BitmapData data = bitmap.LockBits(new Rectangle(0, 0, WIDTH, HEIGHT), ImageLockMode.WriteOnly, format);
            var rows = new byte[data.Stride * HEIGHT];
            for (int y = 0; y < HEIGHT; ++y)
            {
                for (int x = 0; x < WIDTH; ++x)
                {
                    int index = indices[y * WIDTH + x];
                    int bit = x * bits;
                    rows[y * data.Stride + bit / 8] |= (byte)(index << (8 - bits - bit % 8));
                }
            }
            System.Runtime.InteropServices.Marshal.Copy(rows, 0, data.Scan0, rows.Length);
            bitmap.UnlockBits(data);
            return bitmap;
        }

        private static bool CornerWithPaletteAlpha(string name)
        {
            return name.StartsWith("8-bit with palette alpha/32-bit game/target 0/")
                && new[] { "TopLeft", "BottomLeft", "TopRight", "BottomRight" }.Any(m => name.Contains("/" + m + "/"));
        }

        // The sources by what they are: indexed, not indexed (what GDI+ makes of a PNG with tRNS too), with a magenta
        // pixel that is not 32-bit
        private static readonly string[] IndexedSources = { "1-bit", "4-bit", "8-bit", "8-bit with palette alpha", "8-bit BMP of 16 colors" };
        private static readonly string[] NotIndexedSources = { "PNG of 16 colors with tRNS", "15-bit", "16-bit", "24-bit", "32-bit RGB", "32-bit ARGB" };
        private static readonly string[] MagentaSources =
        {
            "1-bit", "4-bit", "8-bit", "8-bit with palette alpha", "8-bit BMP of 16 colors", "15-bit", "16-bit", "24-bit",
        };

        // An 8-bit image whose palette gives entry 0 alpha 0 and entry 4 alpha 128
        private static Bitmap IndexedWithPaletteAlpha()
        {
            Bitmap bitmap = Indexed(PixelFormat.Format8bppIndexed, 256);
            ColorPalette palette = bitmap.Palette;
            palette.Entries[0] = Color.FromArgb(0, palette.Entries[0]);
            palette.Entries[4] = Color.FromArgb(128, palette.Entries[4]);
            bitmap.Palette = palette;
            return bitmap;
        }

        // A PNG of 16 colors whose tRNS gives entry 0 alpha 0 and entry 4 alpha 128, as GDI+ loads it (32-bit ARGB)
        private static Bitmap PngWithPaletteAlpha()
        {
            var transparency = Enumerable.Repeat((byte)255, 16).ToArray();
            transparency[0] = 0;
            transparency[4] = 128;
            var image = new PaletteImage(WIDTH, HEIGHT, SourceIndices(16), SourcePalette(16), transparency);
            var stream = new MemoryStream();
            image.Write(stream);
            stream.Position = 0;
            using (var loaded = new Bitmap(stream))
            {
                return CloneOf(loaded);
            }
        }

        // A copy of a loaded bitmap in its own format, free of its stream
        private static Bitmap CloneOf(Bitmap bitmap)
        {
            return bitmap.Clone(new Rectangle(0, 0, bitmap.Width, bitmap.Height), bitmap.PixelFormat);
        }

        // An 8-bit BMP whose palette has 16 entries, as GDI+ loads it
        private static Bitmap BmpOf16Colors()
        {
            Color[] palette = SourcePalette(16);
            byte[] indices = SourceIndices(16);
            var stream = new MemoryStream();
            var writer = new BinaryWriter(stream);
            int pixelsAt = 14 + 40 + 16 * 4;
            writer.Write((byte)'B');
            writer.Write((byte)'M');
            writer.Write(pixelsAt + WIDTH * HEIGHT);
            writer.Write(0);
            writer.Write(pixelsAt);
            writer.Write(40);
            writer.Write(WIDTH);
            writer.Write(HEIGHT);
            writer.Write((short)1);
            writer.Write((short)8);
            writer.Write(0);
            writer.Write(WIDTH * HEIGHT);
            writer.Write(2835);
            writer.Write(2835);
            writer.Write(16);
            writer.Write(16);
            foreach (Color color in palette)
            {
                writer.Write(color.B);
                writer.Write(color.G);
                writer.Write(color.R);
                writer.Write((byte)0);
            }
            for (int y = HEIGHT - 1; y >= 0; --y)
            {
                writer.Write(indices, y * WIDTH, WIDTH);
            }
            writer.Flush();
            stream.Position = 0;
            using (var loaded = new Bitmap(stream))
            {
                return CloneOf(loaded);
            }
        }

        // A true color source: the corners' colors, magenta, near magenta, black, white, a color of the game's palette;
        // with alpha, a pixel of alpha 0 and one of alpha 128
        private static Bitmap TrueColor(PixelFormat format)
        {
            var bitmap = new Bitmap(WIDTH, HEIGHT, format);
            for (int y = 0; y < HEIGHT; ++y)
            {
                for (int x = 0; x < WIDTH; ++x)
                {
                    bitmap.SetPixel(x, y, Color.FromArgb(255, 30 + x * 20, 40 + y * 30, 90));
                }
            }
            bitmap.SetPixel(0, 0, Color.FromArgb(200, 10, 10));
            bitmap.SetPixel(WIDTH - 1, 0, Color.FromArgb(10, 200, 10));
            bitmap.SetPixel(0, HEIGHT - 1, Color.FromArgb(10, 10, 200));
            bitmap.SetPixel(WIDTH - 1, HEIGHT - 1, Color.FromArgb(200, 200, 10));
            bitmap.SetPixel(1, 1, Color.FromArgb(255, 0, 255));
            bitmap.SetPixel(2, 1, Color.FromArgb(255, 1, 255));
            bitmap.SetPixel(3, 1, Color.FromArgb(0, 0, 0));
            bitmap.SetPixel(4, 1, Color.FromArgb(255, 255, 255));
            bitmap.SetPixel(5, 1, GamePaletteColor(20));
            if (format == PixelFormat.Format32bppArgb)
            {
                bitmap.SetPixel(1, 2, Color.FromArgb(0, 1, 2, 3));
                bitmap.SetPixel(2, 2, Color.FromArgb(128, 100, 150, 200));
                bitmap.SetPixel(3, 2, Color.FromArgb(0, 255, 0, 255));
            }
            return bitmap;
        }

        private static readonly KeyValuePair<string, Func<Bitmap>>[] Sources =
        {
            new KeyValuePair<string, Func<Bitmap>>("1-bit", () => Indexed(PixelFormat.Format1bppIndexed, 2)),
            new KeyValuePair<string, Func<Bitmap>>("4-bit", () => Indexed(PixelFormat.Format4bppIndexed, 16)),
            new KeyValuePair<string, Func<Bitmap>>("8-bit", () => Indexed(PixelFormat.Format8bppIndexed, 256)),
            new KeyValuePair<string, Func<Bitmap>>("8-bit with palette alpha", IndexedWithPaletteAlpha),
            new KeyValuePair<string, Func<Bitmap>>("PNG of 16 colors with tRNS", PngWithPaletteAlpha),
            new KeyValuePair<string, Func<Bitmap>>("8-bit BMP of 16 colors", BmpOf16Colors),
            new KeyValuePair<string, Func<Bitmap>>("15-bit", () => TrueColor(PixelFormat.Format16bppRgb555)),
            new KeyValuePair<string, Func<Bitmap>>("16-bit", () => TrueColor(PixelFormat.Format16bppRgb565)),
            new KeyValuePair<string, Func<Bitmap>>("24-bit", () => TrueColor(PixelFormat.Format24bppRgb)),
            new KeyValuePair<string, Func<Bitmap>>("32-bit RGB", () => TrueColor(PixelFormat.Format32bppRgb)),
            new KeyValuePair<string, Func<Bitmap>>("32-bit ARGB", () => TrueColor(PixelFormat.Format32bppArgb)),
        };

        // --- the game ---

        // The game's palette: a ramp, 0 black; slots 16 to 31 are the background's
        private static Color GamePaletteColor(int i)
        {
            return i == 0 ? Color.FromArgb(0, 0, 0) : Color.FromArgb((i * 7) % 256, (i * 13) % 256, (i * 29) % 256);
        }

        private static Color RoomPaletteColor(int i)
        {
            return Color.FromArgb(255 - i, i, (i * 5) % 256);
        }

        private static bool IsBackgroundSlot(int i)
        {
            return i >= 16 && i < 32;
        }

        private static Game MakeGame(GameColorDepth depth)
        {
            var game = new Game();
            game.Settings.ColorDepth = depth;
            for (int i = 0; i < 256; ++i)
            {
                game.Palette[i].Color = GamePaletteColor(i);
                game.Palette[i].ColorType = IsBackgroundSlot(i) ? PaletteColorType.Background : PaletteColorType.Gamewide;
            }
            return game;
        }

        // The bridge's palette: the game's, with the room's in the background slots when the room's is used
        private void SetBridgePalette(Game game, bool withRoom)
        {
            for (int i = 0; i < 256; ++i)
            {
                game.Palette[i].Color = withRoom && IsBackgroundSlot(i) ? RoomPaletteColor(i) : GamePaletteColor(i);
            }
            _native.PaletteColorsUpdated(game);
            for (int i = 0; i < 256; ++i)
            {
                game.Palette[i].Color = GamePaletteColor(i);
            }
        }

        // --- the conversion ---

        // The depth, the size and the pixels of a sprite, or why it was refused
        private static string Describe(int depth, int width, int height, byte[] pixels)
        {
            return depth + "-bit " + width + "x" + height + " " + BitConverter.ToString(pixels).Replace("-", "");
        }

        private static int DepthOf(PixelFormat format)
        {
            switch (format)
            {
                case PixelFormat.Format8bppIndexed: return 8;
                case PixelFormat.Format16bppRgb555: return 15;
                case PixelFormat.Format16bppRgb565: return 16;
                case PixelFormat.Format24bppRgb: return 24;
                default: return 32;
            }
        }

        private static int DepthOf(NativePixelFormat format)
        {
            switch (format)
            {
                case NativePixelFormat.Indexed8: return 8;
                case NativePixelFormat.R5G5B5: return 15;
                case NativePixelFormat.R5G6B5: return 16;
                case NativePixelFormat.R8G8B8: return 24;
                default: return 32;
            }
        }

        private string BridgeConversion(Bitmap source, int target, SpriteImportTransparency transparency, bool remap,
            bool room, bool alpha)
        {
            try
            {
                var sprite = new Sprite(SLOT, source.Width, source.Height);
                _native.ReplaceSpriteWithBitmap(sprite, source, target, (int)transparency, TRANSPARENT_INDEX,
                    remap || room, room, alpha);
                using (Bitmap result = _native.GetSpriteBitmap(SLOT))
                {
                    int depth = DepthOf(result.PixelFormat);
                    return Describe(depth, result.Width, result.Height,
                        NativeComparison.PackedPixels(result, (depth + 1) / 8));
                }
            }
            catch (AGSEditorException)
            {
                return "refused";
            }
        }

        private static string LibraryConversion(Bitmap source, GameColorDepth gameDepth, int target,
            SpriteImportTransparency transparency, bool remap, bool room, bool alpha, PaletteEntry[] gamePalette)
        {
            var options = new NativeSpriteImportOptions
            {
                ColorDepth = target == 8 ? SpriteImportColorDepth.Indexed8Bit : SpriteImportColorDepth.GameDefault,
                Transparency = transparency,
                TransparentColorIndex = TRANSPARENT_INDEX,
                RemapToGamePalette = remap,
                RemapToRoomPalette = room,
                ImportAlpha = alpha,
            };
            Color[] roomPalette = room ? Enumerable.Range(0, 256).Select(RoomPaletteColor).ToArray() : null;
            try
            {
                using (NativeImage image = NativeComparison.GdiToNative(source))
                using (NativeImage sprite = NativeSpriteImport.Convert(image, options, gameDepth, gamePalette, roomPalette))
                {
                    return Describe(DepthOf(sprite.Format), sprite.Width, sprite.Height, sprite.CopyPixels());
                }
            }
            catch (AGSEditorException)
            {
                return "refused";
            }
        }

        [Test]
        public void ConversionsGiveTheBridgesPixels()
        {
            var cases = new SortedDictionary<string, string>(StringComparer.Ordinal);
            int refusedByBoth = 0;
#pragma warning disable CS0612 // HighColor is obsolete for new games, and still a depth that games have
            GameColorDepth[] depths = { GameColorDepth.Palette, GameColorDepth.HighColor, GameColorDepth.TrueColor };
#pragma warning restore CS0612
            foreach (GameColorDepth depth in depths)
            {
                Game game = MakeGame(depth);
                _native.GameSettingsChanged(game);
                foreach (KeyValuePair<string, Func<Bitmap>> source in Sources)
                {
                    foreach (int target in depth == GameColorDepth.Palette ? new[] { 0 } : new[] { 0, 8 })
                    {
                        foreach (SpriteImportTransparency transparency in Enum.GetValues(typeof(SpriteImportTransparency)))
                        {
                            foreach (string remap in new[] { "no remap", "remap to the game", "remap to the room" })
                            {
                                foreach (bool alpha in new[] { false, true })
                                {
                                    bool toGame = remap == "remap to the game";
                                    bool toRoom = remap == "remap to the room";
                                    string name = string.Format("{0}/{1}-bit game/target {2}/{3}/{4}/alpha {5}", source.Key,
                                        (int)depth * 8, target, transparency, remap, alpha ? "on" : "off");
                                    SetBridgePalette(game, toRoom);
                                    string bridge, library;
                                    using (Bitmap bitmap = source.Value())
                                    {
                                        bridge = BridgeConversion(bitmap, target, transparency, toGame, toRoom, alpha);
                                    }
                                    using (Bitmap bitmap = source.Value())
                                    {
                                        library = LibraryConversion(bitmap, depth, target, transparency, toGame, toRoom,
                                            alpha, game.Palette);
                                    }
                                    refusedByBoth += bridge == "refused" && library == "refused" ? 1 : 0;
                                    cases.Add(name, bridge == library ? string.Empty
                                        : "bridge " + bridge + ", library " + library);
                                }
                            }
                        }
                    }
                }
            }
            _native.DeleteSprite(SLOT);
            List<string> failures = KnownDifference.Failures(cases, Known);
            TestContext.WriteLine("{0} conversions compared, {1} differing, {2} refused by both, {3} failures", cases.Count,
                cases.Count(c => c.Value.Length > 0), refusedByBoth, failures.Count);
            foreach (string failure in failures)
            {
                TestContext.WriteLine("  " + failure);
            }
            Assert.That(failures, Is.Empty);
        }

        // --- the sprite files ---

        // The editor's save of its sprites against the library's writer, as a front end would save them: the sprite
        // file of a folder (the editor's default one, LZW, no storage flags) loaded by the bridge, three slots replaced
        // by imports into a 32-bit game (a 32-bit image, an 8-bit one kept 8-bit, one past the file's last slot),
        // saved by the bridge (SaveGame); and by the library: every slot that the import replaced written from the
        // bridge's pixels, every other one copied raw from the file, or loaded and written again when the compression
        // or the storage flags change (as Common's SaveSpriteFile does). Both sprite files and both index files are
        // the same, byte by byte.
        [TestCase(0, SpriteCompression.LZW)]
        [TestCase(0, SpriteCompression.None)]
        [TestCase(0, SpriteCompression.RLE)]
        [TestCase(0, SpriteCompression.Deflate)]
        [TestCase(1, SpriteCompression.LZW)]
        [TestCase(1, SpriteCompression.Deflate)]
        public void TheEditorsSaveAndTheLibrarysWriterWriteTheSameFiles(int storeFlags, SpriteCompression compression)
        {
            string dir = Path.Combine(_dir, "save-" + storeFlags + "-" + compression);
            Directory.CreateDirectory(dir);
            string original = Path.Combine(dir, "original.spr");
            File.Copy(Path.Combine(TestContext.CurrentContext.TestDirectory, ProjectFormat.SPRITE_FILE_NAME), original);
            File.Copy(original, Path.Combine(dir, ProjectFormat.SPRITE_FILE_NAME));
            var replaced = new Dictionary<int, NativeImage>();
            try
            {
                Directory.SetCurrentDirectory(dir);
                _native.NewWorkingDirSet(dir);
                _native.LoadNewSpriteFile();
                Game game = MakeGame(GameColorDepth.TrueColor);
                game.Settings.OptimizeSpriteStorage = storeFlags != 0;
                game.Settings.CompressSpritesType = compression;
                _native.GameSettingsChanged(game);
                SetBridgePalette(game, false);
                int topmost;
                using (NativeSpriteFile file = NativeSpriteFile.Open(original))
                {
                    topmost = file.Topmost;
                }
                var imports = new[]
                {
                    new { Slot = 1, Source = (Func<Bitmap>)(() => TrueColor(PixelFormat.Format32bppArgb)), Target = 0 },
                    new { Slot = 2, Source = (Func<Bitmap>)(() => Indexed(PixelFormat.Format8bppIndexed, 256)), Target = 8 },
                    new { Slot = topmost + 3, Source = (Func<Bitmap>)(() => TrueColor(PixelFormat.Format24bppRgb)), Target = 0 },
                };
                foreach (var import in imports)
                {
                    using (Bitmap source = import.Source())
                    {
                        _native.ReplaceSpriteWithBitmap(new Sprite(import.Slot, WIDTH, HEIGHT), source, import.Target,
                            (int)SpriteImportTransparency.LeaveAsIs, 0, false, false, true);
                    }
                    using (Bitmap sprite = _native.GetSpriteBitmap(import.Slot))
                    {
                        int depth = DepthOf(sprite.PixelFormat);
                        replaced.Add(import.Slot, NativeImage.Create(sprite.Width, sprite.Height,
                            depth == 8 ? NativePixelFormat.Indexed8 : NativePixelFormat.A8R8G8B8,
                            NativeComparison.PackedPixels(sprite, depth / 8), sprite.Width * depth / 8));
                    }
                }
                _native.SaveGame(game);
                _native.NewWorkingDirSet(_dir);
                Directory.SetCurrentDirectory(_dir);
                _native.LoadNewSpriteFile();

                string written = Path.Combine(dir, "library.spr");
                string writtenIndex = Path.Combine(dir, "library.dat");
                using (NativeSpriteFile file = NativeSpriteFile.Open(original))
                using (NativeSpriteWriter writer = NativeSpriteWriter.Create(written, storeFlags, compression))
                {
                    bool recompress = file.Compression != compression || file.StoreFlags != storeFlags;
                    int last = Math.Max(file.Topmost, replaced.Keys.Max());
                    for (int i = 0; i <= last; ++i)
                    {
                        NativeImage image;
                        if (replaced.TryGetValue(i, out image))
                        {
                            writer.WriteImage(image);
                        }
                        else if (!file.GetInfo(i).Exists)
                        {
                            writer.WriteEmpty();
                        }
                        else if (recompress)
                        {
                            using (NativeImage loaded = file.Load(i))
                            {
                                writer.WriteImage(loaded);
                            }
                        }
                        else
                        {
                            writer.CopyFrom(file, i);
                        }
                    }
                    writer.Finish(writtenIndex);
                }
                Assert.That(File.ReadAllBytes(written),
                    Is.EqualTo(File.ReadAllBytes(Path.Combine(dir, ProjectFormat.SPRITE_FILE_NAME))), "the sprite files");
                Assert.That(File.ReadAllBytes(writtenIndex),
                    Is.EqualTo(File.ReadAllBytes(Path.Combine(dir, ProjectFormat.SPRITE_INDEX_FILE_NAME))), "the index files");
            }
            finally
            {
                foreach (NativeImage image in replaced.Values)
                {
                    image.Dispose();
                }
                Directory.SetCurrentDirectory(_dir);
            }
        }
    }
}
