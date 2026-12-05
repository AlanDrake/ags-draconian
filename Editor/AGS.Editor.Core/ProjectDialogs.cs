using AGS.Types;
using System.IO;
using System.Xml;

namespace AGS.Editor
{
    /// <summary>
    /// The dialogs' files in the project's Dialogs folder: one XML document and one script per dialog.
    /// </summary>
    public static class ProjectDialogs
    {
        /// <summary>
        /// Loads dialog data from its xml document.
        /// </summary>
        public static void LoadDialogFromXml(Dialog dialog)
        {
            XmlDocument xml = FileOperations.LoadXml(dialog.DataFileName);
            if (xml != null)
            {
                dialog.LoadFromXml(xml.SelectSingleNode("Dialog"));
            }
        }

        /// <summary>
        /// Saves dialog data to its xml document.
        /// </summary>
        public static void SaveDialogToXml(Dialog dialog)
        {
            using (var writer = new XmlTextWriter(dialog.DataFileName, Types.Utilities.UTF8))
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
