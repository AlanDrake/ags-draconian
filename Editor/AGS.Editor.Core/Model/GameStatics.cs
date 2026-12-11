using AGS.Types;

namespace AGS.Editor
{
    /// <summary>
    /// What the model keeps in statics for the one open game: the property grid's lists and color
    /// conversions, and the cursors' interaction schema. A front end fills them from its game after a
    /// load and after every change of the game.
    /// </summary>
    public static class GameStatics
    {
        // Fills the nine converters' lists (audio clips, audio clip types, font files, fonts, GUIs,
        // rooms, scripts, translations, the global variables' types), the mask resolutions (1 to 4), the color mode,
        // AGSColor.ColorMapper and the cursors' interaction schema from the game. A second call changes
        // nothing more; the schema's events are made again, as new objects (an object's events are
        // found by their UID).
        public static void Fill(Game game)
        {
            AudioClipTypeConverter.SetAudioClipList(game.RootAudioClipFolder.GetAllAudioClipsFromAllSubFolders());
            AudioClipTypeTypeConverter.SetAudioClipTypeList(game.AudioClipTypes);
            FontFileTypeConverter.SetFontFileList(game.FontFiles);
            FontTypeConverter.SetFontList(game.Fonts);
            GUIIndexTypeConverter.SetGUIList(game.GUIs);
            RoomListTypeConverter.SetRoomList(game.Rooms);
            RoomMaskResolutionTypeConverter.SetResolutionRange(1, 4);
            ScriptListTypeConverter.SetScriptList(game.ScriptsAndHeaders);
            TranslationListTypeConverter.SetTranslationsList(game.Translations);
            GlobalVariableTypeConverter.SetTypeList(GlobalVariableTypes.Names);
            CustomColorConverter.ColorMode = game.Settings.ColorDepth;
            AGSColor.ColorMapper = new GameColorMapper(game);
            EditRules.SyncCursorsWithInteractionSchema(game.Cursors, InteractionSchema.Instance);
        }
    }
}
