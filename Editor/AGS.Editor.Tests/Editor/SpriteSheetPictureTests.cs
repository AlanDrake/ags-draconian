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
    /// The sheet of sprites of the tool picture (SpriteSheetPicture): its layout from the sprites' sizes alone (the
    /// cell, the scale, the columns, the sprites of a page and the pages, within the numbers measured with a real
    /// client) and its drawing, read by pixels at chosen places: the checker under a transparent pixel, a sprite's
    /// pixel over it, a digit's pixels, an opaque picture; the byte limit with sprites of noise.
    /// </summary>
    [TestFixture]
    public class SpriteSheetPictureTests
    {
        private static List<Size> Sizes(int count, int width, int height)
        {
            return Enumerable.Repeat(new Size(width, height), count).ToList();
        }

        private static void AssertWithinTheLimits(SpriteSheetPicture.PageLayout page)
        {
            Assert.That(page.Width, Is.LessThanOrEqualTo(SpriteSheetPicture.MAX_SIDE));
            Assert.That(page.Height, Is.LessThanOrEqualTo(SpriteSheetPicture.MAX_SIDE));
            Assert.That(page.Count, Is.LessThanOrEqualTo(SpriteSheetPicture.MAX_CELLS));
            Assert.That(page.Columns, Is.LessThanOrEqualTo(SpriteSheetPicture.MAX_COLUMNS).And.LessThanOrEqualTo(page.Count));
            Assert.That(page.Rows * page.Columns, Is.GreaterThanOrEqualTo(page.Count));
            Assert.That((page.Rows - 1) * page.Columns, Is.LessThan(page.Count), "no empty row");
        }

        // --- the layout ---

        [Test]
        public void ACellIsThePagesLargestWidthAndHeightEachCappedAt256()
        {
            var page = SpriteSheetPicture.LayoutPage(new List<Size> { new Size(10, 20), new Size(300, 5), new Size(40, 40) }, 0, 200, 0);

            Assert.That(page.CellWidth, Is.EqualTo(256));
            Assert.That(page.CellHeight, Is.EqualTo(40));
            Assert.That(page.Scale, Is.EqualTo(1), "the longer side is over 128");
            Assert.That(page.Columns, Is.EqualTo(3));
            Assert.That(page.Rows, Is.EqualTo(1));
            Assert.That(SpriteSheetPicture.Divisor(300, 5, page.CellWidth, page.CellHeight), Is.EqualTo(2));
            Assert.That(SpriteSheetPicture.Divisor(40, 40, page.CellWidth, page.CellHeight), Is.EqualTo(1));
        }

        [TestCase(4, 16, 16, 4)]   // 64: the largest is 4
        [TestCase(5, 40, 30, 3)]   // 120
        [TestCase(20, 64, 8, 2)]   // 128 exactly
        [TestCase(20, 65, 8, 1)]
        [TestCase(21, 16, 16, 1)]  // more than 20 sprites
        [TestCase(1, 32, 16, 4)]
        public void TheScaleChosenIsTheLargestUpToFourThatKeepsTheCellAt128ForTwentySpritesOrFewer(int count, int width, int height, int scale)
        {
            Assert.That(SpriteSheetPicture.LayoutPage(Sizes(count, width, height), 0, 200, 0).Scale, Is.EqualTo(scale));
        }

        [Test]
        public void AScaleAskedIsKeptOrLoweredToTheLargestThatFits()
        {
            Assert.That(SpriteSheetPicture.LayoutPage(Sizes(30, 16, 16), 0, 200, 3).Scale, Is.EqualTo(3), "asked, over 20 sprites too");
            SpriteSheetPicture.PageLayout big = SpriteSheetPicture.LayoutPage(Sizes(2, 256, 256), 0, 200, 8);
            Assert.That(big.Scale, Is.EqualTo(7), "256 x 8 is wider than 1932");
            AssertWithinTheLimits(big);
            Assert.That(SpriteSheetPicture.LayoutPage(Sizes(2, 16, 16), 0, 200, 12).Scale, Is.EqualTo(8), "at most 8");
            Assert.That(SpriteSheetPicture.LayoutPage(Sizes(1, 1000, 10), 0, 200, 4).Scale, Is.EqualTo(1), "one sprite");
        }

        [Test]
        public void TheColumnsAreThoseThatFitAtMostTwentyAndNoMoreThanTheSprites()
        {
            Assert.That(SpriteSheetPicture.LayoutPage(Sizes(30, 8, 8), 0, 200, 0).Columns, Is.EqualTo(20));
            Assert.That(SpriteSheetPicture.LayoutPage(Sizes(3, 8, 8), 0, 200, 0).Columns, Is.EqualTo(3));
            // 256 wide and 2 between: 7 fit in 1932
            SpriteSheetPicture.PageLayout wide = SpriteSheetPicture.LayoutPage(Sizes(10, 256, 16), 0, 200, 0);
            Assert.That(wide.Columns, Is.EqualTo(7));
            Assert.That(wide.Rows, Is.EqualTo(2));
            Assert.That(wide.Width, Is.EqualTo(2 + 7 * 258));
            Assert.That(wide.Height, Is.EqualTo(2 + 2 * (SpriteSheetPicture.LABEL_HEIGHT + 16 + 2)));
        }

        [Test]
        public void APageHoldsAtMost200Sprites()
        {
            List<SpriteSheetPicture.PageLayout> pages = SpriteSheetPicture.Layout(Sizes(450, 8, 8), 0);

            Assert.That(pages.Select(p => p.Count), Is.EqualTo(new[] { 200, 200, 50 }));
            Assert.That(pages.Select(p => p.First), Is.EqualTo(new[] { 0, 200, 400 }));
            pages.ForEach(AssertWithinTheLimits);
        }

        [Test]
        public void APageThatWouldBeHigherThan1932HoldsFewerSprites()
        {
            // 7 columns of 256, rows of 14 + 256 + 2: 7 rows
            List<SpriteSheetPicture.PageLayout> pages = SpriteSheetPicture.Layout(Sizes(100, 256, 256), 0);

            Assert.That(pages.Select(p => p.Count), Is.EqualTo(new[] { 49, 49, 2 }));
            pages.ForEach(AssertWithinTheLimits);
        }

        [Test]
        public void ASheetOfOneSpriteIsCappedAt1932AndHasNoLabelNorGap()
        {
            SpriteSheetPicture.PageLayout huge = SpriteSheetPicture.LayoutPage(new List<Size> { new Size(2000, 500) }, 0, 200, 0);
            Assert.That(huge.Single, Is.True);
            Assert.That(huge.CellWidth, Is.EqualTo(1932));
            Assert.That(new[] { huge.Width, huge.Height, huge.Scale }, Is.EqualTo(new[] { 1932, 500, 1 }));
            Assert.That(SpriteSheetPicture.Divisor(2000, 500, huge.CellWidth, huge.CellHeight), Is.EqualTo(2));

            SpriteSheetPicture.PageLayout small = SpriteSheetPicture.LayoutPage(new List<Size> { new Size(32, 16) }, 0, 200, 0);
            Assert.That(new[] { small.Width, small.Height, small.Scale }, Is.EqualTo(new[] { 128, 64, 4 }));
        }

        [Test]
        public void EveryPageOfMixedSizesIsWithinTheLimits()
        {
            var random = new Random(7);
            for (int round = 0; round < 20; ++round)
            {
                List<Size> sizes = Enumerable.Range(0, random.Next(1, 600))
                    .Select(i => new Size(random.Next(0, 700), random.Next(0, 700))).ToList();
                List<SpriteSheetPicture.PageLayout> pages = SpriteSheetPicture.Layout(sizes, random.Next(0, 9));
                Assert.That(pages.Sum(p => p.Count), Is.EqualTo(sizes.Count));
                pages.ForEach(AssertWithinTheLimits);
            }
        }

        // --- the drawing ---

        private static Bitmap Solid(int width, int height, Color color)
        {
            var image = new Bitmap(width, height, PixelFormat.Format32bppArgb);
            for (int y = 0; y < height; ++y)
                for (int x = 0; x < width; ++x)
                    image.SetPixel(x, y, color);
            return image;
        }

        // The picture of the sprites, each read as a copy of the image given for its number
        private static SpritePicture Compose(Dictionary<int, Bitmap> images, int scale = 1, int page = 1)
        {
            return SpriteSheetPicture.Compose(images.Keys.ToList(), n => images[n] != null ? images[n].Size : Size.Empty,
                n => images[n] != null ? (Bitmap)images[n].Clone() : null, scale, page);
        }

        private static Bitmap Decode(SpritePicture picture)
        {
            return new Bitmap(new MemoryStream(picture.Png));
        }

        private static void AssertPixel(Bitmap sheet, int x, int y, Color color)
        {
            Assert.That(sheet.GetPixel(x, y).ToArgb(), Is.EqualTo(color.ToArgb()), "pixel " + x + "," + y);
        }

        [Test]
        public void ASpriteIsDrawnWithItsAlphaOverAChecker()
        {
            // Sprite 7: its left half transparent, its right half red; a pixel half transparent blue
            Bitmap seven = Solid(16, 16, Color.FromArgb(0, 0, 0, 0));
            for (int y = 0; y < 16; ++y)
                for (int x = 8; x < 16; ++x)
                    seven.SetPixel(x, y, Color.Red);
            seven.SetPixel(1, 9, Color.FromArgb(128, 0, 0, 255));
            var images = new Dictionary<int, Bitmap> { { 7, seven }, { 8, Solid(4, 4, Color.Lime) } };

            SpritePicture picture = Compose(images);

            using (Bitmap sheet = Decode(picture))
            {
                Assert.That(sheet.Size, Is.EqualTo(new Size(picture.Width, picture.Height)));
                // The cell of 7: the label band from (2, 2), the sprite from (2, 2 + 14)
                int left = 2, top = 2 + SpriteSheetPicture.LABEL_HEIGHT;
                AssertPixel(sheet, left, top, SpriteSheetPicture.CheckerLight);
                AssertPixel(sheet, left + 7, top + 7, SpriteSheetPicture.CheckerLight);
                AssertPixel(sheet, left, top + 8, SpriteSheetPicture.CheckerDark);
                AssertPixel(sheet, left + 8, top, Color.Red);
                AssertPixel(sheet, left + 15, top + 15, Color.Red);
                Color under = SpriteSheetPicture.CheckerDark;
                AssertPixel(sheet, left + 1, top + 9, Color.FromArgb((under.R * 127 + 127) / 255, (under.G * 127 + 127) / 255, (255 * 128 + under.B * 127 + 127) / 255));
                // Sprite 8 is smaller than the cell: the checker only under it, the background beside it
                int left8 = 2 + SpriteSheetPicture.LABEL_WIDTH + 2;
                Assert.That(picture.Numbers, Is.EqualTo(new[] { 7, 8 }));
                AssertPixel(sheet, left8 + 3, top + 3, Color.Lime);
                AssertPixel(sheet, left8 + 4, top, SpriteSheetPicture.Background);
                AssertPixel(sheet, left8, top + 4, SpriteSheetPicture.Background);
            }
        }

        [Test]
        public void TheNumberIsAboveTheSpriteInTheSheetsOwnDigits()
        {
            var images = new Dictionary<int, Bitmap> { { 7, Solid(8, 8, Color.Red) }, { 80, Solid(8, 8, Color.Red) } };

            SpritePicture picture = Compose(images);

            using (Bitmap sheet = Decode(picture))
            {
                // 7's first row is "######", its second "....##", from (2 + 2, 2 + 2)
                for (int x = 0; x < 6; ++x)
                {
                    AssertPixel(sheet, 4 + x, 4, SpriteSheetPicture.Digits);
                }
                AssertPixel(sheet, 4, 5, SpriteSheetPicture.Background);
                AssertPixel(sheet, 4 + 4, 5, SpriteSheetPicture.Digits);
                AssertPixel(sheet, 4 + 6, 4, SpriteSheetPicture.Background); // between the digits
                // 80: an 8 has a waist on its fifth row (".####."), a 0 does not ("##..##")
                int left = 2 + SpriteSheetPicture.LABEL_WIDTH + 2 + 2;
                AssertPixel(sheet, left, 4 + 4, SpriteSheetPicture.Background);
                AssertPixel(sheet, left + 1, 4 + 4, SpriteSheetPicture.Digits);
                AssertPixel(sheet, left + 7, 4 + 4, SpriteSheetPicture.Digits);
                AssertPixel(sheet, left + 7 + 2, 4 + 4, SpriteSheetPicture.Background);
                // Nothing of the label over the sprite
                AssertPixel(sheet, 2, 2 + SpriteSheetPicture.LABEL_HEIGHT, Color.Red);
                AssertPixel(sheet, 2, 2 + SpriteSheetPicture.LABEL_HEIGHT - 1, SpriteSheetPicture.Background);
            }
        }

        [Test]
        public void EveryPixelIsOpaqueAndThePngHasNoAlpha()
        {
            var images = new Dictionary<int, Bitmap> { { 1, Solid(20, 10, Color.FromArgb(0, 255, 255, 255)) }, { 2, Solid(5, 30, Color.FromArgb(60, 0, 0, 0)) } };

            SpritePicture picture = Compose(images, 2);

            Assert.That(picture.Png.Take(8), Is.EqualTo(new byte[] { 0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A }), "the PNG signature");
            Assert.That(picture.Png[25], Is.EqualTo(2), "IHDR's color type: RGB, no alpha");
            using (Bitmap sheet = Decode(picture))
            {
                for (int y = 0; y < sheet.Height; ++y)
                    for (int x = 0; x < sheet.Width; ++x)
                        Assert.That(sheet.GetPixel(x, y).A, Is.EqualTo(255));
            }
        }

        [Test]
        public void ASheetOfOneSpriteHasNoNumber()
        {
            SpritePicture picture = Compose(new Dictionary<int, Bitmap> { { 5, Solid(10, 6, Color.Blue) } }, 0);

            Assert.That(new[] { picture.Width, picture.Height, picture.Scale, picture.Columns }, Is.EqualTo(new[] { 40, 24, 4, 1 }));
            using (Bitmap sheet = Decode(picture))
            {
                AssertPixel(sheet, 0, 0, Color.Blue);
                AssertPixel(sheet, 39, 23, Color.Blue);
            }
        }

        [Test]
        public void ASpriteLargerThanTheCellIsDrawnSmallerByAWholeDivisor()
        {
            var images = new Dictionary<int, Bitmap> { { 3, Solid(300, 10, Color.Blue) }, { 4, Solid(10, 10, Color.Red) } };

            SpritePicture picture = Compose(images);

            Assert.That(picture.Shrunk, Is.EqualTo(new Dictionary<int, int> { { 3, 2 } }));
            using (Bitmap sheet = Decode(picture))
            {
                int top = 2 + SpriteSheetPicture.LABEL_HEIGHT;
                AssertPixel(sheet, 2 + 149, top, Color.Blue);
                AssertPixel(sheet, 2 + 149, top + 4, Color.Blue);
                AssertPixel(sheet, 2 + 150, top, SpriteSheetPicture.Background);
                AssertPixel(sheet, 2 + 149, top + 5, SpriteSheetPicture.Background);
            }
        }

        // An 8-bit sprite as the sprite set gives it: indexed, its palette's alpha says what is transparent
        [Test]
        public void AnIndexedSpriteIsDrawnWithItsPalette()
        {
            var indexed = new Bitmap(16, 16, PixelFormat.Format8bppIndexed);
            ColorPalette palette = indexed.Palette;
            palette.Entries[0] = Color.FromArgb(0, 255, 0, 255);
            palette.Entries[1] = Color.FromArgb(255, 0, 0, 200);
            indexed.Palette = palette;
            BitmapData data = indexed.LockBits(new Rectangle(0, 0, 16, 16), ImageLockMode.WriteOnly, PixelFormat.Format8bppIndexed);
            var bytes = new byte[data.Stride * 16];
            for (int y = 0; y < 16; ++y)
                for (int x = 8; x < 16; ++x)
                    bytes[y * data.Stride + x] = 1;
            System.Runtime.InteropServices.Marshal.Copy(bytes, 0, data.Scan0, bytes.Length);
            indexed.UnlockBits(data);

            SpritePicture picture = Compose(new Dictionary<int, Bitmap> { { 1, indexed }, { 2, Solid(1, 1, Color.Red) } });

            using (Bitmap sheet = Decode(picture))
            {
                int top = 2 + SpriteSheetPicture.LABEL_HEIGHT;
                AssertPixel(sheet, 2, top, SpriteSheetPicture.CheckerLight);
                AssertPixel(sheet, 2 + 8, top, Color.FromArgb(0, 0, 200));
            }
        }

        [Test]
        public void TheSameSpritesGiveTheSameBytesAndWhatWasReadIsDisposed()
        {
            var read = new List<Bitmap>();
            Func<SpritePicture> compose = () => SpriteSheetPicture.Compose(new[] { 4, 9, 2 }, n => new Size(n * 3, n * 2), n =>
            {
                Bitmap image = Solid(n * 3, n * 2, Color.FromArgb(200, n * 20, 255 - n * 20, 80));
                read.Add(image);
                return image;
            }, 0, 1);

            byte[] first = compose().Png;
            byte[] second = compose().Png;

            Assert.That(second, Is.EqualTo(first));
            Assert.That(read.Count, Is.EqualTo(6));
            foreach (Bitmap image in read)
            {
                Assert.Throws<ArgumentException>(() => { int width = image.Width; }, "disposed");
            }
        }

        [Test]
        public void ANumberWithoutPixelsIsAnEmptyCell()
        {
            var images = new Dictionary<int, Bitmap> { { 1, Solid(8, 8, Color.Red) }, { 2, null } };

            SpritePicture picture = Compose(images);

            Assert.That(picture.Numbers, Is.EqualTo(new[] { 1, 2 }));
            using (Bitmap sheet = Decode(picture))
            {
                AssertPixel(sheet, 2 + SpriteSheetPicture.LABEL_WIDTH + 2, 2 + SpriteSheetPicture.LABEL_HEIGHT, SpriteSheetPicture.Background);
            }
        }

        [Test]
        public void APagePastTheLastOrNoNumbersAreRefused()
        {
            var images = new Dictionary<int, Bitmap> { { 1, Solid(8, 8, Color.Red) } };

            Assert.That(Assert.Throws<AGSEditorException>(() => Compose(images, 1, 2)).Message, Does.Contain("page 2").And.Contain("1"));
            Assert.Throws<AGSEditorException>(() => Compose(new Dictionary<int, Bitmap>()));
        }

        // Sprites of noise: a page of 200 is far over 500,000 bytes, so it holds half as many until it is under; the
        // next page starts after the sprites of this one, and the count of pages follows
        [Test]
        public void APageWhosePngIsTooLargeHoldsHalfAsManySprites()
        {
            var random = new Random(1);
            var images = new Dictionary<int, Bitmap>();
            for (int n = 100; n < 300; ++n)
            {
                var image = new Bitmap(64, 64, PixelFormat.Format32bppArgb);
                BitmapData data = image.LockBits(new Rectangle(0, 0, 64, 64), ImageLockMode.WriteOnly, PixelFormat.Format32bppArgb);
                var bytes = new byte[data.Stride * 64];
                random.NextBytes(bytes);
                for (int i = 3; i < bytes.Length; i += 4)
                {
                    bytes[i] = 255;
                }
                System.Runtime.InteropServices.Marshal.Copy(bytes, 0, data.Scan0, bytes.Length);
                image.UnlockBits(data);
                images.Add(n, image);
            }
            Assert.That(SpriteSheetPicture.Layout(Sizes(200, 64, 64), 0).Count, Is.EqualTo(1), "one page without the byte limit");

            SpritePicture first = Compose(images, 0, 1);
            SpritePicture second = Compose(images, 0, 2);

            Assert.That(first.Png.Length, Is.LessThan(SpriteSheetPicture.MAX_PNG_BYTES));
            Assert.That(second.Png.Length, Is.LessThan(SpriteSheetPicture.MAX_PNG_BYTES));
            Assert.That(first.Numbers.Count, Is.EqualTo(25), "200, 100, 50, 25");
            Assert.That(first.Numbers, Is.EqualTo(Enumerable.Range(100, 25)));
            Assert.That(second.Numbers.First(), Is.EqualTo(125));
            Assert.That(first.Pages, Is.EqualTo(2), "the pages after it as the layout counts them");
            Assert.That(second.Pages, Is.EqualTo(3));
            Assert.That(first.Count, Is.EqualTo(200));
        }
    }
}
