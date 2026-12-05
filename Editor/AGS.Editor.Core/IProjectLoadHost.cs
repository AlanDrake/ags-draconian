using AGS.Types;
using System.Xml;

namespace AGS.Editor
{
    /// <summary>
    /// What a project load (ProjectFile.Load) asks of its host, where the editor has work of its own;
    /// the messages of the load go through IUserMessages.
    /// </summary>
    public interface IProjectLoadHost : IUserMessages
    {
        /// <summary>
        /// The root of the user data file, for the components' preferences; null when there is no file
        /// or it could not be read.
        /// </summary>
        void UserDataLoaded(XmlNode rootNode);

        /// <summary>
        /// The root of the game file, for the components' sections, after Game.FromXml.
        /// </summary>
        void GameFileLoaded(XmlNode rootNode);

        /// <summary>
        /// Upgrades a game of an older format; false ends the load. forceSave asks for a save after
        /// the load.
        /// </summary>
        bool UpgradeGame(Game game, CompileMessages errors, out bool forceSave);

        /// <summary>
        /// Loads the game's sprite file, or makes one.
        /// </summary>
        void LoadSpriteFile(Game game, CompileMessages errors);

        /// <summary>
        /// The game is loaded and its model complete.
        /// </summary>
        void GameLoaded(Game game);
    }
}
