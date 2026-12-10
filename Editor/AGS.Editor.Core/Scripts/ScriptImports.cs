using AGS.Types;
using System.Collections.Generic;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// Which headers a script imports: the headers that are not the game's own (the built-in one, the generated ones,
    /// the plugins'), which the caller gives in their order, then the game's module headers in the order of the
    /// scripts' list, up to the script's own header.
    /// </summary>
    public static class ScriptImports
    {
        /// <summary>
        /// Finds a script header corresponding to this script.
        /// If the given script is a header itself, then returns it.
        /// Returns null if this script does not have a header pair.
        /// </summary>
        public static Script HeaderFor(Game game, Script script)
        {
            if (script.IsHeader) return script;
            foreach (ScriptAndHeader sh in game.RootScriptFolder.AllItemsFlat)
            {
                if (sh.Script.UniqueKey == script.UniqueKey)
                    return sh.Header;
            }
            return null;
        }

        /// <summary>
        /// The headers that are not the game's own, then the game's module headers.
        /// </summary>
        public static List<Script> AllHeaders(Game game, IEnumerable<Script> internalHeaders)
        {
            List<Script> scripts = new List<Script>(internalHeaders);

            foreach (ScriptAndHeader script in game.RootScriptFolder.AllItemsFlat)
            {
                scripts.Add(script.Header);
            }
            return scripts;
        }

        /// <summary>
        /// Gets all script headers that are supposed to be imported into the given
        /// script: according to the current AGS rules these are all headers preceding
        /// this script in the list. Includes the script's own header, if available.
        /// </summary>
        public static List<Script> ImportedHeaders(Game game, Script script, IList<Script> internalHeaders, bool onlyInternal = false)
        {
            Script header = HeaderFor(game, script);
            int hkey = header != null ? header.UniqueKey : -1;
            var allHeaders = onlyInternal ? internalHeaders : AllHeaders(game, internalHeaders);
            var list = allHeaders.TakeWhile(s => s.UniqueKey != hkey).ToList();
            if (header != null)
                list.Add(header);
            return list;
        }
    }
}
