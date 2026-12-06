using AGS.Types;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Xml;

namespace AGS.Editor
{
    /// <summary>
    /// The dialogs' files in the project's Dialogs folder: one XML document and one script per dialog.
    /// </summary>
    public static class ProjectDialogs
    {
        /// <summary>
        /// Loads the dialog from its two files, each when it exists: the data from its xml document,
        /// then the script from its script file, unmodified. Without a script file the dialog keeps the
        /// script it has: after its xml document, which holds none, an unmodified placeholder (the
        /// dialog's pane writes the file when it opens). Records the xml document's stamp
        /// (Dialog.DataFileStamp), that of a missing one too, and the files read (Dialog.FilesOnDisk).
        /// </summary>
        public static void LoadDialogFiles(Dialog dialog)
        {
            string dataFile = dialog.DataFileName;
            dialog.DataFileStamp = FileStamp.Read(dataFile);
            XmlDocument xml = FileOperations.LoadXml(dataFile);
            if (xml != null)
            {
                dialog.LoadFromXml(xml.SelectSingleNode("Dialog"));
            }
            if (File.Exists(dialog.Script.FileName))
            {
                dialog.Script.LoadFromDisk();
            }
            dialog.FilesOnDisk = new DialogFiles(dialog.ID, dataFile, dialog.Script.FileName);
        }

        /// <summary>
        /// Saves dialog data to its xml document, and records the document's stamp and the dialog's files
        /// under its current names (Dialog.FilesOnDisk): a dialog renamed since its files were read or
        /// written has them moved first (MoveFilesToCurrentNames).
        /// </summary>
        public static void SaveDialogToXml(Dialog dialog)
        {
            WriteDialogXml(dialog, new FileStream(dialog.DataFileName, FileMode.Create, FileAccess.Write, FileShare.Read));
            dialog.DataFileStamp = FileStamp.Read(dialog.DataFileName);
            dialog.FilesOnDisk = new DialogFiles(dialog);
        }

        /// <summary>
        /// Makes the files of the game's dialogs match their current names (Dialog.DataFileName,
        /// ScriptFileName), where a dialog's record of its files on disk (Dialog.FilesOnDisk) says otherwise: after
        /// a rename, or a change of the ID of a dialog without a script name (its files are @dialog<ID>, also
        /// after a deletion shifts the IDs). The editor's way of moving them, kept: the two files of each such
        /// dialog are first copied to a .bkp beside them (FileOperations.BackupFile); then, dialog by dialog in
        /// the order of game.Dialogs, its old files are deleted and the copies moved to the new names; then the
        /// xml document of each is written with its name and ID (SaveDialogToXml, which records the files),
        /// and so is the xml document of a dialog whose ID alone changed. A missing file is not moved; a dialog
        /// without a record is left. When a step fails, the steps done are put back in the reverse order (the
        /// files with their bytes and times, the records and stamps) and an AGSEditorException names the file:
        /// nothing is left half-moved. Dialog by dialog, two dialogs without names whose IDs were swapped each
        /// meet the other's file: that fails, and is put back.
        /// </summary>
        public static void MoveFilesToCurrentNames(Game game)
        {
            var renamed = new List<Dialog>();
            var renumbered = new List<Dialog>();
            foreach (Dialog dialog in game.Dialogs)
            {
                DialogFiles files = dialog.FilesOnDisk;
                if (files == null)
                {
                    continue;
                }
                if (files.DataFile != dialog.DataFileName || files.ScriptFile != dialog.ScriptFileName)
                {
                    renamed.Add(dialog);
                }
                else if (files.ID != dialog.ID)
                {
                    renumbered.Add(dialog);
                }
            }

            // What puts back each step done, the last first
            var putBack = new Stack<Action>();
            // The file of the step that runs
            string file = null;
            try
            {
                var copies = new Dictionary<Dialog, string[]>();
                foreach (Dialog dialog in renamed)
                {
                    string[] old = { dialog.FilesOnDisk.DataFile, dialog.FilesOnDisk.ScriptFile };
                    var copy = new string[old.Length];
                    for (int i = 0; i < old.Length; ++i)
                    {
                        file = old[i];
                        copy[i] = FileOperations.BackupFile(old[i]);
                        string made = copy[i];
                        if (made.Length > 0)
                        {
                            putBack.Push(() => FileOperations.TryDeleteFile(made));
                        }
                    }
                    copies[dialog] = copy;
                }
                foreach (Dialog dialog in renamed)
                {
                    string[] old = { dialog.FilesOnDisk.DataFile, dialog.FilesOnDisk.ScriptFile };
                    string[] now = { dialog.DataFileName, dialog.ScriptFileName };
                    string[] copy = copies[dialog];
                    for (int i = 0; i < old.Length; ++i)
                    {
                        string oldFile = old[i];
                        string copyFile = copy[i];
                        if (copyFile.Length > 0)
                        {
                            file = oldFile;
                            FileOperations.TryDeleteFile(oldFile);
                            putBack.Push(() => File.Copy(copyFile, oldFile));
                        }
                    }
                    for (int i = 0; i < old.Length; ++i)
                    {
                        string copyFile = copy[i];
                        string newFile = now[i];
                        if (copyFile.Length > 0)
                        {
                            file = newFile;
                            File.Move(copyFile, newFile);
                            putBack.Push(() => File.Move(newFile, copyFile));
                        }
                    }
                }
                foreach (Dialog dialog in renamed.Concat(renumbered))
                {
                    file = dialog.DataFileName;
                    putBack.Push(SaveDialogToXmlAndPutBack(dialog));
                }
            }
            catch (Exception ex)
            {
                var notPutBack = new List<string>();
                while (putBack.Count > 0)
                {
                    try
                    {
                        putBack.Pop()();
                    }
                    catch (Exception putBackError)
                    {
                        notPutBack.Add(putBackError.Message);
                    }
                }
                string message = "The dialogs' files could not be moved to their new names: " + file + ": " + ex.Message;
                message += notPutBack.Count == 0 ? " Every file is as it was." :
                    " Not every file could be put back as it was: " + string.Join(" ", notPutBack);
                throw new AGSEditorException(message, ex);
            }
        }

