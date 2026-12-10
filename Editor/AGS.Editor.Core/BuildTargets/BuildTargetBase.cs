using AGS.Editor.Build;
using AGS.Types;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text;

namespace AGS.Editor
{
    /// <summary>
    /// A build target of the editor, which finds the game and the editor's files through its BuildSite.
    /// </summary>
    public abstract class BuildTargetBase : IBuildTarget
    {
        private string missingFile;
        private readonly BuildSite _site;

        protected BuildTargetBase(BuildSite site)
        {
            _site = site;
        }

        /// <summary>
        /// Where the target finds the game and the editor's files.
        /// </summary>
        protected BuildSite Site
        {
            get { return _site; }
        }

        public abstract IDictionary<string, string> GetRequiredLibraryPaths();
        public abstract string[] GetPlatformStandardSubfolders();

        public virtual bool Build(CompileMessages errors, bool forceRebuild)
        {
            if (!IsAvailable)
            {
                errors.Add(new CompileError("Could not build target platform " + Name + ", because the file '" +
                    missingFile + "' is unavailable."));
                return false;
            }
            EnsureStandardSubfoldersExist(errors);
            return true;
        }

        public virtual string GetCompiledPath(params string[] parts)
        {
            StringBuilder sb = new StringBuilder(Path.Combine(ProjectFormat.OUTPUT_DIRECTORY, OutputDirectory));
            if (parts.Length == 0) return sb.ToString();
            int i = 0;
            if (parts[0] == ProjectFormat.OUTPUT_DIRECTORY)
            {
                if (parts[1] == OutputDirectory) i++;
                i++;
            }
            else if (parts[0] == OutputDirectory) i++;
            for (; i < parts.Length; ++i)
            {
                if (!string.IsNullOrEmpty(parts[i])) sb.Append(Path.DirectorySeparatorChar + parts[i]);
            }
            return sb.ToString();
        }

        public virtual RuntimeSetup FixInvalidSettings(RuntimeSetup setup)
        {
            return setup;
        }

        public virtual string[] GetRequiredLibraryNames()
        {
            return new List<string>(GetRequiredLibraryPaths().Keys).ToArray();
        }

        public virtual void EnsureStandardSubfoldersExist(CompileMessages errors)
        {
            foreach (string subfolder in GetPlatformStandardSubfolders())
            {
                Directory.CreateDirectory(Path.Combine(_site.Game.DirectoryPath, subfolder)); // automatically checks if directories exist
            }
        }

        public virtual void DeleteMainGameData(string name, CompileMessages errors)
        {
        }

        // The required file that the last read of IsAvailable did not find; null when it found all
        public string MissingFile
        {
            get { return missingFile; }
        }

        public virtual bool IsAvailable
        {
            get
            {
                missingFile = null; // checking IsAvailable will also update the missing file for error messages
                IDictionary<string, string> paths = GetRequiredLibraryPaths();
                if (paths == null) return false;
                foreach (KeyValuePair<string, string> pair in paths)
                {
                    string fullPath = pair.Value;
                    if (!fullPath.EndsWith(pair.Key)) fullPath = Path.Combine(fullPath, pair.Key);
                    if (!File.Exists(fullPath))
                    {
                        missingFile = pair.Key;
                        return false;
                    }
                }
                return true;
            }
        }

        public virtual bool IsTargetedForBuild
        {
            get
            {
                List<string> targets = new List<string>(
                    _site.Game.Settings.BuildTargets.Split(Types.Utilities.StringListSeparators,
                    StringSplitOptions.RemoveEmptyEntries));
                return targets.Contains(Name);
            }
        }

        public virtual bool IsOnlyBuildTarget
        {
            get
            {
                return (_site.Game.Settings.BuildTargets == Name);
            }
        }

        public virtual bool IsNormalBuildTarget
        {
            get
            {
                return true;
            }
        }

        public abstract string Name
        {
            get;
        }

        public abstract string OutputDirectory
        {
            get;
        }

        public virtual string OutputDirectoryFullPath
        {
            get
            {
                return Path.Combine(Path.Combine(_site.Game.DirectoryPath, ProjectFormat.OUTPUT_DIRECTORY), OutputDirectory);
            }
        }

