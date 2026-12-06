using AGS.Types;
using System;
using System.Collections.Generic;

namespace AGS.Editor
{
    /// <summary>
    /// The editor as the MCP server's tools see it (IProjectFrontEnd): the calls run on the main form's
    /// thread through the dispatcher, each under the capture of what the editor would show
    /// (MessageCapture.Run); the save and the builds are the editor's own (SaveGameFiles, BuildGame, BuildGameForRun). An
    /// exception of a call goes to the tool's result (ProjectTools), never to the editor's error dialog.
    /// </summary>
    public sealed class EditorFrontEnd : IProjectFrontEnd
    {
        private readonly AGSEditor _editor;
        private readonly EditorCallDispatcher _dispatcher;
        private readonly Func<bool> _gameIsRunning;
        private readonly ISpriteStore _sprites;

        public EditorFrontEnd(AGSEditor editor, EditorCallDispatcher dispatcher, Func<bool> gameIsRunning, ISpriteStore sprites)
        {
            _editor = editor;
            _dispatcher = dispatcher;
            _gameIsRunning = gameIsRunning;
            _sprites = sprites;
        }

        public bool TryRun(Action call, IList<string> messages, out string busyReason)
        {
            // The capture begins on the form's thread, after the dispatcher's checks
            return _dispatcher.TryRun(() => MessageCapture.Run(call, messages), out busyReason);
        }

        /// <summary>
        /// The editor's game; null before a project was loaded (the game of the start has no folder).
        /// </summary>
        public Game Game
        {
            get
            {
                Game game = _editor.CurrentGame;
                return game != null && !string.IsNullOrEmpty(game.DirectoryPath) ? game : null;
            }
        }

        public CommandStack Changes
        {
            get { return _editor.Changes; }
        }

        public bool GameIsRunning
        {
            get { return _gameIsRunning(); }
        }

        public IEnumerable<ProjectFileSection> GameFileSections
        {
            get { return Factory.ComponentController.GameFileSections; }
        }

        public bool SaveAll()
        {
            return _editor.SaveGameFiles();
        }

        public CompileMessages Build(bool rebuild)
        {
            return _editor.BuildGame(rebuild);
        }

        public CompileMessages BuildForRun()
        {
            return _editor.BuildGameForRun();
        }

        /// <summary>
        /// AGSEditor.RefreshScriptsFromPanesAndDisk: the panes' text first. Every call of the server
        /// passes here before its tool reads the project (ProjectTools); the editor's own save takes a
        /// pane's text when it writes the script (BeforeSaveGame), and so does save_all through it.
        /// </summary>
        public ScriptRefresh RefreshScriptsFromDisk()
        {
            return _editor.RefreshScriptsFromPanesAndDisk();
        }

        /// <summary>
        /// AutoComplete.ConstructCacheIfStale, with a module script's imported headers as the build's links
        /// make it (AGSEditor.LinkEventHandlers); a room's script without them.
        /// </summary>
        public void MakeScriptDataCurrent(Script script)
        {
            bool module = _editor.CurrentGame.ScriptsAndHeaders.GetScriptByFilename(script.FileName) == script;
            AutoComplete.ConstructCacheIfStale(script, module ? _editor.GetImportedScriptHeaders(script) : null);
        }

        public ISpriteStore Sprites
        {
            get { return _sprites; }
        }
    }
}
