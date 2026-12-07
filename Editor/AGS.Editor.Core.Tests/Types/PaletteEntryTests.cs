using NUnit.Framework;
using System.Drawing;

namespace AGS.Types
{
    [TestFixture]
    public class PaletteEntryTests
    {
        [Test]
        public void Clone_CopiesIndexColorAndType()
        {
            PaletteEntry entry = new PaletteEntry(7, Color.FromArgb(10, 20, 30));
            entry.ColorType = PaletteColorType.Gamewide;

            PaletteEntry copy = entry.Clone();

            Assert.AreNotSame(entry, copy);
            Assert.AreEqual(7, copy.Index);
            Assert.AreEqual(Color.FromArgb(10, 20, 30), copy.Color);
            Assert.AreEqual(PaletteColorType.Gamewide, copy.ColorType);
        }

        [Test]
        public void Clone_ChangingTheCopyLeavesTheOriginal()
        {
            PaletteEntry entry = new PaletteEntry(3, Color.Red);

            PaletteEntry copy = entry.Clone();
            copy.Color = Color.Blue;
            copy.ColorType = PaletteColorType.Gamewide;

            Assert.AreEqual(Color.Red, entry.Color);
            Assert.AreEqual(PaletteColorType.Background, entry.ColorType);
        }
    }
}
