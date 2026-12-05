using AGS.Types;
using System;
using System.IO;
using System.Text;
using System.Xml;

namespace AGS.Editor
{
    /// <summary>
    /// The project's files as the editor reads them, without its user interface: the lock file, the
    /// user data file (Game.agf.user) and the game file (Game.agf), and the load of a project (Load).
    /// The names are relative to the project's folder, which is the current directory during a load.
    /// </summary>
    public static class ProjectFile
    {
        /// <summary>
        /// Throws when the project's folder has a lock file that cannot be deleted, which is that of
        /// another editor that has the project open; deletes a stale one.
        /// </summary>
        public static void CheckNotOpenInAnotherEditor()
        {
            if (!File.Exists(ProjectFormat.LOCK_FILE_NAME))
            {
                return;
            }

            try
            {
                try
                {
                    File.Delete(ProjectFormat.LOCK_FILE_NAME);
                }
                catch (UnauthorizedAccessException)
                {
                    File.SetAttributes(ProjectFormat.LOCK_FILE_NAME, FileAttributes.Normal);
                    File.Delete(ProjectFormat.LOCK_FILE_NAME);
                }
            }
            catch
            {
                throw new AGSEditorException("Cannot load the game, because it is already open in another copy of the AGS Editor");
            }
        }

        /// <summary>
        /// Creates the lock file in the project's folder, which is deleted when the returned stream is
        /// closed; returns null when the folder is read-only.
        /// </summary>
        public static FileStream TakeLock()
        {
            try
            {
                return File.Create(ProjectFormat.LOCK_FILE_NAME, 32, FileOptions.DeleteOnClose);
            }
            catch (UnauthorizedAccessException)
            {
                // If the whole game folder is read-only, don't worry about it
                return null;
            }
        }

        /// <summary>
        /// Loads the project's user data file (Game.agf.user): the per-user editor state, that is the
        /// components' preferences (userDataLoaded gets the root node), the open windows and the game's
        /// workspace state. A missing file gives null to userDataLoaded only. The file is ancillary and
        /// must never keep the project from opening: when any part of it cannot be read, the user is
        /// warned, the state starts from defaults (null to both), and the file is deleted (the next
        /// save writes a new one).
        /// </summary>
        public static void LoadUserData(string fileName, Game game, Action<XmlNode> userDataLoaded, IUserMessages messages)
        {
            if (!File.Exists(fileName))
            {
                userDataLoaded(null);
                return;
            }

            try
            {
                XmlNode docNode = ReadUserData(fileName);
                userDataLoaded(docNode);
                game.WorkspaceState.FromXml(docNode);
                return;
            }
            catch (Exception ex)
            {
                messages.ShowMessage(UserMessageText.WithException("Unable to read the user preferences file for this project (" + Path.GetFileName(fileName) +
                    "). The file has been reset, so the editor's preferences for this project start from defaults.", ex), MessageBoxIconType.Warning);
            }

            userDataLoaded(null);
            game.WorkspaceState.FromXml(null);
            try
            {
                File.Delete(fileName);
            }
            catch (Exception)
            {
                // Not deletable (locked, read-only): the next save overwrites it
            }
        }

