using AGS.Types;

namespace AGS.Editor.ViewModels
{
    /// <summary>
    /// An object of the game shown as a document with a grid of its own, as the WinForms editor's BigPropertySheet panes
    /// show General Settings and Default Setup (SettingsComponent, DefaultSetupComponent): the ID and title of the
    /// object's node in the project tree, and a grid over the object alone, without the list of objects above it. The
    /// lip sync opens so too, its twenty frames rows of its grid (LipSync's frame properties).
    /// </summary>
    public sealed class PropertySheetDocumentViewModel : DocumentViewModel
    {
        public PropertySheetDocumentViewModel(Game game, CommandStack changes, ProjectTreeNode node)
        {
            Id = node.ID;
            Title = node.Label;
            Target = node.Item;
            Grid = new PropertyGridViewModel(game, changes) { ShowsObjectList = false };
            Grid.Select(new[] { Target });
        }

        public override string Id { get; }

        public override string Title { get; }

        public object Target { get; }

        public PropertyGridViewModel Grid { get; }

        /// <summary>
        /// Whether the object of the node is one that opens as a sheet: the game's Settings, its RuntimeSetup or its
        /// LipSync.
        /// </summary>
        public static bool IsSheet(Game game, object item)
        {
            return item != null && (item == game.Settings || item == game.DefaultSetup || item == game.LipSync);
        }
    }
}
