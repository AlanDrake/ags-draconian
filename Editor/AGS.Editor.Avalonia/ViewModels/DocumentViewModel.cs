namespace AGS.Editor.ViewModels
{
    /// <summary>
    /// A document of the main window's document area: its ID, unique among the open documents, and its title.
    /// </summary>
    public abstract class DocumentViewModel : ViewModelBase
    {
        public abstract string Id { get; }

        public abstract string Title { get; }
    }
}
