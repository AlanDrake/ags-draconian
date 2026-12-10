using System;
using System.IO;

namespace AGS.Editor.ViewModels
{
    /// <summary>
    /// Tools > MCP server: while it is on, the project's pipe (PipeTransport, named after the project's folder) is
    /// answered by an McpServer over the program's front end (ProgramFrontEnd), as the WinForms editor's McpServerHost
    /// answers it. Off at each start unless --mcp-server; nothing is stored. A start that fails is told and the switch
    /// goes off; the pipe ends with the switch and when the window's contents are disposed. A command that a call runs
    /// is followed by AfterCommand's refresh, as the program's own edits are (the stack's CommandRun).
    /// </summary>
    public sealed partial class MainWindowViewModel
    {
        public const string MCP_NOT_STARTED = "The MCP server could not start: ";

        private PipeTransport _pipe;
        private ProgramFrontEnd _frontEnd;
        private bool _mcpAtStart;

        /// <summary>
        /// The MCP server's view of the program; null without a project.
        /// </summary>
        public ProgramFrontEnd FrontEnd
        {
            get { return _frontEnd; }
        }

        /// <summary>
        /// The menu's check item: the server answers the project's pipe.
        /// </summary>
        public bool McpServerOn
        {
            get { return _pipe != null; }
            set
            {
                if (value == McpServerOn)
                {
                    return;
                }
                if (value)
                {
                    StartMcpServer();
                }
                else
                {
                    StopMcpServer();
                }
                OnPropertyChanged();
            }
        }

        private void MakeMcpServer(bool onAtStart)
        {
            _frontEnd = new ProgramFrontEnd(this);
            _mcpAtStart = onAtStart;
        }

        /// <summary>
        /// What the command line asked for once the window is there to tell what goes wrong: the MCP server of
        /// --mcp-server. The window calls it when its dialogs are set.
        /// </summary>
        public void StartRequested()
        {
            if (_mcpAtStart)
            {
                _mcpAtStart = false;
                McpServerOn = true;
            }
        }

        private void StartMcpServer()
        {
            if (Project == null)
            {
                return;
            }
            try
            {
                _pipe = new PipeTransport(PipeTransport.PipeName(Project.Game.DirectoryPath), new McpServer(_frontEnd).Handle);
            }
            catch (IOException ex)
            {
                Dialogs?.ShowMessage(MCP_NOT_STARTED + ex.Message);
            }
            catch (UnauthorizedAccessException ex)
            {
                Dialogs?.ShowMessage(MCP_NOT_STARTED + ex.Message);
            }
        }

        private void StopMcpServer()
        {
            if (_pipe != null)
            {
                _pipe.Dispose();
                _pipe = null;
            }
        }
    }
}
