using AGS.Types;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Threading;

namespace AGS.Editor.Build
{
    /// <summary>
    /// The build of a project, for every program that holds one (IBuildHost): repairs the object IDs, links the empty
    /// events to the functions of their default names (EventLinks), saves the project, which is what agsbuild reads,
    /// brings the audio cache up to date and checks the rooms' files, lets the program prepare the sources, runs the
    /// checks, builds with agsbuild and deploys the selected build targets from there (Build), or builds the run layout
    /// in _Debug (BuildForRun). Returns the messages; showing them is the program's.
    /// </summary>
    public static class ProjectBuild
    {
        // The name of the build target of the run layout (the WinForms editor's BuildTargetDebug)
        public const string DEBUG_TARGET_NAME = "_Debug";

        /// <summary>
        /// Build EXE and Rebuild all: Compiled/Data with agsbuild, then the other selected targets, which copy from
        /// there. Saves the user data after a successful build.
        /// </summary>
        public static CompileMessages Build(Game game, CommandStack changes, IBuildHost host, bool forceRebuild)
        {
            return Build(game, changes, host, forceRebuild, false);
        }

        /// <summary>
        /// What the Run commands start the engine on, with agsbuild --data-only into _Debug: the game data, scripts,
        /// translations and acsetup.cfg, the rooms in _Debug/Rooms; the engine reads the rest from the project's folders
        /// (TestRun). The same steps as Build before agsbuild runs; no build target is touched.
        /// </summary>
        public static CompileMessages BuildForRun(Game game, CommandStack changes, IBuildHost host)
        {
            return Build(game, changes, host, false, true);
        }

        private static CompileMessages Build(Game game, CommandStack changes, IBuildHost host, bool forceRebuild, bool forRun)
        {
            CompileMessages messages = new CompileMessages();
            // An upgraded project (or one with rooms to upgrade) asks for a full build once; cleared below
            forceRebuild |= game.WorkspaceState.RequiresRebuild;

            ProjectPaths.EnsureStandardSubFoldersExist();
            // In case something went wrong during the editing session (plugins can also edit the
            // game data); before the save, which agsbuild reads
            string fillersReport = ObjectIDRepair.FillGapsAndRenumberDuplicates(game);
            if (fillersReport != null)
            {
                host.UserMessages.ShowMessage(fillersReport, MessageBoxIconType.Warning);
            }
            string enginePath = Path.Combine(host.ToolsDirectory, ToolFiles.EngineFileName);
            if (forRun && !File.Exists(enginePath))
            {
                messages.Add(new CompileError("The game cannot be run, because the engine '" + enginePath +
                    "' is missing. Your AGS installation may be incomplete."));
            }
            else
            {
                LinkEventHandlers(game, changes, host, messages);
                if (!host.Save())
                {
                    messages.Add(new CompileError("The game was not built, because the project could not be saved."));
                }
                else
                {
                    BuildSavedGame(game, host, forceRebuild, forRun, messages);
                }
            }

            if (!messages.HasErrors)
            {
                game.WorkspaceState.RequiresRebuild = false;
                // The user data may have been amended by the building process
                host.SaveUserData();
            }
            return messages;
        }

        private static void BuildSavedGame(Game game, IBuildHost host, bool forceRebuild, bool forRun, CompileMessages messages)
        {
            forceRebuild |= NeedsRebuildForDebugMode(game);
            forceRebuild |= game.WorkspaceState.RequiresRebuild;

            if (!UpdateAudioCache(game, forceRebuild, messages, host.UserMessages) || !CheckRoomFilesExist(game, messages) ||
                !host.PrepareSources(messages, forceRebuild))
            {
                return;
            }
            RunPreCompilationChecks(game, messages);
            if (messages.HasErrors)
            {
                return;
            }
            RunGameScriptChecks(game, host, messages);

            // On this thread: the headers come from the program's components and plugins
            IList<Script> pluginHeaders = host.PluginScriptHeaders();
            try
            {
                using (ScriptHeaderFiles headerFiles = new ScriptHeaderFiles(pluginHeaders))
                {
                    if (forRun)
                    {
                        host.RunWithProgress("Building the game", (progress, cancel) => BuildRunLayout(game, host, progress,
                            messages, forceRebuild, headerFiles.Paths, cancel));
                    }
                    else
                    {
                        host.RunWithProgress("Building the game", (progress, cancel) => BuildWithToolsAndDeploy(game, host,
                            progress, messages, forceRebuild, headerFiles.Paths, cancel));
                    }
                    headerFiles.Dispose();
                    if (headerFiles.DeleteError != null)
                    {
                        messages.Add(new CompileWarning(headerFiles.DeleteError));
                    }
                }
            }
            catch (Exception ex)
            {
                messages.Add(new CompileError("Unexpected error: " + ex.Message));
            }
        }

