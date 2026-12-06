using AGS.Types.Interfaces;
using System;
using System.IO;
using System.Linq;
using System.Text;

namespace AGS.Types
{
    /// <summary>
    /// DialogScript class implements a script related to the particular Dialog.
    /// Dialog script is a superset of a AGS script, featuring dialog-specific command syntax.
    /// </summary>
    [Serializable]
    public class DialogScript : IScript, ISaveable
    {
        public const string DIALOG_SCRIPT_FILE_EXT = "dasc";

        private string _fileName = string.Empty;
        private string _text = string.Empty;
        [NonSerialized]
        private bool _modified = false;
        [NonSerialized]
        private ScriptAutoCompleteData _autoCompleteData = new ScriptAutoCompleteData();
        [NonSerialized]
        private bool _isBeingSaved = false;
        [NonSerialized]
        private DateTime _lastSavedAt = DateTime.MinValue;
        // The file as LoadFromDisk read it or SaveToDisk wrote it
        [NonSerialized]
        private FileStamp _fileStamp;

        public DialogScript()
        {
        }

        public DialogScript(string fileName, string text)
        {
            _fileName = fileName;
            _text = text ?? string.Empty;
        }

        /// <summary>
        /// Current global text encoding for dialog scripts.
        /// TODO: store per-script, assign from the game setting when it is changed?
        /// </summary>
        public static Encoding TextEncoding
        {
            get { return Script.TextEncoding; }
        }

        public string FileName
        {
            get { return _fileName; }
            set { _fileName = value; }
        }

        public string Text
        {
            get { return _text; }
            set
            {
                if (_text != value)
                {
                    _text = value;
                    _modified = true;
                }
            }
        }

        public bool Modified
        {
            get { return _modified; }
            set { _modified = value; }
        }

        public ScriptAutoCompleteData AutoCompleteData
        {
            get { return _autoCompleteData; }
        }

        public bool IsBeingSaved
        {
            get { return _isBeingSaved; }
        }

        public DateTime LastSavedAt
        {
            get { return _lastSavedAt; }
        }

        public void SaveToDisk()
        {
            SaveToDisk(false);
        }

        public void SaveToDisk(bool force)
        {
            if (_modified || force)
            {
                _isBeingSaved = true;
                try
                {
                    byte[] bytes = TextEncoding.GetBytes(_text);
                    using (BinaryWriter binWriter = new BinaryWriter(File.Open(_fileName, FileMode.Create)))
                    {
                        binWriter.Write(bytes);
                        _lastSavedAt = DateTime.Now;
                    }
                }
                finally
                {
                    _isBeingSaved = false;
                }
                _modified = false;
                _fileStamp = FileStamp.Read(_fileName);
            }
        }

        /// <summary>
        /// The file differs from what LoadFromDisk read or SaveToDisk wrote: another length or write
        /// time, or gone, and other bytes than SaveToDisk would write of the text (a file that holds them,
        /// touched or put back, gets its stamp recorded again: FileStamp.ChangedSince). False when neither
        /// has run.
        /// </summary>
        public bool FileChangedOnDisk()
        {
            return FileStamp.ChangedSince(_fileStamp, _fileName, () => File.ReadAllBytes(_fileName).SequenceEqual(TextEncoding.GetBytes(_text)),
                stamp => _fileStamp = stamp);
        }

        // The file's text, or false when it cannot be read
        private bool ReadFile(out string text)
        {
            try
            {
                using (BinaryReader reader = new BinaryReader(File.Open(_fileName, FileMode.Open, FileAccess.Read)))
                {
                    byte[] bytes = reader.ReadBytes((int)reader.BaseStream.Length);
                    text = TextEncoding.GetString(bytes) ?? string.Empty;
                    return true;
                }
            }
            catch (Exception)
            {
                // TODO: add warning? would require changes to report system
                text = null;
                return false;
            }
        }

        /// <summary>
        /// Reads the file; a file that cannot be read gives an empty text.
        /// </summary>
        public void LoadFromDisk()
        {
            // The stamp before the read: a change during the read is seen by the next comparison
            _fileStamp = FileStamp.Read(_fileName);
            string text;
            _text = ReadFile(out text) ? text : string.Empty;
            _modified = false;
        }

        /// <summary>
        /// Reads the file again as LoadFromDisk does, but keeps the text, and returns false, when the
        /// file cannot be read.
        /// </summary>
        public bool TryLoadFromDisk()
        {
            FileStamp stamp = FileStamp.Read(_fileName);
            string text;
            if (!ReadFile(out text))
            {
                return false;
            }
            _fileStamp = stamp;
            _text = text;
            _modified = false;
            return true;
        }
    }
}