        // Writes the dialog's xml document (SaveDialogToXml), and gives what puts back the document's bytes and
        // time as they were (or no document), with the record and the stamp
        private static Action SaveDialogToXmlAndPutBack(Dialog dialog)
        {
            string file = dialog.DataFileName;
            DialogFiles files = dialog.FilesOnDisk;
            FileStamp stamp = dialog.DataFileStamp;
            byte[] bytes = File.Exists(file) ? File.ReadAllBytes(file) : null;
            DateTime time = bytes != null ? File.GetLastWriteTimeUtc(file) : DateTime.MinValue;
            SaveDialogToXml(dialog);
            return () =>
            {
                if (bytes != null)
                {
                    File.WriteAllBytes(file, bytes);
                    File.SetLastWriteTimeUtc(file, time);
                }
                else
                {
                    FileOperations.TryDeleteFile(file);
                }
                dialog.FilesOnDisk = files;
                dialog.DataFileStamp = stamp;
            };
        }

        /// <summary>
        /// Why the dialog may not get the script name, since its files would then be moved
        /// (MoveFilesToCurrentNames) and the move would fail: a file in the place of one of the new files that
        /// is not one of the dialog's own (another dialog's, or one left on disk), or a .bkp beside one of its
        /// files, which the move's copy does not replace. Null when the name moves no file, or the move can be
        /// made. Judged by the files on disk (Dialog.FilesOnDisk): before the name is written (set) or after
        /// (the property grid).
        /// </summary>
        public static string RenameRefusal(Dialog dialog, string scriptName)
        {
            DialogFiles files = dialog.FilesOnDisk;
            if (files == null)
            {
                return null;
            }
            string[] own = { files.DataFile, files.ScriptFile };
            string[] now = { Dialog.DataFileNameFor(scriptName, dialog.ID), Dialog.ScriptFileNameFor(scriptName, dialog.ID) };
            if (now.SequenceEqual(own))
            {
                return null;
            }
            foreach (string file in now)
            {
                if (File.Exists(file) && !own.Any(o => SameFile(o, file)))
                {
                    return file + " is on disk already, and is not this dialog's file: the dialog's files would be moved onto it. " +
                        "Choose another name, or move that file away.";
                }
            }
            foreach (string file in own)
            {
                if (File.Exists(file) && File.Exists(file + ".bkp"))
                {
                    return file + ".bkp is on disk: the move of the dialog's files to the new name first copies " + file +
                        " there. Delete it or move it away, and give the name again.";
                }
            }
            return null;
        }

        private static bool SameFile(string a, string b)
        {
            return string.Equals(Path.GetFullPath(a), Path.GetFullPath(b), StringComparison.OrdinalIgnoreCase);
        }