        /// <summary>
        /// Links the empty events of the game's objects and of the program's open rooms to the functions of their
        /// default names (EventLinks), as one command on the stack, and reports each link in the messages; before the
        /// save that precedes a build, which writes them (the other rooms are linked and written in their files
        /// before the checks: PrepareSources). The scripts are brought up to date first: the panes' text, the files
        /// changed on disk, the autocomplete data that is missing or stale.
        /// </summary>
        private static void LinkEventHandlers(Game game, CommandStack changes, IBuildHost host, CompileMessages messages)
        {
            host.RefreshScripts();
            foreach (Script script in game.RootScriptFolder.AllScriptsFlat.OrderBy(s => s.IsHeader ? 0 : 1))
            {
                host.MakeScriptDataCurrent(script);
            }
            IEnumerable<object> objects = EventLinks.GameObjects(game);
            List<Room> rooms = host.OpenRooms.Where(r => r != null && r.Script != null).ToList();
            foreach (Room room in rooms)
            {
                host.MakeScriptDataCurrent(room.Script);
                objects = objects.Concat(EventLinks.RoomObjects(room));
            }

            Func<string, ScriptAutoCompleteData> gameData = EventLinks.ScriptData(game, null);
            List<EventLink> links = EventLinks.Find(objects, fileName =>
                rooms.Select(r => EventLinks.ScriptData(null, r)(fileName)).FirstOrDefault(d => d != null) ?? gameData(fileName));
            if (links.Count == 0)
            {
                return;
            }
            changes.Execute(new LinkHandlersCommand(links));
            foreach (EventLink link in links)
            {
                messages.Add(new CompileInformation(link.Description));
            }
        }

        /// <summary>
        /// What a program without components of its own does before the checks (IBuildHost.PrepareSources): the rooms'
        /// pass (LinkAndCheckRooms), and a warning for the lip sync data, which it does not compile yet. True: the build
        /// goes on.
        /// </summary>
        public static bool PrepareWithoutComponents(Game game, IEnumerable<Room> openRooms, CompileMessages messages)
        {
            LinkAndCheckRooms(game, openRooms, messages);
            if (Directory.Exists(ProjectFormat.SPEECH_DIRECTORY) &&
                Directory.EnumerateFiles(ProjectFormat.SPEECH_DIRECTORY, "*.pam", SearchOption.AllDirectories).Any())
            {
                messages.Add(new CompileWarning("The lip sync data of the Speech folder (*.pam) is not compiled by this program yet."));
            }
            return true;
        }