        /// <summary>
        /// Reads the game file (Game.agf) into the game: the versions it was saved with, then its
        /// contents (Game.FromXml). Returns the document's root, whose Component sections the caller
        /// hands to the components. Throws when the file is not an AGS game file or its version is one
        /// this editor does not load.
        /// </summary>
        public static XmlNode ReadGameFile(string fileName, Game game)
        {
            XmlDocument doc = new XmlDocument();
            doc.Load(fileName);
            if (doc.DocumentElement.Name != ProjectFormat.XML_ROOT_NODE_NAME)
            {
                throw new AGSEditorException("Invalid game data file. This is not a valid AGS game.");
            }

            string gameSavedWithEditorVersion = null;
            XmlAttribute editorVersionNode = doc.DocumentElement.Attributes[ProjectFormat.XML_ATTRIBUTE_EDITOR_VERSION];
            if (editorVersionNode != null)
            {
                gameSavedWithEditorVersion = editorVersionNode.InnerText;
            }

            string fileVersion = doc.DocumentElement.Attributes[ProjectFormat.XML_ATTRIBUTE_VERSION].InnerXml;
            System.Version primaryVersion;
            if (!System.Version.TryParse(fileVersion, out primaryVersion))
            {
                throw new AGSEditorException("Game data file has an invalid version identifier.");
            }

            // Numeric version indexes have been used in a long range of Editors between 3.0 and 4.0;
            // we optionally check it too if it's present.
            int? versionIndex = null;
            XmlAttribute versionIndexNode = doc.DocumentElement.Attributes[ProjectFormat.XML_ATTRIBUTE_VERSION_INDEX];
            if (versionIndexNode != null)
            {
                versionIndex = Convert.ToInt32(versionIndexNode.InnerText);
            }

            // Refuses a project newer than this editor or older than AGS 4.0; a project without
            // a version index gets one derived from its version, in case we still use this
            // somewhere in code (or if Editor plugins use it)
            int savedVersionIndex = ProjectVersion.Check(primaryVersion, versionIndex, gameSavedWithEditorVersion);

            game.SavedXmlVersion = primaryVersion;
            game.SavedXmlVersionIndex = savedVersionIndex;
            game.SavedXmlEditorVersion = new System.Version(gameSavedWithEditorVersion);
            try
            { // Try to retrieve the xml encoding declaration, to be used as a fallback for older projects
                XmlDeclaration dec = doc.FirstChild as XmlDeclaration;
                game.SavedXmlEncodingCodePage = Encoding.GetEncoding(dec.Encoding).CodePage;
            }
            catch (Exception) {}

			game.FromXml(doc.DocumentElement);
            return doc.DocumentElement;
        }

        /// <summary>
        /// Loads the project of the game file into the game, which it fills in place: makes the
        /// project's folder the current directory and the game's DirectoryPath, refuses a project that
        /// another editor has open, reads the user data and the game file, has the host upgrade the
        /// game, repairs the object IDs, makes the standard folders, has the host load the sprite file,
        /// and completes the model (the relative source paths, the dialogs' files, the fonts, the rooms'
        /// rebuild flag, the translations' conversion to PO).
        /// Returns false when the host's upgrade ends the load; throws when a file cannot be loaded.
        /// needToSave is the upgrade's request for a save.
        /// </summary>
        public static bool Load(string gameFile, Game game, IProjectLoadHost host, CompileMessages errors,
            out bool needToSave)
        {
            needToSave = false;
            string gameDirectory = Path.GetDirectoryName(gameFile);
            Directory.SetCurrentDirectory(gameDirectory);
            game.DirectoryPath = gameDirectory;

            CheckNotOpenInAnotherEditor();
            LoadUserData(gameFile + ProjectFormat.USER_DATA_FILE_SUFFIX, game, host.UserDataLoaded, host);
            host.GameFileLoaded(ReadGameFile(gameFile, game));

            bool forceSave;
            if (!host.UpgradeGame(game, errors, out forceSave))
                return false;
            needToSave = forceSave;

            // Object IDs must be tested after updating the project,
            // because when filler objects are creaed, they are already complying to the current data version.
            string fillersReport = ObjectIDRepair.FillGapsAndRenumberDuplicates(game);
            if (fillersReport != null)
            {
                host.ShowMessage(fillersReport, MessageBoxIconType.Warning);
            }

            ProjectPaths.EnsureStandardSubFoldersExist();

            host.LoadSpriteFile(game, errors);

            // The model's work after a load, in the order of the editor's handlers that did it before
            ProjectPaths.MakeSourcePathsRelative(game);
            // After the game document is loaded, we load all dialog documents,
            // filling in actual dialog data. The scripts are not loaded here though,
            // they are loaded only when the dialog editor is about to open.
            foreach (Dialog dialog in game.Dialogs)
            {
                ProjectDialogs.LoadDialogFromXml(dialog);
            }
            ProjectFonts.PostGameLoadInit(game);
            // If there's a need to upgrade all rooms data, do not do that right away,
            // as the project is not saved immediately after load, and if we modify rooms
            // then it may enter an inconsistent state.
            //
            // Instead we mark the project as requiring a full rebuild. A room is
            // upgraded when the editor opens and saves it; the build (crmbuild) reads
            // the older room formats itself.
            if (IsRoomUpgradeNecessary(game))
            {
                game.WorkspaceState.RequiresRebuild = true;
            }
            ProjectTranslations.ConvertTranslationsToPOFormat(game);

            host.GameLoaded(game);
            return true;
        }

