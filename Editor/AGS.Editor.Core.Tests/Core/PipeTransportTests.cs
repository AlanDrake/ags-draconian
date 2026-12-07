using NUnit.Framework;
using System;
using System.Diagnostics;
using System.IO;
using System.IO.Pipes;
using System.Linq;
using System.Runtime.InteropServices;
using System.Security.AccessControl;
using System.Security.Principal;
using System.Text;
using System.Threading;
using System.Threading.Tasks;

namespace AGS.Editor
{
    /// <summary>
    /// The named pipe between the MCP bridge and the editor (PipeTransport): its name from the project's
    /// folder, a line answered per line, clients at the same time, long and non-ASCII lines, the end
    /// that a client sees when the server goes, and a call with no server. Each server's pipe has a
    /// name of the test's own.
    /// </summary>
    [TestFixture]
    public class PipeTransportTests
    {
        private static readonly TimeSpan Timeout = TimeSpan.FromSeconds(10);

        private static string UniqueName()
        {
            return "ags-editor-mcp-test-" + Guid.NewGuid().ToString("N");
        }

        [Test]
        public void TheNameComesFromTheProjectsFolder()
        {
            // A folder of this system: "C:\Game" is a relative path on another
            string game = Path.Combine(Path.GetTempPath(), "Game");
            string name = PipeTransport.PipeName(game);

            Assert.That(name, Does.Match("^ags-editor-mcp-[0-9a-f]{32}$"));
            Assert.That(PipeTransport.PipeName(game), Is.EqualTo(name), "stable");
            Assert.That(PipeTransport.PipeName(game + Path.DirectorySeparatorChar), Is.EqualTo(name), "a trailing separator");
            Assert.That(PipeTransport.PipeName(Path.Combine(Path.GetTempPath(), "Other")), Is.Not.EqualTo(name));
            Assert.That(PipeTransport.PipeName(Path.Combine(game, "Sub")), Is.Not.EqualTo(name));
            if (RuntimeInformation.IsOSPlatform(OSPlatform.Windows))
            {
                Assert.That(PipeTransport.PipeName(game.ToLowerInvariant()), Is.EqualTo(name), "case");
                Assert.That(PipeTransport.PipeName(game.Replace('\\', '/') + "/"), Is.EqualTo(name), "forward slashes");
            }
            else
            {
                Assert.That(PipeTransport.PipeName(game.ToLowerInvariant()), Is.Not.EqualTo(name), "case names another folder");
            }
        }

        [Test]
        public void ALineIsAnsweredWithALine()
        {
            string name = UniqueName();
            using (new PipeTransport(name, line => "answer to " + line))
            {
                Assert.That(PipeTransport.Call(name, "hello", 2000), Is.EqualTo("answer to hello"));
                Assert.That(PipeTransport.Call(name, "again", 2000), Is.EqualTo("answer to again"), "a connection per call");
            }
        }

        // The first call is answered only after the second arrived: one connection at a time would wait
        // for ever
        [Test]
        public void TwoClientsAreAnsweredAtTheSameTime()
        {
            string name = UniqueName();
            var secondArrived = new ManualResetEventSlim();
            using (new PipeTransport(name, line =>
            {
                if (line == "first")
                {
                    return secondArrived.Wait(Timeout) ? "first done" : "first timed out";
                }
                secondArrived.Set();
                return "second done";
            }))
            {
                Task<string> first = Task.Run(() => PipeTransport.Call(name, "first", 2000));
                Thread.Sleep(200);
                Task<string> second = Task.Run(() => PipeTransport.Call(name, "second", 2000));

                Assert.That(Task.WaitAll(new Task[] { first, second }, Timeout), Is.True);
                Assert.That(first.Result, Is.EqualTo("first done"));
                Assert.That(second.Result, Is.EqualTo("second done"));
            }
        }

