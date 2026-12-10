using AGS.Editor.Build;
using AGS.Editor.Components;
using AGS.Editor.Preferences;
using AGS.Editor.Utils;
using AGS.Types;
using AGS.Types.AutoComplete;
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Text;
using System.Windows.Forms;

namespace AGS.Editor
{
    public class Tasks
    {
        public delegate void TestGameFinishedHandler(int exitCode);
        public event TestGameFinishedHandler TestGameFinished;
        public delegate void GetFilesForInclusionInTemplateHandler(List<string> fileNames);
        public event GetFilesForInclusionInTemplateHandler GetFilesForInclusionInTemplate;
        // Fired when a new game directory has just been created from a template,
        // but before the game is loaded into AGS.
        public delegate void NewGameFilesExtractedHandler();
        public event NewGameFilesExtractedHandler NewGameFilesExtracted;

        private Process _testGameProcess = null;
        private bool _runningGameWithDebugger = false;

        public void CreateNewGameFromTemplate(string templateFileName, string newGameDirectory)
        {
            Directory.CreateDirectory(newGameDirectory);
            Directory.SetCurrentDirectory(newGameDirectory);
            ProjectPaths.EnsureStandardSubFoldersExist();
            Factory.NativeProxy.ExtractTemplateFiles(templateFileName);

            if (NewGameFilesExtracted != null)
            {
                NewGameFilesExtracted();
            }
        }

        /// <summary>
        /// Returns a collection of patterns used to find standard game project files.
        /// Uses game's last saved format version to distinguish different file sets.
        /// </summary>
        public string[] GetPatternsForStandardGameFiles(Game game, bool mediaResources)
        {
            string[] commonFiles = new string[]
            {
                AGSEditor.GAME_FILE_NAME,
                AGSEditor.SPRITE_FILE_NAME,
                "*.ico",
                "*.asc",
                "*.ash",
                "*.txt",
                "*.trs"
            };
            // A later pattern overrides an earlier one, so these come last: an include pattern
            // matches at any depth ("AudioCache/*" matches the build's _obj/AudioCache/*)
            string[] excludedFolders = new string[]
            {
                "!_Debug/*",
                "!Compiled/*",
                $"!{AGSEditor.BUILD_TEMP_DIRECTORY}/*"
            };

            string[] mediaRes;
            if (mediaResources)
            {
                mediaRes = new string[]
                {
                    $"{ProjectFormat.AUDIO_CACHE_DIRECTORY}/*",
                    $"{ProjectFormat.SPEECH_DIRECTORY}/*",
                    "preload.pcx",
                    "flic*.fl?",
                    "*.ogv"
                };
            }
            else
            {
                mediaRes = new string[0];
            }

            string[] roomFiles = null;
            if ((game.SavedXmlVersionIndex != null && game.SavedXmlVersionIndex >= ProjectFormat.AGS_4_0_0_XML_VERSION_INDEX_OPEN_ROOMS)
                || game.SavedXmlVersion >= new System.Version(ProjectFormat.FIRST_XML_VERSION_WITHOUT_INDEX))
            {
                roomFiles = new string[] {
                    "Rooms/*/data.xml",
                    "Rooms/*/*.png",
                    "Rooms/*/room*.asc"
                };
            }

            string[] fontFiles = null;
            if (game.SavedXmlVersionIndex != null && game.SavedXmlVersionIndex > 0 && game.SavedXmlVersionIndex < ProjectFormat.AGS_4_0_0_XML_VERSION_INDEX_FONT_SOURCES)
            {
                fontFiles = new string[]
                {
                    "*.ttf",
                    "*.wfn"
                };
            }
            else if ((game.SavedXmlVersionIndex != null && game.SavedXmlVersionIndex >= ProjectFormat.AGS_4_0_0_XML_VERSION_INDEX_FONT_SOURCES)
                || game.SavedXmlVersion >= new System.Version(ProjectFormat.FIRST_XML_VERSION_WITHOUT_INDEX))
            {
                fontFiles = new string[]
                {
                    $"{FontsComponent.FONT_FILES_DIRECTORY}/*.ttf",
                    $"{FontsComponent.FONT_FILES_DIRECTORY}/*.wfn"
                };
            }

            string[] dialogFiles = null;
            if (game.SavedXmlVersion >= new System.Version(ProjectFormat.AGS_4_0_0_XML_VERSION_OPEN_DIALOGS))
            {
                dialogFiles = new string[]
                {
                    $"{Dialog.DIALOG_FILES_DIRECTORY}/*.{Dialog.DIALOG_DATA_FILE_EXT}",
                    $"{Dialog.DIALOG_FILES_DIRECTORY}/*.{DialogScript.DIALOG_SCRIPT_FILE_EXT}"
                };
            }

            List<string> allFiles = new List<string>();
            allFiles.AddRange(commonFiles);
            if (mediaRes != null)
                allFiles.AddRange(mediaRes);
            if (roomFiles != null)
                allFiles.AddRange(roomFiles);
            if (fontFiles != null)
                allFiles.AddRange(fontFiles);
            if (dialogFiles != null)
                allFiles.AddRange(dialogFiles);
            allFiles.AddRange(excludedFolders);
            return allFiles.ToArray();
        }

