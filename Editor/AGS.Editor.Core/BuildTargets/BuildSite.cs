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

        public BuildSite(Func<Game> game, string toolsDirectory)
        {
            _game = game;
            ToolsDirectory = toolsDirectory;
        }

        public Game Game
        {
            get { return _game(); }
        }

        public string ToolsDirectory { get; }
    }
}
