using System;
using System.Collections.Generic;
using System.IO;
using System.Xml;
using AGS.Editor.Panes.Room;
using AGS.Types;

namespace AGS.Editor.Components
{
    /// <summary>
    /// The design-time data of a room, its user file (Room.UserFileName, "room&lt;n&gt;.crm.user"): each layer's
    /// visibility and lock and its items' (DesignTimeProperties), and the layer tree's selected node, as a path
    /// (RoomLayerTree.GetPath). Read and written over a room's layer tree, without a view and without a message: a
    /// file that cannot be read is an error text, a write that fails a warning text, which the caller shows.
    /// -----------------------------------------------------------------------
    /// [ivan-mogilko] As of now design-time information is stored separately
    /// from the room objects, inside the IRoomEditorFilter classes. This is a
    /// temporary solution based on @tzachshabtay's original UI code. Partially
    /// the reason I kept this approach is that I was not confident in the best
    /// direction at this time.
    ///
    /// In the future it would be a good idea to develop a concept of a
    /// design-time only properties "layer" over game objects. The question is
    /// how these properties should be implemented. They could be added
    /// directly in the entity classes, but in such case there has to be a way
    /// to distinct which of the properties are serialized as a game data and
    /// which as "user" data (property attributes?). On the other hand they
    /// could be implemented as a separate class paired with game entity and
    /// linked by some kind of a table, or attached otherwise (as component).
    /// </summary>
    public static class RoomDesignData
    {
        private const string XML_DATA_ROOT_NODE = "AGSRoomUserData";
        private const string XML_ROOM_NODE = "Room";
        private const string XML_ROOM_SELECTION = "SelectedItem";
        private const string XML_SELITEM_ATTRIB_PATH = "BreadcrumbPath"; // named for the bar before the layer tree; kept for existing files
        private const string XML_ROOM_LAYERS_NODE = "Layers";
        private const string XML_LAYER_ELEM_VISIBLE = "Visible";
        private const string XML_LAYER_ELEM_LOCKED = "Locked";
        private const string XML_LAYER_ITEMS_NODE = "Items";
        private const string XML_LAYER_ITEM_NODE = "Item";
        private const string XML_ITEM_ATTRIB_ID = "ID";
        private const int CURRENT_DATA_VERSION_INDEX = 2;

        /// <summary>
        /// What the text of a file that cannot be read starts with.
        /// </summary>
        public const string READ_FAILED = "Unable to read the room design-time preferences. This SHOULD NOT affect the actual game data, but the design-time state of all room items will be reset.";

        /// <summary>
        /// What the text of a write that fails starts with.
        /// </summary>
        public const string WRITE_FAILED = "Unable to write the room design-time preferences. Ensure that you have write access to the game folder, and that the file is not already open";

        // What a file holds for a layer, read before anything is applied
        private sealed class LayerData
        {
            public IRoomLayer Layer;
            public bool? Visible;
            public bool? Locked;
            public readonly List<KeyValuePair<DesignTimeProperties, DesignTimeProperties>> Items =
                new List<KeyValuePair<DesignTimeProperties, DesignTimeProperties>>();
        }

