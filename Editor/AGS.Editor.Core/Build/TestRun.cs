using AGS.Types;
using System;
using System.Diagnostics;
using System.IO;

namespace AGS.Editor.Build
{
    /// <summary>
    /// The run of a game from the editor (Run, Run without the debugger): the engine of the tools' folder started on
    /// the run layout that ProjectBuild.BuildForRun made in _Debug.
    /// </summary>
    public static class TestRun
    {
        /// <summary>
        /// The arguments that start the engine on the run layout: --runfromide with the layout, its rooms folder, the
        /// project's folders, then the game's data file; extra first (--windowed, the debugger's).
        /// </summary>
        public static string Arguments(Game game, string extra)
        {
            string runDirectory = Path.Combine(game.DirectoryPath, ProjectFormat.DEBUG_OUTPUT_DIRECTORY);
            string gameDataPath = Path.Combine(runDirectory, GameFileNames.BaseGameFileName(game) + ".ags");
            // The run layout is the install folder (the config, the translations) and its rooms folder
            // the first data folder, so that a room file left in the project folder is never loaded;
            // the other data folders are where the project keeps what the run layout leaves out.
            // Command syntax is:
            //    --runfromide <INSTALLDIR> [OPT_PATH1:FILTER[,OPT_PATH2:FILTER[, ...]]]
            //
            // NOTE: OPT_PATHs and FILTERs must be encased in doublequotes, and separated by a single comma (no spaces).
            //
            string parameter = extra + " --runfromide" +
                " \"" + runDirectory + "\" " +
                "\"\\\"" + Path.Combine(runDirectory, ProjectFormat.DEBUG_ROOMS_DIRECTORY) + "\\\"\":\"\"" + "," +
                "\"\\\"" + game.DirectoryPath + "\\\"\":\"\"" + "," +
                "\"\\\"" + Path.Combine(game.DirectoryPath, ProjectFormat.FONT_FILES_DIRECTORY) + "\\\"\":\"\"" + "," +
                "\"\\\"" + ProjectFormat.AUDIO_CACHE_DIRECTORY + "\\\"\":\"audio\"" + "," +
                "\"\\\"" + ProjectFormat.SPEECH_DIRECTORY + "\\\"\":\"voice\"";

            // Explicit path to the file containing main game data,
            // this is to ensure that the engine won't try to scan other places
            parameter += " \"" + gameDataPath + "\"";
            return parameter;
        }

        /// <summary>
        /// Starts the engine of the tools' folder with Arguments; exited is called from another thread with the exit
        /// code. When the engine is missing or does not start, exited is called with -1 first, then the exception is
        /// thrown.
        /// </summary>
        public static Process Start(Game game, string toolsDirectory, string extra, Action<int> exited)
        {
            string engine = Path.Combine(toolsDirectory, ToolFiles.EngineFileName);
            var process = new Process();
            try
            {
                if (!File.Exists(engine))
                {
                    throw new FileNotFoundException("Game EXE '" + engine + "' has not been built. Use the Build EXE command and then try again.");
                }

                process.StartInfo.UseShellExecute = false;
                process.StartInfo.FileName = engine;
                process.StartInfo.Arguments = Arguments(game, extra);
                process.EnableRaisingEvents = true;
                process.Exited += (sender, e) => exited(process.ExitCode);
                process.Start();
            }
            catch (Exception)
            {
                process.Dispose();
                exited(-1);
                throw;
            }
            return process;
        }
    }
}