        private void ConstructFileListUsingIncludeFile(List<string> filesToInclude, string fileDir, string includeFile)
        {
            using (Stream s = File.OpenRead(includeFile))
            {
                var patterns = 
                    IncludeUtils.CreatePatternList(s, IncludeUtils.MatchOption.CaseInsensitive);
                if (patterns.Length == 0)
                    return;

                string[] files = Utilities.GetDirectoryFileList(fileDir, "*.*", SearchOption.AllDirectories, relativePaths: true);
                if (files.Length == 0)
                    return;

                files = IncludeUtils.FilterItemList(files, patterns, IncludeUtils.MatchOption.CaseInsensitive);
                filesToInclude.AddRange(files);
            }
        }

        private void ConstructBasicFileListForTemplate(List<string> filesToInclude)
        {
            var patternStr = GetPatternsForStandardGameFiles(Factory.AGSEditor.CurrentGame, mediaResources: true);
            var patterns = IncludeUtils.CreatePatternList(patternStr, IncludeUtils.MatchOption.CaseInsensitive);
            string[] files = Utilities.GetDirectoryFileList(Factory.AGSEditor.CurrentGame.DirectoryPath, "*.*", SearchOption.AllDirectories, relativePaths: true);
            files = IncludeUtils.FilterItemList(files, patterns, IncludeUtils.MatchOption.CaseInsensitive);
            filesToInclude.AddRange(files);
        }

        // The files that plugins add to a game template, as full paths
        private List<string> GetPluginFilesForTemplate()
        {
            List<string> extraFiles = new List<string>();
            if (GetFilesForInclusionInTemplate != null)
            {
                GetFilesForInclusionInTemplate(extraFiles);
            }
            return extraFiles;
        }

        public void CreateTemplateFromCurrentGame(string templateFileName)
        {
            string projectDir = Factory.AGSEditor.CurrentGame.DirectoryPath;
            List<string> files = new List<string>();
            List<string> pluginFiles = new List<string>();

            string templateIncludeFile = Path.Combine(projectDir, AGSEditor.TEMPLATE_INCLUDE_FILE);
            if (File.Exists(templateIncludeFile))
            {
                ConstructFileListUsingIncludeFile(files, projectDir, templateIncludeFile);
            }
            else
            {
                ConstructBasicFileListForTemplate(files);
                pluginFiles = GetPluginFilesForTemplate();
            }

            List<KeyValuePair<string, string>> assets = MakeTemplateAssets(projectDir, files);
            // A plugin's file is stored at the top of the template, under its own name
            foreach (string pluginFile in pluginFiles)
            {
                string name = Path.GetFileName(pluginFile);
                string source = Path.GetFullPath(Path.Combine(projectDir, pluginFile));
                KeyValuePair<string, string> same = assets.FirstOrDefault(a => string.Equals(a.Key, name, StringComparison.OrdinalIgnoreCase));
                if (same.Key == null)
                {
                    assets.Add(new KeyValuePair<string, string>(name, source));
                }
                else if (!string.Equals(Path.GetFullPath(same.Value), source, StringComparison.OrdinalIgnoreCase))
                {
                    throw new AGSEditorException("A plugin adds the file " + source + " to the template, but the template has a file named " + name + " already: " + same.Value);
                }
            }

            CreateTemplateFile(templateFileName, assets);
        }

        /// <summary>
        /// Packs the files of the current game's project, given as paths relative to the project's folder,
        /// into a template file, under those paths. Throws an AGSEditorException if the template was not made.
        /// </summary>
        public static void CreateTemplateFile(string templateFileName, string[] fileList)
        {
            CreateTemplateFile(templateFileName, MakeTemplateAssets(Factory.AGSEditor.CurrentGame.DirectoryPath, fileList));
        }

        // The assets for files given as paths relative to the project's folder: stored under those paths, with '/'
        private static List<KeyValuePair<string, string>> MakeTemplateAssets(string projectDir, IEnumerable<string> relativeFiles)
        {
            return relativeFiles
                .Select(f => new KeyValuePair<string, string>(f.Replace('\\', '/'), Path.Combine(projectDir, f)))
                .ToList();
        }

        private static void CreateTemplateFile(string templateFileName, IEnumerable<KeyValuePair<string, string>> assets)
        {
            string projectDir = Factory.AGSEditor.CurrentGame.DirectoryPath;
            CompileMessages messages = TemplatePackage.Pack(Factory.AGSEditor.EditorDirectory,
                Path.Combine(projectDir, templateFileName), assets,
                Path.Combine(projectDir, AGSEditor.BUILD_TEMP_DIRECTORY, "template"));
            if (messages.HasErrors)
            {
                throw new AGSEditorException(string.Join(Environment.NewLine, messages.Errors.Select(e => e.Message)));
            }
        }

