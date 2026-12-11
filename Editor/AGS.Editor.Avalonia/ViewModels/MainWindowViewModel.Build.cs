using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Linq;
using System.Threading;
using System.Threading.Tasks;
using AGS.Editor.Build;
using AGS.Types;
using Avalonia.Threading;

namespace AGS.Editor.ViewModels
{
    /// <summary>
    /// The Build menu: Build EXE and Rebuild all files (ProjectBuild.Build), Run (ProjectBuild.BuildForRun, then
    /// TestRun.Start), Stop (ends the engine the program started). The build runs on the UI thread as the core asks
    /// (ProgramBuildHost), its long work on another while the progress view shows (RunWithProgress, in a nested frame of
    /// the dispatcher: the window stays alive); meanwhile the build commands and the save are disabled. After a build
    /// the output panel lists the messages and the status area tells the result.
    /// </summary>
    public sealed partial class MainWindowViewModel
    {
        public const string COMPILED = "The game compiled";
        public const string GAME_RUNNING = "The game is running";
        public const string CLOSE_WHILE_RUNNING = "You can't close the editor while testing your game. Quit the game first.";
        public const string YES = "Yes";
        public const string NO = "No";

        private readonly string _toolsDirectory = AppContext.BaseDirectory;
        private bool _building;
        private Process _game;
        private BuildProgressViewModel _progress;
        private string _statusText = string.Empty;

        /// <summary>
        /// The folder of agsbuild, the other tools and the engine: the program's own, or --tools-dir's.
        /// </summary>
        public string ToolsDirectory
        {
            get { return _toolsDirectory; }
        }

        /// <summary>
        /// The output panel; null without a project.
        /// </summary>
        public OutputViewModel Output { get; private set; }

        public StackCommand BuildCommand { get; private set; }

        public StackCommand RebuildCommand { get; private set; }

        public StackCommand RunCommand { get; private set; }

        public StackCommand StopCommand { get; private set; }

        /// <summary>
        /// Arguments put before the run layout's when the engine starts (TestRun.Arguments' extra): none in the program,
        /// whose game's setup decides the window, as the WinForms editor's default does; a test or a run on a desktop
        /// gives --windowed.
        /// </summary>
        public string RunArguments { get; set; } = string.Empty;

        /// <summary>
        /// A build runs: the build commands and the save wait.
        /// </summary>
        public bool IsBuilding
        {
            get { return _building; }
            private set
            {
                if (SetField(ref _building, value))
                {
                    RefreshBuildCommands();
                }
            }
        }

        /// <summary>
        /// The engine the program started runs (Run disabled, Stop enabled).
        /// </summary>
        public bool GameIsRunning
        {
            get { return _game != null; }
        }

        /// <summary>
        /// The progress view of the build's work while it runs; null otherwise.
        /// </summary>
        public BuildProgressViewModel Progress
        {
            get { return _progress; }
            private set { SetField(ref _progress, value); }
        }

        /// <summary>
        /// The status area's line: the last build's result, or the running game.
        /// </summary>
        public string StatusText
        {
            get { return _statusText; }
            private set { SetField(ref _statusText, value); }
        }

        private bool CanBuild
        {
            get { return Project != null && !_building && _game == null; }
        }

        private void MakeBuildCommands()
        {
            Output = new OutputViewModel(OpenOutputLine);
            BuildCommand = new StackCommand(() => Build(false), () => CanBuild);
            RebuildCommand = new StackCommand(() => Build(true), () => CanBuild);
            RunCommand = new StackCommand(() => Run(), () => CanBuild);
            StopCommand = new StackCommand(Stop, () => _game != null);
        }

        private void RefreshBuildCommands()
        {
            BuildCommand?.Refresh();
            RebuildCommand?.Refresh();
            RunCommand?.Refresh();
            StopCommand?.Refresh();
            SaveCommand?.Refresh();
        }

        /// <summary>
        /// Build EXE (F7), or Rebuild all files: the game built into Compiled with the tools' folder's agsbuild, then the
        /// selected targets. Returns the messages, also shown in the output panel; null when no build can run now.
        /// </summary>
        public CompileMessages Build(bool rebuild)
        {
            if (!CanBuild)
            {
                return null;
            }
            CompileMessages messages = RunBuild(host => ProjectBuild.Build(Project.Game, Project.Changes, host, rebuild));
            ShowBuildResult(messages);
            return messages;
        }

