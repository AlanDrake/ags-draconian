namespace AGS.Editor
{
    /// <summary>
    /// The names and versions of the project's files: Game.agf, its user data file (Game.agf.user), the
    /// lock file of an open project and the sprite files, with the history of their formats.
    /// </summary>
    public static class ProjectFormat
    {
        public const string GAME_FILE_NAME = "Game.agf";
		public const string BACKUP_EXTENSION = "bak";

        /*
         * LATEST_XML_VERSION is the X.Y.Z.W string which defines current project format.
         * DO increase this number for every new public release that introduces a new
         * property in the main project's XML, otherwise people who are trying to open
         * newer projects in older Editors will get confusing error messages, instead
         * of clear "wrong version of AGS" message.
         * 
         * The project version history follows.
         * NOTE: a large range of versions used VERSION_INDEX as an identifier,
         * rather than a version string.
         * 
         * XML_VERSION_INDEX versions (3.0.3.2 -> 4.0.0.19 inclusive)
         *  6: 3.2.1
         *  7: 3.2.2
         *  8: 3.3.1.1163 - Settings.LastBuildConfiguration;
         *  9: 3.4.0.1    - Settings.CustomResolution
         * 10: 3.4.0.2    - Settings.BuildTargets
         * 11: 3.4.0.4    - Region.TintLuminance
         * 12: 3.4.0.8    - Settings.UseOldCustomDialogOptionsAPI & ScriptAPILevel
         * 13: 3.4.0.9    - Settings.ScriptCompatLevel
         * 14: 3.4.1      - Settings.RenderAtScreenResolution
         * 15: 3.4.1.2    - DefaultSetup node
         *     3.4.3      - Added missing audio properties to DefaultSetup [ forgot to change version index!! ]
         * 16: 3.5.0      - Unlimited fonts (need separate version to prevent crashes in older editors)
         * 17: 3.5.0.4    - Extended sprite source properties
         * 18: 3.5.0.8    - Disallow relative asset resolutions by default, added flag for compatibility;
         *                  Real sprite resolution; Individual font scaling; Default room mask resolution
         * 19: 3.5.0.11   - Custom Say and Narrate functions for dialog scripts. GameFileName.
         * 20: 3.5.0.14   - Sprite.ImportAlphaChannel.
         * 21: 3.5.0.15   - AudioClip ID.
         * 22: 3.5.0.18   - Settings.ScaleMovementSpeedWithMaskResolution.
         * 23-24: 3.5.0.20+ - Sprite tile import properties.
         * 25: 3.5.0.22   - Full editor version saved into XML header, RuntimeSetup.ThreadedAudio.
         * 26:            - Fixed sound references in game properties.
         * 27: 3.5.1      - Settings.AttachDataToExe
         * --------------------------------------------------------------------
         * Since 3.6.0 the format value as is represented as NN,NN,NN,NN:
         * e.g. 3.6.0     is 03,06,00,00 (3060000),
         *      4.12.3.25 is 04,12,03,25 (4120325), and so on
         * --------------------------------------------------------------------
         * 3.6.0          - Settings.CustomDataDir, TTFHeightDefinedBy, TTFMetricsFixup;
         *                - Font.AutoOutlineStyle, AutoOutlineThickness;
         *                - Character.IdleDelay, Character.IdleAnimationDelay;
         *                - Cursor.AnimationDelay
         *                - Room.BackgroundAnimationEnabled
         *                - RuntimeSetup.FullscreenDesktop
         * 3.6.0.20       - Settings.GameTextEncoding, Settings.UseOldKeyboardHandling;
         * 3.6.1.2        - GUIListBox.Translated property moved to GUIControl parent
         * 3.6.1.3        - RuntimeSetup.TextureCache, SoundCache
         * 3.6.1.9        - Settings.ScaleCharacterSpriteOffsets
         * 3.6.1.10       - SetRestartPoint() is no longer auto called in the engine,
         *                  add one into the global script when importing older games.
         * 3.6.2          - Character.TurnWhenFacing, Settings.UseOldVoiceClipNaming,
         *                  ScriptModules for interaction/event lists,
         *                  GlobalVariable may be of array type.
         * 3.6.2.2        - Button.WrapText, TextPadding.
         * 3.6.2.6        - Settings.GameFPS.
         * 3.6.2.9        - Sprite.TransparentColorIndex (can select transparent palette index).
         * 3.6.3          - Settings.GUIHandleOnlyLeftMouseButton, Font.CharacterSpacing.
         * 3.6.3.3        - Moved FontHeightDefinition property from General Settings to Font.
         * 3.6.3.4        - Expanded Color properties for GUI Controls. TextBox's TextAlignment.
         * 3.6.3.5        - Renamed ShadowColor -> BorderShadeColor.
         * 3.6.3.6        - Character.BlockingRectangle, RoomObject.BlockingRectangle.
         *                  expose Character.Transparency, Baseline, RoomObject.Transparency.
         * 3.6.3.8        - Font Overrides in Translation, TextOutlineColor in GUI controls.
         * 3.6.3.10       - Settings.GameTextLanguage, TranslateTextParser, DisplaySingleDialogOption;
         *                  InventoryItem.Hotspot now treats value 0,0 exactly, and not "centered in graphic"
         * 3.6.3.12       - Settings.TurnOrderPriority, TextBoxKeyClaimStyle.
         * 3.6.3.14       - InventoryItem.HotspotAlignment.
         * 3.6.3.15       - Settings.DeveloperErrorText.
         * 3.6.3.16       - Default border width fix for Labels and InventoryWindows.
         *
         * 3.99.99.00     - BlendMode for various objects, Character.Transparency.
         * 3.99.99.01     - Open rooms. Deprecate '[' as a linebreak.
         * 3.99.99.07     - PO translations
         * 4.00.00.00     - Raised for org purposes without project changes
         * 4.00.00.03     - Distinct Character and Object Enabled and Visible properties;
         *                - FaceDirectionRatio
         * 4.00.00.07     - Sprite.ImportColorDepth
         * 4.00.00.08     - Custom properties supported by AudioClips, Dialogs, GUI,
         *                  Regions, Walkable Areas
         * 4.00.00.09     - True 32-bit color properties
         * 4.00.00.10     - Font and FontFile separation;
         *                  Settings.ScriptCompiler as a selection of script compiler IDs,
         *                  ExtendedCompiler is deprecated.
         * 4.00.00.12     - ViewFrame.Flip has full flip selection.
         * 4.00.00.14     - Obligatory alpha component in 32-bit color.
         * 4.00.00.16     - GUIControl.BlendMode and Transparency.
         * 4.00.00.18     - ViewFrame offsets.
         * 
         * XML_VERSION versions:
         * 4.00.00.20     - start using version string again.
         * 4.00.00.24     - New event tables; Cursors have "create event" property.
         *                  ViewFrame.EventName, OnFrameEvent.
         * 4.00.00.26     - sync with colored gui controls (3.6.3),
         *                  and other properties (BlockingRectangle etc)
         * 4.00.00.27     - Character.GraphicAnchor/Offset.
         * 4.00.00.29     - Sync with 3.6.3.10.
         * 4.00.00.31     - Default border width fix for Labels and InventoryWindows.
         * 4.00.00.33     - Script names for Regions, Walkable areas and Walk-behinds.
         *                  unlimited InventoryItems, and using item ID 0.
         * 4.00.00.34     - Opacity (0-255) instead of Transparency (0-100).
         *                - LightLevel/TintLuminance/TintSaturation are now 0-255
        */
        public const string LATEST_XML_VERSION = "4.0.0.34";

        /*
         * FIRST_XML_VERSION_USING_INDEX is the old version of the Editor that froze the version string
         * and started using XML_VERSION_INDEX instead.
        */
        public const string FIRST_XML_VERSION_USING_INDEX = "3.0.3.2";
        /*
         * FIRST_XML_VERSION_WITHOUT_INDEX is the version of the Editor
         * that stopped using version index.
        */
        public const string FIRST_XML_VERSION_WITHOUT_INDEX = "4.0.0.20";
        /*
         * LAST_XML_VERSION_INDEX is the last value of the version index used within the AGS projects.
         * ***!! This value should NO LONGER be updated, use LATEST_XML_VERSION instead !!***
        */
        public const int    LAST_XML_VERSION_INDEX = 4000019;

        /// <summary>
        /// XML version index on the release of AGS 4.0.0, this constant be used to determine
        /// if upgrade of Rooms/Sprites/etc. to new format have been performed.
        /// </summary>
        public const int    AGS_4_0_0_XML_VERSION_INDEX_OPEN_ROOMS = 3999901;
        public const int    AGS_4_0_0_XML_VERSION_INDEX_PO_TRANSLATIONS = 3999907;
        public const int    AGS_4_0_0_XML_VERSION_INDEX_COLORS_32BIT = 4000009;
        public const int    AGS_4_0_0_XML_VERSION_INDEX_FONT_SOURCES = 4000010;
        public const string AGS_4_0_0_XML_VERSION_OPEN_DIALOGS = "4.0.0.33";

        /*
         * LATEST_XML_VERSION is the X.Y.Z.W string which defines project's user data format.
         * 
         * The project version history follows.
         * NOTE: a certain range of versions used VERSION_INDEX as an identifier,
         * rather than a version string.
         * 
         * USER_DATA_VERSION_INDEX versions (3.0.2.1 -> 4.0.0.18 inclusive)
         * 1: 3.0.2.1
         * 2: 3.4.0.1     - WorkspaceState section
         * 3: 3.5.0.11
         * 4: 3.5.1 (?)
         * 3.6.3.13       - WorkspaceState: RequiredRebuildTime
         * 
         * USER_DATA_VERSION versions:
         * 4.00.00.20     - start using version string again.
         * 4.00.00.33     - sync with 3.6.3.13.
         * 
        */
        public const string LATEST_USER_DATA_VERSION = "4.0.0.33";

        /*
         * FIRST_USER_DATA_VERSION_USING_INDEX is the old version of the Editor
         * that froze the version string and started using XML_VERSION_INDEX instead.
        */
        public const string FIRST_USER_DATA_VERSION_USING_INDEX = "3.0.2.1";
        /*
         * FIRST_USER_DATA_VERSION_WITHOUT_INDEX is the version of the Editor
         * that stopped using version index.
        */
        public const string FIRST_USER_DATA_VERSION_WITHOUT_INDEX = "4.0.0.20";
        /*
         * LAST_USER_DATA_VERSION_INDEX is the last value of the version index used within
         * the AGS project's workspace file.
         * ***!! This value should NO LONGER be updated, use LATEST_USER_DATA_VERSION instead !!***
        */
        public const int LAST_USER_DATA_VERSION_INDEX = 4;

        public const string USER_DATA_FILE_NAME = GAME_FILE_NAME + USER_DATA_FILE_SUFFIX;
        public const string USER_DATA_FILE_SUFFIX = ".user";
        public const string LOCK_FILE_NAME = "_OpenInEditor.lock";
        public const string SPRITE_FILE_NAME = "acsprset.spr";
        public const string SPRITE_INDEX_FILE_NAME = "sprindex.dat";
        public const string XML_USER_DATA_ROOT_NODE_NAME = "AGSEditorUserData";
        public const string XML_ROOT_NODE_NAME = "AGSEditorDocument";
        public const string XML_ATTRIBUTE_VERSION = "Version";
        public const string XML_ATTRIBUTE_VERSION_INDEX = "VersionIndex";
        public const string XML_ATTRIBUTE_EDITOR_VERSION = "EditorVersion";

        public const string OUTPUT_DIRECTORY = "Compiled";
        public const string DATA_OUTPUT_DIRECTORY = "Data"; // subfolder in OUTPUT_DIRECTORY for data file outputs
        public const string DEBUG_OUTPUT_DIRECTORY = "_Debug"; // the run layout of the Run commands (agsbuild --data-only)
        public const string DEBUG_ROOMS_DIRECTORY = "Rooms"; // subfolder in DEBUG_OUTPUT_DIRECTORY for the compiled rooms
        public const string CONFIG_FILE_NAME = "acsetup.cfg";
        public const string SPEECH_DIRECTORY = "Speech";
        public const string AUDIO_CACHE_DIRECTORY = "AudioCache";
        // The audio clips packed by a build, in DATA_OUTPUT_DIRECTORY of OUTPUT_DIRECTORY
        public const string AUDIO_VOX_FILE_NAME = "audio.vox";
        public const string FONT_FILES_DIRECTORY = "Fonts";
    }
}
