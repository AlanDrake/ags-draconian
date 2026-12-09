using System.Collections.Generic;

namespace AGS.Editor
{
    /// <summary>
    /// A node of the project tree as ProjectTreeNodes gives it: the ID, label and icon key the WinForms
    /// editor's tree gives the node, whether it is shown greyed out, the model object it stands for and the
    /// nodes below it.
    /// </summary>
    public sealed class ProjectTreeNode
    {
        private static readonly ProjectTreeNode[] NoChildren = new ProjectTreeNode[0];

        public ProjectTreeNode(string id, string label, string iconKey, object item, bool greyedOut = false,
            IReadOnlyList<ProjectTreeNode> children = null)
        {
            ID = id;
            Label = label;
            IconKey = iconKey;
            Item = item;
            GreyedOut = greyedOut;
            Children = children ?? NoChildren;
        }

        /// <summary>
        /// The node's ID in the WinForms editor's tree, which its component reads back when the node is chosen.
        /// </summary>
        public string ID { get; }

        public string Label { get; }

        /// <summary>
        /// The key of the node's icon, as the WinForms editor registers it ("CharactersIcon", "RoomIcon"):
        /// one of ProjectTreeNodes.IconKeys.
        /// </summary>
        public string IconKey { get; }

        public bool GreyedOut { get; }

        /// <summary>
        /// The model object or list the node stands for (a Character, a folder, an UnloadedRoom, a Script,
        /// game.Fonts), null for a node that stands for none.
        /// </summary>
        public object Item { get; }

        public IReadOnlyList<ProjectTreeNode> Children { get; }
    }
}
