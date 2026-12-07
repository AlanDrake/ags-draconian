/* Adventure Game Studio Editor
 * Copyright (c) 2006-2010 Chris Jones
 * Use of this source must be strictly in accordance with the LICENSE.TXT file
 * that accompanies this source distribution.
 */
using System;
using System.Collections.Generic;
using System.IO;
using System.Windows.Forms;
using System.Linq;
using System.Reflection;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using System.Text;

namespace AGS.Editor
{
    static class Program
    {
        private static string[] _commandLineArgs;
        private static ApplicationController _application;
        private static int _exitCode = 0;

        public static void SetExitCode(int exit_code)
        {
            _exitCode = exit_code;
        }

        [STAThread]
        static int Main(string[] args)
        {
            // The MCP bridge, before anything that loads WinForms: Main itself references none of its
            // types, so that its JIT loads none (MainGui is not inlined)
            if (args.Length > 0 && args[0] == MCP_SWITCH)
            {
                return RunMcpBridge(args);
            }
            return MainGui(args);
        }

        private const string MCP_SWITCH = "/mcp";

        [MethodImpl(MethodImplOptions.NoInlining)]
        private static int MainGui(string[] args)
        {
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            RunApplication(args);
            return _exitCode;
        }

        /// <summary>
        /// AGSEditor.exe /mcp &lt;project folder&gt;: the MCP server that a client starts, on the raw
        /// standard streams (StdioBridge); 0 at the end of the input, 2 without a project folder that
        /// holds a Game.agf. It must reach nothing of the editor's start (the splash screen,
        /// ApplicationController, StdConsoleWriter), which writes to the standard output.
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
                    error.WriteLine("Usage: AGSEditor.exe " + MCP_SWITCH + " <project folder>, the folder that holds the project's " +
                        ProjectFormat.GAME_FILE_NAME + (folder == null ? "." : "; " + folder + " has none."));
                    return 2;
                }
                using (Stream input = Console.OpenStandardInput())
                using (Stream output = Console.OpenStandardOutput())
                {
                    StdioBridge.Run(Path.GetFullPath(folder), input, output, error);
                }
                // For a test of the bridge's start: the assemblies it loaded, one per line
                string assembliesFile = Environment.GetEnvironmentVariable("AGS_MCP_BRIDGE_ASSEMBLIES");
                if (!string.IsNullOrEmpty(assembliesFile))
                {
                    File.WriteAllLines(assembliesFile, AppDomain.CurrentDomain.GetAssemblies().Select(a => a.GetName().Name).OrderBy(n => n));
                }
                return 0;
            }
        }

        private static void RunApplication(string[] args)
        {
#if !DEBUG
            try
#endif
            {
                Application.SetUnhandledExceptionMode(UnhandledExceptionMode.CatchException);
                Application.ThreadException += Application_ThreadException;
                AppDomain.CurrentDomain.UnhandledException += CurrentDomain_UnhandledException;
                AppDomain.CurrentDomain.AssemblyResolve += CurrentDomain_AssemblyResolve;

                string filePath = System.Reflection.Assembly.GetExecutingAssembly().Location;
                Directory.SetCurrentDirectory(Path.GetDirectoryName(filePath));

                _commandLineArgs = args;
                SplashScreen splash = new SplashScreen();
                splash.Load += splash_Load;
                Application.Run(splash);

                // If Application Controller failed to init, then bail out early
                if (_application == null)
                {
                    Program.SetExitCode(1);
                    return;
                }

                // Need to re-add these because the end of Application.Run removes them
                Application.ThreadException += Application_ThreadException;
                AppDomain.CurrentDomain.UnhandledException += CurrentDomain_UnhandledException;

                _application.StartGUI();
            }
#if !DEBUG
            catch (Exception ex)
            {
                ApplicationController.ShowMessage("An unexpected error occurred. See below for details." + Environment.NewLine + ex.ToString(), "Application Error", MessageBoxIcon.Stop);
            }
#endif
        }

        private static void splash_Load(object sender, EventArgs e)
        {
            // The splash screen hasn't appeared yet, so we need to start
            // a timer to enable us to do our actual loading tasks once
            // it has done so.
            Timer timer = new Timer();
            timer.Interval = 40;
            timer.Tick += startupTimer_Tick;
            timer.Start();
        }

        private static void startupTimer_Tick(object sender, EventArgs e)
        {
            ((Timer)sender).Stop();
            ((Timer)sender).Dispose();

            // This line does all the work loading the app
            _application = new ApplicationController(_commandLineArgs);

            // Close the splash screen; control will return to
            // the RunApplication function where it will start
            // the main form.
            Application.OpenForms[0].Close();
        }

        private static void Application_ThreadException(object sender, System.Threading.ThreadExceptionEventArgs e)
        {
			HandleException(e.Exception);
        }

        private static void CurrentDomain_UnhandledException(object sender, UnhandledExceptionEventArgs e)
        {
            HandleException((Exception)e.ExceptionObject);
        }

        private static Assembly CurrentDomain_AssemblyResolve(object sender, ResolveEventArgs args)
        {
            AssemblyName assembly = new AssemblyName(args.Name);
            Assembly resolved = null;

            if (assembly.GetPublicKey() == null)
            {
                switch(assembly.Name)
                {
                    case "AGS.Controls":
                    case "AGS.Native":
                    case "AGS.Types":
                    case "AGS.Types.WinForms":
                        // UnsafeLoadFrom prevents the assembly being blocked
                        // by ZoneIdentifiers in NTFS alternate stream data
                        resolved = Assembly.UnsafeLoadFrom(assembly.Name + ".dll");
                        break;
                }
            }

            return resolved;
        }

		private static void HandleException(Exception ex)
		{
			if (_application != null)
			{
				_application.UnhandledErrorHandler(ex);
			}
			else
			{
                string error = ex.Message;
                try
                {
                    error = ex.ToString();
                }
                catch (SEHException sehException)
                {
                    error = string.Format("\nStack Trace SEHException: HResult Error Code: {0}, Exception: {1}",
                        sehException.ErrorCode, error);
                }
                ApplicationController.ShowMessage("An unexpected error occurred trying to start up the AGS Editor. Please consult the details below and post the error to the AGS Technical Forum.\n\n" + error, "Error", MessageBoxIcon.Stop);

                // Close the Splash Screen if it was open while the exception occured
                if (Application.OpenForms.Count > 0)
                {
                    Application.OpenForms[0].Close();
                }
            }
		}
    }
}