        [Test]
        public void ALongLineArrivesWhole()
        {
            string name = UniqueName();
            string line = new string('x', 1024 * 1024);
            using (new PipeTransport(name, l => l.Length + ":" + l))
            {
                string answer = PipeTransport.Call(name, line, 2000);
                Assert.That(answer, Is.EqualTo(line.Length + ":" + line));
            }
        }

        [Test]
        public void NonAsciiTextArrivesAsItIs()
        {
            string name = UniqueName();
            const string text = "Café, ⚡, 日本語, 😀";
            using (new PipeTransport(name, l => l))
            {
                Assert.That(PipeTransport.Call(name, text, 2000), Is.EqualTo(text));
            }
        }

        [Test]
        public void AClientSeesTheEndWhenTheServerIsDisposed()
        {
            string name = UniqueName();
            var server = new PipeTransport(name, l => l);
            using (var client = new NamedPipeClientStream(".", name, PipeDirection.InOut))
            {
                client.Connect(2000);
                var reader = new StreamReader(client, new UTF8Encoding(false));
                Task<string> read = Task.Run(() => reader.ReadLine());
                Thread.Sleep(200);

                server.Dispose();

                Assert.That(read.Wait(Timeout), Is.True, "the read ends");
                Assert.That(read.Result, Is.Null, "at the end of the stream");
            }
            Assert.That(PipeTransport.Call(name, "anyone?", 300), Is.Null, "nobody listens any more");
        }

        [Test]
        public void ACallWithNoServerGivesNull()
        {
            var watch = System.Diagnostics.Stopwatch.StartNew();
            Assert.That(PipeTransport.Call(UniqueName(), "hello", 300), Is.Null);
            Assert.That(watch.Elapsed, Is.LessThan(TimeSpan.FromSeconds(5)));
        }

        // A handler that throws ends the connection, not the server
        [Test]
        public void AHandlerThatThrowsEndsItsConnectionOnly()
        {
            string name = UniqueName();
            using (new PipeTransport(name, l => { if (l == "bad") throw new InvalidOperationException("bad line"); return l; }))
            {
                Assert.That(PipeTransport.Call(name, "bad", 2000), Is.Null);
                Assert.That(PipeTransport.Call(name, "good", 2000), Is.EqualTo("good"));
            }
        }

        [Test]
        public void ThePipeIsTheCurrentUsersOnly()
        {
            // Not [Platform]: NUnit 3.12 on .NET then leaves the whole fixture out, without a word
            if (!RuntimeInformation.IsOSPlatform(OSPlatform.Windows))
            {
                Assert.Ignore("The access rules of a Windows pipe");
            }
            string name = UniqueName();
            using (new PipeTransport(name, l => l))
            using (var client = new NamedPipeClientStream(".", name, PipeDirection.InOut))
            {
                client.Connect(2000);
                // By SID: the text form of the rules names a well-known account by an alias
                var rules = client.GetAccessControl().GetAccessRules(true, false, typeof(SecurityIdentifier)).Cast<PipeAccessRule>().ToList();
                var allowed = rules.Where(r => r.AccessControlType == AccessControlType.Allow).Select(r => r.IdentityReference).ToList();
                var denied = rules.Where(r => r.AccessControlType == AccessControlType.Deny).Select(r => r.IdentityReference).ToList();
                Assert.That(allowed, Is.EqualTo(new[] { WindowsIdentity.GetCurrent().User }), "one allow rule, the current user's");
                Assert.That(denied, Is.EqualTo(new[] { new SecurityIdentifier(WellKnownSidType.NetworkSid, null) }), "nothing from the network");
            }
        }

#if NET
        // On Linux and macOS the pipe is a socket file in the temporary folder, and its tests need a
        // program of another user: root's through sudo where it asks no password (a CI runner), nobody's
        // where the tests run as root. The Python code gets the socket's path.
        private const string BecomeNobody = @"
import os, pwd
nobody = pwd.getpwnam('nobody')
os.setgid(nobody.pw_gid)
os.setuid(nobody.pw_uid)";

