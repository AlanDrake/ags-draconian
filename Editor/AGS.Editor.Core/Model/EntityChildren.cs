using System.Collections.Generic;

namespace AGS.Editor
{
    /// <summary>
    /// A part of the children of a path (EntityPaths.Children): the entries from an offset, at most a
    /// limit of them, and the count of all.
    /// </summary>
    public sealed class EntityChildren
    {
        public EntityChildren(IReadOnlyList<EntityEntry> entries, int offset, int total)
        {
            Entries = entries;
            Offset = offset;
            Total = total;
        }

        public IReadOnlyList<EntityEntry> Entries { get; }

        public int Offset { get; }

        public int Total { get; }

        /// <summary>
        /// Children follow the entries: the limit cut the list.
        /// </summary>
        public bool Cut
        {
            get { return Offset + Entries.Count < Total; }
        }
    }
}
