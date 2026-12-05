using System;
using System.Collections.Generic;

namespace AGS.Editor
{
    /// <summary>
    /// What the editor would show while an MCP server call runs: GUIController.ShowMessage gives its
    /// message here instead of a message box, and ShowQuestion its question, answered No. One capture
    /// at a time, for the whole process: the busy dialog's worker thread shows messages too.
    /// </summary>
    public sealed class MessageCapture : IDisposable
    {
        private static readonly object Lock = new object();
        private static MessageCapture _current;

        private readonly List<string> _messages = new List<string>();

        private MessageCapture()
        {
        }

        /// <summary>
        /// Starts a capture; throws InvalidOperationException while another one runs.
        /// </summary>
        public static MessageCapture Begin()
        {
            lock (Lock)
            {
                if (_current != null)
                {
                    throw new InvalidOperationException("A capture of the editor's messages is running already.");
                }
                _current = new MessageCapture();
                return _current;
            }
        }

        /// <summary>
        /// Runs the call under a capture and adds what was captured to messages, also when the call
        /// throws; the capture ends with the call.
        /// </summary>
        public static void Run(Action call, IList<string> messages)
        {
            using (MessageCapture capture = Begin())
            {
                try
                {
                    call();
                }
                finally
                {
                    foreach (string message in capture.Messages)
                    {
                        messages.Add(message);
                    }
                }
            }
        }

        /// <summary>
        /// Whether a capture runs: an MCP server call is running, whose result carries what it shows.
        /// </summary>
        public static bool IsRunning
        {
            get
            {
                lock (Lock)
                {
                    return _current != null;
                }
            }
        }

        /// <summary>
        /// The messages captured, in their order.
        /// </summary>
        public IReadOnlyList<string> Messages
        {
            get
            {
                lock (Lock)
                {
                    return _messages.ToArray();
                }
            }
        }

        /// <summary>
        /// Takes the message when a capture runs; false when none runs and the message is to be shown.
        /// </summary>
        public static bool TryCaptureMessage(string message)
        {
            lock (Lock)
            {
                if (_current == null)
                {
                    return false;
                }
                _current._messages.Add(message);
                return true;
            }
        }

        /// <summary>
        /// Takes the question when a capture runs, which answers it No; false when none runs and the
        /// question is to be asked.
        /// </summary>
        public static bool TryCaptureQuestion(string question)
        {
            return TryCaptureMessage(question + " (answered No)");
        }

        public void Dispose()
        {
            lock (Lock)
            {
                if (_current == this)
                {
                    _current = null;
                }
            }
        }
    }
}