        /// <summary>
        /// Loads the game project and upgrades it if its format is older. With upgradeWithoutWizard
        /// the upgrade runs every task that applies with the choices the wizard offers by default,
        /// makes no backup and fails when a task fails (UpgradeGameManager.UpgradeWithoutWizard).
        /// A batch operation (console mode) leaves the recent games list as it is.
        /// </summary>
        public bool LoadGameFromDisk(string gameToLoad, bool upgradeWithoutWizard)
        {
            bool needToSave = false;
            string gameDirectory = Path.GetDirectoryName(gameToLoad);

            CompileMessages errors = new CompileMessages();

            Directory.SetCurrentDirectory(gameDirectory);
            Factory.NativeProxy.NewWorkingDirSet(gameDirectory);
            Game game = Factory.AGSEditor.CurrentGame;

            if (game == null)
                return false;

            if (!ProjectFile.Load(gameToLoad, game, new ProjectLoadHost(upgradeWithoutWizard), errors, out needToSave))
                return false;

            // WARNING: this is where the "global" Factory.AGSEditor.CurrentGame is set;
            // any tasks and events that expect to reference it must be called after!
            Factory.AGSEditor.RefreshEditorAfterGameLoad(game, errors);
            if (needToSave)
            {
                Factory.AGSEditor.SaveGameFiles();
            }

            Factory.AGSEditor.ReportGameLoad(errors);
            return true;
        }

        /// <summary>
        /// The editor's side of a project load (ProjectFile.Load): the events of the components, the
        /// upgrade (UpgradeGameManager), the native sprite file, the recent games and the messages.
        /// </summary>
        private class ProjectLoadHost : IProjectLoadHost
        {
            private readonly bool _upgradeWithoutWizard;

            public ProjectLoadHost(bool upgradeWithoutWizard)
            {
                _upgradeWithoutWizard = upgradeWithoutWizard;
            }

            public void ShowMessage(string message, MessageBoxIconType icon)
            {
                Factory.GUIController.ShowMessage(message, icon);
            }

            public bool Confirm(string message, MessageBoxIconType icon)
            {
                return Factory.GUIController.Confirm(message, icon);
            }

            public void UserDataLoaded(System.Xml.XmlNode rootNode)
            {
                Factory.Events.OnLoadedUserData(rootNode);
            }

            public void GameFileLoaded(System.Xml.XmlNode rootNode)
            {
                Factory.Events.OnGameLoad(rootNode);
            }

            public bool UpgradeGame(Game game, CompileMessages errors, out bool forceSave)
            {
                forceSave = false;
                // Run game upgrade process if necessary
                UpgradeGameManager.UpgradeGameResult result;
                bool upgraded = _upgradeWithoutWizard ?
                    UpgradeGameManager.UpgradeWithoutWizard(game, errors, out result) :
                    UpgradeGameManager.UpgradeWithWizard(game, errors, out result);
                if (!upgraded)
                    return false;
                forceSave = result.ForceSaveProject;
                return true;
            }

            public void LoadSpriteFile(Game game, CompileMessages errors)
            {
                InitSpritesAfterGameLoad(game, errors);
            }

            public void GameLoaded(Game game)
            {
                // Process after game load operations
                if (!StdConsoleWriter.IsEnabled)
                {
                    RecentGame recentGame = new RecentGame(game.Settings.GameName, game.DirectoryPath);
                    if (Factory.AGSEditor.Settings.RecentGames.Contains(recentGame))
                    {
                        Factory.AGSEditor.Settings.RecentGames.Remove(recentGame);
                    }
                    Factory.AGSEditor.Settings.RecentGames.Insert(0, recentGame);
                }

                Factory.Events.OnGamePostLoad(game);
            }
        }

        /// <summary>
        /// Initializes sprite file after loading a new game.
        /// Tests if the file exists and suggests to recreate if one is missing.
        /// </summary>
        private static void InitSpritesAfterGameLoad(Game game, CompileMessages errors)
        {
            // TODO: could not quickly find a more suitable place for this update...
            // we might do this somewhere in SpriteManagerComponent, for example, but then
            // there's a chance that spritefile will be recreated twice on game import.
            // ...revise this later
            bool colorDepth16bitFixed = false;
            if (game.Settings.ColorDepth == GameColorDepth.HighColor)
            {
                Factory.GUIController.ShowMessage("16-bit games are no longer supported by this version of AGS. Your game will be changed to a 32-bit game.\nAll the sprites and room backgrounds will be converted to match the new color depth.", MessageBoxIconType.Warning);
                // NOTE: sprite reimport from sources below will be using this new color depth
                game.Settings.ColorDepth = GameColorDepth.TrueColor;
                colorDepth16bitFixed = true;
            }

            // Load the sprite file
            bool isNewSpriteFile = false;
            bool isSpriteFileRecreated = false;
            if (!File.Exists(Path.Combine(game.DirectoryPath, AGSEditor.SPRITE_FILE_NAME)))
            {
                if (Factory.GUIController.ShowQuestion(string.Format("Spriteset file ({0}) was not found. Would you like to try reimport sprites from their sources? Otherwise, we'll generate an empty spritefile.\nNOTE: you may always try reimporting sprites later using respective menu commands.", AGSEditor.SPRITE_FILE_NAME), MessageBoxIcon.Warning)
                    == DialogResult.Yes)
                {
                    RecreateSpriteFileFromSources();
                    isSpriteFileRecreated = true;
                }
                else
                {
                    CreateNewSpriteFile();
                    isNewSpriteFile = true;
                }
            }

            if (colorDepth16bitFixed && !isNewSpriteFile && !isSpriteFileRecreated)
            {
                RecreateSpriteFileWithNewGameColorDepth();
            }

            try
            {
                Factory.NativeProxy.LoadNewSpriteFile();
            }
            catch (Exception e)
            {
                errors.Add(new CompileError(e.Message));
                if (!isNewSpriteFile)
                {
                    CreateNewSpriteFile();
                }
            }
        }

