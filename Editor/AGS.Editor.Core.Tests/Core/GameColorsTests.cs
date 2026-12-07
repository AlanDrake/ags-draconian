using AGS.Types;
using NUnit.Framework;
using System.Drawing;
using System.IO;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// The color number conversions of GameColors that the project upgrade uses
    /// (UpgradeGameCommonTaskTests pins them through the upgrade: the legacy remap, the opaque remap and
    /// the old GUI colors taken from the palette), and GameFileNames.BaseGameFileName.
    /// An AGS color number of a 32-bit game is ARGB, 8 bits each.
    /// </summary>
    [TestFixture]
    public class GameColorsTests
    {
        private static int Argb(uint color)
        {
            return unchecked((int)color);
        }

        // 256 entries of black, but for entry 5
        private static PaletteEntry[] Palette()
        {
            PaletteEntry[] palette = Enumerable.Range(0, 256).Select(i => new PaletteEntry(i, Color.FromArgb(0, 0, 0))).ToArray();
            palette[5] = new PaletteEntry(5, Color.FromArgb(10, 20, 30));
            return palette;
        }

        [TestCase(0)]
        [TestCase(5)]
        [TestCase(200)]
        [TestCase(0xF800)]
        public void ALegacyNumberOfAPaletteGameIsItsPaletteIndex(int number)
        {
            Assert.That(GameColors.RemapFromLegacyColorNumber(number, Palette(), GameColorDepth.Palette, false), Is.EqualTo(number));
        }

        [Test]
        public void LegacyZeroIsTransparentAsABackgroundAndBlackOtherwise()
        {
            Assert.That(GameColors.RemapFromLegacyColorNumber(0, Palette(), GameColorDepth.TrueColor, true), Is.EqualTo(0));
            Assert.That(GameColors.RemapFromLegacyColorNumber(0, Palette(), GameColorDepth.TrueColor, false), Is.EqualTo(Argb(0xFF000000)));
        }

        [Test]
        public void LegacyNumbersBelow32AreOpaquePaletteColors()
        {
            Assert.That(GameColors.RemapFromLegacyColorNumber(5, Palette(), GameColorDepth.TrueColor, false), Is.EqualTo(Argb(0xFF0A141E)));
            Assert.That(GameColors.RemapFromLegacyColorNumber(5, Palette(), GameColorDepth.TrueColor, true), Is.EqualTo(Argb(0xFF0A141E)));
        }

        [TestCase(0xFFFFu, 0xFFFFFFFFu)]
        [TestCase(0xF800u, 0xFFFF0000u)]
        [TestCase(0x07E0u, 0xFF00FF00u)]
        // pure blue, 0x001F, is below 32: a palette index
        [TestCase(0x003Fu, 0xFF0004FFu)]
        // red 1 of 31, green 2 of 63, blue 1 of 31: 8 each, by Allegro's scale tables
        [TestCase(0x0841u, 0xFF080808u)]
        public void LegacyNumbersFrom32OnAreOpaqueR5G6B5(uint legacy, uint argb)
        {
            Assert.That(GameColors.RemapFromLegacyColorNumber((int)legacy, Palette(), GameColorDepth.TrueColor, true), Is.EqualTo(Argb(argb)));
        }

        [Test]
        public void MakeOpaqueSetsTheAlphaOfA32BitGamesNumber()
        {
            Assert.That(GameColors.MakeOpaque(0x123456, GameColorDepth.TrueColor), Is.EqualTo(Argb(0xFF123456)));
            Assert.That(GameColors.MakeOpaque(Argb(0x80123456), GameColorDepth.TrueColor), Is.EqualTo(Argb(0xFF123456)));
        }

        [Test]
        public void MakeOpaqueLeavesAPaletteIndexAlone()
        {
            Assert.That(GameColors.MakeOpaque(15, GameColorDepth.Palette), Is.EqualTo(15));
        }

        [Test]
        public void APaletteEntryBecomesItsArgbNumber()
        {
            PaletteEntry[] palette = Palette();
            palette[7] = new PaletteEntry(7, Color.FromArgb(0x40, 1, 2, 3));

            Assert.That(GameColors.PaletteToToAgsColorNumberDirect(palette, 5), Is.EqualTo(Argb(0xFF0A141E)));
            Assert.That(GameColors.PaletteToToAgsColorNumberDirect(palette, 7), Is.EqualTo(Argb(0x40010203)));
        }

        [Test]
        public void TheBaseGameFileNameIsTheSetting()
        {
            var game = new Game();
            game.DirectoryPath = Path.Combine(Path.GetTempPath(), "Games", "MyProject");
            game.Settings.GameFileName = "mygame";

            Assert.That(GameFileNames.BaseGameFileName(game), Is.EqualTo("mygame"));
        }

        [TestCase("")]
        [TestCase("  ")]
        public void TheBaseGameFileNameIsTheProjectFolderWithoutTheSetting(string setting)
        {
            var game = new Game();
            game.DirectoryPath = Path.Combine(Path.GetTempPath(), "Games", "MyProject");
            game.Settings.GameFileName = setting;

            Assert.That(GameFileNames.BaseGameFileName(game), Is.EqualTo("MyProject"));
        }
    }
}
