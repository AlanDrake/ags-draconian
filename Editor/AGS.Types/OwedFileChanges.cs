using System.Collections.Generic;

namespace AGS.Types
{
    /// <summary>
    /// What an owed file change does to a file of the project's folder at the next save.
    /// </summary>
    public enum OwedFileChangeKind
    {
        // The file goes, kept aside (Kept) while the project is open, so that an undo's save can put it back
        Remove,
        // The file is moved to Target
        Move,
        // The file is copied over Target (an audio clip's source into the audio cache)
        Copy,
    }

    /// <summary>
    /// A change of a file that a save owes (OwedFileChanges): a file of a path relative to the project's folder, which
    /// a save removes, moves or copies.
    /// </summary>
    public sealed class OwedFileChange
    {
        public OwedFileChange(OwedFileChangeKind kind, string file, string target = null)
        {
            Kind = kind;
            File = file;
            Target = target;
        }

        public OwedFileChangeKind Kind { get; }

        public string File { get; }

        /// <summary>
        /// Where a move or a copy puts the file; null for a remove.
        /// </summary>
        public string Target { get; }

        /// <summary>
        /// Whether a save made the change.
        /// </summary>
        public bool Done { get; set; }

        /// <summary>
        /// For a remove that a save made: where the file was kept aside (the holding folder), null when there was no
        /// file to remove.
        /// </summary>
        public string Kept { get; set; }

        /// <summary>
        /// For a move that puts a file back from where a remove kept it: that remove.
        /// </summary>
        public OwedFileChange Restores { get; set; }
    }

    /// <summary>
    /// The changes of files that a save owes beyond writing its documents, for the commands that make, delete and rename
    /// the elements that own files (dialogs, script modules, translations, audio clips): a command changes the model
    /// only, the next save makes the project's folder match it. Pending: in the order they are owed, which a save makes
    /// them in; Done: the removes that a save made, whose files are kept aside for an undo's save. Not written to
    /// Game.agf.
    /// </summary>
    public sealed class OwedFileChanges
    {
        public List<OwedFileChange> Pending { get; } = new List<OwedFileChange>();

        public List<OwedFileChange> Done { get; } = new List<OwedFileChange>();
    }
}
