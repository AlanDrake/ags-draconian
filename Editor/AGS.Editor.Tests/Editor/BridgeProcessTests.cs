using AGS.Types;
using Newtonsoft.Json.Linq;
using NUnit.Framework;
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Text;
using System.Threading.Tasks;

namespace AGS.Editor
{
    /// <summary>
    /// The MCP bridge as a client starts it: AGSEditor.exe /mcp &lt;project folder&gt;, the built editor
    /// beside the test assembly, with its standard streams redirected. The editor's side is in the test's
    /// process: a PipeTransport on the project's pipe answering with an McpServer over a TestFrontEnd.
    /// The environment variable AGS_MCP_BRIDGE_ASSEMBLIES names a file into which the bridge writes the
    /// assemblies it loaded, at its end. The bridge is killed by its process ID if it is still running.
    /// </summary>
    [TestFixture]
    public class BridgeProcessTests
    {
        private static readonly TimeSpan Timeout = TimeSpan.FromSeconds(30);
        private string _oldDirectory;
        private string _testDir;

        [SetUp]
        public void SetUp()
        {
            _oldDirectory = Directory.GetCurrentDirectory();
            _testDir = Path.Combine(Path.GetTempPath(), "ags-bridge-test-" + Path.GetRandomFileName());
            Directory.CreateDirectory(_testDir);
        }

        [TearDown]
        public void TearDown()
        {
            Directory.SetCurrentDirectory(_oldDirectory);
            Directory.Delete(_testDir, true);
            ProjectSamples.ResetSharedState();
        }

        private static string EditorExe()
        {
            string exe = Path.Combine(TestContext.CurrentContext.TestDirectory, "AGSEditor.exe");
            Assert.That(File.Exists(exe), Is.True, "the built editor is not beside the tests: " + exe);
            return exe;
        }

        // A bridge process; Finish closes its input and collects what it wrote
        private sealed class Bridge
        {
            public Process Process;
            public Stream Input;
            public StreamReader Output;
            public Task<string> Error;
            public Stopwatch Clock;

            public static Bridge Start(string arguments, string assembliesFile)
            {
                var info = new ProcessStartInfo(EditorExe(), arguments)
                {
                    UseShellExecute = false,
                    RedirectStandardInput = true,
                    RedirectStandardOutput = true,
                    RedirectStandardError = true,
                    CreateNoWindow = true,
                    StandardOutputEncoding = new UTF8Encoding(false),
                    StandardErrorEncoding = new UTF8Encoding(false),
                };
                if (assembliesFile != null)
                {
                    info.EnvironmentVariables["AGS_MCP_BRIDGE_ASSEMBLIES"] = assembliesFile;
                }
                var bridge = new Bridge();
                bridge.Clock = Stopwatch.StartNew();
                bridge.Process = Process.Start(info);
                bridge.Input = bridge.Process.StandardInput.BaseStream;
                bridge.Output = bridge.Process.StandardOutput;
                bridge.Error = bridge.Process.StandardError.ReadToEndAsync();
                return bridge;
            }

            public void Send(string line)
            {
                byte[] bytes = new UTF8Encoding(false).GetBytes(line + "\n");
                Input.Write(bytes, 0, bytes.Length);
                Input.Flush();
            }

            public string Receive()
            {
                Task<string> read = Output.ReadLineAsync();
                Assert.That(read.Wait(Timeout), Is.True, "an answer from the bridge");
                return read.Result;
            }

            public void Kill()
            {
                try
                {
                    Process.GetProcessById(Process.Id).Kill();
                }
                catch (ArgumentException)
                {
                    // It has exited
                }
                catch (InvalidOperationException)
                {
                    // It has exited
                }
            }
        }

        private static string Request(int id, string method, string paramsJson)
        {
            return "{\"jsonrpc\":\"2.0\",\"id\":" + id + ",\"method\":\"" + method + "\",\"params\":" + paramsJson + "}";
        }

        private static string Call(int id, string tool, string argumentsJson)
        {
            return Request(id, "tools/call", "{\"name\":\"" + tool + "\",\"arguments\":" + argumentsJson + "}");
        }

        private static JObject Parse(string line)
        {
            Assert.That(line, Is.Not.Null, "an answer line");
            return JObject.Parse(line);
        }

