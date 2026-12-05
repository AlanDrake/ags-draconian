namespace AGS.Editor
{
    /// <summary>
    /// An object or a list that EntityPaths.Children gives: its canonical path, the name of its type
    /// (EntityPaths.COLLECTION_TYPE_NAME for a list), its ID if it has one, and its name (a script
    /// name, a cursor's name, a room's description), if any.
    /// </summary>
    public sealed class EntityEntry
    {
        public EntityEntry(string path, string typeName, int? id, string name)
        {
            Path = path;
            TypeName = typeName;
            ID = id;
            Name = name;
        }

        public string Path { get; }

        public string TypeName { get; }

        public int? ID { get; }

        public string Name { get; }
    }
}
