using AGS.Types;

namespace AGS.Editor.ViewModels
{
    /// <summary>
    /// A document of the main window's document area: its ID, unique among the open documents, and its title.
    /// </summary>
    public abstract class DocumentViewModel : ViewModelBase
    {
        public abstract string Id { get; }

        public abstract string Title { get; }

        /// <summary>
        /// Whether the game still holds the object the document shows: the window's model closes a document whose
        /// object a command took away (a deleted script module or dialog).
        /// </summary>
        public virtual bool IsHeldBy(Game game)
        {
            return true;
        }
    }
}
