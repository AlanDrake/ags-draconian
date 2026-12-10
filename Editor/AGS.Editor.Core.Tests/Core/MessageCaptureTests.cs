using NUnit.Framework;
using System;
using System.Threading;

namespace AGS.Editor
{
    /// <summary>
    /// The capture of what the editor would show while an MCP server call runs (MessageCapture):
    /// messages and questions in their order from any thread (the build's busy dialog shows messages
    /// from its worker), a question answered No, nothing outside a capture, and one capture at a time.
    /// </summary>
    [TestFixture]
    public class MessageCaptureTests
    {
        [Test]
        public void MessagesAndQuestionsAreCollectedInTheirOrderFromAnyThread()
        {
            using (MessageCapture capture = MessageCapture.Begin())
            {
                Assert.That(MessageCapture.TryCaptureMessage("first"), Is.True);
                var other = new Thread(() =>
                {
                    MessageCapture.TryCaptureMessage("from the busy dialog's thread");
                    MessageCapture.TryCaptureQuestion("Replace it?");
                });
                other.Start();
                other.Join();
                MessageCapture.TryCaptureMessage("last");

                Assert.That(capture.Messages, Is.EqualTo(new[] { "first", "from the busy dialog's thread",
                    "Replace it? (answered No)", "last" }));
            }
        }

        [Test]
        public void NothingIsCollectedOutsideACapture()
        {
            Assert.That(MessageCapture.TryCaptureMessage("shown as usual"), Is.False);
            Assert.That(MessageCapture.TryCaptureQuestion("asked as usual"), Is.False);

            MessageCapture capture = MessageCapture.Begin();
            capture.Dispose();
            Assert.That(MessageCapture.TryCaptureMessage("after the end"), Is.False);
            Assert.That(capture.Messages, Is.Empty);
        }

        // Server calls run one at a time (EditorCallDispatcher): a second capture is a defect
        [Test]
        public void OneCaptureAtATime()
        {
            using (MessageCapture.Begin())
            {
                Assert.Throws<InvalidOperationException>(() => MessageCapture.Begin());
            }
            using (MessageCapture again = MessageCapture.Begin())
            {
                MessageCapture.TryCaptureMessage("again");
                Assert.That(again.Messages, Is.EqualTo(new[] { "again" }));
            }
        }

        // What both front ends run around a server call
        [Test]
        public void RunCapturesTheCallAndEndsTheCaptureAlsoWhenItThrows()
        {
            var messages = new System.Collections.Generic.List<string>();
            MessageCapture.Run(() => MessageCapture.TryCaptureMessage("one"), messages);
            Assert.That(messages, Is.EqualTo(new[] { "one" }));

            Assert.Throws<InvalidOperationException>(() => MessageCapture.Run(() =>
            {
                MessageCapture.TryCaptureMessage("two");
                throw new InvalidOperationException();
            }, messages));

            Assert.That(messages, Is.EqualTo(new[] { "one", "two" }));
            Assert.That(MessageCapture.TryCaptureMessage("after"), Is.False, "ended");
        }

        [Test]
        public void TheMessagesOfAnEndedCaptureStay()
        {
            MessageCapture capture;
            using (capture = MessageCapture.Begin())
            {
                MessageCapture.TryCaptureMessage("kept");
            }
            Assert.That(capture.Messages, Is.EqualTo(new[] { "kept" }));
        }
    }
}
