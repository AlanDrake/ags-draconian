using System;
using System.IO;
using System.Linq;
using System.Runtime.CompilerServices;
using System.Text;
using AGS.Editor.Build;
using AGS.Editor.ViewModels;
using AGS.Types;
using Avalonia;

namespace AGS.Editor
{
    public static class Program
    {
        /// <summary>
        /// The application on the system's windowing platform. The headless tests configure App
        /// themselves, without a platform.
        /// </summary>
        public static AppBuilder BuildAvaloniaApp()
        {
            return AppBuilder.Configure<App>().UsePlatformDetect().WithInterFont().LogToTrace();
        }

        // AGSEditor [<Game.agf>] [--tools-dir <folder>] [--mcp-server]; AGSEditor --resave <Game.agf> (or /resave, as
        // Script/compare_projects.py passes it); AGSEditor --compile <Game.agf> (or /compile, as Script/compare_builds.py
        // passes it): ProgramOptions. AGSEditor --mcp <project folder> (or /mcp): the MCP bridge, before anything that
        // loads Avalonia: Main references none of its types, so that its JIT loads none (MainProgram is not inlined)
        [STAThread]
        public static int Main(string[] args)
        {
            if (ProgramOptions.IsMcpBridge(args))
            {
                return RunMcpBridge(args);
            }
            return MainProgram(args);
        }

        /// <summary>
        /// AGSEditor --mcp &lt;project folder&gt;: the MCP server that a client starts, on the raw standard streams
        /// (StdioBridge), as the WinForms editor's AGSEditor.exe /mcp runs it: 0 at the end of the input, 2 without a
        /// project folder that holds a Game.agf. The environment variable AGS_MCP_BRIDGE_ASSEMBLIES names a file into
        /// which it writes the assemblies it loaded, at its end, for a test of its start.
        /// </summary>
        [MethodImpl(MethodImplOptions.NoInlining)]
        private static int RunMcpBridge(string[] args)
        {
            var encoding = new UTF8Encoding(false);
            using (Stream errorStream = Console.OpenStandardError())
            using (var error = new StreamWriter(errorStream, encoding) { AutoFlush = true, NewLine = "\n" })
            {
                string folder = args.Length > 1 ? args[1] : null;
                if (string.IsNullOrEmpty(folder) || !File.Exists(Path.Combine(folder, ProjectFormat.GAME_FILE_NAME)))
                {
                    error.WriteLine("Usage: AGSEditor --mcp <project folder>, the folder that holds the project's " +
                        ProjectFormat.GAME_FILE_NAME + (folder == null ? "." : "; " + folder + " has none."));
                    return 2;
                }
                using (Stream input = Console.OpenStandardInput())
                using (Stream output = Console.OpenStandardOutput())
                {
                    StdioBridge.Run(Path.GetFullPath(folder), input, output, error);
                }
                string assembliesFile = Environment.GetEnvironmentVariable("AGS_MCP_BRIDGE_ASSEMBLIES");
                if (!string.IsNullOrEmpty(assembliesFile))
                {
                    File.WriteAllLines(assembliesFile, AppDomain.CurrentDomain.GetAssemblies().Select(a => a.GetName().Name).OrderBy(n => n));
                }
                return 0;
            }
        }

        [MethodImpl(MethodImplOptions.NoInlining)]
        private static int MainProgram(string[] args)
        {
            ProgramOptions options = ProgramOptions.Parse(args);
            if (options.Resave)
            {
                return Resave(options.GameFile, Console.Error);
            }
            if (options.Compile)
            {
                return Compile(options.GameFile, options.ToolsDirectory, Console.Out);
            }
            return BuildAvaloniaApp().StartWithClassicDesktopLifetime(args);
        }

        /// <summary>
        /// Loads the project of the game file and saves it, without a window or a display: 0 when it was saved, else 1
        /// with the reason written to errors (a project of an older format is refused, as the window refuses it). The
        /// load's and the save's messages go to errors too, a question answered yes. The project's lock is taken for the
        /// run and given back.
        /// </summary>
        public static int Resave(string gameFile, TextWriter errors)
        {
            if (string.IsNullOrEmpty(gameFile))
            {
                errors.WriteLine("No game file to resave: AGSEditor --resave <Game.agf>");
                return 1;
            }
            try
            {
                using (OpenProject project = OpenProject.Load(gameFile))
                {
                    foreach (string message in project.LoadMessages)
                    {
                        errors.WriteLine(message);
                    }
                    if (project.Save(new TextUserMessages(errors)))
                    {
                        return 0;
                    }
                    errors.WriteLine("The project " + gameFile + " was not saved.");
                    return 1;
                }
            }
            catch (Exception ex)
            {
                // A file that cannot be read, or a project that the editor refuses (AGSEditorException)
                errors.WriteLine("The project " + gameFile + " was not saved: " + ex.Message);
                return 1;
            }
        }

