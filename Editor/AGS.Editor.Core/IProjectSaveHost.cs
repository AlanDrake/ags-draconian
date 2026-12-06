using AGS.Types;
using System;
using System.Collections.Generic;

namespace AGS.Editor
{
    /// <summary>
    /// What a project save (ProjectFile.Save) asks of its host, where the editor has work of its own;
    /// the messages of the save go through IUserMessages.
    /// </summary>
    public interface IProjectSaveHost : IUserMessages
    {
        /// <summary>
        /// The front end writes into the game and to disk what it holds outside the game (the open
        /// panes, the plugins' data, the loaded room). False: a part of it could not be saved; the save
        /// goes on and returns false.
        /// </summary>
        bool BeforeSave(Game game);

        /// <summary>
        /// The front end writes the held room in its BeforeSave (the room of its pane, with its images): the
        /// save does not write it (ProjectRooms.SaveModifiedRooms).
        /// </summary>
        bool SavesRoom(Room room);

        /// <summary>
        /// The components' sections of Game.agf.user, in the order they are written.
        /// </summary>
        IEnumerable<ProjectFileSection> UserDataSections { get; }

        /// <summary>
        /// The components' sections of Game.agf, in the order they are written.
        /// </summary>
        IEnumerable<ProjectFileSection> GameFileSections { get; }

        bool SpriteFileModified { get; }

        /// <summary>
        /// Writes the game's sprite file (native until PLAN.md 6.7).
        /// </summary>
        void SaveSpriteFile(Game game);

        /// <summary>
        /// The files can be written: runs the writing, which may take long, and returns its result
        /// (the editor updates its recent games and runs it on a thread behind its busy dialog).
        /// </summary>
        bool WriteFiles(Func<bool> write);
    }
}
