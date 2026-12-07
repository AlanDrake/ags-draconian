using Newtonsoft.Json.Linq;
using NUnit.Framework;
using System.IO;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// The MCP server's protocol (McpServer): JSON-RPC 2.0, one message per line; the handshake
    /// revisions' initialize with its version answer, the notifications, ping, tools/list and tools/call,
    /// the error codes, the IDs as they came, a tool's error as a result, and the loop until the end of
    /// the input; the 2026-07-28 revision's server/discover, the version and capabilities of each request
    /// in its _meta, the unsupported version's error, and the fields of its results. The tools run over a
    /// front end without a game, so that a call ends in the tool error of no project.
    /// </summary>
    [TestFixture]
    public class McpServerTests
    {
        private McpServer _server;

        [SetUp]
        public void SetUp()
        {
            var frontEnd = new TestFrontEnd(null);
            frontEnd.NoGame = true;
            _server = new McpServer(frontEnd);
        }

        private JObject Answer(string line)
        {
            string answer = _server.Handle(line);
            Assert.That(answer, Is.Not.Null, line);
            Assert.That(answer, Does.Not.Contain("\n"), "one line");
            JObject response = JObject.Parse(answer);
            Assert.That((string)response["jsonrpc"], Is.EqualTo("2.0"));
            return response;
        }

        private int ErrorCode(string line)
        {
            JObject response = Answer(line);
            Assert.That(response["result"], Is.Null, line);
            return (int)response["error"]["code"];
        }

        private static string Request(object id, string method, string paramsJson = null)
        {
            var request = new JObject { ["jsonrpc"] = "2.0", ["id"] = JToken.FromObject(id), ["method"] = method };
            if (paramsJson != null)
            {
                request["params"] = JToken.Parse(paramsJson);
            }
            return request.ToString(Newtonsoft.Json.Formatting.None);
        }

        private const string Modern = "2026-07-28";

        private static readonly string[] Supported = { "2026-07-28", "2025-11-25", "2025-06-18", "2025-03-26", "2024-11-05" };

        // The _meta of a request of the 2026-07-28 revision
        private static string Meta(string version = Modern)
        {
            return "\"_meta\":{\"io.modelcontextprotocol/protocolVersion\":\"" + version + "\"," +
                "\"io.modelcontextprotocol/clientInfo\":{\"name\":\"test\",\"version\":\"1\"}," +
                "\"io.modelcontextprotocol/clientCapabilities\":{}}";
        }

        // A result of the 2026-07-28 revision: complete, with the server in its _meta
        private static JObject CompleteResult(JObject response)
        {
            Assert.That(response["error"], Is.Null, response.ToString());
            JObject result = (JObject)response["result"];
            Assert.That((string)result["resultType"], Is.EqualTo("complete"));
            Assert.That((string)result["_meta"]["io.modelcontextprotocol/serverInfo"]["name"], Is.EqualTo("ags-editor"));
            Assert.That((string)result["_meta"]["io.modelcontextprotocol/serverInfo"]["version"], Is.EqualTo(AGS.Types.Version.AGS_EDITOR_VERSION));
            return result;
        }

        private static void AssertCacheable(JObject result)
        {
            Assert.That(result["ttlMs"].Type, Is.EqualTo(JTokenType.Integer));
            Assert.That((long)result["ttlMs"], Is.GreaterThanOrEqualTo(0));
            Assert.That((string)result["cacheScope"], Is.EqualTo("public"));
        }

        [TestCase("2025-11-25")]
        [TestCase("2025-06-18")]
        [TestCase("2025-03-26")]
        [TestCase("2024-11-05")]
        public void InitializeAnswersWithAVersionTheServerKnows(string version)
        {
            JObject result = (JObject)Answer(Request(1, "initialize",
                "{\"protocolVersion\":\"" + version + "\",\"capabilities\":{},\"clientInfo\":{\"name\":\"test\",\"version\":\"1\"}}"))["result"];

            Assert.That((string)result["protocolVersion"], Is.EqualTo(version));
            Assert.That(result["capabilities"]["tools"], Is.InstanceOf<JObject>());
            Assert.That((string)result["serverInfo"]["name"], Is.Not.Empty);
            Assert.That((string)result["serverInfo"]["version"], Is.EqualTo(AGS.Types.Version.AGS_EDITOR_VERSION));
            Assert.That((string)result["instructions"], Is.EqualTo(ProjectTools.Instructions));
        }

        [Test]
        public void InitializeWithAnUnknownVersionAnswersTheNewest()
        {
            JObject result = (JObject)Answer(Request(1, "initialize", "{\"protocolVersion\":\"1999-01-01\",\"capabilities\":{}}"))["result"];

            Assert.That((string)result["protocolVersion"], Is.EqualTo(McpServer.ProtocolVersions[0]));
            Assert.That(McpServer.ProtocolVersions[0], Is.EqualTo("2025-11-25"));
        }

        [Test]
        public void ANotificationHasNoAnswer()
        {
            Assert.That(_server.Handle("{\"jsonrpc\":\"2.0\",\"method\":\"notifications/initialized\"}"), Is.Null);
            Assert.That(_server.Handle("{\"jsonrpc\":\"2.0\",\"method\":\"notifications/cancelled\",\"params\":{\"requestId\":3}}"), Is.Null);
            Assert.That(_server.Handle("{\"jsonrpc\":\"2.0\",\"method\":\"no/such/method\"}"), Is.Null, "an unknown notification too");
        }

        [Test]
        public void PingAnswersAnEmptyResult()
        {
            JObject response = Answer(Request(5, "ping"));
            Assert.That(response["result"], Is.InstanceOf<JObject>());
            Assert.That(((JObject)response["result"]).Count, Is.EqualTo(0));
        }

        [Test]
        public void ToolsListGivesTheTable()
        {
            JArray tools = (JArray)Answer(Request(2, "tools/list"))["result"]["tools"];

            Assert.That(tools.Select(t => (string)t["name"]), Is.EqualTo(new[] {
                "get_state", "list", "describe", "get", "picture", "set", "import_sprites", "replace_sprites", "create", "delete", "undo", "redo", "save_all", "build", "compile" }));
            foreach (JObject tool in tools)
            {
                Assert.That((string)tool["description"], Is.Not.Empty);
                Assert.That((string)tool["inputSchema"]["type"], Is.EqualTo("object"));
                Assert.That(tool["annotations"]["readOnlyHint"], Is.Not.Null);
            }
        }

        // The tool's own error is a result the model sees, not a protocol error
        [Test]
        public void AToolThatRefusesAnswersAResultWithIsError()
        {
            JObject response = Answer(Request(3, "tools/call", "{\"name\":\"get_state\",\"arguments\":{}}"));

            Assert.That(response["error"], Is.Null);
            Assert.That((bool)response["result"]["isError"], Is.True);
            Assert.That((string)response["result"]["content"][0]["type"], Is.EqualTo("text"));
            Assert.That((string)response["result"]["content"][0]["text"], Is.EqualTo("No project is open in the editor."));
        }

        [Test]
        public void TheIdIsEchoedAsItCame()
        {
            JObject text = Answer(Request("abc-1", "ping"));
            JObject number = Answer(Request(42, "ping"));

            Assert.That(text["id"].Type, Is.EqualTo(JTokenType.String));
            Assert.That((string)text["id"], Is.EqualTo("abc-1"));
            Assert.That(number["id"].Type, Is.EqualTo(JTokenType.Integer));
            Assert.That((int)number["id"], Is.EqualTo(42));
        }

        [Test]
        public void ALineThatIsNotJsonIsAParseErrorWithANullId()
        {
            JObject response = Answer("{\"jsonrpc\":\"2.0\",\"id\":1,");
            Assert.That((int)response["error"]["code"], Is.EqualTo(-32700));
            Assert.That(response["id"].Type, Is.EqualTo(JTokenType.Null));
        }

        [Test]
        public void WhatIsNotARequestIsAnInvalidRequest()
        {
            Assert.That(ErrorCode("[{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"ping\"}]"), Is.EqualTo(-32600), "a batch");
            Assert.That(ErrorCode("42"), Is.EqualTo(-32600));
            Assert.That(ErrorCode("{\"id\":1,\"method\":\"ping\"}"), Is.EqualTo(-32600), "no jsonrpc");
            Assert.That(ErrorCode("{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":7}"), Is.EqualTo(-32600), "a method that is not a string");
            Assert.That(ErrorCode("{\"jsonrpc\":\"2.0\",\"id\":{},\"method\":\"ping\"}"), Is.EqualTo(-32600), "an id that is an object");
        }

        [Test]
        public void AnUnknownMethodIsMethodNotFound()
        {
            Assert.That(ErrorCode(Request(1, "resources/list")), Is.EqualTo(-32601));
            Assert.That(ErrorCode(Request(1, "resources/list", "{" + Meta() + "}")), Is.EqualTo(-32601));
        }

        // --- the 2026-07-28 revision ---

        [Test]
        public void DiscoverGivesTheVersionsTheCapabilitiesAndTheServer()
        {
            JObject result = CompleteResult(Answer(Request("discover-1", "server/discover", "{" + Meta() + "}")));

            Assert.That(result["supportedVersions"].Select(v => (string)v), Is.EqualTo(Supported));
            Assert.That(result["capabilities"]["tools"], Is.InstanceOf<JObject>());
            Assert.That((string)result["instructions"], Is.EqualTo(ProjectTools.Instructions));
            AssertCacheable(result);
        }

        // A client of both eras probes with server/discover before anything else: an answer keeps it
        // in the new era
        [Test]
        public void AClientOfBothErasThatProbesFirstGetsTheDiscovery()
        {
            JObject response = Answer(Request(1, "server/discover", "{" + Meta() + "}"));

            Assert.That(response["error"], Is.Null);
            Assert.That(response["result"]["supportedVersions"].Select(v => (string)v), Does.Contain(Modern));
        }

        // No initialize before them, as the revision has none
        [Test]
        public void ListAndCallOfTheNewEraNeedNoHandshake()
        {
            JObject list = CompleteResult(Answer(Request(1, "tools/list", "{" + Meta() + "}")));
            JObject call = CompleteResult(Answer(Request(2, "tools/call", "{\"name\":\"get_state\",\"arguments\":{}," + Meta() + "}")));

            Assert.That(list["tools"].Select(t => (string)t["name"]), Is.EqualTo(new[] {
                "get_state", "list", "describe", "get", "picture", "set", "import_sprites", "replace_sprites", "create", "delete", "undo", "redo", "save_all", "build", "compile" }));
            AssertCacheable(list);
            Assert.That((bool)call["isError"], Is.True);
            Assert.That((string)call["content"][0]["text"], Is.EqualTo("No project is open in the editor."));
            Assert.That(call["ttlMs"], Is.Null, "a call's result is not cached");
        }

        [TestCase("server/discover", "{")]
        [TestCase("tools/list", "{")]
        [TestCase("tools/call", "{\"name\":\"get_state\",")]
        public void AnUnsupportedVersionIsAnsweredWithTheSupportedOnes(string method, string paramsStart)
        {
            JObject response = Answer(Request(7, method, paramsStart + Meta("1900-01-01") + "}"));

            Assert.That(response["result"], Is.Null);
            Assert.That((int)response["id"], Is.EqualTo(7));
            Assert.That((int)response["error"]["code"], Is.EqualTo(-32022));
            Assert.That((string)response["error"]["message"], Is.EqualTo("Unsupported protocol version"));
            Assert.That(response["error"]["data"]["supported"].Select(v => (string)v), Is.EqualTo(Supported));
            Assert.That((string)response["error"]["data"]["requested"], Is.EqualTo("1900-01-01"));
        }

        // A request of the new era without its version or capabilities is malformed; server/discover
        // has no meaning without them
        [Test]
        public void ARequestWithoutTheVersionIsInvalidParams()
        {
            Assert.That(ErrorCode(Request(1, "server/discover")), Is.EqualTo(-32602), "no params");
            Assert.That(ErrorCode(Request(1, "server/discover", "{}")), Is.EqualTo(-32602), "no _meta");
            Assert.That(ErrorCode(Request(1, "tools/list",
                "{\"_meta\":{\"io.modelcontextprotocol/clientCapabilities\":{}}}")), Is.EqualTo(-32602), "capabilities without the version");
            Assert.That(ErrorCode(Request(1, "tools/list",
                "{\"_meta\":{\"io.modelcontextprotocol/protocolVersion\":\"2026-07-28\"}}")), Is.EqualTo(-32602), "the version without capabilities");
            Assert.That(ErrorCode(Request(1, "tools/list",
                "{\"_meta\":{\"io.modelcontextprotocol/protocolVersion\":20260728,\"io.modelcontextprotocol/clientCapabilities\":{}}}")),
                Is.EqualTo(-32602), "a version that is not a string");
            Assert.That(ErrorCode(Request(1, "tools/list", "{\"_meta\":[]}")), Is.EqualTo(-32602), "a _meta that is not an object");
        }

        // A request without the revision's _meta keys is of the handshake era, with its results as they
        // were; its own _meta (a progress token) does not change that
        [Test]
        public void TheHandshakeErasResultsHaveNoFieldsOfTheNewEra()
        {
            JObject list = (JObject)Answer(Request(1, "tools/list", "{\"_meta\":{\"progressToken\":1}}"))["result"];
            JObject call = (JObject)Answer(Request(2, "tools/call", "{\"name\":\"get_state\"}"))["result"];

            Assert.That(list["tools"].Count(), Is.EqualTo(ProjectTools.ListTools().Count));
            foreach (JObject result in new[] { list, call })
            {
                Assert.That(result["resultType"], Is.Null);
                Assert.That(result["ttlMs"], Is.Null);
                Assert.That(result["_meta"], Is.Null);
            }
        }

        // The supported list names the handshake revisions too; a request that names one in its _meta
        // is answered in that revision, without the new era's fields
        [Test]
        public void ARequestThatNamesAHandshakeRevisionIsAnsweredInIt()
        {
            JObject list = (JObject)Answer(Request(1, "tools/list", "{" + Meta("2025-11-25") + "}"))["result"];

            Assert.That(list["tools"].Count(), Is.EqualTo(ProjectTools.ListTools().Count));
            Assert.That(list["resultType"], Is.Null);
        }

        // The bridge checks the version before it forwards, passes the line on with its _meta, and gives
        // the editor's answer the new era's fields when it has none (its own error of no editor)
        [Test]
        public void AForwardedCallOfTheNewEraIsAnsweredInIt()
        {
            string forwarded = null;
            var bridge = new McpServer((id, line) =>
            {
                forwarded = line;
                return McpServer.ToolErrorResponse(id, "nobody");
            });
            string call = Request("y", "tools/call", "{\"name\":\"get_state\",\"arguments\":{}," + Meta() + "}");

            JObject result = CompleteResult(JObject.Parse(bridge.Handle(call)));

            Assert.That(forwarded, Is.EqualTo(call), "the line with its _meta, as it came");
            Assert.That((bool)result["isError"], Is.True);
            Assert.That((string)result["content"][0]["text"], Is.EqualTo("nobody"));

            forwarded = null;
            JObject refused = JObject.Parse(bridge.Handle(Request(2, "tools/call", "{\"name\":\"get_state\"," + Meta("1900-01-01") + "}")));
            Assert.That((int)refused["error"]["code"], Is.EqualTo(-32022));
            Assert.That(forwarded, Is.Null, "not forwarded");
            CompleteResult(JObject.Parse(bridge.Handle(Request(3, "server/discover", "{" + Meta() + "}"))));
        }

        // The editor's picture result, an image between two texts without structured content, passes the bridge as it
        // came, in both eras (the new one adds its fields only)
        [Test]
        public void AForwardedPictureResultPassesUnchanged()
        {
            var result = new JObject
            {
                ["content"] = new JArray(
                    new JObject { ["type"] = "text", ["text"] = "Sprite 1: page 1 of 1" },
                    new JObject { ["type"] = "image", ["data"] = System.Convert.ToBase64String(new byte[] { 0x89, 0x50, 0x4E, 0x47, 1, 2, 3 }), ["mimeType"] = "image/png" },
                    new JObject { ["type"] = "text", ["text"] = "1" }),
            };
            var bridge = new McpServer((id, line) =>
                new JObject { ["jsonrpc"] = "2.0", ["id"] = id, ["result"] = result.DeepClone() }.ToString(Newtonsoft.Json.Formatting.None));

            JObject handshake = (JObject)JObject.Parse(bridge.Handle(Request(1, "tools/call", "{\"name\":\"picture\",\"arguments\":{\"sprites\":[1]}}")))["result"];
            JObject modern = CompleteResult(JObject.Parse(bridge.Handle(Request(2, "tools/call",
                "{\"name\":\"picture\",\"arguments\":{\"sprites\":[1]}," + Meta() + "}"))));

            Assert.That(JToken.DeepEquals(handshake, result), Is.True, handshake.ToString());
            Assert.That(JToken.DeepEquals(modern["content"], result["content"]), Is.True);
            Assert.That(modern["structuredContent"], Is.Null);
        }

        [Test]
        public void BadParamsAreInvalidParams()
        {
            Assert.That(ErrorCode(Request(1, "tools/call", "{\"arguments\":{}}")), Is.EqualTo(-32602), "no tool name");
            Assert.That(ErrorCode(Request(1, "tools/call", "{\"name\":\"no_such_tool\"}")), Is.EqualTo(-32602));
            Assert.That(ErrorCode(Request(1, "tools/call", "{\"name\":\"get_state\",\"arguments\":[]}")), Is.EqualTo(-32602));
            Assert.That(ErrorCode(Request(1, "tools/call", "[1]")), Is.EqualTo(-32602), "params that are not an object");
            Assert.That(ErrorCode(Request(1, "initialize", "{\"protocolVersion\":3}")), Is.EqualTo(-32602));
        }

        [Test]
        public void RunAnswersEachRequestOnALineUntilTheEndOfTheInput()
        {
            string input =
                Request(1, "initialize", "{\"protocolVersion\":\"2025-06-18\",\"capabilities\":{}}") + "\n" +
                "{\"jsonrpc\":\"2.0\",\"method\":\"notifications/initialized\"}\n" +
                "\n" +
                Request(2, "ping") + "\r\n" +
                Request(3, "tools/list") + "\n";
            var output = new StringWriter();
            output.NewLine = "\n";

            _server.Run(new StringReader(input), output);

            string text = output.ToString();
            Assert.That(text, Does.Not.Contain("\r"));
            string[] lines = text.Split('\n');
            Assert.That(lines.Length, Is.EqualTo(4), "three answers and the end of the last line");
            Assert.That(lines[3], Is.Empty);
            Assert.That(lines.Take(3).Select(l => (int)JObject.Parse(l)["id"]), Is.EqualTo(new[] { 1, 2, 3 }));
        }

        // The bridge's server forwards the call; when no editor answers, the call ends in the tool error
        [Test]
        public void AForwardedCallIsAnsweredByTheForwardedServer()
        {
            string forwarded = null;
            var bridge = new McpServer((id, line) =>
            {
                forwarded = line;
                return McpServer.ToolErrorResponse(id, "nobody");
            });
            string call = Request("x", "tools/call", "{\"name\":\"get\",\"arguments\":{\"path\":\"Settings\"}}");

            JObject response = JObject.Parse(bridge.Handle(call));

            Assert.That(forwarded, Is.EqualTo(call), "the line as it came");
            Assert.That((string)response["id"], Is.EqualTo("x"));
            Assert.That((bool)response["result"]["isError"], Is.True);
            Assert.That((string)response["result"]["content"][0]["text"], Is.EqualTo("nobody"));
            Assert.That(JObject.Parse(bridge.Handle(Request(1, "tools/list")))["result"]["tools"].Count(), Is.EqualTo(ProjectTools.ListTools().Count),
                "the bridge lists the tools itself");
        }
    }
}
