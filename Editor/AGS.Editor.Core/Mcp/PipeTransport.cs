using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.IO.Pipes;
using System.Runtime.InteropServices;
using System.Security.AccessControl;
using System.Security.Cryptography;
using System.Security.Principal;
using System.Text;
using System.Threading;

namespace AGS.Editor
{
    /// <summary>
    /// The named pipe between the MCP bridge and the editor that has the project open: text lines in
    /// UTF-8, each request line answered by one line. The server takes any number of clients at a time,
    /// each on a thread of its own, and only the current user may open the pipe; a client connects for
    /// one call. On Linux and macOS (.NET only) the pipe is a Unix domain socket, a file in the temporary
    /// folder: .NET refuses a client of another user, and the client a server of another user.
    /// </summary>
    public sealed class PipeTransport : IDisposable
    {
        private static readonly UTF8Encoding Utf8 = new UTF8Encoding(false);

        private readonly string _name;
        private readonly Func<string, string> _answer;
        private readonly Thread _listener;
        private readonly CancellationTokenSource _stop = new CancellationTokenSource();
        private readonly List<NamedPipeServerStream> _connections = new List<NamedPipeServerStream>();
        private readonly object _lock = new object();

        /// <summary>
        /// The pipe's name for the project's folder: the SHA-256 of the folder's full path, without a
        /// trailing separator; on Windows, which compares paths without case, of the path in upper case.
        /// </summary>
        public static string PipeName(string projectDirectory)
        {
            string path = Path.GetFullPath(projectDirectory).TrimEnd(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar);
            if (RuntimeInformation.IsOSPlatform(OSPlatform.Windows))
            {
                path = path.ToUpperInvariant();
            }
            using (SHA256 sha = SHA256.Create())
            {
                byte[] hash = sha.ComputeHash(Encoding.UTF8.GetBytes(path));
                var name = new StringBuilder("ags-editor-mcp-");
                for (int i = 0; i < 16; ++i)
                {
                    name.Append(hash[i].ToString("x2", CultureInfo.InvariantCulture));
                }
                return name.ToString();
            }
        }

        /// <summary>
        /// Sends the line to the pipe's server and returns its answer; null when no server of the
        /// current user takes the connection within the timeout, or when it ends the connection without
        /// an answer.
        /// </summary>
        public static string Call(string pipeName, string line, int connectTimeoutMs)
        {
            PipeOptions options = PipeOptions.None;
#if NET
            if (!OperatingSystem.IsWindows())
            {
                // Another user can make a socket at the pipe's path: .NET then refuses to connect
                options = PipeOptions.CurrentUserOnly;
            }
#endif
            using (var client = new NamedPipeClientStream(".", pipeName, PipeDirection.InOut, options))
            {
                try
                {
                    client.Connect(connectTimeoutMs);
                }
                catch (TimeoutException)
                {
                    return null;
                }
                catch (IOException)
                {
                    return null;
                }
                catch (UnauthorizedAccessException)
                {
                    // The pipe of that name is another user's
                    return null;
                }
                try
                {
                    var writer = new StreamWriter(client, Utf8);
                    writer.Write(line);
                    writer.Write('\n');
                    writer.Flush();
                    return new StreamReader(client, Utf8, false).ReadLine();
                }
                catch (IOException)
                {
                    // The server went during the call
                    return null;
                }
            }
        }

        /// <summary>
        /// Starts the server: answer gets each line a client sends, on the client's thread, and returns
        /// the line sent back. An answer that throws ends that client's connection.
        /// </summary>
        public PipeTransport(string pipeName, Func<string, string> answer)
        {
            _name = pipeName;
            _answer = answer;
            // The first instance now, so that a client can connect when the constructor returns
            NamedPipeServerStream first = CreateInstance();
            _listener = new Thread(() => Listen(first)) { IsBackground = true, Name = "MCP pipe " + pipeName };
            _listener.Start();
        }