        public static void CreateNewSpriteFile()
        {
            string tempFilename = Path.GetTempFileName();
            SpriteTools.WriteDummySpriteFile(tempFilename);
            Factory.NativeProxy.ReplaceSpriteFile(tempFilename, string.Empty);
            File.Delete(tempFilename);
        }

        private class WriteSpriteFileArgs
        {
            public string DestFilename;
            public string DestIndexFilename;
            public string SrcSetFilename;
            public string SrcIndexFilename;

            public WriteSpriteFileArgs(string destFilename, string destIndexFilename, string srcSetFilename, string srcIndexFilename)
            {
                DestFilename = destFilename;
                DestIndexFilename = destIndexFilename;
                SrcSetFilename = srcSetFilename;
                SrcIndexFilename = srcIndexFilename;
            }
        }

        private delegate void WriteSpriteFileWithProgress(string destFilename, string destIndexFilename,
            string srcSetFilename, string srcIndexFilename, IWorkProgress progress);

        private static void RecreateSpriteFile(WriteSpriteFileWithProgress taskProc)
        {
            string tempFilename, tempIndexFilename;
            try
            {
                tempFilename = Path.GetTempFileName();
                tempIndexFilename = Path.GetTempFileName();
                var args = new WriteSpriteFileArgs(tempFilename, tempIndexFilename, AGSEditor.SPRITE_FILE_NAME, AGSEditor.SPRITE_INDEX_FILE_NAME);
                BusyDialog.Show("Please wait while the sprite file is recreated...",
                    new BusyDialog.ProcessingHandler(
                        (IWorkProgress progress, object o) => {
                            WriteSpriteFileArgs writeArgs = (WriteSpriteFileArgs)o;
                            taskProc(writeArgs.DestFilename, writeArgs.DestIndexFilename, writeArgs.SrcSetFilename, writeArgs.SrcIndexFilename, progress);
                            return null;
                        }),
                    args);
            }
            catch (Exception e)
            {
                Factory.GUIController.ShowError("The recreation of a sprite file was interrupted by error.\nNO CHANGES were applied to your game.", e, MessageBoxIcon.Error);
                return;
            }

            Factory.NativeProxy.ReplaceSpriteFile(tempFilename, tempIndexFilename);
            File.Delete(tempFilename);
            File.Delete(tempIndexFilename);

            Factory.Events.OnSpritesImported(null);
        }

        public static void RecreateSpriteFileFromSources()
        {
            RecreateSpriteFile(SpriteTools.WriteSpriteFileFromSources);
        }

        public static void RecreateSpriteFileWithNewGameColorDepth()
        {
            RecreateSpriteFile(SpriteTools.WriteSpriteFileWithNewGameColorDepth);
        }

        public static void ExportSprites(SpriteFolder folder, SpriteTools.ExportSpritesOptions options)
        {
            try
            {
                BusyDialog.Show("Please wait while the sprites are exported...",
                    new BusyDialog.ProcessingHandler(
                        (IWorkProgress progress, object o) => { SpriteTools.ExportSprites(folder, options, progress); return null; }), null);
            }
            catch (Exception ex)
            {
                String message = String.Format("There was an error during the export. The error message was: '{0}'", ex.Message);
                Factory.GUIController.ShowMessage(message, MessageBoxIcon.Warning);
            }
        }

        public static void ExportSprites(SpriteTools.ExportSpritesOptions options)
        {
            ExportSprites(Factory.AGSEditor.CurrentGame.RootSpriteFolder, options);
        }

        /// <summary>
        /// Fills the gaps in the IDs of the game's object lists and renumbers duplicate IDs
        /// (ObjectIDRepair.FillGapsAndRenumberDuplicates), and shows the user the fillers it added.
        /// </summary>
        public void HandleObjectIDErrors(Game game)
        {
            string fillersReport = ObjectIDRepair.FillGapsAndRenumberDuplicates(game);
            if (fillersReport != null)
            {
                Factory.GUIController.ShowMessage(fillersReport, MessageBoxIcon.Warning);
            }
        }

        /// <summary>
        /// Remaps all color properties in game from old color depth to a new color depth;
        /// for example: from palette mode to 32-bit mode, or other way.
        /// </summary>
        public static void RemapColorPropertiesOnDepthChange(Game game, GameColorDepth oldColorDepth)
        {
            GameColors.RemapColorProperties(game, GameColors.ToGameDepth(game, oldColorDepth));
        }

