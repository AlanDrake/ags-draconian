using AGS.Types;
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
        /// dialog's pane writes the file when it opens).
        /// </summary>
        public static void LoadDialogFiles(Dialog dialog)
        {
            XmlDocument xml = FileOperations.LoadXml(dialog.DataFileName);
            if (xml != null)
            {
                dialog.LoadFromXml(xml.SelectSingleNode("Dialog"));
            }
            if (File.Exists(dialog.Script.FileName))
            {
                dialog.Script.LoadFromDisk();
            }
        }

        /// <summary>
        /// Saves dialog data to its xml document.
        /// </summary>
        public static void SaveDialogToXml(Dialog dialog)
        {
            WriteDialogXml(dialog, new FileStream(dialog.DataFileName, FileMode.Create, FileAccess.Write, FileShare.Read));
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
