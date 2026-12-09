using AGS.Types;
using System;
using System.Collections.Generic;
using System.IO;
using System.Xml;

namespace AGS.Editor
{
    /// <summary>
    /// The project that the program has open: its game, as ProjectFile.Load made it, with the model's statics
    /// filled from it (GameStatics), the stack of its commands, and the lock file that keeps another editor from
    /// opening the project, held until Dispose. A process opens one
    /// project: the load makes the project's folder the current directory, which the core reads the
    /// rooms and scripts from (docs/refactor/AVALONIA.md 2).
    /// </summary>
    public sealed class OpenProject : IDisposable
    {
        private FileStream _lock;

        private OpenProject(Game game, IReadOnlyList<string> loadMessages, FileStream lockFile)
        {
            Game = game;
            LoadMessages = loadMessages;
            _lock = lockFile;
            GameStatics.Fill(game);
        }

        public Game Game { get; private set; }

        /// <summary>
        /// The project's commands, with undo and redo, and the documents that differ from their files.
        /// </summary>
        public CommandStack Changes { get; } = new CommandStack();

        /// <summary>
        /// What the load told the user, in its order.
        /// </summary>
        public IReadOnlyList<string> LoadMessages { get; private set; }

        // The program has no sprite store and no upgrade yet. A load asks nothing but in an upgrade
        private class LoadHost : IProjectLoadHost
        {
            public readonly List<string> Messages = new List<string>();

            public void ShowMessage(string message, MessageBoxIconType icon)
            {
                Messages.Add(message);
            }

            public bool Confirm(string message, MessageBoxIconType icon)
            {
                return false;
            }

            public void UserDataLoaded(XmlNode rootNode)
            {
            }

            public void GameFileLoaded(XmlNode rootNode)
            {
            }

            public bool UpgradeGame(Game game, CompileMessages errors, out bool forceSave)
            {
                forceSave = false;
                return !ProjectVersion.IsOlderFormat(game);
            }

            public void LoadSpriteFile(Game game, CompileMessages errors)
            {
            }

            public void GameLoaded(Game game)
            {
            }
        }

        /// <summary>
        /// Loads the project of a game file and takes its lock. Throws AGSEditorException with a text
        /// for the user when the editor does not open the project (another editor has it open, it is
        /// newer than the editor, older than AGS 4.0, or of an older format of AGS 4, which this
        /// program does not upgrade), and what the read of a file throws.
        /// </summary>
        public static OpenProject Load(string gameFile)
        {
            var host = new LoadHost();
            var game = new Game();
            bool needToSave;
            if (!ProjectFile.Load(Path.GetFullPath(gameFile), game, host, new CompileMessages(), out needToSave))
            {
                string savedBy = game.SavedXmlEditorVersion == null ? "an older version of AGS" : "AGS " + game.SavedXmlEditorVersion;
                throw new AGSEditorException("This project was last saved by " + savedBy + ", in an older format, and has to be upgraded. " +
                    "This editor does not upgrade a project yet: open it with the AGS Editor for Windows and save it there first.");
            }
            return new OpenProject(game, host.Messages, ProjectFile.TakeLock());
        }

        /// <summary>
        /// Gives the project's lock back: another editor can open the project.
        /// </summary>
        public void Dispose()
        {
            if (_lock != null)
            {
                _lock.Dispose();
                _lock = null;
            }
        }
    }
}
