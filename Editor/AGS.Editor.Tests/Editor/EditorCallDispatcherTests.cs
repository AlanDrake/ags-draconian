using NUnit.Framework;
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Linq;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
using System.Windows.Forms;

namespace AGS.Editor
{
    /// <summary>
    /// The MCP server's calls into the editor's UI thread (EditorCallDispatcher): a form off the screen
    /// runs its own message loop on an STA thread, as the editor's main form does; the test calls from
    /// its own thread. Covers the result and the exception that come back, a call while another runs
    /// (pumping messages, as the build's busy dialog does), the window disabled by a modal form, a message
    /// box and the editor's BusyDialog (the assumption of the design that a dialog disables the main
    /// window), the timeout that abandons a call, and a control without a window.
    ///
    /// A message box and the busy dialog are shown on the screen for a moment; a test closes them by
    /// their window.
    /// </summary>
    [TestFixture]
    public class EditorCallDispatcherTests
    {
        private static readonly TimeSpan Wait = TimeSpan.FromSeconds(10);

        [DllImport("user32.dll")]
        private static extern bool EnumThreadWindows(int threadId, EnumWindowsProc callback, IntPtr parameter);

        private delegate bool EnumWindowsProc(IntPtr window, IntPtr parameter);

        [DllImport("user32.dll", CharSet = CharSet.Unicode)]
        private static extern int GetClassName(IntPtr window, StringBuilder name, int size);

        [DllImport("user32.dll")]
        private static extern bool IsWindowVisible(IntPtr window);

        [DllImport("user32.dll")]
        private static extern IntPtr PostMessage(IntPtr window, int message, IntPtr wParam, IntPtr lParam);

        [DllImport("kernel32.dll")]
        private static extern int GetCurrentThreadId();

        private const int WM_CLOSE = 0x0010;

        // A form with its message loop on a thread of its own
        private sealed class UiThread : IDisposable
        {
            private readonly Thread _thread;
            private readonly ManualResetEventSlim _ready = new ManualResetEventSlim();
            public Form Form;
            public int ManagedThreadId;
            public int NativeThreadId;

            public UiThread()
            {
                _thread = new Thread(() =>
                {
                    Form = new Form { ShowInTaskbar = false, StartPosition = FormStartPosition.Manual, Location = new Point(-3000, -3000) };
                    Form.Shown += (s, e) => _ready.Set();
                    ManagedThreadId = Thread.CurrentThread.ManagedThreadId;
                    NativeThreadId = GetCurrentThreadId();
                    Application.Run(Form);
                });
                _thread.SetApartmentState(ApartmentState.STA);
                _thread.IsBackground = true;
                _thread.Start();
                Assert.That(_ready.Wait(Wait), Is.True, "the form is shown");
            }

            public void Post(Action action)
            {
                Form.BeginInvoke(action);
            }

            public void Dispose()
            {
                if (!Form.IsDisposed)
                {
                    Form.BeginInvoke(new Action(() => Form.Close()));
                }
                _thread.Join(Wait);
            }

            // The visible windows of the thread of a window class
            public List<IntPtr> Windows(string className)
            {
                var found = new List<IntPtr>();
                EnumThreadWindows(NativeThreadId, (window, parameter) =>
                {
                    var name = new StringBuilder(256);
                    GetClassName(window, name, name.Capacity);
                    if (name.ToString() == className && IsWindowVisible(window))
                    {
                        found.Add(window);
                    }
                    return true;
                }, IntPtr.Zero);
                return found;
            }

            public IntPtr WaitForWindow(string className)
            {
                DateTime end = DateTime.Now + Wait;
                while (DateTime.Now < end)
                {
                    List<IntPtr> windows = Windows(className);
                    if (windows.Count > 0)
                    {
                        return windows[0];
                    }
                    Thread.Sleep(20);
                }
                Assert.Fail("no window of the class " + className);
                return IntPtr.Zero;
            }
        }

        private UiThread _ui;
        private EditorCallDispatcher _dispatcher;

