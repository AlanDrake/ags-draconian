using System;
using System.Collections.Generic;
using System.Text;
using System.Xml;

namespace AGS.Types
{
    public class UnloadedRoomFolders : FolderListHybrid<IRoom, UnloadedRoomFolder>
    {
        public UnloadedRoomFolders() : base(new UnloadedRoomFolder()) { }

        public UnloadedRoomFolders(string name) : base(new UnloadedRoomFolder(name)) { }

        public UnloadedRoomFolders(XmlNode node, XmlNode parentNodeForBackwardsCompatability) :
            base(new UnloadedRoomFolder(node, parentNodeForBackwardsCompatability)) { }
    }

    public class UnloadedRoomFolder : BaseFolderCollection<IRoom, UnloadedRoomFolder>
    {
        public const string MAIN_UNLOADED_ROOM_FOLDER_NAME = "Main";
        private const string XML_ATTRIBUTE_DEBUG_ONLY = "DebugOnly";

        public UnloadedRoomFolder(string name) : base(name) { }

        public UnloadedRoomFolder() : this("Default") { }

        public UnloadedRoomFolder(XmlNode node, XmlNode parentNodeForBackwardsCompatability) :
            base(node, parentNodeForBackwardsCompatability)
        {
            DebugOnly = ReadDebugOnly(node);
        }

        private UnloadedRoomFolder(XmlNode node) : base(node)
        {
            DebugOnly = ReadDebugOnly(node);
        }

        /// <summary>
        /// Whether a release build leaves out the rooms of this folder and of the folders in it.
        /// An attribute of the folder's element in Game.agf, written only when set.
        /// </summary>
        public bool DebugOnly { get; set; }

        private static bool ReadDebugOnly(XmlNode node)
        {
            XmlAttribute attribute = node?.Attributes?[XML_ATTRIBUTE_DEBUG_ONLY];
            return attribute != null && Convert.ToBoolean(attribute.Value);
        }

        protected override void ToXmlAttributes(XmlTextWriter writer)
        {
            if (DebugOnly)
            {
                writer.WriteAttributeString(XML_ATTRIBUTE_DEBUG_ONLY, "True");
            }
        }

        /// <summary>
        /// The outermost folder marked DebugOnly among this folder and the folders in it that
        /// hold the room; null if none is, or the room is not in this folder.
        /// </summary>
        public UnloadedRoomFolder FindDebugOnlyFolderOf(IRoom room)
        {
            UnloadedRoomFolder found;
            FindDebugOnlyFolder(folder => folder.Items.Contains(room), out found);
            return found;
        }

        /// <summary>
        /// The outermost folder marked DebugOnly among this folder and the folders in it on the
        /// way to the given folder, that one included; null if none is, or the folder is not
        /// in this folder.
        /// </summary>
        public UnloadedRoomFolder FindDebugOnlyFolderOf(UnloadedRoomFolder target)
        {
            UnloadedRoomFolder found;
            FindDebugOnlyFolder(folder => folder == target, out found);
            return found;
        }

        // Returns whether the target is in this folder; debugOnlyFolder is the outermost folder
        // marked DebugOnly on the way, assigned on the way back up
        private bool FindDebugOnlyFolder(Predicate<UnloadedRoomFolder> holdsTarget, out UnloadedRoomFolder debugOnlyFolder)
        {
            debugOnlyFolder = null;
            bool found = holdsTarget(this);
            for (int i = 0; !found && i < SubFolders.Count; ++i)
            {
                found = SubFolders[i].FindDebugOnlyFolder(holdsTarget, out debugOnlyFolder);
            }
            if (found && DebugOnly)
            {
                debugOnlyFolder = this;
            }
            return found;
        }

        public override UnloadedRoomFolder CreateChildFolder(string name)
        {
            return new UnloadedRoomFolder(name);
        }

        protected override string OverrideXmlItemListNodeName()
        {
            return "UnloadedRooms";
        }

        public IRoom FindUnloadedRoomByID(int unloadedRoomNumber, bool recursive)
        {
            return FindItem(IsItem, unloadedRoomNumber, recursive);
        }

        protected override void FromXmlBackwardsCompatability(System.Xml.XmlNode parentNodeForBackwardsCompatability, System.Version xmlVersion)
        {
            Init(MAIN_UNLOADED_ROOM_FOLDER_NAME);
            foreach (XmlNode unloadedRoomNode in SerializeUtils.GetChildNodesOrEmpty(parentNodeForBackwardsCompatability, "Rooms"))
            {
                _items.Add(new UnloadedRoom(unloadedRoomNode));
            }
        }

        protected override UnloadedRoomFolder CreateFolder(XmlNode node, System.Version xmlVersion)
        {
            return new UnloadedRoomFolder(node);
        }

        protected override IRoom CreateItem(XmlNode node, System.Version xmlVersion)
        {
            return new UnloadedRoom(node);            
        }

        private bool IsItem(IRoom unloadedRoom, int unloadedRoomNumber)
        {
            return unloadedRoom.Number == unloadedRoomNumber;
        }

    }
}
