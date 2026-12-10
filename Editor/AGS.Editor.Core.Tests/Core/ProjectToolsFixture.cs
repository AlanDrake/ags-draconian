using AGS.Types;
using Newtonsoft.Json.Linq;
using NUnit.Framework;
using System;
using System.IO;

namespace AGS.Editor
{
    /// <summary>
    /// What the fixtures of the MCP server's tools share: the sample project loaded with ProjectFile.Load and saved
    /// once, in a folder of the test's own, a front end of the test's own over it (TestFrontEnd, made by
    /// MakeFrontEnd), and a call of a tool with its result checked. ProjectToolsTests here, and the editor's
    /// ProjectToolsSpriteTests, which compiles this file and gives the front end a sprite store.
    /// </summary>
    public abstract class ProjectToolsFixture
    {
        private string _oldDirectory;
        private string _testDir;
        private protected TestProject _project;
        private protected TestFrontEnd _frontEnd;

        [SetUp]
        public void SetUp()
        {
            _oldDirectory = Directory.GetCurrentDirectory();
            _testDir = Path.Combine(Path.GetTempPath(), "ags-tools-test-" + Path.GetRandomFileName());
            _project = TestProject.Load(Path.Combine(_testDir, "Project"));
            _frontEnd = MakeFrontEnd();
        }

        // The front end of the tests over _project: here without a sprite store
        private protected virtual TestFrontEnd MakeFrontEnd()
        {
            return new TestFrontEnd(_project);
        }

        [TearDown]
        public void TearDown()
        {
            Directory.SetCurrentDirectory(_oldDirectory);
            foreach (string file in Directory.GetFiles(_testDir, "*", SearchOption.AllDirectories))
            {
                File.SetAttributes(file, FileAttributes.Normal);
            }
            Directory.Delete(_testDir, true);
            ProjectSamples.ResetSharedState();
        }

        private protected JObject Call(string tool, string argumentsJson = "{}")
        {
            JObject result = ProjectTools.Call(_frontEnd, tool, JObject.Parse(argumentsJson));
            Assert.That(result["content"][0]["type"].ToString(), Is.EqualTo("text"));
            return result;
        }

        // The structured result of a call that succeeded; its text is the same JSON
        private protected JObject Ok(string tool, string argumentsJson = "{}")
        {
            JObject result = Call(tool, argumentsJson);
            Assert.That(result["isError"], Is.Null, (string)result["content"][0]["text"]);
            JObject structured = (JObject)result["structuredContent"];
            Assert.That(JToken.DeepEquals(JObject.Parse((string)result["content"][0]["text"]), structured), Is.True);
            return structured;
        }

        private protected string Error(string tool, string argumentsJson = "{}")
        {
            JObject result = Call(tool, argumentsJson);
            Assert.That((bool?)result["isError"], Is.True, result.ToString());
            return (string)result["content"][0]["text"];
        }

        private protected static void EditOutside(string file, string text)
        {
            File.WriteAllText(file, text);
            File.SetLastWriteTimeUtc(file, new DateTime(2021, 6, 7, 8, 9, 10, DateTimeKind.Utc));
        }
    }
}