        /// <summary>
        /// Reads the room's user file into the layers of the tree: each layer's Visible and Locked and its items'
        /// design-time properties, by the layer's name and the item's ID (an unknown layer or item, or an item
        /// without an ID, is left out). The whole file is read before anything is applied: a file that cannot be
        /// read changes nothing and gives the error text (READ_FAILED and why); a missing file changes nothing and
        /// gives null, as a file read. selectedPath: the selection the file stores (RoomLayerTree.FindByPath), null
        /// when none; the caller selects it after the layers, so that selecting a hidden layer shows it.
        /// </summary>
        public static string Load(string fileName, RoomLayerTree tree, out string selectedPath)
        {
            selectedPath = null;
            // User file missing is a valid case, and we simply skip deserialization
            if (!File.Exists(fileName))
                return null;

            var layers = new List<LayerData>();
            string path = null;
            try
            {
                XmlDocument doc = new XmlDocument();
                doc.Load(fileName);
                // Copy header style from Game.agf and Game.agf.user
                // TODO: unify all xml header read/write?
                if (doc.DocumentElement.Name != XML_DATA_ROOT_NODE)
                {
                    throw new AGSEditorException("Invalid room user data file. The file was corrupted, edited by hand or saved by incompatible version of AGS.");
                }
                string userDataSavedWithEditorVersion = null;
                XmlAttribute editorVersionNode = doc.DocumentElement.Attributes[ProjectFormat.XML_ATTRIBUTE_EDITOR_VERSION];
                if (editorVersionNode != null)
                {
                    userDataSavedWithEditorVersion = editorVersionNode.InnerText;
                }
                int? versionIndex = null;
                XmlAttribute versionIndexNode = doc.DocumentElement.Attributes[ProjectFormat.XML_ATTRIBUTE_VERSION_INDEX];
                if (versionIndexNode != null)
                    versionIndex = Convert.ToInt32(versionIndexNode.InnerText);
                if (!versionIndex.HasValue || (versionIndex < 1) || (versionIndex > CURRENT_DATA_VERSION_INDEX))
                {
                    throw new AGSEditorException("This game's user data file is from " +
                        ((userDataSavedWithEditorVersion == null) ? "a newer version" : ("version " + userDataSavedWithEditorVersion))
                        + " of AGS or an unsupported beta version. Please check the AGS website for a newer version of the editor.");
                }

                // Now parse actual data
                XmlNode node = doc.DocumentElement.SelectSingleNode(XML_ROOM_NODE);
                if (node != null)
                {
                    ReadLayers(tree, node.SelectSingleNode(XML_ROOM_LAYERS_NODE), layers);
                    XmlNode selectedObject = node.SelectSingleNode(XML_ROOM_SELECTION);
                    if (selectedObject != null && selectedObject.Attributes[XML_SELITEM_ATTRIB_PATH] != null)
                    {
                        path = selectedObject.Attributes[XML_SELITEM_ATTRIB_PATH].InnerText;
                    }
                }
            }
            catch (Exception ex) when (ex is XmlException || ex is IOException || ex is UnauthorizedAccessException ||
                ex is FormatException || ex is OverflowException || ex is AGSEditorException || ex is Types.InvalidDataException ||
                ex is System.IO.InvalidDataException || ex is ArgumentException || ex is NotSupportedException ||
                ex is System.Reflection.TargetInvocationException)
            {
                return READ_FAILED + " " + ex.Message;
            }

            // The layers first: selecting a hidden layer shows it while it stays selected
            foreach (LayerData layer in layers)
            {
                if (layer.Visible.HasValue)
                    layer.Layer.Visible = layer.Visible.Value;
                if (layer.Locked.HasValue)
                    layer.Layer.Locked = layer.Locked.Value;
                foreach (KeyValuePair<DesignTimeProperties, DesignTimeProperties> item in layer.Items)
                {
                    item.Key.Visible = item.Value.Visible;
                    item.Key.Locked = item.Value.Locked;
                }
            }
            if (!string.IsNullOrEmpty(path))
                selectedPath = path;
            return null;
        }

        private static void ReadLayers(RoomLayerTree tree, XmlNode node, List<LayerData> layers)
        {
            if (node == null)
                return;
            // Search for the layer node, if they exist then read layer preferences
            XmlNode collectionNode = node;
            foreach (IRoomLayer layer in tree.Layers)
            {
                node = collectionNode.SelectSingleNode(layer.Name);
                if (node == null)
                    continue;

                var data = new LayerData { Layer = layer };
                layers.Add(data);
                // We do not have a distinct class which would only describe necessary fields,
                // so we do this part by hand for now, trying to be compliant with SerializeUtils.
                foreach (XmlNode child in node.ChildNodes)
                {
                    string elementName = child.Name;
                    string elementValue = child.InnerText;
                    if (elementName == XML_LAYER_ELEM_VISIBLE) data.Visible = Convert.ToBoolean(elementValue);
                    else if (elementName == XML_LAYER_ELEM_LOCKED) data.Locked = Convert.ToBoolean(elementValue);
                    else if (elementName == XML_LAYER_ITEMS_NODE)
                    {
                        foreach (XmlNode itemNode in child.ChildNodes)
                        {
                            string id = itemNode.Attributes?[XML_ITEM_ATTRIB_ID]?.InnerText;
                            if (string.IsNullOrEmpty(id))
                                continue; // no ID, no way to apply the data
                            DesignTimeProperties props;
                            if (!layer.DesignItems.TryGetValue(id, out props))
                                continue; // no matching item
                            // Now read the design-time properties, into a copy until the whole file is read
                            var read = new DesignTimeProperties(props.Visible, props.Locked);
                            SerializeUtils.DeserializePropertiesFromXML(read, itemNode);
                            data.Items.Add(new KeyValuePair<DesignTimeProperties, DesignTimeProperties>(props, read));
                        }
                    }
                }
            }
        }

