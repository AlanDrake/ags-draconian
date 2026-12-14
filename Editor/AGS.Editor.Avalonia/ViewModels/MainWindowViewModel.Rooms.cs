using System.Globalization;
using System.Threading.Tasks;
using AGS.Types;

namespace AGS.Editor.ViewModels
{
    /// <summary>
    /// What the window does for rooms beyond their documents: New room... in the Rooms node and a room folder asks the
    /// number (the first free one offered) and opens the room made (RoomList.NewRoom, one command); a room's mask
    /// resolution, which the core's set refuses, is changed in the grid as the core's command (MaskResolutionCommand),
    /// after a question when the new one is coarser.
    /// </summary>
    public sealed partial class MainWindowViewModel
    {
        public const string NEW_ROOM_NUMBER = "The new room's number (0 to 999; 300 and above keep no state):";
        // The WinForms editor's question (RoomsComponent.AdjustRoomMaskResolution)
        public const string COARSER_MASKS_QUESTION = "The new mask resolution is smaller and this will reduce mask's precision and some pixels may be lost in the process. Do you want to proceed?";

        /// <summary>
        /// New room... of a node's menu: the number asked, the room made in the node's folder, then opened. Returns its
        /// document, or null when the question was closed or the number refused (told).
        /// </summary>
        public async Task<RoomDocumentViewModel> NewRoomInTree(TreeNewEntry entry)
        {
            if (Project == null || Dialogs == null)
            {
                return null;
            }
            Game game = Project.Game;
            string answer = await Dialogs.Prompt(NEW_ROOM_NUMBER, RoomList.FirstFreeNumber(game).ToString(CultureInfo.InvariantCulture));
            if (answer == null)
            {
                return null;
            }
            if (!int.TryParse(answer.Trim(), NumberStyles.Integer, CultureInfo.InvariantCulture, out int number))
            {
                await Dialogs.ShowMessage("\"" + answer + "\" is no room number.");
                return null;
            }
            IProjectCommand command = RunTreeCommand(() =>
                ListChangeCommand.Insert(game, entry.ListPath, new object[] { RoomList.NewRoom(game, number) }, entry.Folder));
            return command != null ? OpenRoom(number) : null;
        }

        // A property that the core's set refuses and that the program's grid takes through its own command: a room's mask
        // resolution
        private static bool TakesRefusedProperty(object target, string name)
        {
            return target is Room && name == nameof(Room.MaskResolution);
        }

        // A room's new mask resolution: a coarser one asks first; the command rescales the masks
        private async Task MaskResolutionCommit(PropertyRowViewModel row, Room room, object value)
        {
            int resolution;
            try
            {
                resolution = (int)PropertyAccess.Convert(room, PropertyAccess.Find(room, row.Name), value);
            }
            catch (AGSEditorException)
            {
                row.Grid.Reload();
                return;
            }
            if (resolution == room.MaskResolution)
            {
                return;
            }
            if (resolution > room.MaskResolution && !await Agreed(COARSER_MASKS_QUESTION))
            {
                row.Grid.Reload();
                return;
            }
            RunTreeCommand(() => MaskResolutionCommand.Create(Project.Game, room, resolution));
            row.Grid.Reload();
        }
    }
}
