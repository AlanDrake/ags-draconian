using NUnit.Framework;

namespace AGS.Editor
{
    [TestFixture]
    public class CommandLineOptionsTests
    {
        [Test]
        public void Resave_IsAnAutoOperation()
        {
            var options = new CommandLineOptions(new string[] { "/RESAVE", @"C:\Game\Game.agf" });

            Assert.That(options.ResaveAndExit, Is.True);
            Assert.That(options.CompileAndExit, Is.False);
            Assert.That(options.TemplateSaveAndExit, Is.False);
            Assert.That(options.AutoOperationRequested, Is.True);
            Assert.That(options.ProjectPath, Is.EqualTo(@"C:\Game\Game.agf"));
            Assert.That(options.UnknownArgs, Is.Empty);
        }

        [TestCase("/compile")]
        [TestCase("/maketemplate")]
        public void OtherBatchOperations_AreNotResave(string operation)
        {
            var options = new CommandLineOptions(new string[] { operation, "Game.agf" });

            Assert.That(options.ResaveAndExit, Is.False);
            Assert.That(options.AutoOperationRequested, Is.True);
        }

        [Test]
        public void ProjectAlone_IsNoAutoOperation()
        {
            var options = new CommandLineOptions(new string[] { "Game.agf" });

            Assert.That(options.AutoOperationRequested, Is.False);
            Assert.That(options.ProjectPath, Is.EqualTo("Game.agf"));
        }
    }
}
