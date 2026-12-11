using AGS.Types;
using AGS.Types.Interfaces;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// The project's scripts in memory against their files: a script is read when the project is loaded
    /// (a room's when the room's script is loaded) and written by a save only when it is modified in
    /// memory, so another program's edit of its file stays unseen until RefreshFromDisk reads it.
    /// </summary>
    public static class ProjectScripts
    {
        // A script of the project, of either class, with what the refresh needs of it
        private sealed class Entry
        {
            public IScript Script;
            public bool Modified;
            public bool FileChanged;
            public Func<bool> TryLoad;
        }

        // The module scripts and headers, every dialog's script, and the scripts of the loaded rooms
        private static IEnumerable<Entry> Scripts(Game game)
        {
            foreach (Script script in game.RootScriptFolder.AllScriptsFlat)
            {
                yield return Of(script);
            }
            foreach (Dialog dialog in game.Dialogs)
            {
                DialogScript script = dialog.Script;
                yield return new Entry
                {
                    Script = script,
                    Modified = script.Modified,
                    FileChanged = script.FileChangedOnDisk(),
                    TryLoad = script.TryLoadFromDisk,
                };
            }
            foreach (IRoom room in game.RootRoomFolder.AllItemsFlat)
            {
                if (room.Script != null)
                {
                    yield return Of(room.Script);
                }
            }
        }

        private static Entry Of(Script script)
        {
            return new Entry
            {
                Script = script,
                Modified = script.Modified,
                FileChanged = script.FileChangedOnDisk(),
                TryLoad = script.TryLoadFromDisk,
            };
        }

        /// <summary>
        /// Reads again each script that is unmodified in memory and whose file changed since it was read
        /// or written, but one whose file the next save moves (ProjectFileChanges.Owes: renamed, its file is
        /// not under the new name yet). A script modified in memory whose file changed too is a conflict: nothing is done.
        /// An unmodified script whose file is gone or cannot be read keeps its text. A script never read
        /// or written is left alone.
        /// </summary>
        public static ScriptRefresh RefreshFromDisk(Game game)
        {
            var readAgain = new List<IScript>();
            var conflicts = new List<IScript>();
            var unreadable = new List<IScript>();
            foreach (Entry entry in Scripts(game).Where(e => e.FileChanged && !ProjectFileChanges.Owes(game, e.Script.FileName)).ToList())
            {
                if (entry.Modified)
                {
                    conflicts.Add(entry.Script);
                }
                else if (!File.Exists(entry.Script.FileName))
                {
                    unreadable.Add(entry.Script);
                }
                else if (entry.TryLoad())
                {
                    readAgain.Add(entry.Script);
                }
                else
                {
                    unreadable.Add(entry.Script);
                }
            }
            return new ScriptRefresh(readAgain.AsReadOnly(), conflicts.AsReadOnly(), unreadable.AsReadOnly());
        }

        /// <summary>
        /// The scripts modified in memory whose file changed since it was read or written: a save
        /// would write over the other program's edit.
        /// </summary>
        public static IReadOnlyList<IScript> Conflicts(Game game)
        {
            return Scripts(game).Where(e => e.Modified && e.FileChanged && !ProjectFileChanges.Owes(game, e.Script.FileName))
                .Select(e => e.Script).ToList().AsReadOnly();
        }
    }
}
