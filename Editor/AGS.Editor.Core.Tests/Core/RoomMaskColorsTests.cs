using System;
using System.Drawing;
using System.Linq;
using AGS.Types;
using NUnit.Framework;

namespace AGS.Editor
{
    /// <summary>
    /// The colors and the alpha a room's mask is drawn with (RoomMaskColors): grays with the selected area bright
    /// or red, or the mask's own palette; area 0 clear.
    /// </summary>
    [TestFixture]
    public class RoomMaskColorsTests
    {
        private static PaletteEntry[] GamePalette()
        {
            return Enumerable.Range(0, 256).Select(i => new PaletteEntry(i, Color.FromArgb(i, i / 2, 255 - i))).ToArray();
        }

        [Test]
        public void GrayedOutAreasAreGraysAndAreaZeroIsClear()
        {
            Color[] colors = RoomMaskColors.Of(PngFiles.Colors(256), GamePalette(), 0, true);

            Assert.That(colors.Length, Is.EqualTo(256));
            Assert.That(colors[0].A, Is.EqualTo(0));
            Assert.That(colors[1], Is.EqualTo(Color.FromArgb(114, 114, 114)), "(50 - 1) % 30 steps of 6");
            Assert.That(colors[20], Is.EqualTo(Color.FromArgb(0, 0, 0)), "(50 - 20) % 30 is 0");
            Assert.That(colors[49], Is.EqualTo(Color.FromArgb(6, 6, 6)));
            Assert.That(colors.Skip(Room.MAX_HOTSPOTS).All(c => c == Color.FromArgb(0, 0, 0)), Is.True);
        }

        [Test]
        public void TheSelectedAreaIsItsBrightGameColorOrRed()
        {
            PaletteEntry[] game = GamePalette();
            Assert.That(RoomMaskColors.Of(new Color[256], game, 3, true)[3], Is.EqualTo(game[3].Color));
            Assert.That(RoomMaskColors.Of(new Color[256], game, 14, true)[14], Is.EqualTo(game[14].Color));
            foreach (int dark in new[] { 7, 8, 15, 40 })
            {
                Assert.That(RoomMaskColors.Of(new Color[256], game, dark, true)[dark], Is.EqualTo(Color.FromArgb(255, 0, 0)),
                    dark.ToString());
            }
        }

        [Test]
        public void WithoutGrayOutTheMaskHasItsOwnColors()
        {
            Color[] mask = PngFiles.Colors(16);
            Color[] colors = RoomMaskColors.Of(mask, GamePalette(), 3, false);

            Assert.That(colors.Skip(1).Take(15), Is.EqualTo(mask.Skip(1)), "the selection changes nothing");
            Assert.That(colors[0].A, Is.EqualTo(0));
            Assert.That(colors[16], Is.EqualTo(Color.FromArgb(0, 0, 0)), "past the mask's palette");
        }

        [Test]
        public void TheAlphaGoesFromOpaqueDownTo155()
        {
            Assert.That(RoomMaskColors.Alpha(0), Is.EqualTo(1f));
            Assert.That(RoomMaskColors.Alpha(100), Is.EqualTo(155 / 255f));
            Assert.Throws<ArgumentOutOfRangeException>(() => RoomMaskColors.Alpha(101));
            Assert.Throws<ArgumentOutOfRangeException>(() => RoomMaskColors.Alpha(-1));
        }
    }
}