        /// <summary>
        /// Generates the target's config file with agfexport game-cfg, as agsbuild does for Compiled/Data:
        /// from a custom config of the project root, if one was provided by user, with the saved project's
        /// DefaultSetup over it (its matching entries overwritten, the other contents kept), the graphics
        /// driver the target's own when FixInvalidSettings changes it. The tool's messages go to errors.
        /// </summary>
        protected void GenerateConfigFile(string destDir, CompileMessages errors)
        {
            Game game = _site.Game;
            string gameDir = game.DirectoryPath;
            destDir = Path.Combine(gameDir, destDir); // resolve to the absolute path for Uri check
            string customCfg = Path.Combine(gameDir, ProjectFormat.CONFIG_FILE_NAME);
            string destPath = Path.Combine(destDir, ProjectFormat.CONFIG_FILE_NAME);

            var arguments = new List<string> { "game-cfg", Path.Combine(gameDir, ProjectFormat.GAME_FILE_NAME), destPath,
                game.Settings.DebugMode ? "--build-debug" : "--build-release" };
            if (File.Exists(customCfg) && !FileOperations.PathsAreEqual(destDir, gameDir))
            {
                arguments.Add("--base");
                arguments.Add(customCfg);
            }
            RuntimeSetup setup = FixInvalidSettings(CloneRuntimeSetup(game.DefaultSetup, game.Settings));
            if (setup.GraphicsDriver != game.DefaultSetup.GraphicsDriver)
            {
                arguments.Add("--gfx-driver");
                arguments.Add(GfxDriverConfigName(setup.GraphicsDriver));
            }
            ToolProcessResult result = ToolProcess.Run(Path.Combine(_site.ToolsDirectory, ToolFiles.FileName("agfexport")),
                string.Join(" ", arguments.Select(BuildToolOptions.QuoteArgument)), gameDir);
            errors.AddRange(result.Messages);
        }

        // The engine's name of a graphics driver in a config file
        private static string GfxDriverConfigName(GraphicsDriver driver)
        {
            switch (driver)
            {
                case GraphicsDriver.Software: return "Software";
                case GraphicsDriver.D3D11: return "D3D11";
                case GraphicsDriver.OpenGL: return "OGL";
                default: return "";
            }
        }

        /// <summary>
        /// clones a RuntimeSetup.
        /// TO-DO: remove this if we decide to implement it in RuntimeSetup itself.
        /// </summary>
        protected static RuntimeSetup CloneRuntimeSetup(RuntimeSetup setup, Settings settings)
        {
            RuntimeSetup clone = new RuntimeSetup(settings);
            NaiveCopyProperties(setup, clone);
            return clone;
        }

        /// <summary>
        /// Do a simple shallow copy of properties that are both readableand writeable from one object to the other
        /// TO-DO: If we do add a Clone or Duplicate to the objects in AGS.Types, move this to Utilities there.
        /// </summary>
        private static void NaiveCopyProperties(object source_obj, object clone)
        {
            IEnumerable<PropertyInfo> properties = source_obj.GetType().GetProperties()
                .Where(f => f.CanWrite && f.CanRead);

            foreach (PropertyInfo prop in properties)
            {
                prop.SetValue(clone, prop.GetValue(source_obj));
            }
        }

        /// <summary>
        /// FileOperations.HardlinkOrCopy, of the paths resolved in the project's folder (ProjectPaths.ResolveSourcePath).
        /// </summary>
        protected bool HardlinkOrCopy(string destFileName, string sourceFileName, bool overwrite)
        {
            return FileOperations.HardlinkOrCopy(ProjectPaths.ResolveSourcePath(destFileName, _site.Game.DirectoryPath),
                ProjectPaths.ResolveSourcePath(sourceFileName, _site.Game.DirectoryPath), overwrite);
        }

        /// <summary>
        /// Deletes all the common game's data files:
        ///  * primary: <name>.ags,
        ///  * split resources: <name>.001, <name>.002, etc.
        /// </summary>
        protected void DeleteCommonGameFiles(string dir, string gamename, CompileMessages errors)
        {
            string filename = Path.Combine(dir, gamename + ".ags");
            FileOperations.ExecuteOrError(() => { FileOperations.TryDeleteFile(filename); }, $"Failed to delete an old file {filename}.", errors);

            // Delete split resources (if any)
            foreach (string fileName in FileOperations.GetDirectoryFileList(dir, gamename + ".0*"))
            {
                FileOperations.ExecuteOrError(() => { FileOperations.TryDeleteFile(filename); }, $"Failed to delete an old file {filename}.", errors);
            }
        }
    }
}