        public void RunGameSetup()
        {
            RunGameEXE("--setup", false);
        }

        /// <summary>
        /// Starts the engine of the editor's folder on the run layout that AGSEditor.BuildGameForRun
        /// made in _Debug, in the project folder.
        /// </summary>
        public void TestGame(bool withDebugger)
        {
            string exePath = Path.Combine(Factory.AGSEditor.EditorDirectory, AGSEditor.ENGINE_EXE_FILE_NAME);
            string runDirectory = Path.Combine(Factory.AGSEditor.GameDirectory, AGSEditor.DEBUG_OUTPUT_DIRECTORY);
            string gameDataPath = Path.Combine(runDirectory, Factory.AGSEditor.BaseGameFileName + ".ags");
            string parameter = string.Empty;
                        
            if (withDebugger)
            {
                string logDebugger = Factory.ComponentController.FindComponent<DebugLogComponent>()?.GetCmdLineLogGroupsAndLevels();
                // debugger connection params
                parameter = logDebugger + " --enabledebugger " + Factory.AGSEditor.Debugger.InstanceIdentifier;
            }
            else if (Factory.AGSEditor.Settings.TestGameWindowStyle == TestGameWindowStyle.Windowed)
            {
                parameter = "--windowed";
            }
            else if (Factory.AGSEditor.Settings.TestGameWindowStyle == TestGameWindowStyle.FullScreen)
            {
                parameter = "--fullscreen";
            }
            _runningGameWithDebugger = withDebugger;
            // The run layout is the install folder (the config, the translations) and its rooms folder
            // the first data folder, so that a room file left in the project folder is never loaded;
            // the other data folders are where the project keeps what the run layout leaves out.
            // Command syntax is:
            //    --runfromide <INSTALLDIR> [OPT_PATH1:FILTER[,OPT_PATH2:FILTER[, ...]]]
            //
            // NOTE: OPT_PATHs and FILTERs must be encased in doublequotes, and separated by a single comma (no spaces).
            //
            parameter += " --runfromide" +
                " \"" + runDirectory + "\" " +
                "\"\\\"" + Path.Combine(runDirectory, AGSEditor.DEBUG_ROOMS_DIRECTORY) + "\\\"\":\"\"" + "," +
                "\"\\\"" + Factory.AGSEditor.GameDirectory + "\\\"\":\"\"" + "," +
                "\"\\\"" + Path.Combine(Factory.AGSEditor.GameDirectory, FontsComponent.FONT_FILES_DIRECTORY) + "\\\"\":\"\"" + "," +
                "\"\\\"" + ProjectFormat.AUDIO_CACHE_DIRECTORY + "\\\"\":\"audio\"" + "," +
                "\"\\\"" + ProjectFormat.SPEECH_DIRECTORY + "\\\"\":\"voice\"";

            // Explicit path to the file containing main game data,
            // this is to ensure that the engine won't try to scan other places
            parameter += " \"" + gameDataPath + "\"";

            Factory.GUIController.ClearEngineLogMessages();

            RunEXEFile(exePath, parameter, true);

            if (withDebugger)
            {
                Factory.AGSEditor.Debugger.InitializeEngine(Factory.AGSEditor.CurrentGame, Factory.GUIController.TopLevelWindowHandle);
            }

        }

        private void RunGameEXE(string parameter, bool raiseEventOnExit)
        {
            string gameDirectory = Directory.GetCurrentDirectory();
            try
            {
                string exeName = Factory.AGSEditor.BaseGameFileName + ".exe";
                string exeDir = Path.Combine(AGSEditor.OUTPUT_DIRECTORY, BuildTargetWindows.WINDOWS_DIRECTORY);
                Directory.CreateDirectory(exeDir); // creates Windows directory if it does not exist
                Directory.SetCurrentDirectory(exeDir); // change into Windows directory to run setup

                RunEXEFile(exeName, parameter, raiseEventOnExit);
            }
            finally
            {
                Directory.SetCurrentDirectory(gameDirectory);
            }
        }

        private void RunEXEFile(string exeName, string parameter, bool raiseEventOnExit)
        {
            try
            {
                if (!File.Exists(exeName))
                {
                    throw new FileNotFoundException("Game EXE '" + exeName + "' has not been built. Use the Build EXE command and then try again.");
                }

                _testGameProcess = new Process();
                _testGameProcess.StartInfo.UseShellExecute = false;
                _testGameProcess.StartInfo.FileName = exeName;
                _testGameProcess.StartInfo.Arguments = parameter;
                if (raiseEventOnExit)
                {
                    _testGameProcess.EnableRaisingEvents = true;
                    _testGameProcess.Exited += _testGameProcess_Exited;
                }
                _testGameProcess.Start();
            }
            catch (Exception ex)
            {
                if (raiseEventOnExit)
                {
                    _testGameProcess_Exited(null, null);
                }
                throw ex;
            }
        }