        private NamedPipeServerStream CreateInstance()
        {
#if NET
            if (!OperatingSystem.IsWindows())
            {
                // A Unix domain socket, which no other computer reaches: .NET refuses a client of another user
                return new NamedPipeServerStream(_name, PipeDirection.InOut, NamedPipeServerStream.MaxAllowedServerInstances,
                    PipeTransmissionMode.Byte, PipeOptions.Asynchronous | PipeOptions.CurrentUserOnly);
            }
#endif
            var security = new PipeSecurity();
            security.AddAccessRule(new PipeAccessRule(WindowsIdentity.GetCurrent().User, PipeAccessRights.FullControl, AccessControlType.Allow));
            // Not from another computer
            security.AddAccessRule(new PipeAccessRule(new SecurityIdentifier(WellKnownSidType.NetworkSid, null),
                PipeAccessRights.FullControl, AccessControlType.Deny));
#if NETFRAMEWORK
            return new NamedPipeServerStream(_name, PipeDirection.InOut, NamedPipeServerStream.MaxAllowedServerInstances,
                PipeTransmissionMode.Byte, PipeOptions.Asynchronous, 0, 0, security);
#else
            // .NET has no such constructor
            return NamedPipeServerStreamAcl.Create(_name, PipeDirection.InOut, NamedPipeServerStream.MaxAllowedServerInstances,
                PipeTransmissionMode.Byte, PipeOptions.Asynchronous, 0, 0, security);
#endif
        }

        // Waits for a client on each instance in turn; each connection gets a thread and the next
        // instance waits for the next client
        private void Listen(NamedPipeServerStream instance)
        {
            while (true)
            {
                bool connected = true;
                try
                {
                    instance.WaitForConnectionAsync(_stop.Token).Wait();
                }
                catch (AggregateException)
                {
                    // Dispose cancelled the wait, or the wait failed for its client: one of another user, which
                    // .NET refuses on Linux and macOS, or one that went before it was taken
                    connected = false;
                }
                lock (_lock)
                {
                    if (_stop.IsCancellationRequested)
                    {
                        instance.Dispose();
                        return;
                    }
                    if (connected)
                    {
                        _connections.Add(instance);
                    }
                }
                NamedPipeServerStream waited = instance;
                if (connected)
                {
                    new Thread(() => Serve(waited)) { IsBackground = true, Name = "MCP pipe client" }.Start();
                }
                try
                {
                    instance = CreateInstance();
                }
                catch (IOException)
                {
                    // The pipe cannot take another instance: the server stops taking clients
                    instance = null;
                }
                if (!connected)
                {
                    // Once the next instance is there: the socket file goes with the pipe's last instance
                    waited.Dispose();
                }
                if (instance == null)
                {
                    return;
                }
            }
        }

        private void Serve(NamedPipeServerStream connection)
        {
            try
            {
                var reader = new StreamReader(connection, Utf8, false);
                var writer = new StreamWriter(connection, Utf8);
                string line;
                while ((line = reader.ReadLine()) != null)
                {
                    writer.Write(_answer(line));
                    writer.Write('\n');
                    writer.Flush();
                }
            }
            catch (IOException)
            {
                // The client went, or Dispose closed the connection
            }
            catch (ObjectDisposedException)
            {
                // Dispose closed the connection
            }
            catch (Exception ex)
            {
                // An answer that failed ends this connection only; the client sees its end
                System.Diagnostics.Debug.WriteLine("MCP pipe: " + ex);
            }
            finally
            {
                lock (_lock)
                {
                    _connections.Remove(connection);
                }
                connection.Dispose();
            }
        }

        /// <summary>
        /// Stops taking clients and ends every connection; a client sees the end of its stream.
        /// </summary>
        public void Dispose()
        {
            List<NamedPipeServerStream> connections;
            lock (_lock)
            {
                if (_stop.IsCancellationRequested)
                {
                    return;
                }
                _stop.Cancel();
                connections = new List<NamedPipeServerStream>(_connections);
            }
            foreach (NamedPipeServerStream connection in connections)
            {
                connection.Dispose();
            }
            _listener.Join(TimeSpan.FromSeconds(5));
        }
    }
}