        /// <summary>
        /// The rooms' pass of a build, as agsbuild compiles the rooms and does not check them: every room of the game
        /// that is not open is opened (ProjectRooms.Open: the held instance), its script's functions made current, its
        /// empty events linked and its data.xml written at once (LinkRoomInItsFile), then its event handlers checked
        /// (EventHandlerChecks.ForRoom); an open room is checked only, since the build's command linked it.
        /// </summary>
        public static void LinkAndCheckRooms(Game game, IEnumerable<Room> openRooms, CompileMessages messages)
        {
            var open = new HashSet<int>(openRooms.Where(r => r != null).Select(r => r.Number));
            foreach (UnloadedRoom listed in game.RootRoomFolder.AllItemsFlat)
            {
                Room room;
                try
                {
                    room = ProjectRooms.Open(game, listed.Number);
                    if (room.Script == null)
                    {
                        if (listed.Script == null)
                        {
                            listed.LoadScript();
                        }
                        room.Script = listed.Script;
                    }
                }
                catch (Exception ex) when (ex is IOException || ex is UnauthorizedAccessException || ex is AGSEditorException)
                {
                    // agsbuild reports what is wrong with the room's files
                    messages.Add(new CompileWarning($"Could not check the event handlers of room {listed.Number}: {ex.Message}"));
                    continue;
                }
                AutoComplete.ConstructCacheIfStale(room.Script, null);
                if (!open.Contains(room.Number))
                {
                    LinkRoomInItsFile(game, room, messages);
                }
                EventHandlerChecks.ForRoom(room, messages);
            }
        }

        /// <summary>
        /// Links the room's empty events (EventLinks) and writes its data.xml at once (ProjectRooms.WriteData): the
        /// room of a build's pass that no command holds. A room that cannot be written is a warning, and keeps its
        /// events; each link is an information.
        /// </summary>
        public static void LinkRoomInItsFile(Game game, Room room, CompileMessages errors)
        {
            List<EventLink> links = EventLinks.Find(EventLinks.RoomObjects(room), EventLinks.ScriptData(null, room));
            if (links.Count == 0)
            {
                return;
            }

            // The fix-ups that a room's save does before a write. Not its write access check, which shows a
            // message box for a read-only file: here the write's own failure is the warning
            ProjectRooms.PerformPreSaveChecks(game, room);
            string notLinked = $"The event handlers of room {room.Number} were not linked: ";
            foreach (EventLink link in links)
            {
                link.Apply();
            }
            try
            {
                // A room held in memory (the build's save wrote its changes before) has its file again, and its
                // saved state is what it holds
                ProjectRooms.WriteData(room);
            }
            catch (Exception ex) when (ex is IOException || ex is UnauthorizedAccessException)
            {
                for (int i = links.Count - 1; i >= 0; --i)
                {
                    links[i].TakeBack();
                }
                errors.Add(new CompileWarning(notLinked + ex.Message));
                return;
            }
            foreach (EventLink link in links)
            {
                errors.Add(new CompileInformation(link.Description));
            }
        }

        /// <summary>
        /// Brings the audio cache up to date: a clip whose source file is newer or older than its cache file, or
        /// whose cache file is missing, or every clip on a full build, is copied there (when the files can be
        /// written: FileOperations.CanWriteFiles); a clip without either file is an error. Sets each clip's actual
        /// priority, repeat and volume from its folders. False when a clip has neither file.
        /// </summary>
        public static bool UpdateAudioCache(Game game, bool forceRebuild, CompileMessages errors, IUserMessages user)
        {
            bool allow = true;
            List<AudioClip> filesToCopy = new List<AudioClip>();
            List<string> fileNamesToUpdate = new List<string>();
            PerformPreCompilationStepForFolder(game.RootAudioClipFolder, forceRebuild, errors, ref allow, filesToCopy,
                fileNamesToUpdate, 100, false, AudioClipPriority.Normal);

            if (FileOperations.CanWriteFiles(fileNamesToUpdate, user))
            {
                for (int i = 0; i < filesToCopy.Count; i++)
                {
                    FileOperations.CopyFileAndSetDestinationWritable(filesToCopy[i].SourceFileName, fileNamesToUpdate[i]);
                }
            }

            game.UpdateAudioClipMap();
            return allow;
        }

        private static void AddAudioClipToListIfFileNeedsToBeCopiedFromSource(AudioClip clip, bool forceRebuild, CompileMessages errors,
            ref bool allow, List<AudioClip> filesToCopy, List<string> fileNamesToUpdate)
        {
            string compiledFileName = clip.CacheFileName;
            if (File.Exists(clip.SourceFileName))
            {
                bool needToCopy = false;
                if ((!File.Exists(compiledFileName)) || forceRebuild)
                {
                    needToCopy = true;
                }
                else if (File.GetLastWriteTimeUtc(compiledFileName) != File.GetLastWriteTimeUtc(clip.SourceFileName))
                {
                    needToCopy = true;
                }

                if (needToCopy)
                {
                    filesToCopy.Add(clip);
                    fileNamesToUpdate.Add(compiledFileName);
                }
            }
            else if (!File.Exists(compiledFileName))
            {
                allow = false;
                errors.Add(new CompileError(clip.ScriptName + " file missing: " + clip.SourceFileName));
            }
        }