        private void _testGameProcess_Exited(object sender, EventArgs e)
        {
            if (_runningGameWithDebugger)
            {
                Factory.AGSEditor.Debugger.EngineHasExited();
                _runningGameWithDebugger = false;
            }

            if (TestGameFinished != null)
            {
                int exitCode = -1;
                try
                {
                    // the ExitCode property will throw an exception
                    // if the process didn't start, in which case
                    // we use -1 as the exit code
                    exitCode = _testGameProcess.ExitCode;
                }
                catch (InvalidOperationException) { }

                TestGameFinished(exitCode);
            }

            _testGameProcess = null;
        }

        /// <summary>
        /// FunctionLocation tells the location of a script function in script.
        /// </summary>
        public struct FunctionLocation
        {
            public string Name;
            public string ScriptName;
            public int LineNumber;
            private static FunctionLocation _empty = new FunctionLocation();

            public static FunctionLocation Empty { get { return _empty; } }

            public FunctionLocation(string name, string scriptName, int lineNumber)
            {
                Name = name;
                ScriptName = scriptName;
                LineNumber = lineNumber;
            }
        }

        /// <summary>
        /// Scans corresponding script module looking for the event functions.
        /// Creates a dictionary of FunctionLocations with event names as keys: the function linked to
        /// an event, or the default name of an empty one (GameObjectEvents.DefaultHandlerName) when
        /// functionPrefix is not null.
        /// Returns null on any error.
        /// </summary>
        public Dictionary<string, FunctionLocation> FindEventHandlersForObject(string functionPrefix,
            Dictionary<string, GameObjectEvent> events, Dictionary<string, string> eventHandlers,
            string scriptModule, ScriptAutoCompleteData autoCompleteData = null)
        {
            if (string.IsNullOrEmpty(scriptModule))
                return null;

            // We generate default function names for those interactions that *DO NOT* have a function linked.
            var lookupFunctionNames = eventHandlers.ToDictionary(f => f.Key,
                // Get or generate expected function name
                f => !string.IsNullOrEmpty(f.Value) ? f.Value :
                    (events.ContainsKey(f.Key) ? GameObjectEvents.DefaultHandlerName(functionPrefix, events[f.Key].Suffix) : null) ?? string.Empty);
            if (autoCompleteData != null)
                return FindEventHandlers(scriptModule, autoCompleteData, lookupFunctionNames);
            else
                return FindEventHandlers(scriptModule, lookupFunctionNames);
        }

        /// <summary>
        /// Scans the script module looking for the list of functions.
        /// Creates a dictionary of FunctionLocations with event names as keys.
        /// Returns null on any error.
        /// <returns></returns>
        public Dictionary<string, FunctionLocation> FindEventHandlers(string scriptName, Dictionary<string, string> functionNames)
        {
            Script script = Factory.AGSEditor.CurrentGame.ScriptsAndHeaders.GetScriptByFilename(scriptName);
            if (script == null || script.AutoCompleteData == null || !script.AutoCompleteData.Populated)
                return null;

            return FindEventHandlers(scriptName, script.AutoCompleteData, functionNames);
        }

        public Dictionary<string, FunctionLocation> FindEventHandlers(string scriptName, ScriptAutoCompleteData scriptData, Dictionary<string, string> functionNames)
        {
            // FIXME: cannot get function line from ScriptToken.StartsAtCharacterIndex here
            // need to either add this to autocomplete, or rescan the file... which is going to be a lot of extra work
            var foundLoc = new Dictionary<string, FunctionLocation>();
            foreach (var fn in functionNames)
            {
                var func = scriptData.FindFunction(fn.Value);
                if (func != null)
                {
                    foundLoc.Add(fn.Key, new FunctionLocation(fn.Value, scriptName, 0));
                }
            }
            return foundLoc;
        }

        /// <summary>
        /// Scans the script of the object's event handlers (GameObjectEvents.HandlerScriptFile) for the
        /// functions of its events. Reports if a linked function is missing, or if a present function
        /// looks like a event handler, but is not linked to any interaction event. The names are for the
        /// messages: objScriptName may be a stand-in for an object without a name; roomNumber is -1 for
        /// an object of the game; objectContext, the GUI of a control, or null. scriptData: the room's
        /// script for an object of a room, null for one of the game, whose script is found by its name.
        /// </summary>
        public void ScanAndReportMissingEventHandlers(object obj,
            string objectFriendlyName, string objectTypeName, string objScriptName, int objid, int roomNumber, string objectContext,
            ScriptAutoCompleteData scriptData, CompileMessages errors)
        {
            bool isRoom = obj is Room;
            string scriptModule = GameObjectEvents.HandlerScriptFile(obj);
            var events = GameObjectEvents.GetEvents(obj);
            var eventHandlers = GameObjectEvents.GetScriptFunctions(obj);
            var funcs = FindEventHandlersForObject(GameObjectEvents.HandlerPrefix(obj), events, eventHandlers, scriptModule, scriptData);
            if (funcs == null || funcs.Count == 0)
                return;

            TestAndReportMissingEventHandlers(objectFriendlyName, objectTypeName, isRoom ? null : objScriptName, objid, roomNumber,
                objectContext, eventHandlers, scriptModule, funcs, errors);
        }

