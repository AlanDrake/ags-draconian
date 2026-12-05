using AGS.Types;
using System;
using System.Xml;

namespace AGS.Editor
{
    /// <summary>
    /// The project's files as the editor reads them, without its user interface: so far the user data
    /// file (Game.agf.user).
    /// </summary>
    public static class ProjectFile
    {
        /// <summary>
        /// Reads and validates the user data file, returning its root node. Throws when the file is not
        /// AGS user data or comes from a version of the editor that this one cannot read.
        /// </summary>
        public static XmlNode ReadUserData(string fileName)
        {
            XmlDocument doc = new XmlDocument();
            doc.Load(fileName);
            if (doc.DocumentElement.Name != ProjectFormat.XML_USER_DATA_ROOT_NODE_NAME)
            {
                throw new AGSEditorException("Invalid user data file. This is not a valid AGS user data file.");
            }

            string userDataSavedWithEditorVersion = null;
            XmlAttribute editorVersionNode = doc.DocumentElement.Attributes[ProjectFormat.XML_ATTRIBUTE_EDITOR_VERSION];
            if (editorVersionNode != null)
            {
                userDataSavedWithEditorVersion = editorVersionNode.InnerText;
            }

            string fileVersion = doc.DocumentElement.Attributes[ProjectFormat.XML_ATTRIBUTE_VERSION].InnerXml;
            System.Version primaryVersion;
            if (!System.Version.TryParse(fileVersion, out primaryVersion))
            {
                throw new AGSEditorException("User data file has an invalid version identifier.");
            }

            // Numeric version indexes have been used in a long range of Editors between 3.0 and 4.0;
            // we optionally check it too if it's present.
            int? versionIndex = null;
            XmlAttribute versionIndexNode = doc.DocumentElement.Attributes[ProjectFormat.XML_ATTRIBUTE_VERSION_INDEX];
            if (versionIndexNode != null)
            {
                versionIndex = Convert.ToInt32(versionIndexNode.InnerText);
            }

            if (primaryVersion > new System.Version(ProjectFormat.LATEST_USER_DATA_VERSION))
            {
                throw new AGSEditorException("This game's user data file is from " +
                        ((userDataSavedWithEditorVersion == null) ? "a newer version" : ("version " + userDataSavedWithEditorVersion))
                        + " of AGS or an unsupported beta version. Please check the AGS website for a newer version of the editor.");
            }
            else if (primaryVersion >= new System.Version(ProjectFormat.FIRST_USER_DATA_VERSION_USING_INDEX)
                && primaryVersion < new System.Version(ProjectFormat.FIRST_USER_DATA_VERSION_WITHOUT_INDEX)
                && versionIndex != null)
            {
                if ((versionIndex < 1) || (versionIndex > ProjectFormat.LAST_USER_DATA_VERSION_INDEX))
                {
                    throw new AGSEditorException("This game's user data file is from " +
                        ((userDataSavedWithEditorVersion == null) ? "a newer version" : ("version " + userDataSavedWithEditorVersion))
                        + " of AGS or an unsupported beta version. Please check the AGS website for a newer version of the editor.");
                }
            }
            else if (primaryVersion < new System.Version(ProjectFormat.FIRST_USER_DATA_VERSION_USING_INDEX))
            {
                throw new AGSEditorException("This game's user data file is from " +
                        ((userDataSavedWithEditorVersion == null) ? "a too old version" : ("version " + userDataSavedWithEditorVersion))
                        + " of AGS or an unsupported beta version. It cannot be loaded.");
            }

            return doc.DocumentElement;
        }
    }
}