        private static void PerformPreCompilationStepForFolder(AudioClipFolder folder, bool forceRebuild, CompileMessages errors,
            ref bool allow, List<AudioClip> filesToCopy, List<string> fileNamesToUpdate, int inheritedVolume, bool inheritedRepeat,
            AudioClipPriority inheritedPriority)
        {
            if (folder.DefaultPriority != AudioClipPriority.Inherit)
            {
                inheritedPriority = folder.DefaultPriority;
            }
            if (folder.DefaultRepeat != InheritableBool.Inherit)
            {
                inheritedRepeat = (folder.DefaultRepeat == InheritableBool.True) ? true : false;
            }
            if (folder.DefaultVolume >= 0)
            {
                inheritedVolume = folder.DefaultVolume;
            }

            foreach (AudioClip clip in folder.Items)
            {
                AddAudioClipToListIfFileNeedsToBeCopiedFromSource(clip, forceRebuild, errors, ref allow, filesToCopy, fileNamesToUpdate);
                SetActualAudioClipProperties(clip, inheritedVolume, inheritedRepeat, inheritedPriority);
            }

            foreach (AudioClipFolder subFolder in folder.SubFolders)
            {
                PerformPreCompilationStepForFolder(subFolder, forceRebuild, errors, ref allow, filesToCopy, fileNamesToUpdate,
                    inheritedVolume, inheritedRepeat, inheritedPriority);
            }
        }

        private static void SetActualAudioClipProperties(AudioClip clip, int inheritedVolume, bool inheritedRepeat, AudioClipPriority inheritedPriority)
        {
            if (clip.DefaultPriority == AudioClipPriority.Inherit)
            {
                clip.ActualPriority = inheritedPriority;
            }
            else
            {
                clip.ActualPriority = clip.DefaultPriority;
            }

            if (clip.DefaultRepeat == InheritableBool.Inherit)
            {
                clip.ActualRepeat = inheritedRepeat;
            }
            else
            {
                clip.ActualRepeat = (clip.DefaultRepeat == InheritableBool.True);
            }

            if (clip.DefaultVolume < 0)
            {
                clip.ActualVolume = inheritedVolume;
            }
            else
            {
                clip.ActualVolume = clip.DefaultVolume;
            }
        }

        /// <summary>
        /// Checks that the source files of every room exist (script, data, first background
        /// and masks), which the build reads.
        /// </summary>
        public static bool CheckRoomFilesExist(Game game, CompileMessages errors)
        {
            bool success = true;
            foreach (UnloadedRoom unloadedRoom in game.RootRoomFolder.AllItemsFlat)
            {
                IEnumerable<string> missingMasks = Enum
                    .GetValues(typeof(RoomAreaMaskType))
                    .Cast<RoomAreaMaskType>()
                    .Where(m => m != RoomAreaMaskType.None)
                    .Select(m => unloadedRoom.GetMaskFileName(m))
                    .Where(f => !File.Exists(f));

                if (!File.Exists(unloadedRoom.ScriptFileName))
                {
                    errors.Add(new CompileError("File not found: " + unloadedRoom.ScriptFileName + "; If you deleted this file, delete the room in the Project Explorer using a context menu."));
                    success = false;
                }
                else if (!File.Exists(unloadedRoom.DataFileName))
                {
                    errors.Add(new CompileError("File not found: " + unloadedRoom.DataFileName + "; If you deleted this file, delete the room from the Project Explorer using a context menu."));
                    success = false;
                }
                else if (!File.Exists(unloadedRoom.GetBackgroundFileName(0)))
                {
                    errors.Add(new CompileError("File not found: " + unloadedRoom.GetBackgroundFileName(0) + "; If you deleted this file, delete the room from the Project Explorer using a context menu."));
                    success = false;
                }
                else if (missingMasks.Any())
                {
                    errors.AddRange(missingMasks.Select(f => new CompileError("File not found: " + f + "; If you deleted this file, delete the room from the Project Explorer using a context menu.")));
                    success = false;
                }
            }
            return success;
        }

