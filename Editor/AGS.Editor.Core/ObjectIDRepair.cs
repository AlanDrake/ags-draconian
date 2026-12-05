using AGS.Types;
using System.Collections.Generic;
using System.Linq;
using System.Text;

namespace AGS.Editor
{
    /// <summary>
    /// Repairs the sequences of IDs in the object lists of a game: the gaps and the duplicates that an
    /// earlier program error or an edit by hand leaves.
    /// </summary>
    public static class ObjectIDRepair
    {
        private delegate TItem CreateFillerItem<TItem>(int id, List<int> skipIDs);

        private class ProcIDErrorsState
        {
            // SkipFillerIndex saves filler indexes used during current processing.
            // This is necessary when generating script name, because Game is not updated
            // while we are creating fillers, and we need to know which script names we've already
            // taken during generation.
            public List<int> SkipFillerIndex = new List<int>();
            // FillerRecord list gathers counts of object fillers created, per type.
            public SortedList<string, int> FillerRecord = new SortedList<string, int>();
            // DuplicatesRecord list gathers counts of object with duplicate IDs resolved, per type.
            public SortedList<string, int> DuplicatesRecord = new SortedList<string, int>();

            // Contains temporary references to fillers created during *the last* object type processing.
            public List<IHasID> Fillers = new List<IHasID>();
            // Contains temporary references to duplicates found during *the last* object type processing.
            public List<IHasID> Duplicates = new List<IHasID>();
        }

        private static void HandleObjectIDErrorsImpl<TItem>(IEnumerable<TItem> items,
            string friendlyTypeName, int startID, ProcIDErrorsState state, CreateFillerItem<TItem> createFiller)
            where TItem : IHasID
        {
            // We don't know if the input list is sorted, so copy item refs to temp list and sort
            List<TItem> sortedList = items.ToList();
            sortedList.Sort();

            state.Fillers.Clear();
            state.Duplicates.Clear();
            int presentItems = 0; // only currently present, not counting generated fillers
            int expectID = startID;
            // Since the items are already sorted in the order of item ID,
            // then we cannot introduce duplicates by inserting fillers.
            foreach (var item in sortedList)
            {
                presentItems++;
                // Since list is sorted, the duplicates are found when the next item has
                // the previous ID.
                if (item.ID < expectID)
                {
                    state.Duplicates.Add(item);
                    continue;
                }

                for (; expectID < item.ID; ++expectID)
                {
                    state.Fillers.Add(createFiller(expectID, state.SkipFillerIndex));
                }
                expectID++;
            }

            // Keep records of created fillers and found duplicates
            if (state.Fillers.Count > 0)
            {
                state.FillerRecord[friendlyTypeName] = state.FillerRecord.GetOrDefault(friendlyTypeName, 0) + state.Fillers.Count;
            }
            // Resolve ID duplicates by moving them to the back of the list;
            // we do this simply be assigning new IDs, their positions will be fixed when the list is sorted next time.
            if (state.Duplicates.Count > 0)
            {
                int newID = presentItems - state.Duplicates.Count + state.Fillers.Count;
                foreach (var dup in state.Duplicates)
                    dup.ID = newID++;
                state.DuplicatesRecord[friendlyTypeName] = state.DuplicatesRecord.GetOrDefault(friendlyTypeName, 0) + state.Duplicates.Count;
            }
        }

        /// <summary>
        /// Fills ID gaps in a BaseFolderCollection (any item list which is represented by folder tree).
        /// </summary>
        private static void HandleObjectIDErrors<TItem, TFolder>(BaseFolderCollection<TItem, TFolder> folder,
            string friendlyTypeName, int startID, ProcIDErrorsState state, CreateFillerItem<TItem> createFiller)
            where TItem : class, IHasID, IToXml
            where TFolder : BaseFolderCollection<TItem, TFolder>
        {
            HandleObjectIDErrorsImpl(folder.AllItemsFlat, friendlyTypeName, startID, state, createFiller);
            // Add fillers to the root folder, and request a full resort
            if (state.Fillers.Count > 0)
            {
                foreach (var filler in state.Fillers)
                    folder.Items.Add(filler as TItem);
            }
            // Resolved duplicates (which already have new IDs) will be moved to their places during Sort().
            if (state.Fillers.Count > 0 || state.Duplicates.Count > 0)
                folder.Sort(true);
        }

        /// <summary>
        /// Fills ID gaps in a plain List (any item list which does not have folders).
        /// </summary>
        private static void HandleObjectIDErrors<TItem>(IList<TItem> list, string friendlyTypeName,
            int startID, ProcIDErrorsState state, CreateFillerItem<TItem> createFiller)
            where TItem : class, IHasID
        {
            HandleObjectIDErrorsImpl(list, friendlyTypeName, startID, state, createFiller);
            // Insert fillers into their respective index slots in the list.
            // This should work, assuming the fillers are arranged in the order of IDs,
            // and the list will expand after each insertion, providing a place for the next one.
            if (state.Fillers.Count > 0)
            {
                foreach (var filler in state.Fillers)
                    list.Insert(filler.ID, filler as TItem);
            }
            // Resolve ID duplicates (which already have new IDs) by moving them to the back of the list;
            // this is done after already (possibly) adding gap fillers.
            if (state.Duplicates.Count > 0)
            {
                foreach (var dup in state.Duplicates)
                {
                    list.Remove(dup as TItem);
                    list.Add(dup as TItem);
                }
            }
        }

