using System.Collections.Generic;

namespace AGS.Editor
{
    /// <summary>
    /// Where an element is in a list that EntityPaths.Insert and Remove change: its folder (the folder object of a
    /// list kept in folders, null for another list), its index in the folder or the list, its ID, and for a GUI's
    /// control its z-order (null: the control's own). What Insert and Remove return also says whether the ID is
    /// among the game's free IDs (a view's, which a new view takes first) and, from Remove, how many other elements
    /// got a new ID, which settings that name a GUI by its ID it made 0 (none), which audio folders it gave the first
    /// audio type and which characters it gave no starting room.
    /// </summary>
    public sealed class ListPlace
    {
        public ListPlace(object folder, int index, int id, int? zOrder = null)
            : this(folder, index, id, zOrder, false, 0)
        {
        }

        internal ListPlace(object folder, int index, int id, int? zOrder, bool idFree, int renumbered,
            IReadOnlyDictionary<string, int> settingsMadeNone = null, IReadOnlyList<object> foldersMadeFirstType = null,
            IReadOnlyList<AGS.Types.Character> charactersWithoutRoom = null)
        {
            CharactersWithoutRoom = charactersWithoutRoom ?? new AGS.Types.Character[0];
            SettingsMadeNone = settingsMadeNone ?? new Dictionary<string, int>();
            FoldersMadeFirstType = foldersMadeFirstType ?? new object[0];
            Folder = folder;
            Index = index;
            ID = id;
            ZOrder = zOrder;
            IDFree = idFree;
            Renumbered = renumbered;
        }

        public object Folder { get; }

        public int Index { get; }

        public int ID { get; }

        public int? ZOrder { get; }

        /// <summary>
        /// From Insert: whether the ID was among the game's free IDs before the insert; from Remove: whether it is
        /// now. Only a view's ID is ever free.
        /// </summary>
        public bool IDFree { get; }

        /// <summary>
        /// From Remove: how many other elements got a new ID (those above it, which moved down); 0 elsewhere.
        /// </summary>
        public int Renumbered { get; }

        /// <summary>
        /// From a GUI's Remove: the settings that name a GUI by its ID (Settings.TextWindowGUI, DialogOptionsGUI,
        /// ThoughtGUI) that it made 0, none, with the values they had: the one that named the GUI, and at ID 0 one that
        /// named the GUI above it. Insert gives each of them back where it is still 0. Empty elsewhere.
        /// </summary>
        public IReadOnlyDictionary<string, int> SettingsMadeNone { get; }

        /// <summary>
        /// From an audio type's delete: the audio clip folders whose default type (AudioClipFolder.DefaultType) was the
        /// type, which it gave the first type. Insert gives each of them the type back. Empty elsewhere.
        /// </summary>
        public IReadOnlyList<object> FoldersMadeFirstType { get; }

        /// <summary>
        /// From a room's Remove: the characters that started in the room, which it gave no starting room (-1). Insert
        /// gives the room back to each of them that still has none. Empty elsewhere.
        /// </summary>
        public IReadOnlyList<AGS.Types.Character> CharactersWithoutRoom { get; }
    }
}