        /// <summary>
        /// Run (F5, Ctrl+F5; the debugger is not there yet): the run layout built in _Debug, then the engine started on
        /// it. Returns the build's messages, with an error when the engine did not start; null when nothing can run now.
        /// </summary>
        public CompileMessages Run()
        {
            if (!CanBuild)
            {
                return null;
            }
            CompileMessages messages = BuildForRun();
            if (!messages.HasErrors)
            {
                StartGame(messages);
            }
            return messages;
        }

        /// <summary>
        /// The build of Run without the run (the MCP server's compile): the run layout built in _Debug. Returns the
        /// messages, also shown in the output panel; null when no build can run now.
        /// </summary>
        public CompileMessages BuildForRun()
        {
            if (!CanBuild)
            {
                return null;
            }
            CompileMessages messages = RunBuild(host => ProjectBuild.BuildForRun(Project.Game, Project.Changes, host));
            ShowBuildResult(messages);
            return messages;
        }

        /// <summary>
        /// Stop (Shift+F5): ends the engine that Run started, and what it started.
        /// </summary>
        public void Stop()
        {
            Process game = _game;
            if (game == null)
            {
                return;
            }
            try
            {
                game.Kill(true);
            }
            catch (InvalidOperationException)
            {
                // it ended meanwhile: its exit comes as usual
            }
            catch (System.ComponentModel.Win32Exception ex)
            {
                Dialogs?.ShowMessage("The game could not be stopped: " + ex.Message);
            }
        }

        private void StartGame(CompileMessages messages)
        {
            Process started = null;
            try
            {
                started = TestRun.Start(Project.Game, _toolsDirectory, RunArguments,
                    exitCode => Dispatcher.UIThread.Post(() => GameExited(started)));
            }
            catch (Exception ex)
            {
                messages.Add(new CompileError(ex.Message));
                Output.Show(messages);
                StatusText = ex.Message;
                return;
            }
            // the exit is posted to this thread, so it comes after this even for an engine that ended at once
            _game = started;
            OnPropertyChanged(nameof(GameIsRunning));
            StatusText = GAME_RUNNING;
            RefreshBuildCommands();
        }

        private void GameExited(Process process)
        {
            if (process == null || _game != process)
            {
                process?.Dispose();
                return;
            }
            _game = null;
            process.Dispose();
            OnPropertyChanged(nameof(GameIsRunning));
            StatusText = "The game has ended";
            RefreshBuildCommands();
        }

        // The build with the program's host, the tools checked first: without agsbuild, one error and nothing else
        private CompileMessages RunBuild(Func<IBuildHost, CompileMessages> build)
        {
            Output.Clear();
            string missing = ProgramBuildHost.MissingTools(_toolsDirectory);
            if (missing != null)
            {
                return new CompileMessages(new CompileError(missing));
            }
            IsBuilding = true;
            try
            {
                ProgramBuildHost.RegisterTargets(() => Project.Game, () => _toolsDirectory);
                var host = new ProgramBuildHost(Project, _scriptHeaders, _toolsDirectory, new DialogMessages(this),
                    () => Documents.OfType<RoomDocumentViewModel>().Select(document => document.Room).ToList(),
                    () => RefreshScripts(), Save, RunWithProgress);
                return build(host);
            }
            catch (Exception ex)
            {
                return new CompileMessages(new CompileError("Unexpected error: " + ex.Message));
            }
            finally
            {
                IsBuilding = false;
                // the links of empty events are a command; the save changed the scripts' state
                AfterCommand();
                foreach (ScriptDocumentViewModel script in Documents.OfType<ScriptDocumentViewModel>())
                {
                    script.ScriptStateChanged();
                }
            }
        }

        // The output panel, and the status area's line, which an MCP server call's result says instead (as the WinForms
        // editor shows no summary for one)
        private void ShowBuildResult(CompileMessages messages)
        {
            Output.Show(messages);
            if (MessageCapture.IsRunning)
            {
                return;
            }
            int errors = messages.Count(m => m is CompileError);
            int warnings = messages.Count(m => m is CompileWarning);
            if (errors > 0)
            {
                StatusText = "The game was not built: " + Count(errors, "error") + (warnings > 0 ? ", " + Count(warnings, "warning") : string.Empty);
            }
            else if (warnings > 0)
            {
                StatusText = COMPILED + " with " + Count(warnings, "warning");
            }
            else
            {
                StatusText = COMPILED;
            }
        }

        private static string Count(int count, string what)
        {
            return count + " " + what + (count == 1 ? string.Empty : "s");
        }

