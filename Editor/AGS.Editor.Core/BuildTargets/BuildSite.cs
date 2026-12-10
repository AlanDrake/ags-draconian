using AGS.Types;
using System;

namespace AGS.Editor
{
    /// <summary>
    /// Where a build target (BuildTargetBase) finds the game and the editor's files: the game the program holds now,
    /// and the folder of the tools, the engine and the targets' files.
    /// </summary>
    public sealed class BuildSite
    {
        private readonly Func<Game> _game;
        private readonly Func<string> _toolsDirectory;

        public BuildSite(Func<Game> game, string toolsDirectory)
            : this(game, () => toolsDirectory)
        {
        }

        /// <summary>
        /// A site whose tools' folder is the program's choice at each read (the Avalonia program's --tools-dir, which the
        /// targets it registers once per process read).
        /// </summary>
        public BuildSite(Func<Game> game, Func<string> toolsDirectory)
        {
            _game = game;
            _toolsDirectory = toolsDirectory;
        }

        public Game Game
        {
            get { return _game(); }
        }

        public string ToolsDirectory
        {
            get { return _toolsDirectory(); }
        }
    }
}