        private static bool DoesGraphicDriverSupportPaletteEffects(GraphicsDriver driver)
        {
            switch (driver)
            {
                case GraphicsDriver.Software: return true;
                case GraphicsDriver.D3D11: return false;
                case GraphicsDriver.OpenGL: return false;
                default: return false;
            }
        }

        /// <summary>
        /// The checks of the game before the tools run: the player character and its room, a palette game's driver
        /// and transition, the dialog options' GUI, the characters' normal views, the views' names, the audio types'
        /// channels and the audio cache's files.
        /// </summary>
        public static void RunPreCompilationChecks(Game game, CompileMessages errors)
        {
            if (game.PlayerCharacter == null)
            {
                errors.Add(new CompileError("No character has been set as the player character"));
            }
            else if (game.FindRoomByID(game.PlayerCharacter.StartingRoom) == null)
            {
                errors.Add(new CompileError($"The player character {game.PlayerCharacter.ScriptName} has StartingRoom set to room {game.PlayerCharacter.StartingRoom} which does not exist"));
            }

            if ((game.Settings.ColorDepth == GameColorDepth.Palette) && !DoesGraphicDriverSupportPaletteEffects(game.DefaultSetup.GraphicsDriver))
            {
                errors.Add(new CompileWarning(
                    string.Format("{0} selected as a default graphics driver may not be well suited for a 256-color game. Consider Software driver instead.",
                        Types.Utilities.GetEnumValueDescription(game.DefaultSetup.GraphicsDriver))));
            }

			if ((game.Settings.ColorDepth == GameColorDepth.Palette) &&
				(game.Settings.RoomTransition == RoomTransitionStyle.CrossFade))
			{
				errors.Add(new CompileError("You cannot use the CrossFade room transition with 256-color games"));
			}

			if ((game.Settings.DialogOptionsGUI < 0) ||
				(game.Settings.DialogOptionsGUI >= game.RootGUIFolder.GetAllItemsCount()))
			{
				if (game.Settings.DialogOptionsGUI != 0)
				{
					errors.Add(new CompileError("Invalid GUI number set for Dialog Options GUI"));
				}
			}

			foreach (Character character in game.RootCharacterFolder.AllItemsFlat)
			{
				AGS.Types.View view = game.FindViewByID(character.NormalView);
				if (view == null)
				{
					errors.Add(new CompileError("Character " + character.ID + " (" + character.ScriptName + ") has invalid normal view."));
				}
			}

			Dictionary<string, AGS.Types.View> viewNames = new Dictionary<string, AGS.Types.View>();
			EnsureViewNamesAreUnique(game.RootViewFolder, viewNames, errors);

            // Test if reserved audio channels do not exceed supported limit
            int reservedChans = 0;
            foreach (AudioClipType type in game.AudioClipTypes)
            {
                if (type.MaxChannels <= 0) continue;
                reservedChans += type.MaxChannels;
                if (reservedChans > Game.MAX_USER_SOUND_CHANNELS)
                {
                    errors.Add(new CompileError("Audio type " + type.Name + " exceeds the limit of sound channels by " +
                        Math.Min(type.MaxChannels, reservedChans - Game.MAX_USER_SOUND_CHANNELS) +
                        ". The sum of reserved channels in ALL user audio types should not exceed " + Game.MAX_USER_SOUND_CHANNELS + "."));
                }
            }
            foreach (AudioClip clip in game.RootAudioClipFolder.GetAllAudioClipsFromAllSubFolders())
            {
                if (!File.Exists(clip.CacheFileName))
                {
                    errors.Add(new CompileError("Audio file missing for " + clip.ScriptName + ": " + clip.CacheFileName));
                }
            }
        }

