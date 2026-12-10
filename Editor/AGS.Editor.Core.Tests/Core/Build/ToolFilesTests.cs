using System.Runtime.InteropServices;
using NUnit.Framework;

namespace AGS.Editor.Build
{
    /// <summary>
    /// The tools' and the engine's file names are the system's (ToolFiles): with .exe on Windows, without elsewhere;
    /// the runners name their tools so.
    /// </summary>
    [TestFixture]
    public class ToolFilesTests
    {
        private static readonly bool Windows = RuntimeInformation.IsOSPlatform(OSPlatform.Windows);

        [TestCase("agsbuild")]
        [TestCase("agspak")]
        [TestCase("crmbuild")]
        [TestCase("po2tra")]
        [TestCase("agfexport")]
        public void AToolsFileIsTheSystems(string tool)
        {
            Assert.That(ToolFiles.FileName(tool), Is.EqualTo(Windows ? tool + ".exe" : tool));
        }

        [Test]
        public void TheEnginesFileIsTheSystems()
        {
            Assert.That(ToolFiles.EngineFileName, Is.EqualTo(Windows ? "acwin.exe" : "ags"));
        }

        [Test]
        public void TheRunnersNameTheirToolsSo()
        {
            Assert.That(BuildToolRunner.ToolFileName, Is.EqualTo(ToolFiles.FileName("agsbuild")));
            Assert.That(TemplatePackage.PackToolFileName, Is.EqualTo(ToolFiles.FileName("agspak")));
            Assert.That(TemplatePackage.RoomToolFileName, Is.EqualTo(ToolFiles.FileName("crmbuild")));
            Assert.That(TranslationCompiler.ToolFileName, Is.EqualTo(ToolFiles.FileName("po2tra")));
        }
    }
}
