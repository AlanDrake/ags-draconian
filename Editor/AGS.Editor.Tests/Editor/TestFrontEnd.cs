using AGS.Types;
using System;
using System.Collections.Generic;

namespace AGS.Editor
{
    /// <summary>
    /// A front end of the MCP server's tools over a TestProject: a call runs inline, in the project's
    /// folder as the editor's current directory, under the capture of what it shows
    /// (MessageCapture.Run, as EditorFrontEnd runs it); the test can make it busy, say that the game
    /// runs, give the result of a build, and show a message or run an action (the copy of a pane's
    /// text into its script) at the start of the refresh of the scripts. SaveAll
    /// saves with ProjectFile.Save and marks the stack; the saves, the builds (Build EXE and the build
    /// of Run) and the refreshes are recorded.
    /// </summary>
    internal sealed class TestFrontEnd : IProjectFrontEnd
    {
        private readonly TestProject _project;
        private readonly CommandStack _changes = new CommandStack();

        public string BusyReason;
        public bool Running;
        public bool NoGame;
        public string MessageAtRefresh;
        public Action AtRefresh;
        public CompileMessages BuildResult = new CompileMessages();
        public Exception BuildException;
        public readonly List<string> Calls = new List<string>();

        // What was shown outside a capture: a message box in the editor
        public readonly List<string> Shown = new List<string>();

        // The room of the room pane, whose flag stays after a command (RoomsComponent's exception); null: none
        public Room PaneRoom;

        // The sprites' pixels over the project's game; a save clears its Modified, as the editor's save of the sprite file
        public readonly FakeSpriteStore SpriteStore;

        public TestFrontEnd(TestProject project)
        {
            _project = project;
            SpriteStore = new FakeSpriteStore(() => _project.Game);
            // What the room component does after each command (RoomsComponent.Changes_CommandRun)
            _changes.CommandRun += (sender, e) =>
            {
                if (_project != null)
                {
                    _project.Enter();
                    ProjectRooms.ClearModifiedWhereCurrent(_project.Game, _changes, room => room == PaneRoom);
                }
                // What the GUI component does after a command that made or deleted a GUI (GuiComponent.ItemChangedByCommand):
                // the GUIs that a setting can name, by ID, as get gives them
                if (e.Command is ListChangeCommand && ((ListChangeCommand)e.Command).ListPath == "GUIs")
                {
                    GUIIndexTypeConverter.SetGUIList(_project.Game.GUIs);
                }
            };
        }

        /// <summary>
        /// What GUIController.ShowMessage does with a message: the capture's when one runs.
        /// </summary>
        public void Show(string message)
        {
            if (!MessageCapture.TryCaptureMessage(message))
            {
                Shown.Add(message);
            }
        }

        public bool TryRun(Action call, IList<string> messages, out string busyReason)
        {
            busyReason = BusyReason;
            if (BusyReason != null)
            {
                return false;
            }
            if (_project != null)
            {
                _project.Enter();
            }
            MessageCapture.Run(call, messages);
            return true;
        }

        public Game Game
        {
            get { return NoGame || _project == null ? null : _project.Game; }
        }

        public CommandStack Changes
        {
            get { return _changes; }
        }

        public bool GameIsRunning
        {
            get { return Running; }
        }

        // The sections of TestProject's saves: none
        public IEnumerable<ProjectFileSection> GameFileSections
        {
            get { return new ProjectFileSection[0]; }
        }

        // The save's host whose messages go where GUIController's go
        private sealed class ShowingSaveHost : TestProject.SaveHost
        {
            private readonly TestFrontEnd _frontEnd;

            public ShowingSaveHost(TestFrontEnd frontEnd)
            {
                _frontEnd = frontEnd;
            }

            public override void ShowMessage(string message, MessageBoxIconType icon)
            {
                _frontEnd.Show(message);
            }

            public override bool Confirm(string message, MessageBoxIconType icon)
            {
                return !MessageCapture.TryCaptureQuestion(message) && base.Confirm(message, icon);
            }
        }

        public bool SaveAll()
        {
            Calls.Add("SaveAll");
            bool saved = ProjectFile.Save(_project.Game, new ShowingSaveHost(this), _changes);
            if (saved)
            {
                SpriteStore.Modified = false;
            }
            return saved;
        }

        public CompileMessages Build(bool rebuild)
        {
            Calls.Add("Build " + rebuild);
            if (BuildException != null)
            {
                throw BuildException;
            }
            return BuildResult;
        }

        // The build of Run, with the result and the exception of the Build EXE
        public CompileMessages BuildForRun()
        {
            Calls.Add("BuildForRun");
            if (BuildException != null)
            {
                throw BuildException;
            }
            return BuildResult;
        }

        public ScriptRefresh RefreshScriptsFromDisk()
        {
            Calls.Add("Refresh");
            AtRefresh?.Invoke();
            if (MessageAtRefresh != null)
            {
                Show(MessageAtRefresh);
            }
            bool historyCut;
            IReadOnlyList<int> droppedRooms = ProjectRooms.RefreshFromDisk(_project.Game, _changes, out historyCut);
            return ProjectScripts.RefreshFromDisk(_project.Game).WithRooms(droppedRooms, historyCut);
        }

        public void MakeScriptDataCurrent(Script script)
        {
            AutoComplete.ConstructCacheIfStale(script, null);
        }

        public ISpriteStore Sprites
        {
            get { return SpriteStore; }
        }
    }
}
