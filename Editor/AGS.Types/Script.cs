using System;
using System.ComponentModel;
using System.IO;
using System.Linq;
using System.Text;
using System.Xml;
using AGS.Types.Interfaces;

namespace AGS.Types
{
    [DefaultProperty("Name")]
    public class Script : IScript, ISaveable, IToXml
    {
        public const string GLOBAL_SCRIPT_FILE_NAME = "GlobalScript.asc";
        public const string GLOBAL_HEADER_FILE_NAME = "GlobalScript.ash";
        public const string SCRIPT_EXTENSION = ".asc";
        public const string HEADER_EXTENSION = ".ash";
        public const string CURRENT_ROOM_SCRIPT_FILE_NAME = "___CurrentRoomScript__.asc";
        public const string DIALOG_SCRIPTS_FILE_NAME = "__DialogScripts.asc";

        private string _fileName;
        private string _text = string.Empty;
        private string _name = string.Empty;
        private string _description = string.Empty;
        private string _author = string.Empty;
        private string _version = string.Empty;
        private bool _isHeader = false;
        private int _uniqueKey = 0;
        private ScriptAutoCompleteData _autoCompleteData = new ScriptAutoCompleteData();
        private bool _modified = false;
        private bool _isBeingSaved = false;
        private int[] _breakpointedLines = new int[0];
        private DateTime _lastSavedAt = DateTime.MinValue;
        // The file as LoadFromDisk read it or SaveToDisk wrote it
        private FileStamp _fileStamp;

        /// <summary>
        /// Current global text encoding for scripts.
        /// TODO: store per-script, assign from the game setting when it is changed?
        /// </summary>
        public static Encoding TextEncoding = Utilities.UTF8;

		/// <summary>
		/// Creates a new Script which can be compiled with the AGS Script Compiler.
		/// </summary>
		/// <param name="fileName">The script filename. If the script is internally
		/// generated and not stored on disk, make up a name and prefix it with
		/// an underscore.</param>
		/// <param name="text">The script itself.</param>
		/// <param name="isHeader">Is this a script header or an actual script?</param>
        public Script(string fileName, string text, bool isHeader)
        {
            _fileName = fileName;
            _text = text ?? string.Empty;
            _uniqueKey = new Random().Next(Int32.MaxValue);
            _isHeader = isHeader;
        }

        public Script(string fileName, string text, string name, string description, string author, string version, int uniqueKey, bool isHeader) : this(fileName, text, isHeader)
        {
            _name = name;
            _description = description;
            _author = author;
            _version = version;
            _uniqueKey = uniqueKey;
        }

        [Browsable(false)]
        public string Text
        {
            get { return _text; }
            set
            {
                if (_text != value)
                {
                    _text = value ?? string.Empty;
                    _modified = true;
                }
            }
        }

        [ReadOnly(true)]
        [Category("Setup")]
        [Description("File name that the script is stored in")]
        public string FileName
        {
            get { return _fileName; }
            set { _fileName = value; }
        }

        [Category("Module information")]
        [Description("Friendly name of this script")]
        [EditorAttribute(EditorTypeNames.MultiLineStringUIEditor, EditorTypeNames.UITypeEditor)]
        public string Name
        {
            get { return _name; }
            set { _name = value; }
        }

        [Category("Module information")]
        [Description("Description of what this script does")]
        [EditorAttribute(EditorTypeNames.MultiLineStringUIEditor, EditorTypeNames.UITypeEditor)]
        public string Description
        {
            get { return _description; }
            set { _description = value; }
        }

        [Category("Module information")]
        [Description("Who wrote this script?")]
        [EditorAttribute(EditorTypeNames.MultiLineStringUIEditor, EditorTypeNames.UITypeEditor)]
        public string Author
        {
            get { return _author; }
            set { _author = value; }
        }

        [Category("Module information")]
        [Description("Version of this script")]
        public string Version
        {
            get { return _version; }
            set { _version = value; }
        }

        [Browsable(false)]
        public string NameForLabelEdit
        {
            get { return Path.GetFileNameWithoutExtension(_fileName); }
            set { _fileName = value + Path.GetExtension(_fileName); }
        }

        [Browsable(false)]
        public bool Modified
        {
            get { return _modified; }
            set { _modified = value; }
        }

        [Browsable(false)]
        public bool IsBeingSaved
        {
            get { return _isBeingSaved; }
        }

        [Browsable(false)]
        public bool IsHeader
        {
            get { return _isHeader; } 
        }

        [Browsable(false)]
        public int[] BreakpointedLines
        {
            get { return _breakpointedLines; }
            set { _breakpointedLines = value; }
        }

        [Browsable(false)]
        public int UniqueKey
        {
            get { return _uniqueKey; }
        }

        [Browsable(false)]
        public ScriptAutoCompleteData AutoCompleteData
        {
            get { return _autoCompleteData; }
            set { _autoCompleteData = value; }
        }

        [Browsable(false)]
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

        public Script(XmlNode node)
        {
            if (node.Name != "Script")
            {
                throw new AGS.Types.InvalidDataException("Script node incorrect");
            }
            _fileName = SerializeUtils.GetElementString(node, "FileName");
            _name = SerializeUtils.GetElementString(node, "Name");
            _description = SerializeUtils.GetElementString(node, "Description");
            _author = SerializeUtils.GetElementString(node, "Author");
            _version = SerializeUtils.GetElementString(node, "Version");
            _uniqueKey = Convert.ToInt32(SerializeUtils.GetElementString(node, "Key"));
            _isHeader = Convert.ToBoolean(SerializeUtils.GetElementString(node, "IsHeader"));

            LoadFromDisk();

            _modified = false;
        }

        public void ToXml(XmlTextWriter writer)
        {
            writer.WriteStartElement("Script");
            writer.WriteElementString("FileName", _fileName);
            writer.WriteElementString("Name", _name);
            writer.WriteElementString("Description", _description);
            writer.WriteElementString("Author", _author);
            writer.WriteElementString("Version", _version);
            writer.WriteElementString("Key", _uniqueKey.ToString());
            writer.WriteElementString("IsHeader", _isHeader.ToString());
            writer.WriteEndElement();

            SaveToDisk();
        }
    }
}
