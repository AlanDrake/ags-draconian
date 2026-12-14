using System.Linq;
using AGS.Editor.Components;
using AGS.Editor.Panes.Room;

namespace AGS.Editor.ViewModels
{
    /// <summary>
    /// A room document's design data, the room's user file (room&lt;n&gt;.crm.user, RoomDesignData): the layers' and
    /// items' visible and locked marks and the selected node, read when the room opens and written when they changed,
    /// at the project's save and when the document closes. It is no undo step and never marks the room modified.
    /// </summary>
    public sealed partial class RoomDocumentViewModel
    {
        // The selected node's path when the design data was last read or written
        private string _savedPath;
        private string _designWarning;

        /// <summary>
        /// The design data's warning: the file could not be read (the marks are the defaults), or not written; empty
        /// without one.
        /// </summary>
        public string DesignWarning
        {
            get { return _designWarning ?? string.Empty; }
            private set
            {
                if (SetField(ref _designWarning, value))
                {
                    OnPropertyChanged(nameof(HasDesignWarning));
                }
            }
        }

        public bool HasDesignWarning
        {
            get { return !string.IsNullOrEmpty(_designWarning); }
        }

        /// <summary>
        /// Whether the marks or the selected node differ from the room's user file.
        /// </summary>
        public bool DesignModified
        {
            get { return Layers.Any(layer => layer.Modified) || SelectedPath != _savedPath; }
        }

        // The selected node as the user file stores it
        private string SelectedPath
        {
            get { return LayerTree.GetPath(_selectedNode ?? LayerTree.Root); }
        }

        // The marks and the selection of the room's user file; without it, every layer hidden; a file that cannot be read
        // is the warning, with the defaults
        private void LoadDesign()
        {
            string path;
            string error = RoomDesignData.Load(Room.UserFileName, LayerTree, out path);
            if (error != null)
            {
                DesignWarning = error;
            }
            else if (path != null)
            {
                RoomLayerNode node = LayerTree.FindByPath(path);
                if (node != null && node != LayerTree.Root)
                {
                    SelectedNode = node;
                }
            }
            MarkDesignSaved();
        }

        private void MarkDesignSaved()
        {
            foreach (RoomLayer layer in Layers)
            {
                layer.Modified = false;
            }
            _savedPath = SelectedPath;
        }

        /// <summary>
        /// Writes the room's user file when the design changed (DesignModified), without a question; a write that fails
        /// is the warning. Returns whether the file holds the design.
        /// </summary>
        public bool SaveDesign()
        {
            // A room that no save wrote yet has no folder: nothing is made for its user file alone
            if (!DesignModified || !System.IO.Directory.Exists(Room.Directory))
            {
                return true;
            }
            string warning = RoomDesignData.Save(Room.UserFileName, LayerTree, SelectedPath);
            if (warning != null)
            {
                DesignWarning = warning;
                return false;
            }
            DesignWarning = null;
            MarkDesignSaved();
            return true;
        }
    }
}