        /// <summary>
        /// Checks the loaded game's version and tells whether all rooms have to be upgraded.
        /// </summary>
        private static bool IsRoomUpgradeNecessary(Game game)
        {
            // Test the game version here and decide if upgrade is needed
            return (game.SavedRoomXmlVersion == null)
                || (game.SavedRoomXmlVersion < new System.Version(Room.LATEST_XML_VERSION));
        }

        /// <summary>
        /// Reads and validates the user data file, returning its root node. Throws when the file is not
        /// AGS user data or comes from a version of the editor that this one cannot read.
        /// </summary>
        public static XmlNode ReadUserData(string fileName)
        {
            XmlDocument doc = new XmlDocument();
            doc.Load(fileName);
            if (doc.DocumentElement.Name != ProjectFormat.XML_USER_DATA_ROOT_NODE_NAME)
            {
                throw new AGSEditorException("Invalid user data file. This is not a valid AGS user data file.");
            }

            string userDataSavedWithEditorVersion = null;
            XmlAttribute editorVersionNode = doc.DocumentElement.Attributes[ProjectFormat.XML_ATTRIBUTE_EDITOR_VERSION];
            if (editorVersionNode != null)
            {
                userDataSavedWithEditorVersion = editorVersionNode.InnerText;
            }

            string fileVersion = doc.DocumentElement.Attributes[ProjectFormat.XML_ATTRIBUTE_VERSION].InnerXml;
            System.Version primaryVersion;
            if (!System.Version.TryParse(fileVersion, out primaryVersion))
            {
                throw new AGSEditorException("User data file has an invalid version identifier.");
            }

            // Numeric version indexes have been used in a long range of Editors between 3.0 and 4.0;
            // we optionally check it too if it's present.
            int? versionIndex = null;
            XmlAttribute versionIndexNode = doc.DocumentElement.Attributes[ProjectFormat.XML_ATTRIBUTE_VERSION_INDEX];
            if (versionIndexNode != null)
            {
                versionIndex = Convert.ToInt32(versionIndexNode.InnerText);
            }

            if (primaryVersion > new System.Version(ProjectFormat.LATEST_USER_DATA_VERSION))
            {
                throw new AGSEditorException("This game's user data file is from " +
                        ((userDataSavedWithEditorVersion == null) ? "a newer version" : ("version " + userDataSavedWithEditorVersion))
                        + " of AGS or an unsupported beta version. Please check the AGS website for a newer version of the editor.");
            }
            else if (primaryVersion >= new System.Version(ProjectFormat.FIRST_USER_DATA_VERSION_USING_INDEX)
                && primaryVersion < new System.Version(ProjectFormat.FIRST_USER_DATA_VERSION_WITHOUT_INDEX)
                && versionIndex != null)
            {
                if ((versionIndex < 1) || (versionIndex > ProjectFormat.LAST_USER_DATA_VERSION_INDEX))
                {
                    throw new AGSEditorException("This game's user data file is from " +
                        ((userDataSavedWithEditorVersion == null) ? "a newer version" : ("version " + userDataSavedWithEditorVersion))
                        + " of AGS or an unsupported beta version. Please check the AGS website for a newer version of the editor.");
                }
            }
            else if (primaryVersion < new System.Version(ProjectFormat.FIRST_USER_DATA_VERSION_USING_INDEX))
            {
                throw new AGSEditorException("This game's user data file is from " +
                        ((userDataSavedWithEditorVersion == null) ? "a too old version" : ("version " + userDataSavedWithEditorVersion))
                        + " of AGS or an unsupported beta version. It cannot be loaded.");
            }

            return doc.DocumentElement;
        }
    }
}
