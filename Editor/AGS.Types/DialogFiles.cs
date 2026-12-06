namespace AGS.Types
{
    /// <summary>
    /// The names of a dialog's two files on disk and the ID its xml document holds, as the editor last read,
    /// wrote or moved them (Dialog.FilesOnDisk): where the files are when the dialog's names have changed since.
    /// </summary>
    public sealed class DialogFiles
    {
        public DialogFiles(int id, string dataFile, string scriptFile)
        {
            ID = id;
            DataFile = dataFile;
            ScriptFile = scriptFile;
        }

        /// <summary>
        /// The dialog's files under its current names and ID.
        /// </summary>
        public DialogFiles(Dialog dialog)
            : this(dialog.ID, dialog.DataFileName, dialog.ScriptFileName)
        {
        }

        public int ID { get; }

        public string DataFile { get; }

        public string ScriptFile { get; }
    }
}
