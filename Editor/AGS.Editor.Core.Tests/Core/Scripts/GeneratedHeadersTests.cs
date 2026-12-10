using AGS.Types;
using NUnit.Framework;
using System.IO;

namespace AGS.Editor
{
    /// <summary>
    /// The script API's header that the core embeds (GeneratedHeaders.BuiltIn) is the file that the tools read
    /// (Editor/AGS.Editor/Resources/agsdefns.sh). The other two headers are compared with agfexport's
    /// (AgfexportHeaderTests).
    /// </summary>
    [TestFixture]
    public class GeneratedHeadersTests
    {
        [Test]
        public void TheBuiltInHeaderIsTheScriptApiHeaderFile()
        {
            Script header = GeneratedHeaders.BuiltIn();

            Assert.That(header.FileName, Is.EqualTo("_BuiltInScriptHeader.ash"));
            Assert.That(header.IsHeader, Is.True);
            Assert.That(header.Text, Is.EqualTo(File.ReadAllText(ProjectSamples.FindFile("Editor/AGS.Editor/Resources/agsdefns.sh"))));
        }
    }
}
