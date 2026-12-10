using AGS.Types;
using NUnit.Framework;
using System.IO;

namespace AGS.Editor.Build
{
    /// <summary>
    /// The engine's arguments of a run from the editor (TestRun.Arguments) on the sample project in a folder of the
    /// test's own, written out as Tasks.TestGame built them before they were the core's.
    /// </summary>
    [TestFixture]
    public class TestRunTests
    {
        private string _testDir;
        private Game _game;

        [SetUp]
        public void SetUp()
        {
            _testDir = Path.Combine(Path.GetTempPath(), "ags-run-test-" + Path.GetRandomFileName());
            _game = ProjectSamples.LoadGame();
            _game.DirectoryPath = Path.Combine(_testDir, "My Game");
        }

        [TearDown]
        public void TearDown()
        {
            ProjectSamples.ResetSharedState();
        }

        [TestCase("")]
        [TestCase("--windowed")]
        public void TheArgumentsAreTheRunLayoutsAfterTheExtraOnes(string extra)
        {
            string dir = _game.DirectoryPath;
            string debug = Path.Combine(dir, "_Debug");
            string rooms = Path.Combine(debug, "Rooms");
            string fonts = Path.Combine(dir, "Fonts");
            string data = Path.Combine(debug, "ags4-auto-test.ags");
            string expected = extra + $@" --runfromide ""{debug}"" ""\""{rooms}\"""":"""",""\""{dir}\"""":"""",""\""{fonts}\"""":"""","
                + @"""\""AudioCache\"""":""audio"",""\""Speech\"""":""voice"" " + $@"""{data}""";

            Assert.That(TestRun.Arguments(_game, extra), Is.EqualTo(expected));
        }
    }
}
