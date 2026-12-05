using AGS.Types;
using System.Collections.Generic;

namespace AGS.Editor
{
    /// <summary>
    /// Finds the script names that are free in a game (and in a room).
    /// </summary>
    public static class ScriptNames
    {
        public static string GetFirstAvailableScriptName(Game game, string namePrefix, int startIndex = 1, Room room = null, List<int> skipIDs = null)
        {
            int tryIndex = startIndex;
            string tryName = null;
            bool canUseName = false;
            while (!canUseName)
            {
                if (skipIDs != null)
                {
                    while (skipIDs.IndexOf(tryIndex) >= 0) tryIndex++;
                }

                tryName = namePrefix + tryIndex;
                canUseName = !game.IsScriptNameAlreadyUsed(tryName, null);
                if (canUseName && room != null)
                    canUseName = !room.IsScriptNameAlreadyUsed(tryName, null);
                if (!canUseName)
                {
                    tryIndex++;
                }
                else if (skipIDs != null)
                {
                    skipIDs.Add(tryIndex);
                }
            }
            return tryName;
        }

        public static string GetFirstAvailableScriptName(Game game, string namePrefix, List<int> skipIDs)
        {
            return GetFirstAvailableScriptName(game, namePrefix, 1, null, skipIDs);
        }
    }
}
