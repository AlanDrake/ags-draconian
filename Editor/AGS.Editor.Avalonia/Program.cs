using System;
using System.IO;
using System.Linq;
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

        // AGSEditor [<Game.agf>]; AGSEditor --resave <Game.agf> (or /resave, as Script/compare_projects.py passes it)
        [STAThread]
        public static int Main(string[] args)
        {
            if (args.Any(IsResave))
            {
                return Resave(args.FirstOrDefault(arg => !IsResave(arg)), Console.Error);
            }
            return BuildAvaloniaApp().StartWithClassicDesktopLifetime(args);
        }

        private static bool IsResave(string arg)
        {
            return string.Equals(arg, "--resave", StringComparison.OrdinalIgnoreCase) || string.Equals(arg, "/resave", StringComparison.OrdinalIgnoreCase);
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
    }
}