        /// <summary>
        /// Loads the project of the game file and builds it as Build EXE does (ProjectBuild.Build with the tools of the
        /// folder given), without a window or a display, and writes as the WinForms editor's /compile does: each line
        /// after "AGS: " (StdConsoleWriter), what the load and the build told (a question answered yes), each of the
        /// build's messages (CompileMessage.AsString) and the same last line for a build with errors or with warnings;
        /// no progress, as the WinForms editor's busy dialog prints none. 0 when the game was built, 1 when the build has
        /// errors or did not run.
        /// </summary>
        public static int Compile(string gameFile, string toolsDirectory, TextWriter output)
        {
            var batch = new BatchWriter(output);
            if (string.IsNullOrEmpty(gameFile))
            {
                batch.WriteLine("No game file to compile: AGSEditor --compile <Game.agf>");
                return 1;
            }
            try
            {
                using (OpenProject project = OpenProject.Load(gameFile))
                {
                    foreach (string message in project.LoadMessages)
                    {
                        batch.WriteLine(message);
                    }
                    var user = new TextUserMessages(batch);
                    CompileMessages messages = BuildWithoutWindow(project, toolsDirectory, user);
                    foreach (CompileMessage message in messages)
                    {
                        batch.WriteLine(message.AsString);
                    }
                    // GUIController.ReportErrorsIfAppropriate in the batch mode
                    if (messages.HasErrors)
                    {
                        batch.WriteLine("The game compiled with errors. See the output window for details.");
                    }
                    else if (messages.HasErrorsOrWarnings)
                    {
                        batch.WriteLine("The game compiled with warnings. See the output window for more details.");
                    }
                    return messages.HasErrors ? 1 : 0;
                }
            }
            catch (Exception ex)
            {
                // A file that cannot be read, or a project that the editor refuses (AGSEditorException)
                batch.WriteLine("The project " + gameFile + " was not built: " + ex.Message);
                return 1;
            }
        }

        // Build EXE on this thread, the project's files the only scripts: no window, no open document
        private static CompileMessages BuildWithoutWindow(OpenProject project, string toolsDirectory, IUserMessages user)
        {
            string missing = ProgramBuildHost.MissingTools(toolsDirectory);
            if (missing != null)
            {
                return new CompileMessages(new CompileError(missing));
            }
            ProgramBuildHost.RegisterTargets(() => project.Game, () => toolsDirectory);
            var host = new ProgramBuildHost(project, new ScriptHeaders(project.Game), toolsDirectory, user,
                Enumerable.Empty<Room>, () => ProjectScripts.RefreshFromDisk(project.Game), () => project.Save(user),
                (title, work) => work(new SilentProgress(), System.Threading.CancellationToken.None));
            return ProjectBuild.Build(project.Game, project.Changes, host, false);
        }

        // Each line after the WinForms editor's prefix of the batch mode
        private sealed class BatchWriter : TextWriter
        {
            private const string PREFIX = "AGS: ";
            private readonly TextWriter _output;

            public BatchWriter(TextWriter output)
            {
                _output = output;
            }

            public override Encoding Encoding
            {
                get { return _output.Encoding; }
            }

            public override void WriteLine(string value)
            {
                _output.WriteLine(PREFIX + value);
                _output.Flush();
            }
        }

        // The batch build's progress, which nothing shows
        private sealed class SilentProgress : IWorkProgress
        {
            public int? Total { get; set; }

            public int? Current { get; set; }

            public string Message { get; set; }

            public bool AutoFormatProgress { get; set; }

            public void SetProgress(int current, string message)
            {
                Current = current;
                Message = message;
            }

            public void SetProgress(int total, int current, string message, bool autoFormatProgress)
            {
                Total = total;
                AutoFormatProgress = autoFormatProgress;
                SetProgress(current, message);
            }
        }
    }
}