		private static void EnsureViewNamesAreUnique(ViewFolder folder, Dictionary<string, AGS.Types.View> viewNames, CompileMessages errors)
		{
			foreach (ViewFolder subFolder in folder.SubFolders)
			{
				EnsureViewNamesAreUnique(subFolder, viewNames, errors);
			}

			foreach (AGS.Types.View view in folder.Views)
			{
				if (!string.IsNullOrEmpty(view.ScriptName))
				{
					if (viewNames.ContainsKey(view.ScriptName.ToLowerInvariant()))
					{
						errors.Add(new CompileError("There are two or more views with the same name '" + view.ScriptName + "'"));
					}
					else
					{
						viewNames.Add(view.ScriptName.ToLowerInvariant(), view);
					}
				}
			}
		}

        // A change of the game's debug mode since the last build asks for a full build; remembers the mode
		private static bool NeedsRebuildForDebugMode(Game game)
		{
			bool result;
			BuildConfiguration pending;

			pending = game.Settings.DebugMode ? BuildConfiguration.Debug : BuildConfiguration.Release;
			if (game.WorkspaceState.LastBuildConfiguration != pending)
			{
				result = true;
				game.WorkspaceState.LastBuildConfiguration = pending;
			}
			else
				result = false;

			return result;
		}

        /// <summary>
        /// Runs few optional script checks.
        /// </summary>
        private static void RunGameScriptChecks(Game game, IBuildHost host, CompileMessages errors)
        {
            // Update autocomplete for all the script modules, if necessary
            // TODO: this is not a ideal solution, as it's likely duplicating script parsing by the script compiler
            // if done right after the compilation. Search for a better way later?
            foreach (ScriptAndHeader scripts in game.RootScriptFolder.AllItemsFlat)
            {
                AutoComplete.ConstructCacheIfStale(scripts.Script, null);
            }

            EventHandlerChecks.ForGame(game, errors);
            host.CheckScripts(errors);
        }

        /// <summary>
        /// Runs agsbuild into Compiled/Data, then the other selected build targets, which copy
        /// from there. Runs on the progress display's thread.
        /// </summary>
        private static void BuildWithToolsAndDeploy(Game game, IBuildHost host, IWorkProgress progress, CompileMessages errors,
            bool forceRebuild, IList<string> pluginHeaders, CancellationToken cancel)
        {
            string baseGameFileName = GameFileNames.BaseGameFileName(game);
            // A selected target that this editor cannot build stays in the project and is left out
            IList<IBuildTarget> targets = new List<IBuildTarget>();
            foreach (IBuildTarget target in BuildTargetsInfo.GetSelectedBuildTargets())
            {
                if (target.IsAvailable)
                {
                    targets.Add(target);
                    continue;
                }
                string missingFile = host.MissingFileOf(target);
                errors.Add(new CompileWarning("The game is not built for " + target.Name + ", because " +
                    (missingFile != null ? "the file '" + missingFile + "' is unavailable." : "the target is unavailable.")));
            }

            // Old game files are deleted from every target, also those of an earlier game file name
            Dictionary<string, string> buildNames = game.WorkspaceState.GetLastBuildGameFiles();
            foreach (IBuildTarget target in targets)
            {
                target.DeleteMainGameData(baseGameFileName, errors);
                string oldName;
                if (buildNames.TryGetValue(target.Name, out oldName) && !string.IsNullOrWhiteSpace(oldName) &&
                    oldName != baseGameFileName)
                {
                    target.DeleteMainGameData(oldName, errors);
                }
            }

            string outputDirectory = Path.Combine(game.DirectoryPath, ProjectFormat.OUTPUT_DIRECTORY, ProjectFormat.DATA_OUTPUT_DIRECTORY);
            if (!RunBuildTool(game, host, progress, errors, outputDirectory, false, forceRebuild, pluginHeaders, cancel))
            {
                return;
            }

            IBuildTarget dataTarget = BuildTargetsInfo.FindBuildTargetByName(BuildTargetsInfo.DATAFILE_TARGET_NAME);
            foreach (IBuildTarget target in targets)
            {
                if (target != dataTarget)
                {
                    if (cancel.IsCancellationRequested)
                    {
                        errors.Add(new CompileError("The build was cancelled before the game was deployed for " + target.Name + "."));
                        break;
                    }
                    progress.SetProgress(0, 0, "Deploying the game for " + target.Name, false);
                    target.Build(errors, forceRebuild);
                }
                buildNames[target.Name] = baseGameFileName;
            }
            game.WorkspaceState.SetLastBuildGameFiles(buildNames);
        }

