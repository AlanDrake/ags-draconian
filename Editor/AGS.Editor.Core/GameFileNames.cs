using AGS.Types;
using System.IO;

namespace AGS.Editor
{
    /// <summary>
    /// The names of the files that a build of the game gets.
    /// </summary>
    public static class GameFileNames
    {
        /// <summary>
        /// The name of the game's files without extension: the game's GameFileName setting, or, when
        /// it is empty, the name of the project's folder.
        /// </summary>
        public static string BaseGameFileName(Game game)
        {
            return string.IsNullOrWhiteSpace(game.Settings.GameFileName) ?
                Path.GetFileName(game.DirectoryPath) : game.Settings.GameFileName;
        }
    }
}
