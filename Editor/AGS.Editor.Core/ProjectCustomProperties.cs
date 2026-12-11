using AGS.Types;
using System.Collections.Generic;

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

        private static void ApplySchemaChanges(List<CustomProperties> allProps, List<CustomPropertyDefChange> schemaChanges)
        {
            if (allProps.Count == 0 || schemaChanges.Count == 0)
                return;

            foreach (var props in allProps)
            {
                if (props.PropertyValues.Count == 0)
                    continue;

                foreach (var change in schemaChanges)
                {
                    if (change.Type == CustomPropertyDefChangeType.Remove)
                    {
                        props.PropertyValues.Remove(change.OriginalName);
                    }
                    else if (change.Type == CustomPropertyDefChangeType.Edit &&
                        change.NewName.ToLowerInvariant() != change.OriginalName.ToLowerInvariant())
                    {
                        if (props.PropertyValues.ContainsKey(change.OriginalName))
                        {
                            var oldProp = props.PropertyValues[change.OriginalName];
                            props.PropertyValues.Remove(change.OriginalName);
                            oldProp.Name = change.NewName;
                            props.PropertyValues.Add(change.NewName, oldProp);
                        }
                    }
                }
            }
        }

        /// <summary>
        /// Applies the changes of the schema to the custom properties of the room and of its contents (a removed
        /// property's value removed, a renamed one's value under the new name), and marks the room modified.
        /// </summary>
        public static void ApplySchemaChanges(Room room, List<CustomPropertyDefChange> schemaChanges)
        {
            List<CustomProperties> allProps = new List<CustomProperties>();
            allProps.Add(room.Properties);
            foreach (var h in room.Hotspots)
                allProps.Add(h.Properties);
            foreach (var o in room.Objects)
                allProps.Add(o.Properties);
            foreach (var r in room.Regions)
                allProps.Add(r.Properties);
            foreach (var wa in room.WalkableAreas)
                allProps.Add(wa.Properties);
            ApplySchemaChanges(allProps, schemaChanges);
            room.Modified = true;
        }

        /// <summary>
        /// Applies the changes of the schema to the custom properties of the game's audio clips, characters, dialogs,
        /// GUIs and their controls, and inventory items; the rooms are each the room's (ApplySchemaChanges of a room).
        /// </summary>
        public static void ApplySchemaChanges(Game game, List<CustomPropertyDefChange> schemaChanges)
        {
            List<CustomProperties> allProps = new List<CustomProperties>();
            foreach (var a in game.AudioClips)
                allProps.Add(a.Properties);
            foreach (var c in game.Characters)
                allProps.Add(c.Properties);
            foreach (var d in game.Dialogs)
                allProps.Add(d.Properties);
            foreach (var g in game.GUIs)
            {
                allProps.Add(g.Properties);
                foreach (var gc in g.Controls)
                    allProps.Add(gc.Properties);
            }
            foreach (var i in game.InventoryItems)
                allProps.Add(i.Properties);
            ApplySchemaChanges(allProps, schemaChanges);
        }
    }
}