        [SetUp]
        public void SetUp()
        {
            _ui = new UiThread();
            _dispatcher = new EditorCallDispatcher(_ui.Form, TimeSpan.FromSeconds(5));
        }

        [TearDown]
        public void TearDown()
        {
            _ui.Dispose();
        }

        private bool TryRun(Action call, out string reason)
        {
            return _dispatcher.TryRun(call, out reason);
        }

        [Test]
        public void ACallFromAnotherThreadRunsOnTheFormsThread()
        {
            int ranOn = 0;
            string reason;

            Assert.That(TryRun(() => ranOn = Thread.CurrentThread.ManagedThreadId, out reason), Is.True, reason);

            Assert.That(ranOn, Is.EqualTo(_ui.ManagedThreadId));
            Assert.That(reason, Is.Null);
        }

        [Test]
        public void AnExceptionOfTheCallReachesTheCaller()
        {
            string reason;
            var thrown = Assert.Throws<InvalidOperationException>(() => TryRun(() => { throw new InvalidOperationException("from the call"); }, out reason));
            Assert.That(thrown.Message, Is.EqualTo("from the call"));

            Assert.That(TryRun(() => { }, out reason), Is.True, "the dispatcher goes on");
        }

        // The first call pumps messages, as a build's busy dialog does: the second is taken by that
        // loop and refused
        [Test]
        public void ACallWhileAnotherRunsIsRefused()
        {
            var release = new ManualResetEventSlim();
            var firstStarted = new ManualResetEventSlim();
            string firstReason = null;
            bool firstRan = false;
            var first = new Thread(() => firstRan = _dispatcher.TryRun(() =>
            {
                firstStarted.Set();
                while (!release.IsSet)
                {
                    Application.DoEvents();
                    Thread.Sleep(10);
                }
            }, out firstReason));
            first.Start();
            Assert.That(firstStarted.Wait(Wait), Is.True);

            string reason;
            bool secondRan = TryRun(() => Assert.Fail("the second call ran"), out reason);
            release.Set();
            first.Join(Wait);

            Assert.That(secondRan, Is.False);
            Assert.That(reason, Is.EqualTo(EditorCallDispatcher.ANOTHER_CALL));
            Assert.That(firstRan, Is.True, firstReason);
        }

        [Test]
        public void ACallWhileAModalFormIsOpenIsRefusedAndTakenAfterItClosed()
        {
            Form modal = null;
            var shown = new ManualResetEventSlim();
            _ui.Post(() =>
            {
                modal = new Form { ShowInTaskbar = false, StartPosition = FormStartPosition.Manual, Location = new Point(-3000, -3000) };
                modal.Shown += (s, e) => shown.Set();
                modal.ShowDialog(_ui.Form);
            });
            Assert.That(shown.Wait(Wait), Is.True);

            string reason;
            Assert.That(TryRun(() => Assert.Fail("ran under the modal form"), out reason), Is.False);
            Assert.That(reason, Is.EqualTo(EditorCallDispatcher.DIALOG_OPEN));

            _ui.Form.Invoke(new Action(() => modal.Close()));
            Assert.That(TryRun(() => { }, out reason), Is.True, reason);
        }

        [TestCase(true)]
        [TestCase(false)]
        public void ACallWhileAMessageBoxIsOpenIsRefused(bool withOwner)
        {
            _ui.Post(() =>
            {
                if (withOwner)
                {
                    MessageBox.Show(_ui.Form, "A test of the MCP dispatcher; it closes by itself.", "AGS Editor test");
                }
                else
                {
                    MessageBox.Show("A test of the MCP dispatcher; it closes by itself.", "AGS Editor test");
                }
            });
            IntPtr box = _ui.WaitForWindow("#32770");

            string reason;
            bool ran;
            try
            {
                ran = TryRun(() => { }, out reason);
            }
            finally
            {
                PostMessage(box, WM_CLOSE, IntPtr.Zero, IntPtr.Zero);
            }

            Assert.That(ran, Is.False, "the message box " + (withOwner ? "with" : "without") + " an owner");
            Assert.That(reason, Is.EqualTo(EditorCallDispatcher.DIALOG_OPEN));
            Thread.Sleep(200);
            Assert.That(TryRun(() => { }, out reason), Is.True, reason);
        }