        /// <summary>
        /// Tells whether the dialog's xml document exists and holds exactly the bytes SaveDialogToXml
        /// would write. Writes nothing; reads the document (an exception when it cannot be read).
        /// </summary>
        public static bool DialogFileIsCurrent(Dialog dialog)
        {
            if (!File.Exists(dialog.DataFileName))
            {
                return false;
            }

            MemoryStream stream = new MemoryStream();
            WriteDialogXml(dialog, stream);
            return File.ReadAllBytes(dialog.DataFileName).SequenceEqual(stream.ToArray());
        }

        /// <summary>
        /// Writes the files of every dialog in the game's dialog folders that differ from it: the script
        /// when it is modified, the xml document when it is not current, making the Dialogs folder if
        /// needed. A read-only file is reported and not written; its script stays modified. A filler
        /// that ObjectIDRepair put into Game.Dialogs has no reference in the folders and gets no files.
        /// </summary>
        public static void SaveDialogFiles(Game game, IUserMessages messages)
        {
            foreach (DialogRef dialogRef in game.DialogFlatList)
            {
                Dialog dialog = dialogRef.Dialog;
                if (dialog.Script.Modified && FileOperations.CanWriteFiles(new string[] { dialog.Script.FileName }, messages))
                {
                    Directory.CreateDirectory(Dialog.DIALOG_FILES_DIRECTORY);
                    dialog.Script.SaveToDisk();
                }
                if (!DialogFileIsCurrent(dialog) && FileOperations.CanWriteFiles(new string[] { dialog.DataFileName }, messages))
                {
                    Directory.CreateDirectory(Dialog.DIALOG_FILES_DIRECTORY);
                    SaveDialogToXml(dialog);
                }
            }
        }

        /// <summary>
        /// What SaveDialogFiles would write, as a short reason, or null: a modified script, or an xml
        /// document that is not current. Writes nothing; reads the xml documents (an exception when one
        /// cannot be read).
        /// </summary>
        public static string FindUnsavedChange(Game game)
        {
            foreach (DialogRef dialogRef in game.DialogFlatList)
            {
                Dialog dialog = dialogRef.Dialog;
                if (dialog.Script.Modified)
                {
                    return "The script of dialog " + dialog.ScriptName + " has changes.";
                }
                if (!DialogFileIsCurrent(dialog))
                {
                    return "The dialog " + dialog.ScriptName + " differs from its file.";
                }
            }
            return null;
        }

        /// <summary>
        /// Writes the dialog's xml document into the stream and closes it.
        /// </summary>
        private static void WriteDialogXml(Dialog dialog, Stream stream)
        {
            // the stream XmlTextWriter(fileName, encoding) opens itself: FileMode.Create, FileShare.Read
            using (var writer = new XmlTextWriter(stream, Types.Utilities.UTF8))
            {
                writer.Formatting = Formatting.Indented;
                dialog.ToXmlDocument().Save(writer);
            }
        }

        public static void ConvertDialogsToIndividualFiles(Game game, IWorkProgress progress, CompileMessages errors)
        {
            if (game.SavedXmlVersion >= new System.Version(ProjectFormat.AGS_4_0_0_XML_VERSION_OPEN_DIALOGS))
                return; // already converted

            // If the dialogs directory we want to write to already exists then backup
            if (Directory.Exists(Dialog.DIALOG_FILES_DIRECTORY))
            {
                string backupRootDir = FileOperations.MakeUniqueDirectory(game.DirectoryPath, Dialog.DIALOG_FILES_DIRECTORY, "Backup-");
                FileOperations.SafeMoveDirectoryFiles(Dialog.DIALOG_FILES_DIRECTORY, backupRootDir);
            }

            Directory.CreateDirectory(Dialog.DIALOG_FILES_DIRECTORY);

            // As the dialogs and their scripts are loaded into memory, we only need to resave them,
            // and they will create respective files in the Dialogs folder.
            foreach (var dialog in game.Dialogs)
            {
                SaveDialogToXml(dialog);
                dialog.Script.SaveToDisk(true);
            }

            errors.Add(new CompileInformation($"Saved {game.Dialogs.Count} dialogs as {Dialog.DIALOG_DATA_FILE_EXT}/{DialogScript.DIALOG_SCRIPT_FILE_EXT} file pairs in the \"Dialogs\" folder"));
        }
    }
}
