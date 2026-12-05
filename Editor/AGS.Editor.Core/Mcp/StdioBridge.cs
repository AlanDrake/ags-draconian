using System.IO;
using System.Text;

namespace AGS.Editor
{
    /// <summary>
    /// The MCP server that a client starts (AGSEditor.exe /mcp): it speaks the protocol on the standard
    /// streams, in either era (McpServer), answers initialize, ping, server/discover and tools/list
    /// itself from ProjectTools, and passes each tools/call request, as its line with its _meta, to the
    /// editor that has the project open, through the project's pipe (PipeTransport), with a connection
    /// per call. The editor answers with an McpServer of its own, in the era of the request.
    /// </summary>
    public static class StdioBridge
    {
        public const string NOT_OPEN = "The project is not open in an AGS Editor with the MCP server turned on (Preferences).";

        // Long enough for an editor's pipe server between two clients, short enough for a call that
        // no editor answers
        private const int CONNECT_TIMEOUT_MS = 1000;

        /// <summary>
        /// Answers the input's lines on the output, one JSON line per answer, until the end of the input;
        /// the output gets nothing else. Diagnostics go to the error writer.
        /// </summary>
        public static void Run(string projectDirectory, Stream input, Stream output, TextWriter diagnostics)
        {
            string pipeName = PipeTransport.PipeName(projectDirectory);
            var server = new McpServer((id, line) =>
            {
                string answer = PipeTransport.Call(pipeName, line, CONNECT_TIMEOUT_MS);
                if (answer == null)
                {
                    diagnostics.WriteLine("ags-editor mcp: no answer on the pipe " + pipeName + " of " + projectDirectory);
                    return McpServer.ToolErrorResponse(id, NOT_OPEN);
                }
                return answer;
            });
            var encoding = new UTF8Encoding(false);
            var reader = new StreamReader(input, encoding, false);
            var writer = new StreamWriter(output, encoding) { NewLine = "\n" };
            server.Run(reader, writer);
        }
    }
}