        [Test]
        public void ACallWhileTheBusyDialogIsOpenIsRefused()
        {
            var release = new ManualResetEventSlim();
            var working = new ManualResetEventSlim();
            _ui.Post(() => BusyDialog.Show("A test of the MCP dispatcher", (progress, parameter) =>
            {
                working.Set();
                release.Wait(Wait);
                return null;
            }, null));
            Assert.That(working.Wait(Wait), Is.True);
            Thread.Sleep(300);

            string reason;
            bool ran;
            try
            {
                ran = TryRun(() => { }, out reason);
            }
            finally
            {
                release.Set();
            }

            Assert.That(ran, Is.False);
            Assert.That(reason, Is.EqualTo(EditorCallDispatcher.DIALOG_OPEN));
            Thread.Sleep(500);
            Assert.That(TryRun(() => { }, out reason), Is.True, reason);
        }

        // The form's thread is held by something that does not pump messages: the call is given up,
        // and it does not run when the thread is free again
        [Test]
        public void ACallThatTheThreadDoesNotTakeInTimeIsAbandoned()
        {
            var dispatcher = new EditorCallDispatcher(_ui.Form, TimeSpan.FromMilliseconds(300));
            var release = new ManualResetEventSlim();
            _ui.Post(() => release.Wait(Wait));
            bool abandonedRan = false;

            string reason;
            bool ran = dispatcher.TryRun(() => abandonedRan = true, out reason);
            release.Set();
            Assert.That(TryRun(() => { }, out reason), Is.True, "the thread is free again: " + reason);

            Assert.That(ran, Is.False);
            Assert.That(abandonedRan, Is.False, "the abandoned call never runs");
            string timeoutReason;
            dispatcher.TryRun(() => { }, out timeoutReason);
            Assert.That(timeoutReason, Is.Null);
        }

        [Test]
        public void TheTimeoutIsNamed()
        {
            var dispatcher = new EditorCallDispatcher(_ui.Form, TimeSpan.FromMilliseconds(200));
            var release = new ManualResetEventSlim();
            _ui.Post(() => release.Wait(Wait));

            string reason;
            Assert.That(dispatcher.TryRun(() => { }, out reason), Is.False);
            release.Set();

            Assert.That(reason, Does.Contain("did not take the call"));
        }

        [Test]
        public void AControlWithoutAWindowRefuses()
        {
            string reason;
            var neverShown = new Control();
            Assert.That(new EditorCallDispatcher(neverShown).TryRun(() => Assert.Fail("ran"), out reason), Is.False);
            Assert.That(reason, Is.EqualTo(EditorCallDispatcher.NO_WINDOW));

            _ui.Form.Invoke(new Action(() => _ui.Form.Close()));
            Assert.That(TryRun(() => Assert.Fail("ran"), out reason), Is.False);
            Assert.That(reason, Is.EqualTo(EditorCallDispatcher.NO_WINDOW));
        }

        [Test]
        public void OnTheFormsThreadACallRunsInlineWithTheSameChecks()
        {
            var inner = new List<string>();
            _ui.Form.Invoke(new Action(() =>
            {
                string reason;
                int before = Thread.CurrentThread.ManagedThreadId;
                bool outer = _dispatcher.TryRun(() =>
                {
                    inner.Add("ran on " + (Thread.CurrentThread.ManagedThreadId == before ? "the same thread" : "another"));
                    string nestedReason;
                    inner.Add(_dispatcher.TryRun(() => inner.Add("nested ran"), out nestedReason) ? "nested taken" : nestedReason);
                }, out reason);
                inner.Add(outer ? "taken" : reason);
            }));

            Assert.That(inner, Is.EqualTo(new[] { "ran on the same thread", EditorCallDispatcher.ANOTHER_CALL, "taken" }));
        }
    }
}
