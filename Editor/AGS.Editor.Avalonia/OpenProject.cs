using AGS.Types;
using System;
using System.Collections.Generic;
using System.IO;
using System.Xml;

namespace AGS.Editor
{
    /// <summary>
    /// The project that the program has open: its game, as ProjectFile.Load made it, with the model's statics
    /// filled from it (GameStatics), the stack of its commands, the Component sections of its files as they were
    /// read (ProjectSections), which a save writes back, and the lock file that keeps another editor from
    /// opening the project, held until Dispose. A process opens one
    /// project: the load makes the project's folder the current directory, which the core reads the
    /// rooms and scripts from (docs/refactor/AVALONIA.md 2).
    /// </summary>
    public sealed class OpenProject : IDisposable
    {
        private FileStream _lock;
        private readonly ProjectSections _sections;

        private OpenProject(Game game, IReadOnlyList<string> loadMessages, ProjectSections sections, FileStream lockFile)
        {
            Game = game;
            LoadMessages = loadMessages;
            _sections = sections;
            _lock = lockFile;
            // The files that a save removed are kept aside while an undo can reach them (ProjectFileChanges)
            Changes.HistoryForgotten += (sender, e) => ProjectFileChanges.ReleaseHeld(Game);
            GameStatics.Fill(game);
        }

        public Game Game { get; private set; }

        /// <summary>
        /// The project's commands, with undo and redo, and the documents that differ from their files.
        /// </summary>
        public CommandStack Changes { get; } = new CommandStack();

        /// <summary>
        /// The Component sections of the game file as they were read, which a save writes back after the game.
        /// </summary>
        public IEnumerable<ProjectFileSection> GameFileSections
        {
            get { return _sections.GameFileSections; }
        }

        /// <summary>
        /// What the load told the user, in its order.
        /// </summary>
        public IReadOnlyList<string> LoadMessages { get; private set; }

        // The program has no sprite store and no upgrade yet. A load asks nothing but in an upgrade
        private class LoadHost : IProjectLoadHost
        {
            public readonly List<string> Messages = new List<string>();
            public readonly ProjectSections Sections = new ProjectSections();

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
                Sections.ReadUserData(rootNode);
            }

            public void GameFileLoaded(XmlNode rootNode)
            {
                Sections.ReadGameFile(rootNode);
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
            return new OpenProject(game, host.Messages, host.Sections, ProjectFile.TakeLock());
        }

        // The program's side of a save: the sections as they were read, no sprite file (the program does not change
        // it), nothing held outside the game (the plugins' list is the game's, as read), the rooms held in memory
        // written by the save; the messages and questions to the given ones
        private sealed class SaveHost : IProjectSaveHost
        {
            private readonly ProjectSections _sections;
            private readonly IUserMessages _messages;

            public SaveHost(ProjectSections sections, IUserMessages messages)
            {
                _sections = sections;
                _messages = messages;
            }

            public void ShowMessage(string message, MessageBoxIconType icon)
            {
                _messages.ShowMessage(message, icon);
            }

            public bool Confirm(string message, MessageBoxIconType icon)
            {
                return _messages.Confirm(message, icon);
            }

            // The rooms' scripts, which ProjectFile.Save leaves to the program (the WinForms editor's rooms component
            // writes them): each modified one that can be written, into its room's folder (a new room's is made then)
            public bool BeforeSave(Game game)
            {
                foreach (IRoom room in game.RootRoomFolder.AllItemsFlat)
                {
                    if (room.Script != null && room.Script.Modified &&
                        FileOperations.CanWriteFiles(new[] { room.Script.FileName }, _messages))
                    {
                        Directory.CreateDirectory(room.Directory);
                        room.Script.SaveToDisk();
                    }
                }
                return true;
            }

            public bool SavesRoom(Room room)
            {
                return false;
            }

            public IEnumerable<ProjectFileSection> UserDataSections
            {
                get { return _sections.UserDataSections; }
            }

            public IEnumerable<ProjectFileSection> GameFileSections
            {
                get { return _sections.GameFileSections; }
            }

            public bool SpriteFileModified
            {
                get { return false; }
            }

            public void SaveSpriteFile(Game game)
            {
            }

            public bool WriteFiles(Func<bool> write)
            {
                return write();
            }
        }

        /// <summary>
        /// Saves the project (ProjectFile.Save) from its folder, which becomes the current directory; the stack is
        /// marked saved when the save succeeds. Returns whether it did; what went wrong is told to messages.
        /// </summary>
        public bool Save(IUserMessages messages)
        {
            Directory.SetCurrentDirectory(Game.DirectoryPath);
            return ProjectFile.Save(Game, new SaveHost(_sections, messages), Changes);
        }

        /// <summary>
        /// Writes the project's user data file (ProjectFile.SaveUserData) with the sections as they were read, as a
        /// build does after it has run; what went wrong is told to messages.
        /// </summary>
        public void SaveUserData(IUserMessages messages)
        {
            ProjectFile.SaveUserData(Game, _sections.UserDataSections, messages);
        }

        /// <summary>
        /// Gives the project's lock back: another editor can open the project.
        /// </summary>
        public void Dispose()
        {
            ProjectFileChanges.ReleaseHeld(null);
            if (_lock != null)
            {
                _lock.Dispose();
                _lock = null;
            }
        }
    }
}
