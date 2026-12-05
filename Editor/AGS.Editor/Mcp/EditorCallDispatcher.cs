using System;
using System.Globalization;
using System.Runtime.ExceptionServices;
using System.Runtime.InteropServices;
using System.Threading;
using System.Windows.Forms;

namespace AGS.Editor
{
    /// <summary>
    /// Runs the MCP server's calls on the thread of a control, the editor's main form, one at a time:
    /// a call from another thread is posted to the control's thread and waited for. On that thread,
    /// before a call runs, it is refused when another call is running (a call that shows the busy
    /// dialog pumps messages, so the next call is taken inside it) and when the control's top-level
    /// window is disabled, as it is while a modal dialog or a message box of the editor is open. A
    /// call that the thread has not taken within the timeout is abandoned and never runs.
    /// </summary>
    public sealed class EditorCallDispatcher
    {
        public const string ANOTHER_CALL = "another call is running";
        public const string DIALOG_OPEN = "a dialog is open in the editor";
        public const string NO_WINDOW = "the editor's window is not open";
        private const string NOT_TAKEN = "the editor did not take the call within {0} seconds";

        [DllImport("user32.dll")]
        [return: MarshalAs(UnmanagedType.Bool)]
        private static extern bool IsWindowEnabled(IntPtr window);

        private readonly Control _control;
        private readonly TimeSpan _timeout;
        // Only the control's thread reads and writes it
        private bool _running;

        public EditorCallDispatcher(Control control)
            : this(control, TimeSpan.FromSeconds(10))
        {
        }

        public EditorCallDispatcher(Control control, TimeSpan timeout)
        {
            _control = control;
            _timeout = timeout;
        }

        // A call posted to the control's thread: it runs once, unless it was abandoned first
        private sealed class PostedCall
        {
            private const int PENDING = 0;
            private const int TAKEN = 1;
            private const int ABANDONED = 2;

            private readonly EditorCallDispatcher _dispatcher;
            private readonly Action _call;
            private int _state = PENDING;
            public readonly ManualResetEventSlim Finished = new ManualResetEventSlim();
            public string Refusal;
            public Exception Exception;

            public PostedCall(EditorCallDispatcher dispatcher, Action call)
            {
                _dispatcher = dispatcher;
                _call = call;
            }

            public void Run()
            {
                if (Interlocked.CompareExchange(ref _state, TAKEN, PENDING) != PENDING)
                {
                    return;
                }
                try
                {
                    _dispatcher.RunHere(_call, out Refusal);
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

        /// <summary>
        /// Runs the call on the control's thread and waits for it; false, with the reason, when it was
        /// not run. An exception of the call is thrown again on the caller's thread.
        /// </summary>
        public bool TryRun(Action call, out string busyReason)
        {
            if (_control.IsDisposed || !_control.IsHandleCreated)
            {
                busyReason = NO_WINDOW;
                return false;
            }
            if (!_control.InvokeRequired)
            {
                return RunHere(call, out busyReason);
            }

            var posted = new PostedCall(this, call);
            try
            {
                _control.BeginInvoke(new MethodInvoker(posted.Run));
            }
            catch (InvalidOperationException)
            {
                // The window went meanwhile
                busyReason = NO_WINDOW;
                return false;
            }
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

        private bool RunHere(Action call, out string busyReason)
        {
            if (_running)
            {
                busyReason = ANOTHER_CALL;
                return false;
            }
            Control topLevel = _control.TopLevelControl ?? _control;
            // A modal form or message box disables the windows of its thread (Win32, not the
            // Enabled property of the form)
            if (!IsWindowEnabled(topLevel.Handle))
            {
                busyReason = DIALOG_OPEN;
                return false;
            }
            _running = true;
            try
            {
                call();
            }
            finally
            {
                _running = false;
            }
            busyReason = null;
            return true;
        }
    }
}
