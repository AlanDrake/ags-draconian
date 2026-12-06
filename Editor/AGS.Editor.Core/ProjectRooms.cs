using System;
using System.Xml;

namespace AGS.Editor
{
    /// <summary>
    /// The files of a project's rooms.
    /// </summary>
    public static class ProjectRooms
    {
        /// <summary>
        /// Writes a room's data.xml, creating or replacing the file: save writes the document into the
        /// writer (Room.ToXmlDocument().Save, or the Save of a document read and changed), which makes it
        /// UTF-8 without a byte order mark and indented, as every editor of this format wrote it (C5).
        /// </summary>
        public static void WriteDataXml(string fileName, Action<XmlWriter> save)
        {
            using (var writer = new XmlTextWriter(fileName, Types.Utilities.UTF8))
            {
                writer.Formatting = Formatting.Indented;
                save(writer);
            }
        }
    }
}
