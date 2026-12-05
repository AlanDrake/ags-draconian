using AGS.Types.Interfaces;
using System.Collections.Generic;

namespace AGS.Editor
{
    /// <summary>
    /// What ProjectScripts.RefreshFromDisk found: the scripts it read again, the scripts modified in
    /// memory whose file changed too (left as they are), and those whose file is gone or cannot be read
    /// (they keep their text).
    /// </summary>
    public sealed class ScriptRefresh
    {
        public ScriptRefresh(IReadOnlyList<IScript> readAgain, IReadOnlyList<IScript> conflicts, IReadOnlyList<IScript> unreadable)
        {
            ReadAgain = readAgain;
            Conflicts = conflicts;
            Unreadable = unreadable;
        }

        public IReadOnlyList<IScript> ReadAgain { get; }

        public IReadOnlyList<IScript> Conflicts { get; }

        public IReadOnlyList<IScript> Unreadable { get; }
    }
}