        [Test]
        public void TheBridgeRelaysTheToolsToTheEditorsPipe()
        {
            TestProject project = TestProject.Load(Path.Combine(_testDir, "Project"));
            var frontEnd = new TestFrontEnd(project);
            var editorSide = new McpServer(frontEnd);
            string assembliesFile = Path.Combine(_testDir, "assemblies.txt");
            Bridge bridge = null;
            using (new PipeTransport(PipeTransport.PipeName(project.Directory), editorSide.Handle))
            {
                try
                {
                    bridge = Bridge.Start("/mcp \"" + project.Directory + "\"", assembliesFile);

                    bridge.Send(Request(1, "initialize", "{\"protocolVersion\":\"2025-06-18\",\"capabilities\":{},\"clientInfo\":{\"name\":\"test\",\"version\":\"1\"}}"));
                    JObject initialize = Parse(bridge.Receive());
                    double firstAnswer = bridge.Clock.Elapsed.TotalMilliseconds;
                    bridge.Send("{\"jsonrpc\":\"2.0\",\"method\":\"notifications/initialized\"}");
                    bridge.Send(Request(2, "tools/list", "{}"));
                    JObject list = Parse(bridge.Receive());
                    bridge.Send(Call(3, "set", "{\"path\":\"Characters/cOne\",\"values\":{\"AnimationDelay\":14,\"DisplayName\":\"Café ⚡\"}}"));
                    JObject set = Parse(bridge.Receive());
                    bridge.Send(Call(4, "get", "{\"path\":\"Characters/cOne\",\"properties\":[\"AnimationDelay\",\"DisplayName\"]}"));
                    JObject get = Parse(bridge.Receive());
                    bridge.Send(Call(5, "save_all", "{}"));
                    JObject save = Parse(bridge.Receive());
                    bridge.Input.Close();

                    Assert.That(bridge.Process.WaitForExit((int)Timeout.TotalMilliseconds), Is.True, "the bridge ends at the end of its input");
                    Assert.That(bridge.Process.ExitCode, Is.EqualTo(0));
                    Assert.That(bridge.Output.ReadToEnd(), Is.Empty, "nothing but the answers");
                    Assert.That(bridge.Error.Result, Is.Empty, "nothing on the error stream");

                    Assert.That((string)initialize["result"]["protocolVersion"], Is.EqualTo("2025-06-18"));
                    Assert.That(list["result"]["tools"].Count(), Is.EqualTo(ProjectTools.ListTools().Count));
                    Assert.That(set["result"]["isError"], Is.Null, set.ToString());
                    Assert.That((int)get["result"]["structuredContent"]["values"]["AnimationDelay"], Is.EqualTo(14));
                    Assert.That((string)get["result"]["structuredContent"]["values"]["DisplayName"], Is.EqualTo("Café ⚡"));
                    Assert.That((bool)save["result"]["structuredContent"]["saved"], Is.True);
                    Assert.That(frontEnd.Changes.UnsavedDocuments, Is.Empty);
                    Assert.That(File.ReadAllText(Path.Combine(project.Directory, "Game.agf")), Does.Contain("Café ⚡"));

                    string[] assemblies = File.ReadAllLines(assembliesFile);
                    TestContext.Progress.WriteLine("bridge: first answer " + firstAnswer.ToString("F0") + " ms after the start; assemblies: " +
                        string.Join(", ", assemblies));
                    Assert.That(assemblies, Does.Contain("AGS.Editor.Core").And.Contain("Newtonsoft.Json"));
                    Assert.That(assemblies, Does.Not.Contain("System.Windows.Forms").And.Not.Contain("AGS.Native").And.Not.Contain("AGS.Controls"));
                }
                finally
                {
                    if (bridge != null)
                    {
                        bridge.Kill();
                    }
                }
            }
        }

        // The _meta of a request of the 2026-07-28 revision
        private const string ModernMeta = "\"_meta\":{\"io.modelcontextprotocol/protocolVersion\":\"2026-07-28\"," +
            "\"io.modelcontextprotocol/clientInfo\":{\"name\":\"test\",\"version\":\"1\"},\"io.modelcontextprotocol/clientCapabilities\":{}}";

        private static void AssertComplete(JObject response)
        {
            Assert.That(response["error"], Is.Null, response.ToString());
            Assert.That((string)response["result"]["resultType"], Is.EqualTo("complete"), response.ToString());
            Assert.That((string)response["result"]["_meta"]["io.modelcontextprotocol/serverInfo"]["name"], Is.EqualTo("ags-editor"));
        }