        /// <summary>
        /// The text of the room's user file: the selection's path, then each layer of the tree in its order with
        /// its visibility by the user's choice (RoomLayerTree.IsVisibleByUser), its lock and every item's
        /// design-time properties; indented, CRLF.
        /// </summary>
        public static string ToText(RoomLayerTree tree, string selectedPath)
        {
            StringWriter sw = new StringWriter();
            XmlTextWriter writer = new XmlTextWriter(sw);
            // Copy header style from Game.agf and Game.agf.user
            // TODO: unify all xml header read/write?
            writer.Formatting = Formatting.Indented;
            writer.WriteProcessingInstruction("xml", "version=\"1.0\" encoding=\"utf-8\"");
            writer.WriteComment("DO NOT EDIT THIS FILE. It is automatically generated by the AGS Editor, changing it manually could break your game");
            writer.WriteStartElement(XML_DATA_ROOT_NODE);
            writer.WriteAttributeString(ProjectFormat.XML_ATTRIBUTE_VERSION_INDEX, CURRENT_DATA_VERSION_INDEX.ToString());
            writer.WriteAttributeString(ProjectFormat.XML_ATTRIBUTE_EDITOR_VERSION, AGS.Types.Version.AGS_EDITOR_VERSION);

            SaveDataToXML(tree, selectedPath, writer);

            writer.WriteEndElement(); // Root node
            writer.Flush(); // Finish writing
            string text = sw.ToString();
            writer.Close();
            return text;
        }

        /// <summary>
        /// Writes the room's user file (ToText), UTF-8 without a byte order mark, replacing it. Returns null, or the
        /// warning text of a write that failed (WRITE_FAILED and why).
        /// </summary>
        public static string Save(string fileName, RoomLayerTree tree, string selectedPath)
        {
            string text = ToText(tree, selectedPath);
            try
            {
                using (StreamWriter fileOutput = new StreamWriter(fileName, false, Types.Utilities.UTF8))
                {
                    fileOutput.Write(text);
                }
                return null;
            }
            catch (Exception ex) when (ex is IOException || ex is UnauthorizedAccessException)
            {
                return WRITE_FAILED + ": " + ex.Message;
            }
        }

        /// <summary>
        /// Saves room user data into the current XML node.
        /// </summary>
        private static void SaveDataToXML(RoomLayerTree tree, string selectedPath, XmlTextWriter writer)
        {
            // We do not have a distinct class which would only describe necessary fields,
            // so we do this part by hand for now, trying to be compliant with SerializeUtils.
            writer.WriteStartElement(XML_ROOM_NODE);

            writer.WriteStartElement(XML_ROOM_SELECTION);
            writer.WriteAttributeString(XML_SELITEM_ATTRIB_PATH, selectedPath);
            writer.WriteEndElement(); // Layer node

            writer.WriteStartElement(XML_ROOM_LAYERS_NODE);
            foreach (IRoomLayer layer in tree.Layers)
            {
                writer.WriteStartElement(layer.Name);
                writer.WriteElementString(XML_LAYER_ELEM_VISIBLE, tree.IsVisibleByUser(layer).ToString());
                writer.WriteElementString(XML_LAYER_ELEM_LOCKED, layer.Locked.ToString());
                writer.WriteStartElement(XML_LAYER_ITEMS_NODE);
                foreach (var item in layer.DesignItems)
                {
                    writer.WriteStartElement(XML_LAYER_ITEM_NODE);
                    writer.WriteAttributeString(XML_ITEM_ATTRIB_ID, item.Key);
                    // Let our generic serializer handle this
                    SerializeUtils.SerializePropertiesToXML(item.Value, writer);
                    writer.WriteEndElement(); // item node
                }
                writer.WriteEndElement(); // Items collection node
                writer.WriteEndElement(); // Layer node
            }
            writer.WriteEndElement(); // Layers collection node
            writer.WriteEndElement(); // Room node
        }
    }
}
