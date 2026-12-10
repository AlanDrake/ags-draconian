using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Threading;
using AGS.Editor.Build;
using AGS.Types;

namespace AGS.Editor.ViewModels
{
    /// <summary>
    /// The program's side of a build (ProjectBuild's IBuildHost): the tools' folder (the program's own, or --tools-dir),
    /// the open rooms, the scripts' refresh and the save of the window's model or of the batch build, the core's rooms'
    /// pass for the sources (ProjectBuild.PrepareWithoutComponents; the program has no components), no script checks of
    /// its own, no plugins' headers; the progress display is the caller's.
    /// </summary>
    public sealed class ProgramBuildHost : IBuildHost
    {
        private readonly OpenProject _project;
        private readonly ScriptHeaders _headers;
        private readonly Func<IEnumerable<Room>> _openRooms;
        private readonly Action _refreshScripts;
        private readonly Func<bool> _save;
        private readonly Action<string, Action<IWorkProgress, CancellationToken>> _runWithProgress;

        public ProgramBuildHost(OpenProject project, ScriptHeaders headers, string toolsDirectory, IUserMessages userMessages,
            Func<IEnumerable<Room>> openRooms, Action refreshScripts, Func<bool> save,
            Action<string, Action<IWorkProgress, CancellationToken>> runWithProgress)
        {
            _project = project;
            _headers = headers;
            ToolsDirectory = toolsDirectory;
            UserMessages = userMessages;
            _openRooms = openRooms;
            _refreshScripts = refreshScripts;
            _save = save;
            _runWithProgress = runWithProgress;
        }

        public string ToolsDirectory { get; }

        public IEnumerable<Room> OpenRooms
        {
            get { return _openRooms().ToList(); }
        }

        public IUserMessages UserMessages { get; }

        public void RefreshScripts()
        {
            _refreshScripts();
        }

        // A module's script with the headers it imports, a room's without them, as the WinForms editor's
        public void MakeScriptDataCurrent(Script script)
        {
            bool module = _project.Game.ScriptsAndHeaders.GetScriptByFilename(script.FileName) == script;
            AutoComplete.ConstructCacheIfStale(script, module ? _headers.ImportedFor(script, null) : null);
        }

        public bool Save()
        {
            return _save();
        }

        public bool PrepareSources(CompileMessages messages, bool forceRebuild)
        {
            return ProjectBuild.PrepareWithoutComponents(_project.Game, OpenRooms, messages);
        }

        public void CheckScripts(CompileMessages messages)
        {
        }

        public IList<Script> PluginScriptHeaders()
        {
            return new List<Script>();
        }

        public void RunWithProgress(string title, Action<IWorkProgress, CancellationToken> work)
        {
            _runWithProgress(title, work);
        }

        public void SaveUserData()
        {
            _project.SaveUserData(UserMessages);
        }

        private static bool _registered;
        private static Func<Game> _siteGame = () => null;
        private static Func<string> _siteTools = () => AppContext.BaseDirectory;

        /// <summary>
        /// The build targets the program deploys (Data, the run layout, Linux, Web; Windows and Android stay with the
        /// WinForms editor), registered once per process over a site that reads the project and the tools' folder of the
        /// last call.
        /// </summary>
        public static void RegisterTargets(Func<Game> game, Func<string> toolsDirectory)
        {
            _siteGame = game;
            _siteTools = toolsDirectory;
            if (_registered)
            {
                return;
            }
            var site = new BuildSite(() => _siteGame(), () => _siteTools());
            BuildTargetsInfo.RegisterBuildTarget(new BuildTargetDataFile(site));
            BuildTargetsInfo.RegisterBuildTarget(new BuildTargetDebug(site));
            BuildTargetsInfo.RegisterBuildTarget(new BuildTargetLinux(site));
            BuildTargetsInfo.RegisterBuildTarget(new BuildTargetWeb(site));
            _registered = true;
        }

        /// <summary>
        /// The one error of a build whose tools' folder has no agsbuild; null when it has one.
        /// </summary>
        public static string MissingTools(string toolsDirectory)
        {
            string agsbuild = ToolFiles.FileName("agsbuild");
            if (File.Exists(Path.Combine(toolsDirectory, agsbuild)))
            {
                return null;
            }
            return "The game was not built: " + agsbuild + " is not in " + toolsDirectory +
                ". Start the editor with " + ProgramOptions.TOOLS_DIR + " <folder> naming the folder of the tools and the engine.";
        }
    }
}
