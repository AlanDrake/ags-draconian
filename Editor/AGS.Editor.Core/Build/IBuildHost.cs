using AGS.Types;
using System;
using System.Collections.Generic;
using System.Threading;

namespace AGS.Editor.Build
{
    /// <summary>
    /// What a build (ProjectBuild) needs of the program that holds the project: its files and folders, its save,
    /// what its components and plugins do with the sources, and its progress display.
    /// </summary>
    public interface IBuildHost
    {
        /// <summary>
        /// The folder of agsbuild, the engine and the targets' files.
        /// </summary>
        string ToolsDirectory { get; }

        /// <summary>
        /// The rooms whose empty events the build's command links with the game's (the WinForms editor: its pane's
        /// room); the other rooms are linked in their files (PrepareSources).
        /// </summary>
        IEnumerable<Room> OpenRooms { get; }

        /// <summary>
        /// Where the build's questions and messages go: ObjectIDRepair's report, a file that cannot be written.
        /// </summary>
        IUserMessages UserMessages { get; }

        /// <summary>
        /// The scripts made current: a pane's text into its script, a file changed on disk read again.
        /// </summary>
        void RefreshScripts();

        /// <summary>
        /// The script's functions (Script.AutoCompleteData) made current, as IProjectFrontEnd.MakeScriptDataCurrent.
        /// </summary>
        void MakeScriptDataCurrent(Script script);

        /// <summary>
        /// The program's save, which the tools read; false: not saved.
        /// </summary>
        bool Save();

        /// <summary>
        /// What the program, its components and its plugins do with the sources after the core's own steps (the audio
        /// cache, the rooms' files) and before the checks: the WinForms editor raises PreCompileGame (the panes, the
        /// rooms' links, the lip sync data). A program without such components calls PrepareWithoutComponents. False:
        /// no build.
        /// </summary>
        bool PrepareSources(CompileMessages messages, bool forceRebuild);

        /// <summary>
        /// What the program's components and plugins check in the scripts after the core's checks
        /// (EventHandlerChecks.ForGame): the WinForms editor raises CheckGameScripts.
        /// </summary>
        void CheckScripts(CompileMessages messages);

        /// <summary>
        /// The headers that plugins add to every script.
        /// </summary>
        IList<Script> PluginScriptHeaders();

        /// <summary>
        /// Runs the work on another thread behind the program's progress display, which can cancel it, and returns
        /// when it ended.
        /// </summary>
        void RunWithProgress(string title, Action<IWorkProgress, CancellationToken> work);

        void SaveUserData();

        /// <summary>
        /// The file whose absence makes the target unavailable, as its last IsAvailable found it; null when it is not
        /// known.
        /// </summary>
        string MissingFileOf(IBuildTarget target);
    }
}
