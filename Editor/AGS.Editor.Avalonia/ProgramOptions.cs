using System;
using System.Collections.Generic;

namespace AGS.Editor
{
    /// <summary>
    /// The program's command line: AGSEditor [&lt;Game.agf&gt;] [--tools-dir &lt;folder&gt;], or a batch mode before the
    /// window: --resave &lt;Game.agf&gt; (or /resave), --compile &lt;Game.agf&gt; (or /compile, the WinForms editor's
    /// option, which Script/compare_builds.py passes). The tools' folder (agsbuild, the engine, the targets' files) is the
    /// program's own unless --tools-dir names another; every mode reads it.
    /// </summary>
    public sealed class ProgramOptions
    {
        public const string TOOLS_DIR = "--tools-dir";

        public string GameFile { get; private set; }

        public string ToolsDirectory { get; private set; } = AppContext.BaseDirectory;

        public bool Resave { get; private set; }

        public bool Compile { get; private set; }

        /// <summary>
        /// An option the program does not know, or --tools-dir without its folder; null when none.
        /// </summary>
        public string Error { get; private set; }

        public static ProgramOptions Parse(IReadOnlyList<string> args)
        {
            var options = new ProgramOptions();
            for (int i = 0; i < (args?.Count ?? 0); i++)
            {
                string arg = args[i];
                if (Is(arg, "resave"))
                {
                    options.Resave = true;
                }
                else if (Is(arg, "compile"))
                {
                    options.Compile = true;
                }
                else if (string.Equals(arg, TOOLS_DIR, StringComparison.OrdinalIgnoreCase))
                {
                    if (i + 1 >= args.Count)
                    {
                        options.Error = TOOLS_DIR + " needs a folder";
                        break;
                    }
                    options.ToolsDirectory = System.IO.Path.GetFullPath(args[++i]);
                }
                else if (options.GameFile == null)
                {
                    options.GameFile = arg;
                }
            }
            return options;
        }

        // --name or /name
        private static bool Is(string arg, string name)
        {
            return string.Equals(arg, "--" + name, StringComparison.OrdinalIgnoreCase) ||
                string.Equals(arg, "/" + name, StringComparison.OrdinalIgnoreCase);
        }
    }
}
