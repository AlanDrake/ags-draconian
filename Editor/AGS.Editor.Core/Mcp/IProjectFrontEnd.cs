using AGS.Types;
using System;
using System.Collections.Generic;

namespace AGS.Editor
{
    /// <summary>
    /// What the MCP server's tools (ProjectTools) need of the program that holds the project, the editor:
    /// its game and its stack of changes, a place to run a call, and what only it does: save, build, and
    /// read the scripts again with what it derives from their text.
    /// </summary>
    public interface IProjectFrontEnd
    {
        /// <summary>
        /// Runs the call where the model may be read and changed (the editor's UI thread) and waits for
        /// it, with what the program would show during it captured into messages (a message box must
        /// never open for a call). False, with the reason and without running it, when no call can run
        /// now.
        /// </summary>
        bool TryRun(Action call, IList<string> messages, out string busyReason);

        /// <summary>
        /// The project's game; null when no project is open.
        /// </summary>
        Game Game { get; }

        CommandStack Changes { get; }

        bool GameIsRunning { get; }

        /// <summary>
        /// The sections that the program's save writes into the game file after the game (its components'),
        /// for what a save would write now (ProjectFile.ChangedOnDisk).
        /// </summary>
        IEnumerable<ProjectFileSection> GameFileSections { get; }

        /// <summary>
        /// Saves the project as the program's own save does.
        /// </summary>
        bool SaveAll();

        /// <summary>
        /// Saves and builds the game as the program's own build does.
        /// </summary>
        CompileMessages Build(bool rebuild);

        /// <summary>
        /// Saves and builds the game as the program does before it runs the game (Run), without running
        /// it: the game data of a run, no build target.
        /// </summary>
        CompileMessages BuildForRun();

        /// <summary>
        /// ProjectScripts.RefreshFromDisk, and what the program derives from the text of each script read
        /// again. Text that the program shows for a script and has not put into it yet (a modified pane)
        /// goes into the script first, so that it is a change in memory. Also ProjectRooms.RefreshFromDisk,
        /// and the program shows a room it shows read again.
        /// </summary>
        ScriptRefresh RefreshScriptsFromDisk();

        /// <summary>
        /// Makes the script's functions as the program knows them (Script.AutoCompleteData) current: made
        /// again when they are missing or were made from another text than the script holds, as a build
        /// does before it links the event handlers.
        /// </summary>
        void MakeScriptDataCurrent(Script script);

        /// <summary>
        /// The sprites' pixels as the program holds them; null in a program that has no sprite store (the Avalonia
        /// front end until its sprite slice). Without one, picture, import_sprites and replace_sprites answer an
        /// error before they look at their arguments, and no result lists acsprset.spr as unsaved; no other tool
        /// reads it.
        /// </summary>
        ISpriteStore Sprites { get; }
    }
}
