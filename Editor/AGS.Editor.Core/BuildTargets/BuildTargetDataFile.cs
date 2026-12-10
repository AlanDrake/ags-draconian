using AGS.Types;
using System.Collections.Generic;

namespace AGS.Editor
{
    public class BuildTargetDataFile : BuildTargetBase
    {
        public BuildTargetDataFile(BuildSite site)
            : base(site)
        {
        }

        public override IDictionary<string, string> GetRequiredLibraryPaths()
        {
            return new Dictionary<string, string>();
        }

        public override string[] GetPlatformStandardSubfolders()
        {
            return new string[] { GetCompiledPath() };
        }

        public override void DeleteMainGameData(string name, CompileMessages errors)
        {
            DeleteCommonGameFiles(OutputDirectoryFullPath, name, errors);
        }

        public override bool IsTargetedForBuild
        {
            get
            {
                return true;
            }
        }

        public override string Name
        {
            get
            {
                return BuildTargetsInfo.DATAFILE_TARGET_NAME;
            }
        }

        public override string OutputDirectory
        {
            get
            {
                return ProjectFormat.DATA_OUTPUT_DIRECTORY;
            }
        }
    }
}