        /// <summary>
        /// Most of the object lists in AGS game are required to have no gaps in IDs,
        /// with small number of exceptions (Views and Sprites). If we've just loaded
        /// a Game, we should have the object lists sorted by ID. See if any IDs are
        /// missing, and fill these gaps with dummy filler objects; an item whose ID another
        /// item has already gets the next free ID at the end of its list. Returns the report
        /// for the user of the fillers added, or null when none was added (renumbered
        /// duplicates are not reported).
        /// </summary>
        public static string FillGapsAndRenumberDuplicates(Game game)
        {
            ProcIDErrorsState state = new ProcIDErrorsState();
            HandleObjectIDErrors(game.RootAudioClipFolder, "Audio Clip", 0, state,
                (int id, List<int> skipIDs) => {
                    return new AudioClip(id, ScriptNames.GetFirstAvailableScriptName(game, "filler", skipIDs), game.GetNextAudioIndex()); });
            HandleObjectIDErrors(game.AudioClipTypes, "Audio Clip Type", AudioClipType.FIRST_VALID_ID, state,
                (int id, List<int> skipIDs) => {
                    return new AudioClipType(id, ScriptNames.GetFirstAvailableScriptName(game, "filler", skipIDs)); });
            HandleObjectIDErrors(game.RootCharacterFolder, "Character", 0, state,
                (int id, List<int> skipIDs) => {
                    return new Character(id, ScriptNames.GetFirstAvailableScriptName(game, "filler", skipIDs)); });
            HandleObjectIDErrors(game.Cursors, "Cursor", 0, state,
                (int id, List<int> skipIDs) => {
                    return new MouseCursor(id, ScriptNames.GetFirstAvailableScriptName(game, "filler", skipIDs)); });
            HandleObjectIDErrors(game.Dialogs, "Dialog", 0, state,
                // FIXME: Dialogs are more complicated to create now, need to add both Dialog and DialogRef!!
                (int id, List<int> skipIDs) => {
                    return new Dialog(id, ScriptNames.GetFirstAvailableScriptName(game, "filler", skipIDs)); });
            HandleObjectIDErrors(game.Fonts, "Font", 0, state,
                (int id, List<int> skipIDs) => {
                    return new Font(id, ScriptNames.GetFirstAvailableScriptName(game, "filler", skipIDs)); });
            HandleObjectIDErrors(game.RootGUIFolder, "GUI", 0, state,
                (int id, List<int> skipIDs) => {
                    var gui = new NormalGUI(id, ScriptNames.GetFirstAvailableScriptName(game, "filler", skipIDs));
                    gui.Visible = false; // filler guis must be hidden by default
                    // the size of a new GUI: a load refuses a GUI of size 0
                    System.Drawing.Size size = NormalGUI.DefaultSize(game.Settings.CustomResolution);
                    gui.Width = size.Width;
                    gui.Height = size.Height;
                    return gui; });
            foreach (GUI gui in game.GUIs)
            {
                HandleObjectIDErrors(gui.Controls, "GUI Controls", 0, state,
                (int id, List<int> skipIDs) => {
                    var label = new GUILabel(id, ScriptNames.GetFirstAvailableScriptName(game, "filler", skipIDs));
                    label.Visible = false; // filler guis must be hidden by default
                    // the smallest size a load accepts (GUIControl.Width, Height)
                    label.Width = 1;
                    label.Height = 1;
                    return label;
                });
            }
            HandleObjectIDErrors(game.RootInventoryItemFolder, "Inventory Item", 0, state,
                (int id, List<int> skipIDs) => {
                    return new InventoryItem(id, ScriptNames.GetFirstAvailableScriptName(game, "filler", skipIDs)); });

            // NOTE: Views are allowed to have gaps in IDs, so dont process them here

            if (state.FillerRecord.Count > 0)
            {
                StringBuilder sb = new StringBuilder();
                sb.AppendLine("There are gaps found in some of the game object lists: their numeric IDs are not sequential. This could have happened in case of an earlier program error, or if the game files have been edited by hand.");
                sb.AppendLine();
                sb.AppendLine("The editor will fill these gaps with the dummy \"filler\" objects now. This is required in order to keep the object lists sequential, and existing object IDs unchanged.");
                sb.AppendLine("You may decide what to do with these filler objects on your own afterwards.");
                sb.AppendLine();
                sb.AppendLine("Following number of fillers have been added:");
                foreach (var record in state.FillerRecord)
                {
                    sb.AppendLine($"- {record.Key}(s): {record.Value}");
                }
                return sb.ToString();
            }
            return null;
        }
    }
}
