using NUnit.Framework;
using System;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using System.Xml;

namespace AGS.Types
{
    /// <summary>
    /// The sample project of Tools/test/data (Game.agf and its rooms), read as the editor reads it, and
    /// the XML formatting of the editor; shared by the round-trip tests of the project format (contract
    /// C5) and the tests of the project upgrade.
    ///
    /// Loading the game sets static state that the editor shares between games: the interaction
    /// schema (InteractionSchema.Instance) and the text encoding of scripts (Script.TextEncoding). A
    /// test that loads it resets the schema in its TearDown (ResetSharedState).
    /// </summary>
    internal static class ProjectSamples
    {
        // A path of the tests is written with '/', which every system takes
        public const string GameFile = "Tools/test/data/Game.agf";

        public static string FindFile(string relativePath)
        {
            string dir = TestContext.CurrentContext.TestDirectory;
            while (!string.IsNullOrEmpty(dir))
            {
                if (Directory.Exists(Path.Combine(dir, "Tools/test")))
                    return Path.Combine(dir, relativePath);
                dir = Path.GetDirectoryName(dir);
            }
            Assert.Fail("Cannot find " + relativePath + " above " + TestContext.CurrentContext.TestDirectory);
            return null;
        }

        /// <summary>
        /// Ends the test as ignored on a system that deletes and moves a file while a program holds it
        /// open (every one but Windows): a test that makes a write fail by holding the file cannot
        /// make that failure there.
        /// </summary>
        public static void NeedsAnOpenFileToBeHeld()
        {
            if (!RuntimeInformation.IsOSPlatform(OSPlatform.Windows))
            {
                Assert.Ignore("An open file can be deleted and moved on this system: the failure this test makes does not happen");
            }
        }

        /// <summary>
        /// Ends the test as ignored on a system other than Windows: the tool runners (AGS.Editor.Build) run the
        /// tools by their .exe names, in a job object, stop them with taskkill, and their tests write batch files.
        /// </summary>
        public static void NeedsTheToolRunnersOfWindows()
        {
            if (!RuntimeInformation.IsOSPlatform(OSPlatform.Windows))
            {
                Assert.Ignore("The tool runners run Windows programs only (.exe names, a job object, taskkill, batch files)");
            }
        }

        public static XmlDocument LoadDocument(string path)
        {
            var doc = new XmlDocument();
            doc.Load(path);
            return doc;
        }

        // Loads the sample into a Game, as the editor does when it opens a project; the version index
        // is left at 0
        public static Game LoadGame(XmlDocument doc)
        {
            XmlElement root = doc.DocumentElement;
            var version = new System.Version(root.GetAttribute("Version"));
            var game = new Game();
            game.SavedXmlVersion = version;
            game.SavedXmlVersionIndex = 0;
            game.SavedXmlEditorVersion = new System.Version(root.GetAttribute("EditorVersion"));
            game.FromXml(root);
            // The editor makes the interaction events from the cursors after it loads the game; the
            // events of characters, inventory items, room objects and hotspots are written with the
            // help of that schema
            AGS.Editor.EditRules.SyncCursorsWithInteractionSchema(game.Cursors, InteractionSchema.Instance);
            return game;
        }

        public static Game LoadGame()
        {
            return LoadGame(LoadDocument(FindFile(GameFile)));
        }

        public static void ResetSharedState()
        {
            // the schema is shared by all the games of the process
            InteractionSchema.Instance.Events = new InteractionEvent[0];
            // the editor sets it once; a test sets one on its game
            AGSColor.ColorMapper = null;
        }

        public static string WriteIndented(Action<XmlTextWriter> write)
        {
            var text = new StringWriter();
            var writer = new XmlTextWriter(text);
            writer.Formatting = Formatting.Indented;
            write(writer);
            writer.Flush();
            return text.ToString().Replace("\r\n", "\n");
        }

        public static string FirstDifferences(string expected, string actual)
        {
            string[] a = expected.Split('\n');
            string[] b = actual.Split('\n');
            var report = new StringBuilder();
            int shown = 0;
            for (int i = 0; i < Math.Max(a.Length, b.Length) && shown < 8; ++i)
            {
                string left = i < a.Length ? a[i] : "<end>";
                string right = i < b.Length ? b[i] : "<end>";
                if (left != right)
                {
                    report.AppendFormat("line {0}:\n  sample: {1}\n  saved:  {2}\n", i + 1, left.Trim(), right.Trim());
                    ++shown;
                }
            }
            return report.ToString();
        }
    }
}
