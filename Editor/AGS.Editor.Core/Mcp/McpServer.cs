using Newtonsoft.Json;
using Newtonsoft.Json.Linq;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// The Model Context Protocol's server side, JSON-RPC 2.0 with one message per line, in both eras of
    /// the protocol with the same tools. A request whose _meta names its protocol version and the
    /// client's capabilities is of the 2026-07-28 revision, which has no handshake: it is answered by
    /// itself, after the check of its version (an unsupported one is the error that lists the supported
    /// ones), and its results carry resultType, the server in their _meta and the caching hints of a
    /// list; server/discover answers the versions, the capabilities and the server. A request without
    /// them is of the revisions that open with the initialize handshake (2025-11-25 and earlier), answered
    /// as those revisions say. The methods are initialize, the notifications (answered by nothing), ping,
    /// server/discover, tools/list from ProjectTools, and tools/call, which runs the tool over a front
    /// end (the editor's side) or passes the request's line on as it is (the bridge's side). A tool that
    /// refuses or fails answers a result with isError; only a message that is not a valid request gets a
    /// JSON-RPC error. The server keeps no state between requests: the editor's side answers the calls
    /// of every bridge, each over its own connection.
    /// </summary>
    public sealed class McpServer
    {
        /// <summary>
        /// The protocol revisions of the initialize handshake that the server answers in, the newest
        /// first.
        /// </summary>
        public static readonly IReadOnlyList<string> ProtocolVersions = new[] { "2025-11-25", "2025-06-18", "2025-03-26", "2024-11-05" };

        /// <summary>
        /// The protocol revisions whose requests carry their version in _meta, with the new fields of
        /// their results.
        /// </summary>
        public static readonly IReadOnlyList<string> PerRequestVersions = new[] { "2026-07-28" };

        /// <summary>
        /// Every revision the server answers in, as server/discover and the unsupported version's error
        /// list them: those of the requests that carry their version first. A request may name any of
        /// them in its _meta; one of a handshake revision is answered as that revision answers.
        /// </summary>
        public static readonly IReadOnlyList<string> SupportedVersions = PerRequestVersions.Concat(ProtocolVersions).ToList().AsReadOnly();

        private const string PROTOCOL_VERSION_KEY = "io.modelcontextprotocol/protocolVersion";
        private const string CLIENT_CAPABILITIES_KEY = "io.modelcontextprotocol/clientCapabilities";
        private const string SERVER_INFO_KEY = "io.modelcontextprotocol/serverInfo";

        // How long a client may keep the answer of server/discover or tools/list: the tools change only
        // with the editor's build
        private const long CACHE_TTL_MS = 3600000;

        private const int PARSE_ERROR = -32700;
        private const int INVALID_REQUEST = -32600;
        private const int METHOD_NOT_FOUND = -32601;
        private const int INVALID_PARAMS = -32602;
        private const int INTERNAL_ERROR = -32603;
        private const int UNSUPPORTED_PROTOCOL_VERSION = -32022;

        private readonly IProjectFrontEnd _frontEnd;
        private readonly Func<JToken, string, string> _forwardToolCall;

        // A request that is answered by an error
        private sealed class RequestError : Exception
        {
            public readonly int Code;
            public readonly JToken ErrorData;

            public RequestError(int code, string message, JToken data = null)
                : base(message)
            {
                Code = code;
                ErrorData = data;
            }
        }

        /// <summary>
        /// A server whose tools run over the front end.
        /// </summary>
        public McpServer(IProjectFrontEnd frontEnd)
        {
            _frontEnd = frontEnd;
        }

        /// <summary>
        /// A server that passes each tools/call request on: the function gets the request's ID and its
        /// line, and returns the response's line.
        /// </summary>
        public McpServer(Func<JToken, string, string> forwardToolCall)
        {
            _forwardToolCall = forwardToolCall;
        }

        /// <summary>
        /// The response to a line, on one line; null for a notification or a response.
        /// </summary>
        public string Handle(string line)
        {
            JToken message;
            try
            {
                message = Parse(line);
            }
            catch (JsonException ex)
            {
                return ErrorLine(JValue.CreateNull(), PARSE_ERROR, "Parse error: " + ex.Message);
            }

            JObject request = message as JObject;
            if (request == null)
            {
                return ErrorLine(JValue.CreateNull(), INVALID_REQUEST,
                    message is JArray ? "Invalid request: batches are not supported." : "Invalid request: not an object.");
            }

            JProperty idProperty = request.Property("id");
            JToken id = idProperty != null ? idProperty.Value : null;
            if (id != null && id.Type != JTokenType.String && id.Type != JTokenType.Integer)
            {
                return ErrorLine(JValue.CreateNull(), INVALID_REQUEST, "Invalid request: the id is a string or an integer.");
            }
            JToken method = request["method"];
            if (method == null && id != null && (request["result"] != null || request["error"] != null))
            {
                // A response: the server sends no requests
                return null;
            }
            JToken version = request["jsonrpc"];
            if (version == null || version.Type != JTokenType.String || (string)version != "2.0")
            {
                return ErrorLine(id ?? JValue.CreateNull(), INVALID_REQUEST, "Invalid request: jsonrpc is not \"2.0\".");
            }
            if (method == null || method.Type != JTokenType.String)
            {
                return ErrorLine(id ?? JValue.CreateNull(), INVALID_REQUEST, "Invalid request: the method is not a string.");
            }
            if (id == null)
            {
                // A notification: notifications/initialized, notifications/cancelled and the others
                // need nothing of the server
                return null;
            }

            try
            {
                JToken parameters = request["params"];
                if (parameters != null && parameters.Type != JTokenType.Object)
                {
                    throw new RequestError(INVALID_PARAMS, "Invalid params: not an object.");
                }
                // Of the 2026-07-28 revision: its results have the new fields
                bool perRequest = PerRequestVersions.Contains(RequestVersion((JObject)parameters));
                switch ((string)method)
                {
                    case "initialize":
                        return ResultLine(id, Initialize((JObject)parameters));
                    case "ping":
                        return ResultLine(id, new JObject());
                    case "server/discover":
                        if (!perRequest)
                        {
                            throw new RequestError(INVALID_PARAMS, "Invalid params: server/discover names the protocol version and the client's capabilities in _meta (" +
                                PROTOCOL_VERSION_KEY + ", " + CLIENT_CAPABILITIES_KEY + ").");
                        }
                        return ResultLine(id, Complete(Cacheable(Discover())));
                    case "tools/list":
                        JObject list = new JObject { ["tools"] = ProjectTools.ListTools() };
                        return ResultLine(id, perRequest ? Complete(Cacheable(list)) : list);
                    case "tools/call":
                        return CallTool(id, (JObject)parameters, line, perRequest);
                    default:
                        throw new RequestError(METHOD_NOT_FOUND, "Method not found: " + (string)method);
                }
            }
            catch (RequestError ex)
            {
                return ErrorLine(id, ex.Code, ex.Message, ex.ErrorData);
            }
            catch (Exception ex)
            {
                // A defect of the server: the client gets it, the server goes on
                return ErrorLine(id, INTERNAL_ERROR, "Internal error: " + ex.Message);
            }
        }

        /// <summary>
        /// Answers each line of the reader until its end, each answer on a line of the writer ("\n").
        /// </summary>
        public void Run(TextReader reader, TextWriter writer)
        {
            string line;
            while ((line = reader.ReadLine()) != null)
            {
                if (line.Trim().Length == 0)
                {
                    continue;
                }
                string answer = Handle(line);
                if (answer != null)
                {
                    writer.Write(answer);
                    writer.Write('\n');
                    writer.Flush();
                }
            }
        }

        /// <summary>
        /// The response line of a tool's call that ended in the error text.
        /// </summary>
        public static string ToolErrorResponse(JToken id, string text)
        {
            return ResultLine(id, ProjectTools.ErrorResult(text));
        }

        private static JToken Parse(string line)
        {
            using (var reader = new JsonTextReader(new StringReader(line)))
            {
                reader.DateParseHandling = DateParseHandling.None;
                reader.FloatParseHandling = FloatParseHandling.Double;
                JToken token = JToken.ReadFrom(reader);
                while (reader.Read())
                {
                    if (reader.TokenType != JsonToken.Comment)
                    {
                        throw new JsonReaderException("More than one value on the line.");
                    }
                }
                return token;
            }
        }

        // The protocol version that the request names in its _meta, or null when it names none (a request
        // of a handshake revision, whose _meta may hold a progress token). A request of the new era
        // names both the version and the client's capabilities, and a version the server answers in
        private static string RequestVersion(JObject parameters)
        {
            JToken meta = parameters != null ? parameters["_meta"] : null;
            if (meta == null)
            {
                return null;
            }
            if (meta.Type != JTokenType.Object)
            {
                throw new RequestError(INVALID_PARAMS, "Invalid params: _meta is not an object.");
            }
            JToken version = meta[PROTOCOL_VERSION_KEY];
            JToken capabilities = meta[CLIENT_CAPABILITIES_KEY];
            if (version == null && capabilities == null)
            {
                return null;
            }
            if (version == null || version.Type != JTokenType.String)
            {
                throw new RequestError(INVALID_PARAMS, "Invalid params: _meta has no " + PROTOCOL_VERSION_KEY + " text.");
            }
            if (capabilities == null || capabilities.Type != JTokenType.Object)
            {
                throw new RequestError(INVALID_PARAMS, "Invalid params: _meta has no " + CLIENT_CAPABILITIES_KEY + " object.");
            }
            if (!SupportedVersions.Contains((string)version))
            {
                throw new RequestError(UNSUPPORTED_PROTOCOL_VERSION, "Unsupported protocol version", new JObject
                {
                    ["supported"] = new JArray(SupportedVersions),
                    ["requested"] = version,
                });
            }
            return (string)version;
        }

        private static JObject ServerInfo()
        {
            return new JObject
            {
                ["name"] = "ags-editor",
                ["title"] = "AGS Editor",
                ["version"] = AGS.Types.Version.AGS_EDITOR_VERSION,
            };
        }

        // A result of the new era: complete, with the server in its _meta
        private static JObject Complete(JObject result)
        {
            result["resultType"] = "complete";
            JObject meta = result["_meta"] as JObject;
            if (meta == null)
            {
                meta = new JObject();
                result["_meta"] = meta;
            }
            meta[SERVER_INFO_KEY] = ServerInfo();
            return result;
        }

        // The caching hints of a result that is the same for every client
        private static JObject Cacheable(JObject result)
        {
            result["ttlMs"] = CACHE_TTL_MS;
            result["cacheScope"] = "public";
            return result;
        }

        private static JObject Discover()
        {
            return new JObject
            {
                ["supportedVersions"] = new JArray(SupportedVersions),
                ["capabilities"] = new JObject { ["tools"] = new JObject() },
                ["instructions"] = ProjectTools.Instructions,
            };
        }

        private static JObject Initialize(JObject parameters)
        {
            JToken requested = parameters != null ? parameters["protocolVersion"] : null;
            if (requested != null && requested.Type != JTokenType.String)
            {
                throw new RequestError(INVALID_PARAMS, "Invalid params: protocolVersion is not a string.");
            }
            // The client's revision when the server knows it, else the newest it knows
            string version = requested != null && ProtocolVersions.Contains((string)requested) ? (string)requested : ProtocolVersions[0];
            return new JObject
            {
                ["protocolVersion"] = version,
                ["capabilities"] = new JObject { ["tools"] = new JObject() },
                ["serverInfo"] = ServerInfo(),
                ["instructions"] = ProjectTools.Instructions,
            };
        }

        private string CallTool(JToken id, JObject parameters, string line, bool perRequest)
        {
            JToken name = parameters != null ? parameters["name"] : null;
            if (name == null || name.Type != JTokenType.String)
            {
                throw new RequestError(INVALID_PARAMS, "Invalid params: the tool's name is missing.");
            }
            if (!ProjectTools.Exists((string)name))
            {
                throw new RequestError(INVALID_PARAMS, "Unknown tool: " + (string)name);
            }
            JToken arguments = parameters["arguments"];
            if (arguments != null && arguments.Type != JTokenType.Object)
            {
                throw new RequestError(INVALID_PARAMS, "Invalid params: the arguments are not an object.");
            }
            if (_forwardToolCall != null)
            {
                string answer = _forwardToolCall(id, line);
                if (!perRequest)
                {
                    return answer;
                }
                // The editor's side answers in the new era itself; an answer without its fields (the
                // bridge's own error of no editor) gets them here
                JObject response = JObject.Parse(answer);
                JObject forwarded = response["result"] as JObject;
                if (forwarded == null || forwarded["resultType"] != null)
                {
                    return answer;
                }
                Complete(forwarded);
                return response.ToString(Formatting.None);
            }
            JObject result = ProjectTools.Call(_frontEnd, (string)name, (JObject)arguments ?? new JObject());
            return ResultLine(id, perRequest ? Complete(result) : result);
        }

        private static string ResultLine(JToken id, JToken result)
        {
            return new JObject { ["jsonrpc"] = "2.0", ["id"] = id, ["result"] = result }.ToString(Formatting.None);
        }

        private static string ErrorLine(JToken id, int code, string message, JToken data = null)
        {
            var error = new JObject { ["code"] = code, ["message"] = message };
            if (data != null)
            {
                error["data"] = data;
            }
            return new JObject
            {
                ["jsonrpc"] = "2.0",
                ["id"] = id,
                ["error"] = error,
            }.ToString(Formatting.None);
        }
    }
}
