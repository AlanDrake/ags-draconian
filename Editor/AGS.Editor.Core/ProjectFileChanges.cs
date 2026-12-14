using AGS.Types;
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// The changes of files that a save owes (Game.OwedFileChanges): a command that makes, deletes or renames an element
    /// that owns files changes the model only and owes the change of its files here; Apply, a step of ProjectFile.Save,
    /// makes them. An owed change that its own take-back follows before a save is cancelled (a move and the move back, a
    /// remove and its restore), so an undo before the save leaves nothing owed for it. A remove keeps the file aside in
    /// the process's holding folder (HoldingFolder), so that an undo after the save owes it back (Restore) with the
    /// bytes it had; ReleaseHeld empties the folder when no undo can reach a kept file any more (the history cut or
    /// forgotten, the project closed), and the process's end removes it.
    /// </summary>
    public static class ProjectFileChanges
    {
        private static string _holdingFolder;
        private static int _kept;

        /// <summary>
        /// The folder outside the project where a save keeps the files it removes: the system's temporary folder,
        /// AGSEditor-held, the process's ID. Made at the first remove; the process's end deletes it.
        /// </summary>
        public static string HoldingFolder
        {
            get
            {
                if (_holdingFolder == null)
                {
                    _holdingFolder = Path.Combine(Path.GetTempPath(), "AGSEditor-held", Process.GetCurrentProcess().Id.ToString(CultureInfo.InvariantCulture));
                    AppDomain.CurrentDomain.ProcessExit += (sender, e) => DeleteHoldingFolder();
                }
                return _holdingFolder;
            }
        }

        private static void DeleteHoldingFolder()
        {
            try
            {
                if (Directory.Exists(HoldingFolder))
                {
                    Directory.Delete(HoldingFolder, true);
                }
            }
            catch (IOException)
            {
                // A held file in use: the temporary folder keeps it
            }
            catch (UnauthorizedAccessException)
            {
            }
        }

        // The last pending change that names the file, as its file or its target
        private static OwedFileChange LastPendingOf(Game game, string file)
        {
            return game.OwedFileChanges.Pending.LastOrDefault(c => SameFile(c.File, file) || (c.Target != null && SameFile(c.Target, file)));
        }

        private static bool SameFile(string a, string b)
        {
            return string.Equals(a, b, StringComparison.OrdinalIgnoreCase);
        }

        /// <summary>
        /// Owes the removal of the file (a path relative to the project's folder): cancels a pending restore of it
        /// instead, whose kept file stays kept, and a pending copy over it where it is not on disk (an import taken back).
        /// </summary>
        public static void Remove(Game game, string file)
        {
            OwedFileChange last = LastPendingOf(game, file);
            if (last != null && last.Restores != null && SameFile(last.Target, file))
            {
                game.OwedFileChanges.Pending.Remove(last);
                return;
            }
            if (last != null && last.Kind == OwedFileChangeKind.Copy && SameFile(last.Target, file) && !File.Exists(file))
            {
                game.OwedFileChanges.Pending.Remove(last);
                return;
            }
            game.OwedFileChanges.Pending.Add(new OwedFileChange(OwedFileChangeKind.Remove, file));
        }

        /// <summary>
        /// Owes the file back as a removal left it: cancels a pending removal of it, or owes the move of the file that
        /// the last save's removal kept aside back to its place. Returns false, and owes nothing, when no removal of it is
        /// pending or was made.
        /// </summary>
        public static bool Restore(Game game, string file)
        {
            OwedFileChange last = LastPendingOf(game, file);
            if (last != null && last.Kind == OwedFileChangeKind.Remove && SameFile(last.File, file))
            {
                game.OwedFileChanges.Pending.Remove(last);
                return true;
            }
            OwedFileChange removed = game.OwedFileChanges.Done.LastOrDefault(c => SameFile(c.File, file) && c.Kept != null &&
                !game.OwedFileChanges.Pending.Any(p => p.Restores == c));
            if (removed != null)
            {
                game.OwedFileChanges.Pending.Add(new OwedFileChange(OwedFileChangeKind.Move, removed.Kept, file) { Restores = removed });
                return true;
            }
            return false;
        }

        /// <summary>
        /// Owes the move of the file to the target: cancels a pending move of the target back to the file instead.
        /// </summary>
        public static void Move(Game game, string file, string target)
        {
            if (SameFile(file, target))
            {
                return;
            }
            OwedFileChange last = LastPendingOf(game, target);
            if (last != null && last.Kind == OwedFileChangeKind.Move && last.Restores == null && SameFile(last.File, target) &&
                SameFile(last.Target, file))
            {
                game.OwedFileChanges.Pending.Remove(last);
                return;
            }
            game.OwedFileChanges.Pending.Add(new OwedFileChange(OwedFileChangeKind.Move, file, target));
        }

        /// <summary>
        /// Owes the copy of the file over the target (an audio clip's source into the audio cache); a pending copy over the
        /// target goes, which this one replaces.
        /// </summary>
        public static void Copy(Game game, string file, string target)
        {
            game.OwedFileChanges.Pending.RemoveAll(c => c.Kind == OwedFileChangeKind.Copy && SameFile(c.Target, target));
            game.OwedFileChanges.Pending.Add(new OwedFileChange(OwedFileChangeKind.Copy, file, target));
        }

        /// <summary>
        /// Takes the pending change out: the save will not make it.
        /// </summary>
        public static void Cancel(Game game, OwedFileChange change)
        {
            game.OwedFileChanges.Pending.Remove(change);
        }

        /// <summary>
        /// Whether a pending change names the file, as the file it changes or as its target: the file is not yet what the
        /// model says (a script renamed whose file has not moved yet is no file gone, nor changed on disk).
        /// </summary>
        public static bool Owes(Game game, string file)
        {
            return LastPendingOf(game, file) != null;
        }

        /// <summary>
        /// Makes the pending changes in their order, in the project's folder (the current directory): a remove moves the
        /// file into the holding folder (nothing when there is none; a room's folder that it leaves empty goes too), a move moves it (nothing when there is none; a
        /// file at the target refuses), a copy copies over the target. A change that cannot be made is reported, and it
        /// and those after it stay owed; those made are done. When a change touched the audio cache, the built
        /// audio.vox goes (it is built again). Returns false when a change could not be made.
        /// </summary>
        public static bool Apply(Game game, IUserMessages messages)
        {
            List<OwedFileChange> pending = game.OwedFileChanges.Pending;
            bool audioCache = false;
            while (pending.Count > 0)
            {
                OwedFileChange change = pending[0];
                try
                {
                    Make(game, change);
                }
                catch (Exception ex) when (ex is IOException || ex is UnauthorizedAccessException || ex is AGSEditorException)
                {
                    // An AGSEditorException says the way out; a file that cannot be read or written is held, or locked
                    string wayOut = ex is AGSEditorException ? "" : " If another program holds the file, close it; then save again.";
                    messages.ShowMessage("The save could not " + Describe(change) + ": " + ex.Message + wayOut + " This and the changes " +
                        "of files after it are made at the next save.", MessageBoxIconType.Warning);
                    return false;
                }
                change.Done = true;
                pending.RemoveAt(0);
                audioCache |= IsInAudioCache(change.File) || IsInAudioCache(change.Target);
            }
            if (audioCache)
            {
                FileOperations.TryDeleteFile(Path.Combine(ProjectFormat.OUTPUT_DIRECTORY, ProjectFormat.DATA_OUTPUT_DIRECTORY,
                    ProjectFormat.AUDIO_VOX_FILE_NAME));
            }
            return true;
        }

        private static bool IsInAudioCache(string file)
        {
            return file != null && file.StartsWith(ProjectFormat.AUDIO_CACHE_DIRECTORY + Path.DirectorySeparatorChar, StringComparison.OrdinalIgnoreCase);
        }

        private static string Describe(OwedFileChange change)
        {
            switch (change.Kind)
            {
                case OwedFileChangeKind.Remove:
                    return "remove " + change.File;
                case OwedFileChangeKind.Move:
                    return change.Restores != null ? "put back " + change.Target : "move " + change.File + " to " + change.Target;
                default:
                    return "copy " + change.File + " to " + change.Target;
            }
        }

        private static void Make(Game game, OwedFileChange change)
        {
            switch (change.Kind)
            {
                case OwedFileChangeKind.Remove:
                    if (File.Exists(change.File))
                    {
                        Directory.CreateDirectory(HoldingFolder);
                        string kept = Path.Combine(HoldingFolder, (++_kept).ToString(CultureInfo.InvariantCulture) + "-" + Path.GetFileName(change.File));
                        File.Move(change.File, kept);
                        change.Kept = kept;
                        game.OwedFileChanges.Done.Add(change);
                        RemoveEmptyRoomFolder(Path.GetDirectoryName(change.File));
                    }
                    break;
                case OwedFileChangeKind.Move:
                    if (File.Exists(change.File))
                    {
                        if (File.Exists(change.Target))
                        {
                            throw new AGSEditorException(change.Target + " is on disk already: move that file away or delete it, then " +
                                "save again.");
                        }
                        string directory = Path.GetDirectoryName(change.Target);
                        if (directory.Length > 0)
                        {
                            Directory.CreateDirectory(directory);
                        }
                        File.Move(change.File, change.Target);
                    }
                    if (change.Restores != null)
                    {
                        game.OwedFileChanges.Done.Remove(change.Restores);
                    }
                    break;
                default:
                    if (!File.Exists(change.File))
                    {
                        throw new AGSEditorException(change.File + " is not on disk: give the audio clip another source (its " +
                            "SourceFileName), delete the clip, or undo what made it (an import, a new source), then save again.");
                    }
                    Directory.CreateDirectory(Path.GetDirectoryName(change.Target));
                    FileOperations.CopyFileAndSetDestinationWritable(change.File, change.Target);
                    break;
            }
        }

        // A room's folder (Rooms/<n>) that a removal left empty goes with it; a put-back makes it again (Make, a move)
        private static void RemoveEmptyRoomFolder(string folder)
        {
            if (!string.IsNullOrEmpty(folder) && string.Equals(Path.GetDirectoryName(folder), UnloadedRoom.ROOM_DIRECTORY, StringComparison.OrdinalIgnoreCase) &&
                Directory.Exists(folder) && !Directory.EnumerateFileSystemEntries(folder).Any())
            {
                Directory.Delete(folder);
            }
        }

        /// <summary>
        /// Lets go of the kept files that no undo can reach any more, after the history was cut or forgotten, or the
        /// project closed: every file of the holding folder but those that a pending restore of the game (null: none)
        /// still puts back.
        /// </summary>
        public static void ReleaseHeld(Game game)
        {
            List<OwedFileChange> restores = game != null ? game.OwedFileChanges.Pending.Where(c => c.Restores != null).ToList() :
                new List<OwedFileChange>();
            if (game != null)
            {
                game.OwedFileChanges.Done.RemoveAll(c => !restores.Any(r => r.Restores == c));
            }
            if (_holdingFolder == null || !Directory.Exists(_holdingFolder))
            {
                return;
            }
            foreach (string file in Directory.GetFiles(_holdingFolder))
            {
                if (!restores.Any(r => string.Equals(Path.GetFullPath(r.File), Path.GetFullPath(file), StringComparison.OrdinalIgnoreCase)))
                {
                    FileOperations.TryDeleteFile(file);
                }
            }
        }
    }
}
