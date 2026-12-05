using AGS.Types;

namespace AGS.Editor
{
    /// <summary>
    /// The custom properties of the game's objects against the game's property schema.
    /// </summary>
    public static class ProjectCustomProperties
    {
        /// <summary>
        /// Gives the characters and inventory items the property names of the schema: a name that
        /// differs only in case takes the schema's, a property the schema does not have is removed.
        /// </summary>
        public static void SyncWithSchema(Game game)
        {
            // Note that this syncs only global objects.
            // Room elements cannot be synced without loading each and every room into memory,
            // which could be a pretty long process. So they are dealt with separately, by the RoomsComponent.
            foreach (var c in game.Characters)
                c.Properties.SyncWithSchema();
            foreach (var i in game.InventoryItems)
                i.Properties.SyncWithSchema();
        }
    }
}