        /// <summary>
        /// Tests a found list of functions matching given events list.
        /// Reports if a linked function is missing, or if a present function looks like
        /// a event handler, but is not linked to any interaction event.
        /// </summary>
        private void TestAndReportMissingEventHandlers(string objectFriendlyName,
            string objTypeName, string objScriptName, int objid, int roomNumber, string objectContext,
            Dictionary<string, string> eventHandlers, string scriptModule,
            Dictionary<string, FunctionLocation> funcs, CompileMessages errors)
        {
            foreach (var evt in eventHandlers)
            {
                bool has_interaction = !string.IsNullOrEmpty(evt.Value);
                bool has_function = funcs.ContainsKey(evt.Key);
                string eventName = evt.Key; // event's name
                string linkedFunctionName = evt.Value; // which function name is linked to this event
                var func = has_function ? funcs[evt.Key] : FunctionLocation.Empty; // which function is actually found in script

                // If we have an assigned interaction function, but the function is not found - report a missing warning
                if (has_interaction && !has_function)
                {
                    if (roomNumber >= 0)
                    {
                        if (objScriptName == null)
                            errors.Add(new CompileWarningWithGameObject($"Room {roomNumber}'s event {eventName} function \"{linkedFunctionName}\" not found in script {scriptModule}.",
                                roomNumber, objTypeName, objScriptName, true));
                        else
                            errors.Add(new CompileWarningWithGameObject($"Room {roomNumber}: {objectFriendlyName} ({objid}) {objScriptName}'s event {eventName} function \"{linkedFunctionName}\" not found in script {scriptModule}.",
                                roomNumber, objTypeName, objScriptName, true));
                    }
                    else
                    {
                        if (string.IsNullOrEmpty(objectContext))
                            errors.Add(new CompileWarningWithGameObject($"{objectFriendlyName} ({objid}) {objScriptName}'s event {eventName} function \"{linkedFunctionName}\" not found in script {scriptModule}.",
                                objTypeName, objScriptName, true));
                        else
                            errors.Add(new CompileWarningWithGameObject($"{objectContext}: {objectFriendlyName} ({objid}) {objScriptName}'s event {eventName} function \"{linkedFunctionName}\" not found in script {scriptModule}.",
                                objTypeName, objScriptName, true));
                    }
                }
                // If we don't have an assignment, but has a similar function - report a possible unlinked function.
                // A build links such a function first (EventLinks); this is reached by the scan of a room's save
                // outside a build, and at a build by a room whose data.xml could not be written.
                else if (!has_interaction && has_function)
                {
                    // ...but first test if this function may accidentally be linked to another event by user's decision
                    var allLinkedFunctions = eventHandlers.Select(e => e.Value);
                    if (!allLinkedFunctions.Contains(func.Name))
                    {
                        if (roomNumber >= 0 && objScriptName == null)
                            errors.Add(new CompileWarningWithGameObject($"Function \"{func.Name}\" looks like an event handler, but is not linked on Room {roomNumber}'s Event pane",
                                objTypeName, objScriptName, func.ScriptName, func.Name, func.LineNumber));
                        else
                            errors.Add(new CompileWarningWithGameObject($"Function \"{func.Name}\" looks like an event handler, but is not linked on {objectFriendlyName} ({objid}) {objScriptName}'s Event pane",
                                objTypeName, objScriptName, func.ScriptName, func.Name, func.LineNumber));
                    }
                }
            }
        }

        /// <summary>
        /// Converts all separate game files which may contain text from one encoding
        /// to another. This is done by loading and resaving them, and may take time
        /// depending on the size of the project.
        /// </summary>
        /// <param name="oldEnc"></param>
        /// <param name="newEnc"></param>
        /// <param name="progress"></param>
        public void ConvertAllGameTexts(Encoding oldEnc, Encoding newEnc, IWorkProgress progress)
        {
            // TODO: have these messages passed into the function, and used in outer code
            CompileMessages messages = new CompileMessages();
            GameTextEncodingChangedArgs evArgs = new GameTextEncodingChangedArgs(Factory.AGSEditor.CurrentGame, oldEnc, progress, messages);
            Factory.Events.OnGameTextEncodingChanged(evArgs);

            // Save game with a new encoding
            // TODO: implement passing IWorkProgress and CompileMessages into SaveGameFiles, and counting progress there
            progress.SetProgress(0, 0, "Saving game files...", false);
            if (Factory.GUIController.InvokeRequired)
            {
                Factory.GUIController.Invoke(new Func<bool>(Factory.AGSEditor.SaveGameFiles));
            }
            else
            {
                Factory.AGSEditor.SaveGameFiles();
            }
        }

