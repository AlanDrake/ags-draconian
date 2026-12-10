using System;

namespace AGS.Editor.Build
{
    /// <summary>
    /// The file names of the tools and of the engine on the system the editor runs on: with .exe on Windows
    /// (agsbuild.exe, acwin.exe), without elsewhere (agsbuild, ags). .NET Framework runs on Windows alone.
    /// </summary>
    public static class ToolFiles
    {
        /// <summary>
        /// The file of a tool named without extension (agsbuild, agspak, crmbuild, po2tra, agfexport).
        /// </summary>
        public static string FileName(string tool)
        {
            return IsWindows ? tool + ".exe" : tool;
        }

        /// <summary>
        /// The engine's file: acwin.exe on Windows, ags elsewhere.
        /// </summary>
        public static string EngineFileName
        {
            get { return IsWindows ? "acwin.exe" : "ags"; }
        }

        private static bool IsWindows
        {
#if NET
            get { return OperatingSystem.IsWindows(); }
#else
            get { return true; }
#endif
        }
    }
}
