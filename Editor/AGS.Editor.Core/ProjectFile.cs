using AGS.Types;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Text;
using System.Xml;

namespace AGS.Editor
{
    /// <summary>
    /// The project's files as the editor reads and writes them, without its user interface: the lock
    /// file, the user data file (Game.agf.user) and the game file (Game.agf), the load of a project
    /// (Load) and its save (Save). The names are relative to the project's folder, which is the current
    /// directory during a load and a save.
    /// </summary>
    public static class ProjectFile
    {
        /// <summary>
        /// Throws when the project's folder has the lock file of another editor that has the project
        /// open; deletes a stale one. On Windows the lock file of an open project cannot be deleted.
        /// The other systems delete a file under the program that holds it, so there the file is
        /// opened first as TakeLock holds it, without sharing: .NET keeps an advisory lock on such a
        /// file, which a second open does not get.
        /// </summary>
        public static void CheckNotOpenInAnotherEditor()
        {
            if (!File.Exists(ProjectFormat.LOCK_FILE_NAME))
            {
                return;
            }

            try
            {
                if (!RuntimeInformation.IsOSPlatform(OSPlatform.Windows))
                {
                    using (new FileStream(ProjectFormat.LOCK_FILE_NAME, FileMode.Open, FileAccess.Read, FileShare.None))
                    {
                    }
                }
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
        /// contents (Game.FromXml), and records its stamp (Game.GameFileStamp). Returns the document's
        /// root, whose Component sections the caller hands to the components. Throws when the file is
        /// not an AGS game file or its version is one this editor does not load.
        /// </summary>
        public static XmlNode ReadGameFile(string fileName, Game game)
        {
            // Before the read: a change during it is seen by the next comparison
            game.GameFileStamp = FileStamp.Read(fileName);
            // The game file of an older project can be in a code page, named in its declaration
            Types.Utilities.RegisterCodePages();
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
            // Game.agf names the dialogs; their data and scripts are in their own files. The passes
            // over the dialogs' scripts (the speech numbering, the translation's text) and the save
            // rely on a loaded script being the file's, not a placeholder. After an upgrade this reads
            // back the files that it wrote from Game.agf.
            foreach (Dialog dialog in game.Dialogs)
            {
                ProjectDialogs.LoadDialogFiles(dialog);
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
        /// Saves the project of the game: has the host write into the game what it holds outside it,
        /// syncs the characters' and inventory items' custom properties with the schema, makes the changes
        /// of files that the commands owe (ProjectFileChanges.Apply: a change that cannot be made is
        /// reported, and the save writes nothing more and returns false), writes the
        /// modified scripts that can be written (a read-only one is reported and stays modified), the
        /// dialogs' files that differ from the dialogs (ProjectDialogs.SaveDialogFiles) and the data.xml of
        /// each modified room held in memory but the host's (ProjectRooms.SaveModifiedRooms), checks
        /// that the user data file, the game file and, when the host has modified them, the sprite
        /// files can be written, then has the host run the writing of the user data file, the game file
        /// and the sprite file (SaveUserData, SaveGameFile, the host's SaveSpriteFile).
        /// Returns false when a file cannot be written (nothing is written then), when the game file
        /// could not be written, or when the host's BeforeSave failed or a room was not written (the
        /// other files are written then).
        /// </summary>
        public static bool Save(Game game, IProjectSaveHost host)
        {
            return Save(game, host, null);
        }

        /// <summary>
        /// Saves the project as Save(game, host) does; when the save returns true, the changes, if
        /// given, are marked saved.
        /// </summary>
        public static bool Save(Game game, IProjectSaveHost host, CommandStack changes)
        {
            bool beforeSaveSucceeded = host.BeforeSave(game);
            ProjectCustomProperties.SyncWithSchema(game);
            // The files moved, removed and copied before the scripts and dialogs are written under their names
            if (!ProjectFileChanges.Apply(game, host))
            {
                return false;
            }
            ProjectTranslations.WriteNewFiles(game);

            foreach (Script script in game.RootScriptFolder.AllScriptsFlat)
            {
                if (script.Modified)
                {
                    if (FileOperations.CanWriteFiles(new string[] { script.FileName }, host))
                    {
                        script.SaveToDisk();
                    }
                }
            }
            // After BeforeSave, in which the dialogs' panes put their text into the dialogs
            ProjectDialogs.SaveDialogFiles(game, host);
            // The rooms held in memory, but the one that BeforeSave wrote with its images
            bool roomsSaved = ProjectRooms.SaveModifiedRooms(game, host);

            List<string> filesToCheck = new List<string>();
            filesToCheck.Add(ProjectFormat.USER_DATA_FILE_NAME);
            filesToCheck.Add(ProjectFormat.GAME_FILE_NAME);
            if (host.SpriteFileModified)
            {
                filesToCheck.Add(ProjectFormat.SPRITE_FILE_NAME);
                filesToCheck.Add(ProjectFormat.SPRITE_INDEX_FILE_NAME);
            }

            if (!FileOperations.CanWriteFiles(filesToCheck, host))
            {
                return false;
            }

            bool result = host.WriteFiles(() =>
            {
                SaveUserData(game, host.UserDataSections, host);
                if (SaveGameFile(game, host.GameFileSections, host))
                {
                    host.SaveSpriteFile(game);
                }
                else
                {
                    return false;
                }

                game.FilesAddedOrRemoved = false;

                return true;
            });

			if (!beforeSaveSucceeded || !roomsSaved)
			{
				result = false;
			}
            if (result && changes != null)
            {
                changes.MarkSaved();
            }
            return result;
        }

        /// <summary>
        /// Writes the user data file (Game.agf.user): the sections, then the game's workspace state. A
        /// file that cannot be written is reported as a warning, and nothing is thrown.
        /// </summary>
        public static void SaveUserData(Game game, IEnumerable<ProjectFileSection> sections, IUserMessages messages)
        {
            StringWriter sw = new StringWriter();
            XmlTextWriter writer = new XmlTextWriter(sw);
            writer.Formatting = Formatting.Indented;
            writer.WriteProcessingInstruction("xml", "version=\"1.0\" encoding=\"utf-8\"");
            writer.WriteComment("DO NOT EDIT THIS FILE. It is automatically generated by the AGS Editor, changing it manually could break your game");
            writer.WriteStartElement(ProjectFormat.XML_USER_DATA_ROOT_NODE_NAME);
            writer.WriteAttributeString(ProjectFormat.XML_ATTRIBUTE_VERSION, ProjectFormat.LATEST_USER_DATA_VERSION);
            writer.WriteAttributeString(ProjectFormat.XML_ATTRIBUTE_EDITOR_VERSION, AGS.Types.Version.AGS_EDITOR_VERSION);

            WriteSections(writer, sections);

            game.WorkspaceState.ToXml(writer);

            writer.WriteEndElement();
            writer.Flush();

            try
            {
                StreamWriter fileOutput = new StreamWriter(ProjectFormat.USER_DATA_FILE_NAME, false, Types.Utilities.UTF8);
                fileOutput.Write(sw.ToString());
                fileOutput.Close();
                writer.Close();
            }
            catch (UnauthorizedAccessException ex)
            {
                messages.ShowMessage(UserMessageText.WithException("Unable to write the user data file. Ensure that you have write access to the game folder, and that the file is not already open.", ex), MessageBoxIconType.Warning);
            }
            catch (IOException ex)
            {
                messages.ShowMessage(UserMessageText.WithException("Unable to write the user data file. Ensure that you have write access to the game folder, and that the file is not already open.", ex), MessageBoxIconType.Warning);
            }
        }

        /// <summary>
        /// Writes the game file (Game.agf) of the game's folder in the game's text encoding: the game,
        /// then the sections. The game's SavedXmlVersion, SavedXmlVersionIndex and
        /// SavedXmlEncodingCodePage become those of the file. The file is written to a temporary file
        /// first; the old game file becomes the backup (Game.agf.bak). Returns false, with a warning
        /// shown, when the temporary file, the backup or the game file cannot be written.
        /// </summary>
        public static bool SaveGameFile(Game game, IEnumerable<ProjectFileSection> sections, IUserMessages messages)
        {
            string gameXml = GameFileText(game, sections);

			game.SavedXmlVersion = new System.Version(ProjectFormat.LATEST_XML_VERSION);
            game.SavedXmlVersionIndex = 0; // Not using a version index anymore
            game.SavedXmlEncodingCodePage = game.TextEncoding.CodePage;

            return WriteMainGameFile(game, gameXml, messages);
        }

        /// <summary>
        /// Tells whether the game file that SaveGameFile would replace exists and holds exactly the bytes
        /// it would write: the game, then the sections, in the game's text encoding. Writes nothing and
        /// assigns nothing; reads the game file (an exception when it cannot be read).
        /// </summary>
        public static bool GameFileIsCurrent(Game game, IEnumerable<ProjectFileSection> sections)
        {
            string gameFile = GameFilePath(game);
            if (!File.Exists(gameFile))
            {
                return false;
            }

            byte[] wouldWrite;
            using (MemoryStream stream = new MemoryStream())
            {
                // The writer of WriteMainGameFile, for its encoding and preamble
                using (StreamWriter fileOutput = new StreamWriter(stream, game.TextEncoding))
                {
                    fileOutput.Write(GameFileText(game, sections));
                    fileOutput.Flush();
                    wouldWrite = stream.ToArray();
                }
            }
            return File.ReadAllBytes(gameFile).SequenceEqual(wouldWrite);
        }

        /// <summary>
        /// The text of the game file: the game, then the sections. Assigns nothing.
        /// </summary>
        private static string GameFileText(Game game, IEnumerable<ProjectFileSection> sections)
        {
            StringWriter sw = new StringWriter();
            XmlTextWriter writer = new XmlTextWriter(sw);
            writer.Formatting = Formatting.Indented;
			writer.WriteProcessingInstruction("xml", "version=\"1.0\" encoding=\"" + Types.Utilities.XmlEncodingName(game.TextEncoding) + "\"");
            writer.WriteComment("DO NOT EDIT THIS FILE. It is automatically generated by the AGS Editor, changing it manually could break your game");
            writer.WriteStartElement(ProjectFormat.XML_ROOT_NODE_NAME);
            writer.WriteAttributeString(ProjectFormat.XML_ATTRIBUTE_VERSION, ProjectFormat.LATEST_XML_VERSION);
            writer.WriteAttributeString(ProjectFormat.XML_ATTRIBUTE_EDITOR_VERSION, AGS.Types.Version.AGS_EDITOR_VERSION);

            game.ToXml(writer);

			WriteSections(writer, sections);

            writer.WriteEndElement();
            writer.Flush();

            string gameXml = sw.ToString();
            writer.Close();

            return gameXml;
        }

        /// <summary>
        /// The files of the project that changed on disk since the editor read or wrote them, as names
        /// relative to the project's folder: the game file, the dialogs' xml documents, and the scripts
        /// and the held rooms' data.xml modified in memory whose file changed too (ProjectScripts.Conflicts,
        /// ProjectRooms.Conflicts; an unmodified one is read again by RefreshFromDisk instead). A file whose
        /// stamp was never recorded is not listed, nor is a file whose stamp differs but which holds what a save
        /// would write now (the game file with the sections, GameFileIsCurrent; a dialog's DialogFileIsCurrent):
        /// its stamp is recorded again (FileStamp.ChangedSince). The game file is not compared while a script is
        /// modified, since its text writes a modified script (Script.ToXml): it is listed then.
        /// </summary>
        public static IReadOnlyList<string> ChangedOnDisk(Game game, IEnumerable<ProjectFileSection> gameFileSections)
        {
            var changed = new List<string>();
            if (FileStamp.ChangedSince(game.GameFileStamp, GameFilePath(game),
                () => !game.RootScriptFolder.AllScriptsFlat.Any(script => script.Modified) && GameFileIsCurrent(game, gameFileSections),
                stamp => game.GameFileStamp = stamp))
            {
                changed.Add(ProjectFormat.GAME_FILE_NAME);
            }
            // A file that the save moves or removes first is not what the model says yet
            foreach (Dialog dialog in game.Dialogs.Where(d => !ProjectFileChanges.Owes(game, d.DataFileName)))
            {
                if (FileStamp.ChangedSince(dialog.DataFileStamp, dialog.DataFileName, () => ProjectDialogs.DialogFileIsCurrent(dialog),
                    stamp => dialog.DataFileStamp = stamp))
                {
                    changed.Add(dialog.DataFileName);
                }
            }
            changed.AddRange(ProjectScripts.Conflicts(game).Select(script => script.FileName));
            changed.AddRange(ProjectRooms.Conflicts(game));
            return changed.AsReadOnly();
        }

        /// <summary>
        /// The game file in the game's folder.
        /// </summary>
        private static string GameFilePath(Game game)
        {
            return ProjectPaths.ResolveSourcePath(ProjectFormat.GAME_FILE_NAME, game.DirectoryPath);
        }

        /// <summary>
        /// Writes each section as a Component element named after it.
        /// </summary>
        private static void WriteSections(XmlTextWriter writer, IEnumerable<ProjectFileSection> sections)
        {
            foreach (ProjectFileSection section in sections)
            {
                writer.WriteStartElement("Component");
                writer.WriteAttributeString("Name", section.Name);

                section.Write(writer);

                writer.WriteEndElement();
            }
        }

        private static bool WriteMainGameFile(Game game, string fileContents, IUserMessages messages)
        {
            // First save the game into the temp file
            string tempFile = Path.GetTempFileName();
            using (StreamWriter fileOutput = new StreamWriter(tempFile, false, game.TextEncoding))
            {
                try
                {
                    fileOutput.Write(fileContents);
                    fileOutput.Flush();
                }
                catch (Exception ex)
                {
                    messages.ShowMessage(UserMessageText.WithException($"Unable to save new game data to '{tempFile}'.", ex), MessageBoxIconType.Warning);
                    return false;
                }
            }

            // Create a backup file, by moving previous game file into backup
            string gameFile = GameFilePath(game);
            string backupFile = $"{gameFile}.{ProjectFormat.BACKUP_EXTENSION}";
            try
            {
                if (File.Exists(gameFile))
                {
                    FileOperations.TryDeleteFile(backupFile);
                    File.Move(gameFile, backupFile);
                }
            }
            catch (Exception ex)
            {
                messages.ShowMessage(UserMessageText.WithException($"Unable to create the backup file '{backupFile}'.", ex), MessageBoxIconType.Warning);
                return false;
            }

            // Finally try moving the saved temp game file into the project folder
            try
            {
                File.Move(tempFile, gameFile);
                game.GameFileStamp = FileStamp.Read(gameFile);
            }
            catch (Exception ex)
            {
                messages.ShowMessage(UserMessageText.WithException($"Unable to create the game file '{gameFile}'.", ex), MessageBoxIconType.Warning);
                return false;
            }

            return true;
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
