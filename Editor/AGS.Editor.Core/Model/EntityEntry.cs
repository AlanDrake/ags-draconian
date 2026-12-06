namespace AGS.Editor
{
    /// <summary>
    /// An object or a list that EntityPaths.Children gives: its canonical path, the name of its type
    /// (EntityPaths.COLLECTION_TYPE_NAME for a list), its ID if it has one, its name (a script name, a
    /// cursor's name, a room's description), if any, and for an element of a kind kept in folders, its
    /// folder.
    /// </summary>
    public sealed class EntityEntry
    {
        public EntityEntry(string path, string typeName, int? id, string name, string folder)
        {
            Path = path;
            TypeName = typeName;
            ID = id;
            Name = name;
            Folder = folder;
        }

        public string Path { get; }

        public string TypeName { get; }

        public int? ID { get; }

        public string Name { get; }

        /// <summary>
        /// The names of the element's folders from the root down, joined with '/', without the root's own
        /// name: empty for an element in the root; null for a kind without folders.
        /// </summary>
        public string Folder { get; }
    }
}
