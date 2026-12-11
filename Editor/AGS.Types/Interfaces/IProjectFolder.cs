namespace AGS.Types
{
    /// <summary>
    /// A folder of one of the game's lists kept in folders (characters, GUIs, views, dialogs, audio clips, scripts,
    /// rooms...): its name, and whether it is the list's root folder, which the project tree shows as the list itself.
    /// </summary>
    public interface IProjectFolder
    {
        string Name { get; set; }

        bool IsRoot { get; }
    }
}
