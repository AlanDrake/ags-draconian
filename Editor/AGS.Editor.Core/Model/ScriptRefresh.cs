using AGS.Types.Interfaces;
using System.Collections.Generic;

namespace AGS.Editor
{
    /// <summary>
    /// What the refresh before a call found: the scripts that ProjectScripts.RefreshFromDisk read again, the
    /// scripts modified in memory whose file changed too (left as they are), and those whose file is gone or
    /// cannot be read (they keep their text); with the rooms that ProjectRooms.RefreshFromDisk dropped to be
    /// read again from their data.xml, and whether that cut the history of the changes (WithRooms).
    /// </summary>
    public sealed class ScriptRefresh
    {
        private static readonly IReadOnlyList<int> NoRooms = new int[0];

        public ScriptRefresh(IReadOnlyList<IScript> readAgain, IReadOnlyList<IScript> conflicts, IReadOnlyList<IScript> unreadable)
        {
            ReadAgain = readAgain;
            Conflicts = conflicts;
            Unreadable = unreadable;
            RoomsReadAgain = NoRooms;
        }

        public IReadOnlyList<IScript> ReadAgain { get; }

        public IReadOnlyList<IScript> Conflicts { get; }

        public IReadOnlyList<IScript> Unreadable { get; }

        /// <summary>
        /// The numbers of the rooms dropped to be read again from their data.xml (ProjectRooms.RefreshFromDisk).
        /// </summary>
        public IReadOnlyList<int> RoomsReadAgain { get; private set; }

        /// <summary>
        /// A command named a room read again, so every command went from the stack (CommandStack.ForgetHistory).
        /// </summary>
        public bool HistoryCut { get; private set; }

        /// <summary>
        /// The refresh of the scripts with what the refresh of the rooms did.
        /// </summary>
        public ScriptRefresh WithRooms(IReadOnlyList<int> roomsReadAgain, bool historyCut)
        {
            return new ScriptRefresh(ReadAgain, Conflicts, Unreadable) { RoomsReadAgain = roomsReadAgain, HistoryCut = historyCut };
        }
    }
}