        private const string ConnectAndSayWhatHappened = @"
import socket, sys
client = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
client.settimeout(5)
try:
    client.connect(sys.argv[1])
    client.sendall(b'hello\n')
    print('answered' if client.recv(100) else 'refused')
except OSError:
    print('refused')";

        // Lets everyone in, as a program that wants the bridge's requests would
        private const string ServeOneClient = @"
import os, socket, sys
server = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
server.bind(sys.argv[1])
os.chmod(sys.argv[1], 0o777)
server.listen(1)
print('listening', flush=True)
server.settimeout(10)
try:
    client, _ = server.accept()
    client.settimeout(5)
    client.recv(100)
    client.sendall(b'from another user\n')
except OSError:
    pass
finally:
    os.unlink(sys.argv[1])";

        private static Process StartAsAnotherUser(string python, string socketPath)
        {
            bool root = Environment.UserName == "root";
            var start = new ProcessStartInfo(root ? "python3" : "sudo") { RedirectStandardOutput = true, RedirectStandardError = true };
            if (!root)
            {
                start.ArgumentList.Add("-n");
                start.ArgumentList.Add("python3");
            }
            start.ArgumentList.Add("-c");
            start.ArgumentList.Add(root ? BecomeNobody + python : python);
            start.ArgumentList.Add(socketPath);
            return Process.Start(start);
        }

        // The socket file of the pipe; ends the test as ignored where there is none, or no other user
        private static string SocketOf(string pipeName)
        {
            if (OperatingSystem.IsWindows())
            {
                Assert.Ignore("The pipe is a socket file on Linux and macOS only");
            }
            bool otherUser;
            try
            {
                using (Process probe = StartAsAnotherUser("", ""))
                {
                    probe.WaitForExit();
                    otherUser = probe.ExitCode == 0;
                }
            }
            catch (System.ComponentModel.Win32Exception)
            {
                otherUser = false;
            }
            if (!otherUser)
            {
                Assert.Ignore("Needs a program of another user: python3, and sudo without a password or a run as root");
            }
            return Path.Combine(Path.GetTempPath(), "CoreFxPipe_" + pipeName);
        }

        private static string CallWithin(string pipeName, string line)
        {
            Task<string> call = Task.Run(() => PipeTransport.Call(pipeName, line, 2000));
            Assert.That(call.Wait(Timeout), Is.True, "the call ends");
            return call.Result;
        }

        // .NET refuses the client while the server waits for one: that wait's failure is not the end
        [Test]
        public void AClientOfAnotherUserIsRefusedAndTheNextIsAnswered()
        {
            string name = UniqueName();
            string socket = SocketOf(name);
            using (new PipeTransport(name, l => "answer to " + l))
            {
                if (!OperatingSystem.IsWindows())
                {
                    // The file's mode lets in its owner and root; with this, nobody too
                    File.SetUnixFileMode(socket, (UnixFileMode)0x1FF);
                }
                using (Process other = StartAsAnotherUser(ConnectAndSayWhatHappened, socket))
                {
                    Assert.That(other.StandardOutput.ReadToEnd().Trim(), Is.EqualTo("refused"));
                    other.WaitForExit();
                }

                Assert.That(CallWithin(name, "hello"), Is.EqualTo("answer to hello"), "the server still takes its user's clients");
            }
        }

        // The temporary folder is everyone's: another user can make a socket at the pipe's path
        [Test]
        public void AServerOfAnotherUserIsNotCalled()
        {
            string name = UniqueName();
            string socket = SocketOf(name);
            using (Process other = StartAsAnotherUser(ServeOneClient, socket))
            {
                Assert.That(other.StandardOutput.ReadLine(), Is.EqualTo("listening"), () => other.StandardError.ReadToEnd());

                Assert.That(CallWithin(name, "hello"), Is.Null);
                other.WaitForExit();
            }
        }
#endif
    }
}
