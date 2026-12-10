using NUnit.Framework;
using System.IO;

namespace AGS.Editor.Build
{
    /// <summary>
    /// The tools of the build tree that the tests are in, which the fixtures that run a tool take when AGS_TOOLS_DIR
    /// names no other folder: Solutions/.build/x64/Release beside Solutions/.test, whose folder x64/Release holds the
    /// net48 tests and x64/Release/net10.0 the others.
    /// </summary>
    internal static class ToolsFolder
    {
        /// <summary>
        /// The folder .build/x64/Release beside the tests' folder .test; null when the tests are in no folder of
        /// that name.
        /// </summary>
        public static string OfTheBuildTree()
        {
            for (string dir = TestContext.CurrentContext.TestDirectory; !string.IsNullOrEmpty(dir); dir = Path.GetDirectoryName(dir))
            {
                if (Path.GetFileName(dir) == ".test")
                {
                    return Path.Combine(Path.GetDirectoryName(dir), ".build", "x64", "Release");
                }
            }
            return null;
        }
    }
}
