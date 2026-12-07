using NUnit.Framework;
using System;
using System.Runtime.InteropServices;
using System.Text;

namespace AGS.Types
{
    /// <summary>
    /// What .NET Framework and .NET, or Windows and the other systems, answer differently, and the model
    /// answers in one way: the encoding of text that names none, the encodings that have a name, the
    /// characters a file name and a path cannot have. The name of an encoding in the game file and the
    /// line end of a saved file, which is the system's, are in ProjectSaveTests.
    /// </summary>
    [TestFixture]
    public class RuntimeDifferencesTests
    {
        [DllImport("kernel32.dll")]
        private static extern uint GetACP();

        // Windows' code page for text without a named encoding; Windows-1252 where the system has none
        private static int AnsiCodePage()
        {
            return RuntimeInformation.IsOSPlatform(OSPlatform.Windows) ? (int)GetACP() : 1252;
        }

        [Test]
        public void AnsiIsTheSystemsCodePageAndNotTheRuntimesDefault()
        {
            Assert.That(Utilities.EncodingFromName("ANSI").CodePage, Is.EqualTo(AnsiCodePage()));
            Assert.That(Utilities.EncodingFromName("ansi").CodePage, Is.EqualTo(AnsiCodePage()));
        }

        [Test]
        public void ATranslationWithoutUtf8IsInTheSystemsCodePage()
        {
            var translation = new Translation("French", "en_US");
            Assert.That(translation.Encoding.CodePage, Is.EqualTo(Encoding.UTF8.CodePage));

            translation.EncodingHint = "ASCII";

            Assert.That(translation.Encoding.CodePage, Is.EqualTo(AnsiCodePage()));
        }

        [TestCase("windows-1252", 1252)]
        [TestCase("Windows-1252", 1252)]
        [TestCase("windows-1251", 1251)]
        [TestCase("shift_jis", 932)]
        [TestCase("utf-8", 65001)]
        public void ACodePageIsFoundByItsName(string name, int codePage)
        {
            Assert.That(Utilities.EncodingFromName(name).CodePage, Is.EqualTo(codePage));
        }

        [Test]
        public void AnEncodingWithoutThatNameIsRefused()
        {
            Assert.Throws<ArgumentException>(() => Utilities.EncodingFromName("no-such-encoding"));
        }

        // What Windows refuses in a file name is refused on every system, so that the project opens there
        [TestCase("a:b")]
        [TestCase("a*b")]
        [TestCase("a?b")]
        [TestCase("a\\b")]
        [TestCase("a/b")]
        [TestCase("a|b")]
        [TestCase("a<b")]
        [TestCase("a>b")]
        [TestCase("a\"b")]
        [TestCase("a\tb")]
        public void AGameFileNameCannotHaveWhatWindowsRefuses(string name)
        {
            var settings = new Settings();
            Assert.Throws<ArgumentException>(() => settings.GameFileName = name);
            Assert.That(settings.GameFileName, Is.EqualTo(string.Empty));
        }

        [Test]
        public void TheSaveGameFolderNameLosesWhatWindowsRefuses()
        {
            var settings = new Settings();

            settings.SaveGameFolderName = "My: game? <1>*";

            Assert.That(settings.SaveGameFolderName, Is.EqualTo("My game 1"));
        }

        // The list of .NET Framework: .NET on Windows takes the quote and the angle brackets, and on other
        // systems everything but NUL
        [TestCase("Sprites/a<b.png")]
        [TestCase("Sprites/a>b.png")]
        [TestCase("Sprites/a|b.png")]
        [TestCase("Sprites/a\"b.png")]
        [TestCase("Sprites/a\nb.png")]
        public void APathCannotHaveWhatNetFrameworkRefuses(string path)
        {
            Assert.That(Utilities.PathIsValid(path), Is.False);
        }

        [TestCase("Sprites/a b.png")]
        [TestCase("C:\\Sprites\\a.png")]
        [TestCase("$AGSEDITORDIR$/a*.png")]
        public void APathCanHaveTheRest(string path)
        {
            Assert.That(Utilities.PathIsValid(path), Is.True);
        }
    }
}
