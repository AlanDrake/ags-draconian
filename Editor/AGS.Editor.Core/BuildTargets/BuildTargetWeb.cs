using AGS.Types;
using System;
using System.Collections.Generic;
using System.IO;
using System.Text;

namespace AGS.Editor
{
    public class BuildTargetWeb : BuildTargetBase
    {
        public const string WEB_DIR = "Web";
        public const string MY_GAME_FILES_JS = "my_game_files.js";

        public BuildTargetWeb(BuildSite site)
            : base(site)
        {
        }

        public override IDictionary<string, string> GetRequiredLibraryPaths()
        {
            Dictionary<string, string> paths = new Dictionary<string, string>();

            string webDir = Path.Combine(Site.ToolsDirectory, WEB_DIR);
       
            paths.Add("ags.js", webDir);
            paths.Add("ags.wasm", webDir);
            paths.Add("index.html", webDir);
            return paths;
        }

        public override string[] GetPlatformStandardSubfolders()
        {
            return new string[] { GetCompiledPath() };
        }

        public override void DeleteMainGameData(string name, CompileMessages errors)
        {
            DeleteCommonGameFiles(OutputDirectoryFullPath, name, errors);
        }

        /// <summary>
        /// Escapes javascript's string quotes.
        /// </summary>
        private string EscapeFilenameForJS(string filename)
        {
            return filename.Replace("'", "\\'").Replace("\"", "\\\"");
        }

        public override bool Build(CompileMessages errors, bool forceRebuild)
        {
            if (!base.Build(errors, forceRebuild)) return false;
            string my_game_files_text = "var gamefiles = [";

            foreach (string fileName in Directory.GetFiles(Path.Combine(ProjectFormat.OUTPUT_DIRECTORY, ProjectFormat.DATA_OUTPUT_DIRECTORY)))
            {
                if ((File.GetAttributes(fileName) & (FileAttributes.Hidden | FileAttributes.System | FileAttributes.Temporary)) != 0)
                    continue;
                if ((!fileName.EndsWith(".dll", StringComparison.OrdinalIgnoreCase)) &&
                    (!Path.GetFileName(fileName).Equals("winsetup.exe", StringComparison.OrdinalIgnoreCase)) &&
                    (!Path.GetFileName(fileName).Equals(ProjectFormat.CONFIG_FILE_NAME, StringComparison.OrdinalIgnoreCase)))
                {
                    HardlinkOrCopy(GetCompiledPath(WEB_DIR, Path.GetFileName(fileName)), fileName, true);

                    my_game_files_text += $"'{EscapeFilenameForJS(Path.GetFileName(fileName))}', ";
                }
            }
            my_game_files_text += $"'{EscapeFilenameForJS(ProjectFormat.CONFIG_FILE_NAME)}'";

            my_game_files_text += "];";

            // Update config file with current game parameters
            GenerateConfigFile(GetCompiledPath(WEB_DIR), errors);

            string compiled_web_path = GetCompiledPath(WEB_DIR);
            string editor_web_prebuilt = Path.Combine(Site.ToolsDirectory, WEB_DIR);

            foreach (KeyValuePair<string, string> pair in GetRequiredLibraryPaths())
            {
                string fileName = pair.Key;
                string originDir = pair.Value;

                string destFile = GetCompiledPath(WEB_DIR, fileName);
                string originFile = Path.Combine(originDir, fileName);

                if (fileName.EndsWith(".wasm"))
                {
                    HardlinkOrCopy(destFile, originFile, true);
                }
                else
                {
                    string destFileName = ProjectPaths.ResolveSourcePath(destFile, Site.Game.DirectoryPath);
                    string sourceFileName = ProjectPaths.ResolveSourcePath(originFile, Site.Game.DirectoryPath);
                    File.Copy(sourceFileName, destFileName, true);
                }
            }

            FileStream stream = File.Create(GetCompiledPath(WEB_DIR, MY_GAME_FILES_JS));
            byte[] bytes = Encoding.UTF8.GetBytes(my_game_files_text);
            stream.Write(bytes, 0, bytes.Length);
            stream.Close();

            return true;
        }

        public override string Name
        {
            get
            {
                return "Web";
            }
        }

        public override string OutputDirectory
        {
            get
            {
                return WEB_DIR;
            }
        }

        private GraphicsDriver ReplaceGraphicsDriver(GraphicsDriver driver)
        {
            switch (driver)
            {
                case GraphicsDriver.D3D11: return GraphicsDriver.OpenGL;
                case GraphicsDriver.Software:
                case GraphicsDriver.OpenGL:
                default:
                    return driver;
            }
        }

        public override RuntimeSetup FixInvalidSettings(RuntimeSetup setup)
        {
            setup.GraphicsDriver = ReplaceGraphicsDriver(setup.GraphicsDriver);
            return setup;
        }
    }
}
