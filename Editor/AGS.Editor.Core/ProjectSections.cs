using AGS.Types;
using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Xml;

namespace AGS.Editor
{
    /// <summary>
    /// The Component sections of the project's files (Game.agf, Game.agf.user) for a front end without the WinForms
    /// editor's components: what those components write into them, held in the core until each component's own code
    /// moves here. Every section of Game.agf is empty but MusicAndSpeech, whose PamFiles element SpeechComponent reads
    /// and writes (the lip sync files' times by folder; anything else of the section goes); Game.agf.user has the
    /// DebugLog section of DebugLogComponent (the model's DebugLog, read from the section, its defaults where the file
    /// or the section is missing or does not read). A section of another name (a WinForms plugin's) goes too, as the
    /// WinForms editor without that plugin drops it.
    /// </summary>
    public sealed class ProjectSections
    {
        // The WinForms editor's components with their ComponentIDs, in the order of ApplicationController.CreateComponents,
        // which is the order of their sections in Game.agf
        private static readonly string[] GameFileNameList =
        {
            "FileCommands", "BuildCommands", "HelpCommands", "GeneralSettings", "DefaultSetup", "Palette", "SpriteManager",
            "TextParser", "LipSync", "CustomProperties", "GUIs", "Inventory", "Dialogs", "Views", "Characters", "Cursors",
            "Fonts", "AudioNew", "GlobalVariables", "Scripts", "Plugins", "Rooms", "Translations", "MusicAndSpeech", "Welcome",
            "DebugLog",
        };

        // Those of the components that keep user data (IPersistUserData), in the same order
        private static readonly string[] UserDataNameList = { DEBUG_LOG };

        private const string SPEECH = "MusicAndSpeech";
        private const string DEBUG_LOG = "DebugLog";
        private const string PAM_FILES = "PamFiles";

        // SpeechComponent's PamFiles: each folder's files with their times, in the order read
        private Dictionary<string, Dictionary<string, DateTime>> _pamFiles = new Dictionary<string, Dictionary<string, DateTime>>();
        private DebugLog _debugLog = new DebugLog();

        public static IReadOnlyList<string> GameFileNames
        {
            get { return GameFileNameList; }
        }

        public static IReadOnlyList<string> UserDataNames
        {
            get { return UserDataNameList; }
        }

        private static XmlNode Section(XmlNode root, string name)
        {
            return root == null ? null : root.SelectNodes("Component").Cast<XmlNode>()
                .FirstOrDefault(node => node.Attributes?["Name"]?.Value == name);
        }

        /// <summary>
        /// Reads the sections of the game file's root (IProjectLoadHost.GameFileLoaded); a null root has none. Throws as
        /// SpeechComponent.FromXml does: for a time that is no date, a folder or a file named twice.
        /// </summary>
        public void ReadGameFile(XmlNode root)
        {
            // SpeechComponent.ReadFileTimes
            _pamFiles = new Dictionary<string, Dictionary<string, DateTime>>();
            XmlNode pamFiles = Section(root, SPEECH)?.SelectSingleNode(PAM_FILES);
            if (pamFiles == null)
            {
                return;
            }
            foreach (XmlNode folder in pamFiles.ChildNodes.Cast<XmlNode>().Where(child => child.Name == "Folder"))
            {
                var times = new Dictionary<string, DateTime>();
                foreach (XmlNode file in folder.ChildNodes.Cast<XmlNode>().Where(child => child.Name == "File"))
                {
                    DateTime time = DateTime.Parse(SerializeUtils.GetAttributeString(file, "FileTime"), CultureInfo.InvariantCulture,
                        DateTimeStyles.AssumeUniversal | DateTimeStyles.AdjustToUniversal);
                    times.Add(SerializeUtils.GetAttributeString(file, "Name"), time);
                }
                _pamFiles.Add(SerializeUtils.GetAttributeString(folder, "Name"), times);
            }
        }

        /// <summary>
        /// Reads the sections of the user data file's root (IProjectLoadHost.UserDataLoaded); a null root, a missing
        /// section or one that does not read gives the defaults (DebugLogComponent.DeSerialize).
        /// </summary>
        public void ReadUserData(XmlNode root)
        {
            _debugLog = new DebugLog();
            XmlNode section = Section(root, DEBUG_LOG);
            if (section == null)
            {
                return;
            }
            try
            {
                _debugLog.FromXml(section);
            }
            catch (Exception)
            {
                // DebugLogComponent.DeSerialize: a section that does not read is the defaults
                _debugLog.SetDefaults();
            }
        }

        /// <summary>
        /// Every name in order, each writing what its component writes.
        /// </summary>
        public IEnumerable<ProjectFileSection> GameFileSections
        {
            get
            {
                return GameFileNameList.Select(name => new ProjectFileSection(name, name == SPEECH ? (Action<XmlTextWriter>)WritePamFiles :
                    writer => { })).ToList();
            }
        }

        public IEnumerable<ProjectFileSection> UserDataSections
        {
            get { return new[] { new ProjectFileSection(DEBUG_LOG, _debugLog.ToXml) }; }
        }

        // SpeechComponent.WriteFileTimes
        private void WritePamFiles(XmlTextWriter writer)
        {
            writer.WriteStartElement(PAM_FILES);
            foreach (KeyValuePair<string, Dictionary<string, DateTime>> folder in _pamFiles)
            {
                writer.WriteStartElement("Folder");
                writer.WriteAttributeString("Name", folder.Key);
                foreach (KeyValuePair<string, DateTime> file in folder.Value)
                {
                    writer.WriteStartElement("File");
                    writer.WriteAttributeString("Name", file.Key);
                    writer.WriteAttributeString("FileTime", file.Value.ToString("u"));
                    writer.WriteEndElement();
                }
                writer.WriteEndElement();
            }
            writer.WriteEndElement();
        }
    }
}
