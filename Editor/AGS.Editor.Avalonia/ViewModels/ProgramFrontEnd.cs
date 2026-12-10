using System;
using System.Collections.Generic;
using System.Globalization;
using System.Runtime.ExceptionServices;
using System.Threading;
using AGS.Types;
using Avalonia.Threading;

namespace AGS.Editor.ViewModels
{
    /// <summary>
    /// The program as the MCP server's tools see it (IProjectFrontEnd), the WinForms editor's EditorFrontEnd and
    /// EditorCallDispatcher in one: a call runs on the UI thread, one at a time, under the capture of what the program
    /// would show (MessageCapture.Run), and the caller waits; a call from another thread that the UI thread has not taken
    /// within the timeout is abandoned and never runs. Refused, without running, while another call runs (a call's build
    /// runs a nested frame, which takes the next call), while a dialog of the program is open, and while a build runs.
    /// The state, the save, the builds and the refresh are the window's model's (MainWindowViewModel); the program has
    /// no sprite store yet.
    /// </summary>
    public sealed class ProgramFrontEnd : IProjectFrontEnd
    {
        // EditorCallDispatcher's texts, which a client reads, and the program's own case of a build
        public const string ANOTHER_CALL = "another call is running";
        public const string DIALOG_OPEN = "a dialog is open in the editor";
        public const string BUILD_RUNNING = "a build is running in the editor";
        private const string NOT_TAKEN = "the editor did not take the call within {0} seconds";

        private readonly MainWindowViewModel _model;
        private readonly TimeSpan _timeout;
        // Only the UI thread reads and writes it
        private bool _running;

        public ProgramFrontEnd(MainWindowViewModel model)
            : this(model, TimeSpan.FromSeconds(10))
        {
        }

        public ProgramFrontEnd(MainWindowViewModel model, TimeSpan timeout)
        {
            _model = model;
            _timeout = timeout;
        }

        // A call posted to the UI thread: it runs once, unless it was abandoned first
        private sealed class PostedCall
        {
            private const int PENDING = 0;
            private const int TAKEN = 1;
            private const int ABANDONED = 2;

            private readonly ProgramFrontEnd _frontEnd;
            private readonly Action _call;
            private readonly IList<string> _messages;
            private int _state = PENDING;
            public readonly ManualResetEventSlim Finished = new ManualResetEventSlim();
            public string Refusal;
            public Exception Exception;

            public PostedCall(ProgramFrontEnd frontEnd, Action call, IList<string> messages)
            {
                _frontEnd = frontEnd;
                _call = call;
                _messages = messages;
            }

            public void Run()
            {
                if (Interlocked.CompareExchange(ref _state, TAKEN, PENDING) != PENDING)
                {
                    return;
                }
                try
                {
                    _frontEnd.RunHere(_call, _messages, out Refusal);
                }
                catch (Exception ex)
                {
                    // It goes on to the caller's thread
                    Exception = ex;
                }
                finally
                {
                    Finished.Set();
                }
            }

            public bool Abandon()
            {
                return Interlocked.CompareExchange(ref _state, ABANDONED, PENDING) == PENDING;
            }
        }

        public bool TryRun(Action call, IList<string> messages, out string busyReason)
        {
            if (Dispatcher.UIThread.CheckAccess())
            {
                return RunHere(call, messages, out busyReason);
            }
            var posted = new PostedCall(this, call, messages);
            Dispatcher.UIThread.Post(posted.Run);
            if (!posted.Finished.Wait(_timeout))
            {
                if (posted.Abandon())
                {
                    busyReason = string.Format(CultureInfo.InvariantCulture, NOT_TAKEN, _timeout.TotalSeconds);
                    return false;
                }
                // Taken at the last moment: its end is waited for
                posted.Finished.Wait();
            }
            if (posted.Exception != null)
            {
                ExceptionDispatchInfo.Capture(posted.Exception).Throw();
            }
            busyReason = posted.Refusal;
            return busyReason == null;
        }

        private bool RunHere(Action call, IList<string> messages, out string busyReason)
        {
            busyReason = _running ? ANOTHER_CALL : _model.Dialogs != null && _model.Dialogs.IsShowing ? DIALOG_OPEN :
                _model.IsBuilding ? BUILD_RUNNING : null;
            if (busyReason != null)
            {
                return false;
            }
            _running = true;
            try
            {
                MessageCapture.Run(call, messages);
            }
            finally
            {
                _running = false;
            }
            return true;
        }

        public Game Game
        {
            get { return _model.Project?.Game; }
        }

        public CommandStack Changes
        {
            get { return _model.Project?.Changes; }
        }

        public bool GameIsRunning
        {
            get { return _model.GameIsRunning; }
        }

        public IEnumerable<ProjectFileSection> GameFileSections
        {
            get { return _model.Project.GameFileSections; }
        }

        /// <summary>
        /// The window's Save: the script documents' text first.
        /// </summary>
        public bool SaveAll()
        {
            return _model.Save();
        }

        public CompileMessages Build(bool rebuild)
        {
            return _model.Build(rebuild) ?? Refused();
        }

        public CompileMessages BuildForRun()
        {
            return _model.BuildForRun() ?? Refused();
        }

        // A build the window refuses now (the game runs: the tools refuse that before); its one error
        private static CompileMessages Refused()
        {
            return new CompileMessages(new CompileError("The game cannot be built now."));
        }

        public ScriptRefresh RefreshScriptsFromDisk()
        {
            return _model.RefreshScripts();
        }

        public void MakeScriptDataCurrent(Script script)
        {
            _model.MakeScriptDataCurrent(script);
        }

        /// <summary>
        /// None yet: the sprite tools answer that this editor cannot read or change sprites.
        /// </summary>
        public ISpriteStore Sprites
        {
            get { return null; }
        }
    }
}