        /// <summary>
        /// Converts all separate game files which may contain text from one encoding
        /// to another. This is done by loading and resaving them, and may take time
        /// depending on the size of the project.
        /// This variant of the operation does not save game itself, only separate
        /// components such as scripts.
        /// </summary>
        /// <param name="game"></param>
        /// <param name="oldEnc"></param>
        /// <param name="progress"></param>
        public void ConvertAllGameTextsNoSaveGame(Game game, Encoding oldEnc, IWorkProgress progress, CompileMessages messages)
        {
            GameTextEncodingChangedArgs evArgs = new GameTextEncodingChangedArgs(game, oldEnc, progress, messages);
            Factory.Events.OnGameTextEncodingChanged(evArgs);
        }

        /// <summary>
        /// Resizes all GUI from one game resolution to another.
        /// </summary>
        public void ResizeAllGUIs(System.Drawing.Size oldResolution, System.Drawing.Size newResolution)
        {
            int oldWidth = oldResolution.Width;
            int oldHeight = oldResolution.Height;
            int newWidth = newResolution.Width;
            int newHeight = newResolution.Height;

            foreach (GUI gui in Factory.AGSEditor.CurrentGame.RootGUIFolder.AllItemsFlat)
            {
                NormalGUI theGui = gui as NormalGUI;
                if (theGui != null)
                {
                    theGui.Width = Math.Max((theGui.Width * newWidth) / oldWidth, 1);
                    theGui.Height = Math.Max((theGui.Height * newHeight) / oldHeight, 1);
                    theGui.Left = (theGui.Left * newWidth) / oldWidth;
                    theGui.Top = (theGui.Top * newHeight) / oldHeight;

                    foreach (GUIControl control in theGui.Controls)
                    {
                        control.Width = Math.Max((control.Width * newWidth) / oldWidth, 1);
                        control.Height = Math.Max((control.Height * newHeight) / oldHeight, 1);
                        control.Left = (control.Left * newWidth) / oldWidth;
                        control.Top = (control.Top * newHeight) / oldHeight;
                    }
                }
            }
        }

        private void ApplyCustomPropertySchemaChanges(List<CustomProperties> allProps, List<CustomPropertyDefChange> schemaChanges)
        {
            if (allProps.Count == 0 || schemaChanges.Count == 0)
                return;

            foreach (var props in allProps)
            {
                if (props.PropertyValues.Count == 0)
                    continue;

                foreach (var change in schemaChanges)
                {
                    if (change.Type == CustomPropertyDefChangeType.Remove)
                    {
                        props.PropertyValues.Remove(change.OriginalName);
                    }
                    else if (change.Type == CustomPropertyDefChangeType.Edit &&
                        change.NewName.ToLowerInvariant() != change.OriginalName.ToLowerInvariant())
                    {
                        if (props.PropertyValues.ContainsKey(change.OriginalName))
                        {
                            var oldProp = props.PropertyValues[change.OriginalName];
                            props.PropertyValues.Remove(change.OriginalName);
                            oldProp.Name = change.NewName;
                            props.PropertyValues.Add(change.NewName, oldProp);
                        }
                    }
                }
            }
        }

        private void ApplyCustomPropertySchemaChangesInRoom(Room room, List<CustomPropertyDefChange> schemaChanges)
        {
            List<CustomProperties> allProps = new List<CustomProperties>();
            allProps.Add(room.Properties);
            foreach (var h in room.Hotspots)
                allProps.Add(h.Properties);
            foreach (var o in room.Objects)
                allProps.Add(o.Properties);
            foreach (var r in room.Regions)
                allProps.Add(r.Properties);
            foreach (var wa in room.WalkableAreas)
                allProps.Add(wa.Properties);
            ApplyCustomPropertySchemaChanges(allProps, schemaChanges);
            room.Modified = true;
        }

        public void HandleCustomPropertySchemaChanges(List<CustomPropertyDefChange> schemaChanges)
        {
            List<CustomProperties> allProps = new List<CustomProperties>();
            var game = AGSEditor.Instance.CurrentGame;
            foreach (var a in game.AudioClips)
                allProps.Add(a.Properties);
            foreach (var c in game.Characters)
                allProps.Add(c.Properties);
            foreach (var d in game.Dialogs)
                allProps.Add(d.Properties);
            foreach (var g in game.GUIs)
            {
                allProps.Add(g.Properties);
                foreach (var gc in g.Controls)
                    allProps.Add(gc.Properties);
            }
            foreach (var i in game.InventoryItems)
                allProps.Add(i.Properties);
            ApplyCustomPropertySchemaChanges(allProps, schemaChanges);

            ComponentController.Instance.FindComponent<RoomsComponent>()?
                .ModifyAllRooms((r, m) => { ApplyCustomPropertySchemaChangesInRoom(r, schemaChanges); },
                    modifyImages: false, modifyScript: false);
        }

        /// <summary>
        /// Helper method which adds a warning to the CompileMessages collection,
        /// and optionally displays same warning on screen.
        /// FIXME: find a better place to put this method to.
        /// </summary>
        public static void IssueUserWarning(string text, CompileMessages messages, bool silent)
        {
            if (messages != null)
                messages.Add(new CompileWarning(text));
            if (!silent)
                Factory.GUIController.ShowMessage(text, MessageBoxIcon.Warning);
        }
    }
}
