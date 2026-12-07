using AGS.Editor.Components;
using AGS.Editor.Preferences;
using AGS.Types;
using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.IO;
using System.Linq;
using System.Windows.Forms;

namespace AGS.Editor
{
    /// <summary>
    /// The MCP server in the editor: the project's pipe (PipeTransport) answered by an McpServer over an
    /// EditorFrontEnd, while the preference McpServerEnabled is on and a project is loaded; never in the
    /// batch modes. It starts again with each game loaded and when the preference changes, and ends at
    /// Dispose (the editor's exit). It also shows in the editor what a command of the server or the
    /// links of a build changed: the components' tree labels and lists
    /// (BaseComponent.PropertiesChangedByCommand, ListChangedByCommand), the property grid and the open panes.
    /// </summary>
    internal sealed class McpServerHost : IDisposable
    {
        private readonly AGSEditor _editor;
        private readonly GUIController _guiController;
        private readonly InteractiveTasks _tasks;
        private readonly EditorFrontEnd _frontEnd;
        private PipeTransport _pipe;
        private bool _testRunning;

        public McpServerHost(AGSEditor editor, GUIController guiController, Control mainForm, InteractiveTasks tasks)
        {
            _editor = editor;
            _guiController = guiController;
            _tasks = tasks;
            _frontEnd = new EditorFrontEnd(editor, new EditorCallDispatcher(mainForm), () => _testRunning || _editor.Debugger.IsActive,
                new EditorSpriteStore(Factory.NativeProxy, editor));
            Factory.Events.GamePostLoad += Events_GamePostLoad;
            _editor.Settings.PropertyChanged += Settings_PropertyChanged;
            _editor.Changes.CommandRun += Changes_CommandRun;
            _tasks.TestGameStarting += Tasks_TestGameStarting;
            _tasks.TestGameFinished += Tasks_TestGameFinished;
        }

        private void Tasks_TestGameStarting()
        {
            _testRunning = true;
        }

        private void Tasks_TestGameFinished()
        {
            _testRunning = false;
        }

        // At the end of ProjectFile.Load, before the editor's panes are refreshed: a call waits for the
        // main form's thread, which finishes the load first
        private void Events_GamePostLoad(Game game)
        {
            Restart();
        }

        private void Settings_PropertyChanged(object sender, PropertyChangedEventArgs e)
        {
            if (e.PropertyName == nameof(AppSettings.McpServerEnabled))
            {
                Restart();
            }
        }

        /// <summary>
        /// Ends the server, and starts it on the current project's pipe when the preference is on.
        /// </summary>
        public void Restart()
        {
            Stop();
            Game game = _frontEnd.Game;
            if (StdConsoleWriter.IsEnabled || !_editor.Settings.McpServerEnabled || game == null)
            {
                return;
            }
            try
            {
                _pipe = new PipeTransport(PipeTransport.PipeName(game.DirectoryPath), new McpServer(_frontEnd).Handle);
            }
            catch (IOException ex)
            {
                _guiController.ShowMessage("The MCP server could not start: " + ex.Message, MessageBoxIcon.Warning);
            }
            catch (UnauthorizedAccessException ex)
            {
                _guiController.ShowMessage("The MCP server could not start: " + ex.Message, MessageBoxIcon.Warning);
            }
        }

        private void Stop()
        {
            if (_pipe != null)
            {
                _pipe.Dispose();
                _pipe = null;
            }
        }

        // A command runs on the main form's thread (EditorCallDispatcher), under the call's capture, or
        // in a build (the links of LinkHandlersCommand, whose events no tree label or list shows). The
        // command is done when this runs: a refresh that fails is reported (to the call's messages) and
        // the other refreshes go on
        private void Changes_CommandRun(object sender, CommandRunEventArgs e)
        {
            SetPropertiesCommand command = e.Command as SetPropertiesCommand;
            ListChangeCommand listChange = e.Command as ListChangeCommand;
            if (command != null)
            {
                foreach (BaseComponent component in Factory.ComponentController.Components.OfType<BaseComponent>())
                {
                    try
                    {
                        component.PropertiesChangedByCommand(command.Target, command.Changes, e.Undone);
                    }
                    catch (Exception ex)
                    {
                        _guiController.ShowError(COULD_NOT_SHOW, ex);
                    }
                }
            }
            else if (listChange != null)
            {
                // Each element, in the order the command put them in or took them out (an undo turns it around)
                bool removed = listChange.Removes != e.Undone;
                IEnumerable<object> items = removed ? listChange.Items.Reverse() : listChange.Items;
                foreach (object item in items)
                {
                    foreach (BaseComponent component in Factory.ComponentController.Components.OfType<BaseComponent>())
                    {
                        try
                        {
                            component.ListChangedByCommand(listChange.Holder, item, removed);
                        }
                        catch (Exception ex)
                        {
                            _guiController.ShowError(COULD_NOT_SHOW, ex);
                        }
                    }
                }
            }
            // The sprite manager follows a sprite command itself (the root folder's SpritesUpdated); the grid's values and
            // the panes that draw a sprite are shown again here
            else if (!(e.Command is LinkHandlersCommand || e.Command is ImportSpritesCommand || e.Command is ReplaceSpritesCommand))
            {
                return;
            }
            try
            {
                _guiController.ShowModelChanged();
            }
            catch (Exception ex)
            {
                _guiController.ShowError(COULD_NOT_SHOW, ex);
            }
        }

        private const string COULD_NOT_SHOW = "The editor could not show the change.";

        public void Dispose()
        {
            Stop();
            Factory.Events.GamePostLoad -= Events_GamePostLoad;
            _editor.Settings.PropertyChanged -= Settings_PropertyChanged;
            _editor.Changes.CommandRun -= Changes_CommandRun;
            _tasks.TestGameStarting -= Tasks_TestGameStarting;
            _tasks.TestGameFinished -= Tasks_TestGameFinished;
        }
    }
}