        /// <summary>
        /// IBuildHost.RunWithProgress: the work on another thread, the progress view shown, this call back when the work
        /// ended (a nested frame of the dispatcher meanwhile); the work's exception is thrown here.
        /// </summary>
        public void RunWithProgress(string title, Action<IWorkProgress, CancellationToken> work)
        {
            var progress = new BuildProgressViewModel(title);
            Progress = progress;
            try
            {
                Task task = Task.Run(() => work(progress, progress.Token));
                WaitFor(task);
                task.GetAwaiter().GetResult();
            }
            finally
            {
                Progress = null;
            }
        }

        // Runs the dispatcher until the task ended, the window alive; on another thread, waits
        private static void WaitFor(Task task)
        {
            if (!Dispatcher.UIThread.CheckAccess())
            {
                task.Wait();
                return;
            }
            if (task.IsCompleted)
            {
                return;
            }
            var frame = new DispatcherFrame();
            task.ContinueWith(t => Dispatcher.UIThread.Post(() => frame.Continue = false), TaskScheduler.Default);
            Dispatcher.UIThread.PushFrame(frame);
        }

        // The build's messages and questions as the window's dialogs; a question waits for its answer
        private sealed class DialogMessages : IUserMessages
        {
            private readonly MainWindowViewModel _model;

            public DialogMessages(MainWindowViewModel model)
            {
                _model = model;
            }

            // An MCP server call's capture takes them first, on any thread: a posted message would come after the call
            public void ShowMessage(string message, MessageBoxIconType icon)
            {
                if (!MessageCapture.TryCaptureMessage(message))
                {
                    Dispatcher.UIThread.Post(() => _model.Dialogs?.ShowMessage(message));
                }
            }

            public bool Confirm(string message, MessageBoxIconType icon)
            {
                if (MessageCapture.TryCaptureQuestion(message))
                {
                    return false;
                }
                if (!Dispatcher.UIThread.CheckAccess())
                {
                    return Dispatcher.UIThread.InvokeAsync(() => Ask(message)).GetAwaiter().GetResult();
                }
                Task<bool> answer = Ask(message);
                WaitFor(answer);
                return answer.GetAwaiter().GetResult();
            }

            private async Task<bool> Ask(string message)
            {
                if (_model.Dialogs == null)
                {
                    return false;
                }
                return await _model.Dialogs.Ask(message, new[] { YES, NO }) == YES;
            }
        }

        // A message's script at its line, or at its event's function; a dialog's ("Dialog <ID>", as the tools name a
        // dialog's script) in its document
        private bool OpenOutputLine(OutputLineViewModel line)
        {
            Dialog dialog = DialogOfScriptName(line.ScriptName);
            if (dialog != null)
            {
                OpenDialog(dialog).ScriptPart.GoToLine(Math.Max(1, line.LineNumber));
                return true;
            }
            Script script = ScriptOfFile(line.ScriptName);
            if (script == null)
            {
                return false;
            }
            int? room = Project.Game.RootRoomFolder.AllItemsFlat.FirstOrDefault(r => r.ScriptFileName == line.ScriptName)?.Number;
            ScriptDocumentViewModel document = OpenScript(script, room);
            if (line.LineNumber > 0)
            {
                document.GoToLine(line.LineNumber);
                return true;
            }
            int body = ScriptGeneration.FindFunctionBody(document.Document.Text, line.FunctionName);
            if (body >= 0)
            {
                document.Select(body);
            }
            return true;
        }

        // The dialog of a script's name "Dialog <ID>" (the tools' name of a dialog's script), or null
        private Dialog DialogOfScriptName(string scriptName)
        {
            const string prefix = "Dialog ";
            if (Project == null || string.IsNullOrEmpty(scriptName) || !scriptName.StartsWith(prefix, StringComparison.Ordinal) ||
                !int.TryParse(scriptName.Substring(prefix.Length), System.Globalization.NumberStyles.None,
                    System.Globalization.CultureInfo.InvariantCulture, out int id))
            {
                return null;
            }
            return Project.Game.Dialogs.FirstOrDefault(d => d.ID == id);
        }

        // A module's script or header, or a room's script (loaded as its node loads it), by its file's name
        private Script ScriptOfFile(string fileName)
        {
            if (Project == null || string.IsNullOrEmpty(fileName))
            {
                return null;
            }
            Script module = Project.Game.ScriptsAndHeaders.GetScriptByFilename(fileName);
            if (module != null)
            {
                return module;
            }
            IRoom room = Project.Game.RootRoomFolder.AllItemsFlat.FirstOrDefault(r => r.ScriptFileName == fileName);
            return room != null ? RoomScript(room.Number) : null;
        }
    }
}