        /// <summary>
        /// Runs agsbuild --data-only into _Debug, after deleting the game package of the last run,
        /// also one of an earlier game file name, and the game EXE that editors before agsbuild made
        /// there. Runs on the progress display's thread.
        /// </summary>
        private static void BuildRunLayout(Game game, IBuildHost host, IWorkProgress progress, CompileMessages errors, bool forceRebuild,
            IList<string> pluginHeaders, CancellationToken cancel)
        {
            string baseGameFileName = GameFileNames.BaseGameFileName(game);
            IBuildTarget target = BuildTargetsInfo.FindBuildTargetByName(DEBUG_TARGET_NAME);
            Dictionary<string, string> buildNames = game.WorkspaceState.GetLastBuildGameFiles();
            target.DeleteMainGameData(baseGameFileName, errors);
            string oldName;
            if (buildNames.TryGetValue(target.Name, out oldName) && !string.IsNullOrWhiteSpace(oldName) &&
                oldName != baseGameFileName)
            {
                target.DeleteMainGameData(oldName, errors);
            }

            string outputDirectory = Path.Combine(game.DirectoryPath, ProjectFormat.DEBUG_OUTPUT_DIRECTORY);
            if (RunBuildTool(game, host, progress, errors, outputDirectory, true, forceRebuild, pluginHeaders, cancel))
            {
                buildNames[target.Name] = baseGameFileName;
                game.WorkspaceState.SetLastBuildGameFiles(buildNames);
            }
        }

        /// <summary>
        /// Builds the game with agsbuild from the tools' folder into the given folder, the run
        /// layout if dataOnly; every room if forceRebuild, else only those whose sources changed.
        /// True if the build succeeded.
        /// </summary>
        private static bool RunBuildTool(Game game, IBuildHost host, IWorkProgress progress, CompileMessages errors, string outputDirectory,
            bool dataOnly, bool forceRebuild, IList<string> pluginHeaders, CancellationToken cancel)
        {
            Directory.CreateDirectory(outputDirectory);
            BuildToolOptions options = new BuildToolOptions
            {
                ProjectFile = Path.Combine(game.DirectoryPath, ProjectFormat.GAME_FILE_NAME),
                OutputDirectory = outputDirectory,
                ToolsDirectory = host.ToolsDirectory,
                DataOnly = dataOnly,
                Rebuild = forceRebuild,
            };
            options.ScriptHeaders.AddRange(pluginHeaders);

            BuildToolResult result = new BuildToolRunner().Run(options, p =>
            {
                string message = p.Task == null ? "Building the game" : "Building the game" + Environment.NewLine + p.Task;
                progress.SetProgress(p.Total, p.Done, message, p.Total > 0);
            }, cancel);

            // The tools' information lines tell about their own workings (agspak: "found pattern file"
            // for the lists agsbuild writes); the editor showed none from its own build either
            errors.AddRange(result.Messages.Where(m => m is CompileError || m is CompileWarning));
            switch (result.Outcome)
            {
                case BuildToolOutcome.Success:
                    return true;
                case BuildToolOutcome.Cancelled:
                    errors.Add(new CompileError("The build was cancelled."));
                    return false;
                default:
                    if (!result.Messages.HasErrors)
                    {
                        errors.Add(new CompileError(string.Format("{0} failed ({1}, exit code {2}) without saying why.",
                            BuildToolRunner.ToolFileName, result.Outcome, result.ExitCode)));
                    }
                    return false;
            }
        }
    }
}
