using NUnit.Framework;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;
using System.Xml;

namespace AGS.Types
{
    /// <summary>
    /// Contract C5 (docs/refactor/PLAN.md): the project format of Game.agf. A project that was saved
    /// by an editor of this format must load and save again as the same XML, or the editor would
    /// change (or lose) the data of existing projects.
    ///
    /// The sample Tools/test/data/Game.agf is a small project written by the editor. This test
    /// loads it with Game.FromXml and writes it with Game.ToXml, and compares the two &lt;Game&gt;
    /// elements. What it leaves out: the attributes of the root element, and the sections that the
    /// editor's components write after the &lt;Game&gt; element (&lt;Component&gt;), which are not part
    /// of the Game class; and the value of the setting BuildTargets, which the editor limits to the
    /// build targets that are registered in it (none in a test, unless a test made AGSEditor.Instance).
    ///
    /// If the editor writes the project differently on purpose (a new property, a new format
    /// version), regenerate the sample: run this test with AGS_UPDATE_GAME_SAMPLE=1 in the
    /// environment, and review the diff. The C++ test AGFReaderSample (Tools/test) then has to
    /// read the new sample without any unknown element.
    /// </summary>
    [TestFixture]
    public class GameXmlRoundTripTests
    {
        private const string SampleFile = ProjectSamples.GameFile;
        private const string UpdateVariable = "AGS_UPDATE_GAME_SAMPLE";

        [TearDown]
        public void TearDown()
        {
            ProjectSamples.ResetSharedState();
        }

        private static void IgnoreBuildTargets(XmlElement game)
        {
            XmlElement targets = game["Settings"]["BuildTargets"];
            Assert.IsNotNull(targets, "<BuildTargets> is not in the settings");
            targets.InnerText = string.Empty;
        }

        [Test]
        public void SampleIsInTheCurrentFormat()
        {
            XmlDocument doc = ProjectSamples.LoadDocument(ProjectSamples.FindFile(SampleFile));
            Assert.AreEqual("AGSEditorDocument", doc.DocumentElement.Name);
            Assert.AreEqual(AGS.Editor.ProjectFormat.LATEST_XML_VERSION, doc.DocumentElement.GetAttribute("Version"),
                "The project format version changed. Regenerate the sample (see the summary of this class).");
        }

        [Test]
        public void SampleLoadsAndSavesAsTheSameXml()
        {
            string path = ProjectSamples.FindFile(SampleFile);
            XmlDocument doc = ProjectSamples.LoadDocument(path);
            Game game = ProjectSamples.LoadGame(doc);
            var savedDoc = new XmlDocument();
            savedDoc.LoadXml(ProjectSamples.WriteIndented(w => game.ToXml(w)));
            // The editor keeps only the build targets that are registered in it, and which are
            // registered in a test depends on the tests that ran before
            IgnoreBuildTargets(doc.DocumentElement["Game"]);
            IgnoreBuildTargets(savedDoc.DocumentElement);
            string saved = ProjectSamples.WriteIndented(w => savedDoc.DocumentElement.WriteTo(w));

            if (Environment.GetEnvironmentVariable(UpdateVariable) == "1")
            {
                // keeps the root element and the components as they are in the file
                XmlElement oldGame = doc.DocumentElement["Game"];
                var newGame = new XmlDocument();
                newGame.LoadXml(saved);
                doc.DocumentElement.ReplaceChild(doc.ImportNode(newGame.DocumentElement, true), oldGame);
                doc.DocumentElement.SetAttribute("Version", AGS.Editor.ProjectFormat.LATEST_XML_VERSION);
                var settings = new XmlWriterSettings { Indent = true, Encoding = new UTF8Encoding(false) };
                using (XmlWriter w = XmlWriter.Create(path, settings))
                    doc.Save(w);
                Assert.Inconclusive(SampleFile + " was rewritten.");
            }

            string expected = ProjectSamples.WriteIndented(w => doc.DocumentElement["Game"].WriteTo(w));
            if (expected != saved)
            {
                Assert.Fail("The editor does not save the sample as it loaded it. If the new XML is intended, "
                    + "regenerate the sample: run this test with " + UpdateVariable + "=1.\n"
                    + ProjectSamples.FirstDifferences(expected, saved));
            }
        }

        [Test]
        public void SampleKeepsWhatItHolds()
        {
            // The round trip would also pass for a sample that lost its contents on load and save
            // alike; so check that the data of every kind of entity is in the loaded game.
            Game game = ProjectSamples.LoadGame();
            Assert.Greater(game.Characters.Count, 0, "characters");
            Assert.Greater(game.InventoryItems.Count, 0, "inventory items");
            Assert.Greater(game.Cursors.Count, 0, "cursors");
            Assert.Greater(game.Fonts.Count, 0, "fonts");
            Assert.Greater(game.GUIs.Count, 0, "GUIs");
            Assert.Greater(game.ViewFlatList.Count, 0, "views");
            Assert.Greater(game.GlobalVariables.ToList().Count, 0, "global variables");
            Assert.Greater(game.PropertySchema.PropertyDefinitions.Count, 0, "custom properties");
            Assert.Greater(game.AudioClips.Count, 0, "audio clips");
            Assert.Greater(game.AudioClipTypes.Count, 0, "audio clip types");
            Assert.Greater(game.Dialogs.Count, 0, "dialogs");
            Assert.Greater(game.Rooms.Count, 0, "rooms");
            Assert.Greater(game.RootScriptFolder.AllItemsFlat.Count(), 0, "scripts");
            Assert.Greater(game.RootSpriteFolder.GetAllSpritesFromAllSubFolders().Count, 0, "sprites");
        }
    }
}