        // A client of the 2026-07-28 revision: server/discover (the bridge's own answer), then the
        // tools without any initialize; the editor's side gets each call with its _meta and answers in
        // the new era itself
        [Test]
        public void AClientOfTheNewEraIsServedEndToEnd()
        {
            TestProject project = TestProject.Load(Path.Combine(_testDir, "Project"));
            var frontEnd = new TestFrontEnd(project);
            var editorSide = new McpServer(frontEnd);
            var editorLines = new List<string>();
            var editorAnswers = new List<string>();
            Bridge bridge = null;
            using (new PipeTransport(PipeTransport.PipeName(project.Directory), line =>
            {
                string answer = editorSide.Handle(line);
                lock (editorLines)
                {
                    editorLines.Add(line);
                    editorAnswers.Add(answer);
                }
                return answer;
            }))
            {
                try
                {
                    bridge = Bridge.Start("/mcp \"" + project.Directory + "\"", null);

                    bridge.Send(Request(1, "server/discover", "{" + ModernMeta + "}"));
                    JObject discover = Parse(bridge.Receive());
                    bridge.Send(Request(2, "tools/list", "{" + ModernMeta + "}"));
                    JObject list = Parse(bridge.Receive());
                    bridge.Send(Request(3, "tools/call", "{\"name\":\"set\",\"arguments\":{\"path\":\"Characters/cOne\",\"values\":{\"AnimationDelay\":15}}," + ModernMeta + "}"));
                    JObject set = Parse(bridge.Receive());
                    bridge.Send(Request(4, "tools/call", "{\"name\":\"get\",\"arguments\":{\"path\":\"Characters/cOne\",\"properties\":[\"AnimationDelay\"]}," + ModernMeta + "}"));
                    JObject get = Parse(bridge.Receive());
                    bridge.Send(Request(5, "tools/call", "{\"name\":\"get_state\",\"arguments\":{}," + ModernMeta.Replace("2026-07-28", "1900-01-01") + "}"));
                    JObject refused = Parse(bridge.Receive());
                    bridge.Input.Close();

                    Assert.That(bridge.Process.WaitForExit((int)Timeout.TotalMilliseconds), Is.True);
                    Assert.That(bridge.Process.ExitCode, Is.EqualTo(0));
                    Assert.That(bridge.Output.ReadToEnd(), Is.Empty, "nothing but the answers");
                    Assert.That(bridge.Error.Result, Is.Empty, "nothing on the error stream");

                    AssertComplete(discover);
                    Assert.That(discover["result"]["supportedVersions"].Select(v => (string)v), Does.Contain("2026-07-28"));
                    AssertComplete(list);
                    Assert.That(list["result"]["tools"].Count(), Is.EqualTo(ProjectTools.ListTools().Count));
                    Assert.That((string)list["result"]["cacheScope"], Is.EqualTo("public"));
                    AssertComplete(set);
                    Assert.That(set["result"]["isError"], Is.Null, set.ToString());
                    AssertComplete(get);
                    Assert.That((int)get["result"]["structuredContent"]["values"]["AnimationDelay"], Is.EqualTo(15));
                    Assert.That((int)refused["error"]["code"], Is.EqualTo(-32022));

                    Assert.That(editorLines.Count, Is.EqualTo(2), "only the two calls reach the editor");
                    Assert.That(editorLines.All(l => l.Contains("\"io.modelcontextprotocol/protocolVersion\":\"2026-07-28\"")), Is.True,
                        "the calls reach the editor with their _meta");
                    Assert.That(editorAnswers.All(a => (string)JObject.Parse(a)["result"]["resultType"] == "complete"), Is.True,
                        "the editor's side answers in the new era itself");
                }
                finally
                {
                    if (bridge != null)
                    {
                        bridge.Kill();
                    }
                }
            }
        }

        [Test]
        public void WithoutAnEditorACallEndsInTheToolError()
        {
            string project = Path.Combine(_testDir, "Lonely");
            Directory.CreateDirectory(project);
            File.WriteAllText(Path.Combine(project, "Game.agf"), "<AGSEditorDocument />");
            Bridge bridge = null;
            try
            {
                bridge = Bridge.Start("/mcp \"" + project + "\"", null);
                bridge.Send(Request(1, "initialize", "{\"protocolVersion\":\"2025-11-25\",\"capabilities\":{}}"));
                Parse(bridge.Receive());
                bridge.Send(Call(2, "get_state", "{}"));
                JObject result = (JObject)Parse(bridge.Receive())["result"];
                bridge.Input.Close();

                Assert.That((bool)result["isError"], Is.True);
                Assert.That((string)result["content"][0]["text"],
                    Is.EqualTo("The project is not open in an AGS Editor with the MCP server turned on (Preferences)."));
                Assert.That(bridge.Process.WaitForExit((int)Timeout.TotalMilliseconds), Is.True);
                Assert.That(bridge.Process.ExitCode, Is.EqualTo(0));
                Assert.That(bridge.Error.Result, Does.Contain("no answer"), "a diagnostic, on the error stream only");
            }
            finally
            {
                if (bridge != null)
                {
                    bridge.Kill();
                }
            }
        }

        [TestCase(false)]
        [TestCase(true)]
        public void AFolderThatIsMissingOrHasNoGameFileEndsWithCode2(bool giveFolder)
        {
            Bridge bridge = null;
            try
            {
                bridge = Bridge.Start(giveFolder ? "/mcp \"" + _testDir + "\"" : "/mcp", null);
                bridge.Input.Close();

                Assert.That(bridge.Process.WaitForExit((int)Timeout.TotalMilliseconds), Is.True);
                Assert.That(bridge.Process.ExitCode, Is.EqualTo(2));
                Assert.That(bridge.Output.ReadToEnd(), Is.Empty);
                Assert.That(bridge.Error.Result, Does.Contain("Game.agf"));
            }
            finally
            {
                if (bridge != null)
                {
                    bridge.Kill();
                }
            }
        }
    }
}
