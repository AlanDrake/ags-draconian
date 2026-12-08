using System;

namespace AGS.Editor.ViewModels
{
    /// <summary>
    /// What the main window shows: the title with the game's name, and a text where there is no
    /// project (none was named, or the one named was not opened). It owns the open project.
    /// </summary>
    public sealed class MainWindowViewModel : IDisposable
    {
        public const string NoProjectMessage = "No project is open. Start the editor with a game file: AGSEditor <Game.agf>";

        private MainWindowViewModel(OpenProject project, string message)
        {
            Project = project;
            Message = message;
            Title = project == null ? Types.Version.AGS_EDITOR_TITLE
                : project.Game.Settings.GameName + " - " + Types.Version.AGS_EDITOR_TITLE;
        }

        /// <summary>
        /// The open project, or null.
        /// </summary>
        public OpenProject Project { get; private set; }

        public string Title { get; private set; }

        /// <summary>
        /// Why there is no project; empty with one.
        /// </summary>
        public string Message { get; private set; }

        public bool HasMessage
        {
            get { return Message.Length > 0; }
        }

        /// <summary>
        /// The window's contents for the program's arguments: the project of the game file that the
        /// first one names, or the reason why it was not opened.
        /// </summary>
        public static MainWindowViewModel ForCommandLine(string[] args)
        {
            if (args == null || args.Length == 0)
            {
                return new MainWindowViewModel(null, NoProjectMessage);
            }

            try
            {
                return new MainWindowViewModel(OpenProject.Load(args[0]), string.Empty);
            }
            catch (Exception ex)
            {
                // A file that cannot be read, or a project that the editor refuses (AGSEditorException)
                return new MainWindowViewModel(null, "The project " + args[0] + " was not opened." +
                    Environment.NewLine + Environment.NewLine + ex.Message);
            }
        }

        public void Dispose()
        {
            if (Project != null)
            {
                Project.Dispose();
            }
        }
    }
}
