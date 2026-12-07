using AGS.Types;
using AGS.Types.Interfaces;
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Imaging;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading.Tasks;
using System.Windows.Forms;
using System.Xml;
using System.Xml.Linq;

namespace AGS.Editor.Components
{
    class RoomsComponent : BaseComponentWithScripts<IRoom, UnloadedRoomFolder>, ISaveable, IDisposable, IRoomController
    {
        private const string ROOMS_COMMAND_ID = "Rooms";
        private const string COMMAND_NEW_ITEM = "NewRoom";
        private const string COMMAND_IMPORT_ROOM = "AddExistingRoom";
        private const string COMMAND_GO_TO_ROOM_NUMBER = "GoToRoomNumber";
        private const string COMMAND_SORT_BY_NUMBER = "SortByNumber";
        private const string COMMAND_DELETE_ITEM = "DeleteRoom";        
		private const string COMMAND_CREATE_TEMPLATE = "TemplateFromRoom";
        // The room reader refuses older .crm files (3.x, the 3.99 alphas' version 40)
        private const string CRM_IMPORT_VERSION_NOTE = "AGS Draconian imports rooms built by AGS 4.0 or later.";
        private const string TREE_PREFIX_ROOM_NODE = "Rom";
        private const string TREE_PREFIX_ROOM_SETTINGS = "Roe";
        private const string TREE_PREFIX_ROOM_SCRIPT = "Ros";
        private const string COMMAND_LOAD_ROOM = "LoadRoom";
        private const string COMMAND_SAVE_ROOM = "SaveRoom";
        private const string COMMAND_CHANGE_NUMBER = "ChangeRoomID";
        private const string COMMAND_DEBUG_ONLY_ROOM = "DebugOnlyRoom";
        private const string COMMAND_DEBUG_ONLY_FOLDER = "DebugOnlyRoomFolder";
        private const string MENU_TEXT_DEBUG_ONLY = "Debug only (left out of release builds)";

        private const string ROOM_ICON = "RoomsIcon";
        private const string ROOM_ICON_UNLOADED = "RoomIcon";
        private const string ROOM_ICON_LOADED = "RoomColorIcon";
        private const string ROOM_ICON_SAVE_UNLOADED = "RoomIconSaving";
        private const string ROOM_ICON_SAVE_LOADED = "RoomColorIconSaving";
        private const string FOLDER_ICON_DEBUG = "RoomFolderIconDebug";
        private const string SCRIPT_ICON = "ScriptIcon";
        // A room or folder that a release build leaves out has the icon it would have, with a "D"
        private static readonly Dictionary<string, string> DEBUG_ONLY_ICONS = new Dictionary<string, string>
        {
            { ROOM_ICON, "RoomsIconDebug" },
            { ROOM_ICON_UNLOADED, "RoomIconDebug" },
            { ROOM_ICON_LOADED, "RoomColorIconDebug" },
            { ROOM_ICON_SAVE_UNLOADED, "RoomIconSavingDebug" },
            { ROOM_ICON_SAVE_LOADED, "RoomColorIconSavingDebug" },
        };

        // First (lowest) room number to suggest to the user
        private const int FIRST_SUGGESTED_ROOM_NUMBER = 1;

        /// <summary>
        /// RoomImage contains one of the room's images (bg or mask)
        /// paired with its Modified state.
        /// </summary>
        private class RoomImage : IDisposable
        {
            public Bitmap Image;
            public bool Modified;

            public RoomImage(Bitmap image, bool modified)
            {
                Image = image;
                Modified = modified;
            }

            public void Dispose()
            {
                Image?.Dispose();
            }
        }

        private readonly List<RoomImage> _backgroundCache = new List<RoomImage>(Room.MAX_BACKGROUNDS);
        private readonly Dictionary<RoomAreaMaskType, RoomImage> _maskCache = new Dictionary<RoomAreaMaskType, RoomImage>(Enum.GetValues(typeof(RoomAreaMaskType)).Length);
        // The room whose images the caches hold (LoadImageCache): a save of another room writes no image
        private Room _imageCacheRoom;
        private readonly FileWatcherCollection _fileWatchers = new FileWatcherCollection();

        public event PreSaveRoomHandler PreSaveRoom;
        private ContentDocument _roomSettings;
        private Dictionary<int,ContentDocument> _roomScriptEditors = new Dictionary<int,ContentDocument>();
        private Room _loadedRoom;
        // Current room palette combines game-wide slots from the default game pal,
        // and background slots from the room background pal
        // FIXME: this rool palette should be a part of some kind of a "edited room" object instance (not Room)
        private PaletteEntry[] _roomPalette;
        private NativeProxy _nativeProxy;
        private int _rightClickedRoomNumber;
        private Room.RoomModifiedChangedHandler _modifiedChangedHandler;
		private object _roomLoadingOrSavingLock = new object();
        private bool _grayOutMasks = true;

        public RoomsComponent(GUIController guiController, AGSEditor agsEditor)
            : base(guiController, agsEditor, ROOMS_COMMAND_ID)
        {
            _guiController.RegisterIcon(ROOM_ICON, Resources.ResourceManager.GetIcon("room.ico"));
            _guiController.RegisterIcon(ROOM_ICON_UNLOADED, Resources.ResourceManager.GetIcon("room-item.ico"));
            _guiController.RegisterIcon(ROOM_ICON_LOADED, Resources.ResourceManager.GetIcon("roomsareas.ico"));
            _guiController.RegisterIcon("MenuIconSaveRoom", Resources.ResourceManager.GetIcon("menu_file_save-room.ico"));
            _guiController.RegisterIcon(ROOM_ICON_SAVE_UNLOADED, Resources.ResourceManager.GetIcon("room-item-save.ico"));
            _guiController.RegisterIcon(ROOM_ICON_SAVE_LOADED, Resources.ResourceManager.GetIcon("menu_file_save-room.over.ico"));
            _guiController.RegisterIcon(DEBUG_ONLY_ICONS[ROOM_ICON], Resources.ResourceManager.GetIcon("room-debug.ico"));
            _guiController.RegisterIcon(DEBUG_ONLY_ICONS[ROOM_ICON_UNLOADED], Resources.ResourceManager.GetIcon("room-item-debug.ico"));
            _guiController.RegisterIcon(DEBUG_ONLY_ICONS[ROOM_ICON_LOADED], Resources.ResourceManager.GetIcon("roomsareas-debug.ico"));
            _guiController.RegisterIcon(DEBUG_ONLY_ICONS[ROOM_ICON_SAVE_UNLOADED], Resources.ResourceManager.GetIcon("room-item-save-debug.ico"));
            _guiController.RegisterIcon(DEBUG_ONLY_ICONS[ROOM_ICON_SAVE_LOADED], Resources.ResourceManager.GetIcon("menu_file_save-room.over-debug.ico"));
            _guiController.RegisterIcon(FOLDER_ICON_DEBUG, Resources.ResourceManager.GetIcon("folder-debug.ico"));

            MenuCommands commands = new MenuCommands(GUIController.FILE_MENU_ID, 50);
            commands.Commands.Add(new MenuCommand(COMMAND_SAVE_ROOM, "Save Room", Keys.Control | Keys.R, "MenuIconSaveRoom"));
            _guiController.AddMenuItems(this, commands);

			_nativeProxy = Factory.NativeProxy;
            _guiController.ProjectTree.AddTreeRoot(this, TOP_LEVEL_COMMAND_ID, "Rooms", "RoomsIcon");
            _guiController.OnZoomToFile += GUIController_OnZoomToFile;
            _guiController.OnGetScript += GUIController_OnGetScript;
            _guiController.OnScriptChanged += GUIController_OnScriptChanged;
            _guiController.OnGetScriptEditorControl += _guiController_OnGetScriptEditorControl;
            _agsEditor.PreCompileGame += AGSEditor_PreCompileGame;
            _agsEditor.PreSaveGame += AGSEditor_PreSaveGame;
            _agsEditor.HeldRoomsDropped += AGSEditor_HeldRoomsDropped;
            _agsEditor.Changes.CommandRun += Changes_CommandRun;
            _agsEditor.ProcessAllGameTexts += AGSEditor_ProcessAllGameTexts;
			_agsEditor.PreDeleteSprite += AGSEditor_PreDeleteSprite;
            Factory.Events.GamePrepareUpgrade += Events_GamePrepareUpgrade;
            Factory.Events.GameTextEncodingChanged += Events_GameTextEncodingChanged;
            _modifiedChangedHandler = _loadedRoom_RoomModifiedChanged;
            RePopulateTreeView();
        }

        public void Dispose()
        {
            ClearImageCache();
            _fileWatchers.Dispose();
        }

        private void _guiController_OnGetScriptEditorControl(GetScriptEditorControlEventArgs evArgs)
        {
            var scriptEditor = GetScriptEditor(evArgs.ScriptFileName, evArgs.ShowEditor);
            if (scriptEditor != null)
            {
                evArgs.ScriptEditor = scriptEditor.ScriptEditorControl;
            }
        }

        public override string ComponentID
        {
            get { return ComponentIDs.Rooms; }
        }

        public bool IsBeingSaved { get; private set; }

        public DateTime LastSavedAt { get; private set; }

        protected override void ItemCommandClick(string controlID)
        {
            if (controlID == COMMAND_NEW_ITEM)
            {
				List<RoomTemplate> templates = ConstructListOfRoomTemplates();
				NewRoomDialog dialog = new NewRoomDialog(_agsEditor.CurrentGame, templates);
				if (dialog.ShowDialog() == DialogResult.OK)
				{
					CreateNewRoom(dialog.ChosenRoomNumber, dialog.ChosenTemplate);
				}
				dialog.Dispose();
				DisposeIcons(templates);
            }
            else if (controlID == COMMAND_IMPORT_ROOM)
            {
                string fileName = _guiController.ShowOpenFileDialog("Choose room to import...", "AGS room files (*.crm)|*.crm");
                if (fileName != null)
                {
                    ImportExistingRoomFile(fileName);
                }
            }
			else if (controlID == COMMAND_CREATE_TEMPLATE)
			{
				CreateTemplateFromRoom(_rightClickedRoomNumber);
			}
            else if (controlID == COMMAND_CHANGE_NUMBER)
            {
                ChangeRoomNumber(_rightClickedRoomNumber);
            }
			else if (controlID == COMMAND_DELETE_ITEM)
			{
				if (MessageBox.Show("Are you sure you want to delete this room? It cannot be recovered.", "Confirm delete", MessageBoxButtons.YesNo, MessageBoxIcon.Question) == DialogResult.Yes)
				{
                    if (EnsureNoCharactersStartInRoom(_rightClickedRoomNumber))
                    {
                        DeleteSingleItem(FindRoomByID(_rightClickedRoomNumber));
                    }
                }
            }
            else if (controlID == COMMAND_GO_TO_ROOM_NUMBER)
            {
                ShowGoToRoomDialog();
            }
            else if (controlID == COMMAND_SORT_BY_NUMBER)
            {
                _agsEditor.CurrentGame.RootRoomFolder.Sort(true);
                RePopulateTreeView();
                RoomListTypeConverter.SetRoomList(_agsEditor.CurrentGame.Rooms);
            }
            else if (controlID == COMMAND_DEBUG_ONLY_ROOM)
            {
                UnloadedRoom room = FindRoomByID(_rightClickedRoomNumber);
                room.DebugOnly = !room.DebugOnly;
                Room held;
                if (_agsEditor.CurrentGame.HeldRooms.TryGetValue(room.Number, out held))
                {
                    held.DebugOnly = room.DebugOnly;
                    if (held == _loadedRoom)
                    {
                        _guiController.RefreshPropertyGrid();
                    }
                }
                RePopulateTreeView(GetItemNodeID(room));
            }
            else if (controlID == COMMAND_DEBUG_ONLY_FOLDER)
            {
                UnloadedRoomFolder folder = _folders[_rightClickedID];
                folder.DebugOnly = !folder.DebugOnly;
                RePopulateTreeView(_rightClickedID);
            }
			else if (controlID.StartsWith(TREE_PREFIX_ROOM_SETTINGS))
			{
				LoadRoomAndShowEditor(controlID);
			}
			else if (controlID.StartsWith(TREE_PREFIX_ROOM_SCRIPT))
			{
				UnloadedRoom selectedRoom = FindRoomByID(Convert.ToInt32(controlID.Substring(3)));
				if (selectedRoom.Script == null)
				{
                    TryLoadScriptAndCreateMissing(selectedRoom);
				}

				CreateOrShowScript(selectedRoom);
			}
			else if (controlID == COMMAND_LOAD_ROOM)
			{
                if ((_loadedRoom == null) || (_roomSettings == null) ||
                    (_loadedRoom.Number != _rightClickedRoomNumber))
                {
                    UnloadedRoom selectedRoom = FindRoomByID(_rightClickedRoomNumber);
                    LoadDifferentRoom(selectedRoom);
                }

				if (_roomSettings != null)
				{
                    _roomSettings.TreeNodeID = TREE_PREFIX_ROOM_SETTINGS + _rightClickedRoomNumber;
					_guiController.AddOrShowPane(_roomSettings);
				}
			}
			else if (controlID == COMMAND_SAVE_ROOM)
			{
				if (_loadedRoom != null)
				{
                    SaveRoomIfModifiedAndShowErrors(_loadedRoom, _roomSettings?.Control as RoomSettingsEditor);
                }
            }
            else if (controlID.StartsWith(TREE_PREFIX_ROOM_NODE))
            {
                LoadRoomAndShowEditor(controlID);
            }
        }

        public static IRoom GetRoomByNumber(int roomNumber)
        {
            List<IRoom> matchingRooms = Factory.AGSEditor.CurrentGame.Rooms.Where(r => r.Number == roomNumber).ToList();
            IRoom selectedRoom = null;
            if (matchingRooms.Count > 0)
            {
                selectedRoom = matchingRooms[0];
            }
            return selectedRoom;
        }

        private void SelectRoomByNumber(int roomNumber)
        {
            IRoom selectedRoom = GetRoomByNumber(roomNumber);

            if (selectedRoom != null)
            {
                _guiController.ProjectTree.SelectNode(this, GetItemNodeID(selectedRoom));
            }
            else
            {
                _guiController.ShowMessage("Room not found.", MessageBoxIconType.Error);
            }
        }

        private void ShowGoToRoomDialog()
        {
            IList<Types.IRoom> rooms = Factory.AGSEditor.CurrentGame.Rooms;
            if (rooms.Count == 0) return;

            GoToNumberDialog goToRoomDialog = new GoToNumberDialog()
            {
                Text = "Go To Room",
                NodeTypeName = "Room",
                List = rooms
                    .Select(r => Tuple.Create(r.Number, r.Description))
                    .ToList()
            };
            if (goToRoomDialog.ShowDialog() != DialogResult.OK) return;
            int roomNumber = goToRoomDialog.Number;
            SelectRoomByNumber(roomNumber);
        }

        private void TryLoadScript(UnloadedRoom room, CompileMessages errors = null)
        {
            try
            {
                room.LoadScript();
            }
            catch (FileNotFoundException)
            {
                string errorMsg = $"The script file '{room.ScriptFileName}' is missing. An empty script will be initialized instead.";
                if (errors != null)
                    errors.Add(new CompileWarning(errorMsg));
            }
        }

        private void TryLoadScriptAndCreateMissing(UnloadedRoom room, CompileMessages errors = null, bool silent = false)
        {
            try
            {
                room.LoadScript();
            }
            catch (FileNotFoundException)
            {
                room.Script.SaveToDisk(true);
                Tasks.IssueUserWarning($"The script file '{room.ScriptFileName}' is missing. An empty script file has been created instead.",
                    errors, silent);
            }
        }

        private bool EnsureNoCharactersStartInRoom(int roomNumber)
        {
            bool okToContinue = true;
            List<Character> charactersThatStartInThisRoom = new List<Character>();
            string characterList = string.Empty;
            foreach (var character in _agsEditor.CurrentGame.RootCharacterFolder.AllItemsFlat)
            {
                if (character.StartingRoom == roomNumber)
                {
                    charactersThatStartInThisRoom.Add(character);
                    characterList += string.Format("{0} ({1}){2}", character.ID, character.ScriptName, Environment.NewLine);
                }
            }
            if (charactersThatStartInThisRoom.Count > 0)
            {
                if (_guiController.ShowQuestion("The following characters are set to start in this room. If you remove the room, they will be set to have no starting room. Do you want to continue?" + 
                    Environment.NewLine + Environment.NewLine + characterList, MessageBoxIcon.Warning) == DialogResult.No)
                {
                    okToContinue = false;
                }
                else
                {
                    charactersThatStartInThisRoom.ForEach(c => c.StartingRoom = -1);
                }
            }
            return okToContinue;
        }

        private void ChangeRoomNumber(int roomNumber)
        {
            var room = FindRoomByID(roomNumber);
            int oldNumber = room.Number;
            int newNumber = Factory.GUIController.ShowChangeRoomNumberDialog(oldNumber);
            if (newNumber < 0 || newNumber == oldNumber)
                return;

            RenameRoom(oldNumber, newNumber);
            RoomListTypeConverter.RefreshRoomList();
        }

        protected override void DeleteResourcesUsedByItem(IRoom item)
        {
            DeleteRoom(item);
        }

        private bool DeleteRoom(IRoom roomToDelete)
        {
            UnloadRoom(roomToDelete);
            // Its changes in memory go with it
            DropRoom(roomToDelete.Number);

            CloseRoomScriptEditorIfOpen(roomToDelete.Number);

            if (!DeleteRoomFiles(roomToDelete))
                return false;

            RoomListTypeConverter.SetRoomList(_agsEditor.CurrentGame.Rooms);
            _agsEditor.CurrentGame.FilesAddedOrRemoved = true;
            return true;
        }

        /// <summary>
        /// Deletes any files, both source and compiled ones, related to the given Room.
        /// </summary>
        private bool DeleteRoomFiles(IRoom roomToDelete)
        {
            List<string> filesToDelete = new List<string>();

            if (File.Exists(roomToDelete.FileName))
            {
                filesToDelete.Add(roomToDelete.FileName);
            }
            if (File.Exists(roomToDelete.ScriptFileName))
            {
                filesToDelete.Add(roomToDelete.ScriptFileName);
            }
            if (File.Exists(roomToDelete.UserFileName))
            {
                filesToDelete.Add(roomToDelete.UserFileName);
            }
            if (File.Exists(roomToDelete.DataFileName))
            {
                filesToDelete.Add(roomToDelete.DataFileName);
            }

            var backgroundFiles = Enumerable.Range(0, Room.MAX_BACKGROUNDS)
                .Select(i => roomToDelete.GetBackgroundFileName(i))
                .Where(f => File.Exists(f));
            filesToDelete.AddRange(backgroundFiles);

            var maskFiles = Enum.GetValues(typeof(RoomAreaMaskType))
                .Cast<RoomAreaMaskType>()
                .Where(m => m != RoomAreaMaskType.None)
                .Select(m => roomToDelete.GetMaskFileName(m))
                .Where(f => File.Exists(f));
            filesToDelete.AddRange(maskFiles);

            try
            {
                _agsEditor.DeleteFileOnDisk(filesToDelete.ToArray());
            }
            catch (CannotDeleteFileException ex)
            {
                _guiController.ShowError("The room file(s) could not be deleted.", ex, MessageBoxIcon.Warning);
                return false;
            }

            try
            {
                if (Directory.Exists(roomToDelete.Directory))
                    Directory.Delete(roomToDelete.Directory);
            }
            catch (Exception ex)
            {
                _guiController.ShowError("The room file(s) have been deleted, but could not delete the room directory.", ex, MessageBoxIcon.Warning);
            }
            return true;
        }

		private void CreateTemplateFromRoom(int roomNumber)
		{
			UnloadedRoom roomToTemplatize = FindRoomByID(roomNumber);
			if (_loadedRoom != null)
			{
                if (!SaveRoomOnlyGameDataAndShowErrors(_loadedRoom))
                {
                    return;
                }
			}

			if ((_loadedRoom == null) || (_loadedRoom.Number != roomNumber))
			{
				LoadDifferentRoom(roomToTemplatize);
			}

			bool createTemplate = true;
			
			foreach (RoomObject obj in _loadedRoom.Objects)
			{
				if (obj.Image > 0)
				{
					if (_guiController.ShowQuestion("This room has one or more objects which use sprites from the current game. If you create a template of this room and then use it in another game, the object sprites will not match up. Do you want to continue?") == DialogResult.No)
					{
						createTemplate = false;
					}
					break;
				}
			}

			if (createTemplate)
			{
				_guiController.SaveRoomAsTemplate(roomToTemplatize);
			}
		}

        private List<RoomTemplate> ConstructListOfRoomTemplates()
        {
            List<RoomTemplate> templates = new List<RoomTemplate>();
            templates.Add(new RoomTemplate(null, null, "Blank Room"));
            string[] directories = new string[] { _agsEditor.TemplatesDirectory, _agsEditor.UserTemplatesDirectory };

            foreach (string directory in directories)
            {
                foreach (string fileName in Utilities.GetDirectoryFileList(directory, "*.art", SearchOption.TopDirectoryOnly))
                {
                    RoomTemplate template = _nativeProxy.LoadRoomTemplateFile(fileName);

                    if (template != null)
                    {
                        templates.Add(template);
                    }
                }
            }

            return templates;
        }

		private void DisposeIcons(List<RoomTemplate> templates)
		{
			foreach (RoomTemplate template in templates)
			{
				if (template.Icon != null)
				{
					template.Icon.Dispose();
				}
			}
		}

		private void CloseRoomScriptEditorIfOpen(int roomNumber)
		{            
            ContentDocument document;
			if (_roomScriptEditors.TryGetValue(roomNumber, out document))
			{
                DisposePane(document);
				_roomScriptEditors.Remove(roomNumber);
			}
		}

        private void UnloadRoom(IRoom room)
        {
            if ((_loadedRoom != null) && (room.Number == _loadedRoom.Number))
            {
                UnloadCurrentRoom();
            }
        }

        /// <summary>
        /// Lets go of the room held in memory without saving it (ProjectRooms.Drop): its next use reads its
        /// file again; the commands that changed it hold objects that are gone, and the history is cut when
        /// one did (CommandStack.ForgetHistory).
        /// </summary>
        private void DropRoom(int roomNumber)
        {
            ProjectRooms.Drop(_agsEditor.CurrentGame, roomNumber);
            _agsEditor.Changes.ForgetHistory(ProjectDocument.Room(roomNumber));
        }

        private void ImportExistingRoomFile(string fileName)
        {
            bool selectedFileInGameDirectory = false;
            if (Path.GetDirectoryName(fileName).ToLower() == _agsEditor.GameDirectory.ToLower())
            {
                selectedFileInGameDirectory = true;
            }

            int newRoomNumber, fileRoomNumber = -1;
            string fileNameWithoutPath = Path.GetFileName(fileName);
            Match match = Regex.Match(fileNameWithoutPath, @"room(\d+).crm", RegexOptions.IgnoreCase);
            if ((match.Success) && (match.Groups.Count == 2))
            {
                fileRoomNumber = Convert.ToInt32(match.Groups[1].Captures[0].Value);
                if (_agsEditor.CurrentGame.DoesRoomNumberAlreadyExist(fileRoomNumber))
                {
                    if (selectedFileInGameDirectory)
                    {
                        _guiController.ShowMessage("This file is already part of this game.", MessageBoxIcon.Information);
                        return;
                    }
                    _guiController.ShowMessage("This game already has a room " + fileRoomNumber + ". If you are sure that you want to import this file, rename it first.", MessageBoxIcon.Warning);
                    return;
                }
                newRoomNumber = fileRoomNumber;
            }
            else
            {
                newRoomNumber = _agsEditor.CurrentGame.FindFirstAvailableRoomNumber(FIRST_SUGGESTED_ROOM_NUMBER);
            }

            // Read the room file before copying anything, so that a room the reader refuses
            // (one built before AGS 4.0) gets a single message
            try
            {
                _nativeProxy.LoadRoomScript(fileName);
            }
            catch (Exception ex)
            {
                _guiController.ShowMessage($"There was an error importing the room. {CRM_IMPORT_VERSION_NOTE} The error was:{Environment.NewLine}{ex.Message}", MessageBoxIcon.Warning);
                return;
            }

            List<string> newFiles = new List<string>();
            try
            {
                string newFileName = string.Format("room{0}.crm", newRoomNumber);
                string newScriptName = Path.ChangeExtension(newFileName, ".asc");

                if (selectedFileInGameDirectory)
                {
                    if (!File.Exists(newScriptName))
                    {
                        CopyScriptOutOfOldRoomFile(fileName, newScriptName);
                        newFiles.Add(newScriptName);
                    }
					if (newRoomNumber != fileRoomNumber)
					{
						File.Copy(fileName, newFileName, true);
                        newFiles.Add(newFileName);
                    }
                }
                else
                {
                    File.Copy(fileName, newFileName, true);

                    if (File.Exists(Path.ChangeExtension(fileName, ".asc")))
                    {
                        File.Copy(Path.ChangeExtension(fileName, ".asc"), newScriptName, true);
                    }
                    else
                    {
                        CopyScriptOutOfOldRoomFile(fileName, newScriptName);    
                    }

                    newFiles.Add(newFileName);
                    newFiles.Add(newScriptName);
                }

                UnloadedRoom newRoom = new UnloadedRoom(newRoomNumber);
                CompileMessages errors = new CompileMessages();
                Task.WaitAll(ConvertRoomFromCrmToOpenFormat(newRoom, errors, null).ToArray());
                if (errors.HasErrors)
                {
                    _guiController.ShowMessage($"There was an error importing the room. The error was:{Environment.NewLine}{errors.FirstError.AsString}", MessageBoxIcon.Warning);
                    _agsEditor.DeleteFileOnDisk(newFiles.ToArray());
                    return;
                }

                var nodeId = AddSingleItem(newRoom);
				_agsEditor.CurrentGame.FilesAddedOrRemoved = true;
                RePopulateTreeView(nodeId);
                RoomListTypeConverter.SetRoomList(_agsEditor.CurrentGame.Rooms);
                _guiController.ShowMessage("Room file imported successfully as room " + newRoomNumber + ".", MessageBoxIcon.Information);
            }
            catch (Exception ex)
            {
                _guiController.ShowError("There was a problem importing the room file.", ex, MessageBoxIcon.Warning);
                _agsEditor.DeleteFileOnDisk(newFiles.ToArray());
            }
        }

        private void CopyScriptOutOfOldRoomFile(string roomFile, string scriptFile)
        {
            string roomScript = null;
            try
            {
                roomScript = _nativeProxy.LoadRoomScript(roomFile);
            }
            catch (Exception e)
            {
                _guiController.ShowError($"There was an error loading the script from the old room {roomFile}.", e, MessageBoxIcon.Warning);
            }

            if (roomScript == null)
            {
                roomScript = "// room script file\r\n";
            }

            try
            {
                // NOTE: old game format: texts are always ANSI/ASCII
                StreamWriter sw = new StreamWriter(scriptFile, false, Encoding.Default);
                sw.Write(roomScript);
                sw.Close();
            }
            catch (AGSEditorException ex)
            {
                _guiController.ShowError("There was an error saving the script for room " + roomFile + ".", ex, MessageBoxIcon.Warning);
            }
        }

        private bool PromptForAndDeleteAnyExistingRoom(UnloadedRoom room)
        {
            if (Directory.Exists(room.Directory))
            {
                if (_guiController.ShowQuestion($"A \"{room.Directory}\" subdirectory already exists inside this game project. Do you want to overwrite it?", MessageBoxIcon.Warning) == DialogResult.No)
                {
                    return false;
                }

                return DeleteRoom(room);
            }
            return true;
        }

        /// <summary>
        /// Creates empty room definition, not attached to any actual resources yet.
        /// </summary>
        private Room CreateEmptyRoom(int roomNumber, bool genScript, List<Bitmap> backgrounds, List<Bitmap> masks)
        {
            Room room = new Room(roomNumber);
            var gameSettings = _agsEditor.CurrentGame.Settings;
            room.GameID = gameSettings.UniqueID;
            room.Width = gameSettings.CustomResolution.Width;
            room.Height = gameSettings.CustomResolution.Height;
            room.MaskResolution = gameSettings.DefaultRoomMaskResolution;
            room.ColorDepth = (int)gameSettings.ColorDepth * 8; // from bytes to bits per pixel
            room.BackgroundCount = 1;
            room.RightEdgeX = room.Width - 1;
            room.BottomEdgeY = room.Height - 1;

            if (genScript)
            {
                room.Script = new Script(room.ScriptFileName, "// room script file", false);
            }

            if (backgrounds != null)
            {
                backgrounds.Add(BitmapExtensions.CreateClearBitmap(room.Width, room.Height,
                    Utils.SpriteTools.ColorDepthToPixelFormat(room.ColorDepth), Color.Black));
            }

            if (masks != null)
            {
                Bitmap maskBm = new Bitmap(room.Width, room.Height, PixelFormat.Format8bppIndexed);
                foreach (var m in Enum.GetValues(typeof(RoomAreaMaskType)).Cast<RoomAreaMaskType>())
                {
                    masks.Add(maskBm);
                }
            }

            return room;
        }

        private void CreateNewRoom(int roomNumber, RoomTemplate template)
        {
            UnloadedRoom newRoom = new UnloadedRoom(roomNumber);

            if (!PromptForAndDeleteAnyExistingRoom(newRoom))
            {
                return;
            }

            List<string> newFiles = new List<string>(); // these are extra files outside of room dir
            try
            {
                CompileMessages errors = new CompileMessages();
                Directory.CreateDirectory(newRoom.Directory);
				if (template.FileName == null)
				{
                    // Create a default room and save it, generating clear backgrounds and masks
                    List<Bitmap> backgrounds = new List<Bitmap>();
                    List<Bitmap> masks = new List<Bitmap>();
                    Room room = CreateEmptyRoom(roomNumber, true, backgrounds, masks);
                    try
                    {
                        SaveUnloadedRoom(room, backgrounds, masks, errors);
                    }
                    catch (Exception ex)
                    {
                        errors.Add(new CompileError($"Failed to save a new room: {ex.Message}"));
                    }
				}
				else
				{
					_nativeProxy.ExtractRoomTemplateFiles(template.FileName, newRoom.Number, newFiles);
                    Task.WaitAll(ConvertRoomFromCrmToOpenFormat(newRoom, errors, null, template.FileName == null).ToArray());
                }

                if (errors.HasErrors)
                {
                    _guiController.ShowMessage($"There was an error attempting to create the new room. The error was:{Environment.NewLine}{Environment.NewLine}{errors.FirstError.AsString}", MessageBoxIcon.Warning);
                    _agsEditor.DeleteFileOnDisk(newFiles.ToArray());
                    DeleteRoomFiles(newRoom);
                    return;
                }

                string newNodeID = AddSingleItem(newRoom);
                _agsEditor.CurrentGame.FilesAddedOrRemoved = true;
                _guiController.ProjectTree.SelectNode(this, newNodeID);
                RoomListTypeConverter.SetRoomList(_agsEditor.CurrentGame.Rooms);
            }
            catch (Exception ex)
            {
                _guiController.ShowError("There was an error attempting to create the new room.", ex, MessageBoxIcon.Warning);
                _agsEditor.DeleteFileOnDisk(newFiles.ToArray());
            }
        }

        /// <summary>
        /// Save the given room into its files.
        /// Do only minimal required pre-save checks and corrections.
        /// </summary>
        private void SaveRoomDirectly(Room room, CompileMessages errors)
        {
            // Do any automatic fixups that do not raise errors
            ProjectRooms.PerformPreSaveChecks(_agsEditor.CurrentGame, room);

            if (!_agsEditor.AttemptToGetWriteAccess(room.DataFileName))
            {
                errors.Add(new CompileError("Unable to open file " + room.DataFileName + " for writing"));
                return;
            }

            // Save room data
            SaveRoomData(room, errors);
        }

        /// <summary>
        /// Stops File Watchers and writes the room to disk when it is modified: its images when they are the
        /// image cache's (the room of the pane, or a room whose images a pass over all rooms loaded), then its
        /// data.xml (ProjectRooms.SaveData). A script name that the room or the game uses is an error in
        /// errors, and nothing is written.
        /// </summary>
        private void SaveRoomData(Room room, CompileMessages errors)
        {
            _fileWatchers.TemporarilyDisable(() =>
            {
                IsBeingSaved = true;
                if (room.Modified && ProjectRooms.CheckScriptNames(_agsEditor.CurrentGame, room, errors))
                {
                    if (room == _imageCacheRoom)
                    {
                        SaveImages(room, false);
                    }
                    ProjectRooms.SaveData(_agsEditor.CurrentGame, room, errors);
                }
                IsBeingSaved = false;
                LastSavedAt = DateTime.Now;
            });
        }

        private void SaveRoomButDoNotShowAnyErrors(Room room, CompileMessages errors, string pleaseWaitText)
        {
			lock (_roomLoadingOrSavingLock)
			{
                // First test the Room for valid content
                if (!ProjectRooms.CheckScriptNames(_agsEditor.CurrentGame, room, errors))
                    return;

                // Do any automatic fixups that do not raise errors
                // TODO: perhaps a wrong place to do so, find another time and place for this?
                room.Modified |= (ProjectRooms.PerformPreSaveChecks(_agsEditor.CurrentGame, room) > 0);

				if (!_agsEditor.AttemptToGetWriteAccess(room.DataFileName))
				{
					errors.Add(new CompileError("Unable to open file " + room.DataFileName + " for writing"));
					return;
				}

                if (PreSaveRoom != null)
                {
                    PreSaveRoom(room, errors);
                    if (errors.HasErrors)
                        return;
                }

                try
                {
                    BusyDialog.Show(pleaseWaitText, new BusyDialog.ProcessingHandler(SaveRoomOnThread), new CompileRoomParameters(room, errors));
                }
                catch (CompileMessage ex)
                {
                    errors.Add(ex);
                }
                catch (AGSEditorException ex)
                {
                    errors.Add(new CompileError(ex.Message, ex));
                }
			}
        }

        private bool SaveRoomComponentsAndShowErrors(Room room, RoomSettingsEditor editor, bool onlyIfModified)
        {
            CompileMessages errors = new CompileMessages();

            // Save design-time room preferences. Currently they are stored directly
            // in the editor class, therefore we need an instance on one to do this.
            if (editor != null && (editor.DesignModified || !onlyIfModified))
            {
                RoomDesignData.SaveToUserFile(_loadedRoom, editor, errors);
                editor.DesignModified = false;
            }

            if (room != null && (room.Modified || !onlyIfModified))
            {
                if (_roomScriptEditors.ContainsKey(room.Number))
                {
                    ((ScriptEditor)_roomScriptEditors[room.Number].Control).SaveChanges();
                }

                SaveRoomButDoNotShowAnyErrors(room, errors, "Please wait while the room is saved...");
            }

            if (!errors.HasErrors)
                errors.Add(new CompileInformation("The room saved successfully"));
            Factory.GUIController.PostOutputAndReportErrors(errors, "The room saved");
            return !errors.HasErrors;
        }

        private bool SaveRoomAlwaysAndShowErrors(Room room, RoomSettingsEditor editor)
        {
            return SaveRoomComponentsAndShowErrors(room, editor, false);
        }

        private bool SaveRoomIfModifiedAndShowErrors(Room room, RoomSettingsEditor editor)
        {
            return SaveRoomComponentsAndShowErrors(room, editor, true);
        }

        private bool SaveRoomOnlyGameDataAndShowErrors(Room room)
        {
            return SaveRoomComponentsAndShowErrors(room, null, false);
        }

        private class CompileRoomParameters
        {
            internal Room Room { get; set; }
            internal CompileMessages Errors { get; set; }

            internal CompileRoomParameters(Room room, CompileMessages errors)
            {
                Room = room;
                Errors = errors;
            }
        }

        private object SaveRoomOnThread(IWorkProgress progress, object parameter)
        {
            CompileRoomParameters par = (CompileRoomParameters)parameter;
            Room room = par.Room;

            // Save the room sources only: the room script is compiled, and room<n>.crm
            // built, by the game build (agsbuild), which reports the script's errors.
            SaveRoomData(room, par.Errors);

            // Scan after saving, because saving a room here is a more critical task,
            // and scanning is rather a extra aid.
            AutoComplete.ConstructCacheIfStale(room.Script, null);
            ScanAndReportMissingEventHandlers(room, par.Errors);

            return null;
        }

        private IScriptEditor GetScriptEditor(string fileName, bool showEditor)
        {
            int roomNumberToEdit = GetRoomNumberForFileName(fileName, false);

            if (roomNumberToEdit >= 0)
            {
                UnloadedRoom roomToGetScriptFor = GetUnloadedRoom(roomNumberToEdit);
                ScriptEditor editor = (ScriptEditor)GetScriptEditor(roomToGetScriptFor).Control;
                if (showEditor && editor != null)
                {
                    ContentDocument document = _roomScriptEditors[roomNumberToEdit];
                    document.TreeNodeID = TREE_PREFIX_ROOM_SCRIPT + roomNumberToEdit;
                    _guiController.AddOrShowPane(document);            
                }
                return editor;
            }
            return null;
        }        

        private ContentDocument GetScriptEditor(UnloadedRoom selectedRoom)
        {
            ContentDocument document;
            if (_roomScriptEditors.TryGetValue(selectedRoom.Number, out document) && !document.Visible)
            {
                DisposePane(document);
                _roomScriptEditors.Remove(selectedRoom.Number);
            }

            if (!_roomScriptEditors.TryGetValue(selectedRoom.Number, out document) || document.Control.IsDisposed)
            {
                if (selectedRoom.Script == null)
                {
                    TryLoadScriptAndCreateMissing(selectedRoom);
                }
                CreateScriptEditor(selectedRoom);
            }

            return _roomScriptEditors[selectedRoom.Number];
        }

        private void CreateScriptEditor(UnloadedRoom selectedRoom)
        {
            ScriptEditor scriptEditor = new ScriptEditor(selectedRoom.Script, _agsEditor, null);
            scriptEditor.RoomNumber = selectedRoom.Number;
            if (scriptEditor.DockingContainer == null)
            {
                scriptEditor.DockingContainer = new DockingContainer(scriptEditor);
            }
            if ((_loadedRoom != null) && (_loadedRoom.Number == selectedRoom.Number))
            {
                scriptEditor.Room = _loadedRoom;
            }
            _roomScriptEditors[selectedRoom.Number] = new ContentDocument(scriptEditor,
                scriptEditor.GetScriptTabName(), this, SCRIPT_ICON);
            _roomScriptEditors[selectedRoom.Number].ToolbarCommands = scriptEditor.ToolbarIcons;
            _roomScriptEditors[selectedRoom.Number].MainMenu = scriptEditor.ExtraMenu; 
        }

        private ContentDocument CreateOrShowScript(UnloadedRoom selectedRoom)
        {
            ContentDocument scriptEditor = GetScriptEditor(selectedRoom);
            ContentDocument document = _roomScriptEditors[selectedRoom.Number];
            document.TreeNodeID = TREE_PREFIX_ROOM_SCRIPT + selectedRoom.Number;
            _guiController.AddOrShowPane(document);
            return scriptEditor;
        }

        private DockData GetPreviousDockData()
        {
            if (_roomSettings != null && _roomSettings.Control != null && 
                _roomSettings.Control.DockingContainer != null &&
                _roomSettings.Control.DockingContainer.DockState != DockingState.Hidden &&
                _roomSettings.Control.DockingContainer.DockState != DockingState.Unknown)
            {
                EditorContentPanel control = _roomSettings.Control;
                if (control.DockingContainer.FloatPane == null ||
                    control.DockingContainer.FloatPane.FloatWindow == null)
                {
                    return new DockData(control.DockingContainer.DockState, Rectangle.Empty);
                }
                IFloatWindow floatWindow = control.DockingContainer.FloatPane.FloatWindow;
                return new DockData(control.DockingContainer.DockState, new Rectangle(
                    floatWindow.Location, floatWindow.Size));
            }
            return null;
        }

        public bool LoadRoomAndShowEditor(int roomNumber)
        {
            DockData previousDockData = GetPreviousDockData();
            UnloadedRoom selectedRoom = FindRoomByID(roomNumber);
            if ((_loadedRoom == null) || (_roomSettings == null) ||
                (selectedRoom.Number != _loadedRoom.Number))
            {
                if (!LoadDifferentRoom(selectedRoom))
                    return false;
            }
            if (_roomSettings != null)
            {
                if (_roomSettings.Control.IsDisposed)
                {
                    CreateRoomSettings(previousDockData);
                }
                _roomSettings.TreeNodeID = TREE_PREFIX_ROOM_SETTINGS + roomNumber;
                _guiController.AddOrShowPane(_roomSettings);
            }
            return true;
        }

        private void LoadRoomAndShowEditor(string controlID)
        {
            LoadRoomAndShowEditor(Convert.ToInt32(controlID.Substring(3)));
        }

        private delegate void DisposePaneDelegate(ContentDocument doc);

        private void DisposePane(ContentDocument doc)
        {
            if (doc != null)
            {
                if (doc.Control.InvokeRequired)
                {
                    doc.Control.Invoke(new DisposePaneDelegate(DisposePane), doc);
                }
                else
                {
                    _guiController.RemovePaneIfExists(doc);
                    doc.Dispose();
                }
            }
        }

        private void UnloadCurrentRoomAndGreyOutTree()
        {
            if (_loadedRoom != null)
            {
                if (_roomScriptEditors.ContainsKey(_loadedRoom.Number))
                {
                    ((ScriptEditor)_roomScriptEditors[_loadedRoom.Number].Control).Room = null;
                }

                ProjectTree treeController = _guiController.ProjectTree;
                treeController.ChangeNodeIcon(this, TREE_PREFIX_ROOM_NODE + _loadedRoom.Number,
                    RoomNodeIcon(_loadedRoom.Number, _loadedRoom.StateSaving ? ROOM_ICON_SAVE_UNLOADED : ROOM_ICON_UNLOADED));
                treeController.ChangeNodeIcon(this, TREE_PREFIX_ROOM_SETTINGS + _loadedRoom.Number, ROOM_ICON_UNLOADED);
            }

            UnloadCurrentRoom();
        }

		private void UnloadCurrentRoom()
		{
            _fileWatchers.Enabled = false;

			if (_roomSettings != null)
			{
				((RoomSettingsEditor)_roomSettings.Control).SaveRoom -= new RoomSettingsEditor.SaveRoomHandler(RoomEditor_SaveRoom);
                ((RoomSettingsEditor)_roomSettings.Control).AbandonChanges -= new RoomSettingsEditor.AbandonChangesHandler(RoomsComponent_AbandonChanges);
            }
			DisposePane(_roomSettings);
			_roomSettings = null;

			if (_loadedRoom != null)
			{
				_loadedRoom.RoomModifiedChanged -= _modifiedChangedHandler;
			}
			_loadedRoom = null;
		}

        /// <summary>
        /// Makes the room held in memory (ProjectRooms.Open, which reads it the first time with the load's
        /// fix-ups) the room of the pane: with the game's room's script, its images and palette, and the
        /// fix-ups that need them. The instance stays held when the pane closes; the pane's edits and the
        /// commands change the same room. imagesMissing: an image was missing and made empty.
        /// </summary>
        private Room LoadNewRoomForEditing(UnloadedRoom newRoom, CompileMessages errors, out bool imagesMissing)
        {
            // IMPORTANT: we **MUST** create Script object in the UnloadedRoom object,
            // because then it will be shared between UnloadedRoom and LoadedRoom.
            // When the script is opened for editing in the editor window, it is taken
            // from UnloadedRoom. It's modified state should be accessible in both
            // UnloadedRoom and LoadedRoom objects. That's how Editor is organized...
            if ((newRoom.Script == null) || (!newRoom.Script.Modified))
            {
                TryLoadScriptAndCreateMissing(newRoom, errors, silent: false);
            }
            else if (_roomScriptEditors.ContainsKey(newRoom.Number))
            {
                ((ScriptEditor)_roomScriptEditors[newRoom.Number].Control).UpdateScriptObjectWithLatestTextInWindow();
            }

            // Load the room into the editing state;
            // currently AGS Editor supports only a single room in edit state.
            // The room held in memory, with its changes; DebugOnly is the game's (Game.agf), not in the room's data.xml
            _loadedRoom = ProjectRooms.Open(_agsEditor.CurrentGame, newRoom.Number);
            _loadedRoom.Script = newRoom.Script;
            _loadedRoom.DebugOnly = newRoom.DebugOnly;

            // Update and fixup room as necessary
            CheckRoomForValidity(_loadedRoom, errors);

            // Sync the loaded room with the up-to-date game data: what needs the room's images and palette
            if (_loadedRoom.GameID != _agsEditor.CurrentGame.Settings.UniqueID)
            {
                _loadedRoom.Modified |= ApplyDefaultMaskResolution(_loadedRoom);
            }
            CopyGamePalette();

            // Force reload room script into the respective editor panel, if necessary
            if (_loadedRoom.Script.Modified)
            {
                if (_roomScriptEditors.ContainsKey(_loadedRoom.Number))
                {
                    ((ScriptEditor)_roomScriptEditors[_loadedRoom.Number].Control).ScriptModifiedExternally();
                }
            }

            // Post-load setup
            imagesMissing = LoadImageCache(_loadedRoom, errors, silent: false);
            _fileWatchers.Clear();
            _fileWatchers.AddRange(LoadFileWatchers());
            return _loadedRoom;
        }

        /// <summary>
        /// The room for a pass over all rooms: the room held in memory when there is one (with the changes
        /// in memory, which the pass's own save then writes; with the game's room's script, read when asked
        /// and not modified), else a room read for the pass alone (LoadRoomAsTemporary), which is not held.
        /// </summary>
        private Room RoomForPass(UnloadedRoom unloadedRoom, CompileMessages errors, bool doLoadScript)
        {
            Room held;
            if (!_agsEditor.CurrentGame.HeldRooms.TryGetValue(unloadedRoom.Number, out held))
            {
                return LoadRoomAsTemporary(unloadedRoom, errors, doLoadScript);
            }
            if (doLoadScript && held != _loadedRoom)
            {
                LoadRoomScript(unloadedRoom, errors, silentIfMissing: true);
                held.Script = unloadedRoom.Script;
            }
            return held;
        }

        private Room LoadRoomAsTemporary(UnloadedRoom newRoom, CompileMessages errors, bool doLoadScript)
        {
            // Load the room into memory
            Room room = new Room(LoadData(newRoom)) { Script = newRoom.Script };
            if (doLoadScript)
            {
                LoadRoomScript(room, errors, silentIfMissing: true);
            }
            // Update and fixup room as necessary
            CheckRoomForValidity(room, errors);
            UpdateRoomToCurrentVersion(room, errors, doLoadScript);
            // Sync the loaded room with the up-to-date game data
            SyncRoomWithGame(room, true);
            return room;
        }

        private void LoadRoomScript(UnloadedRoom room, CompileMessages errors, bool silentIfMissing)
        {
            if ((room.Script == null) || (!room.Script.Modified))
            {
                TryLoadScriptAndCreateMissing(room, errors, silentIfMissing);
            }
            else if (_roomScriptEditors.ContainsKey(room.Number))
            {
                ((ScriptEditor)_roomScriptEditors[room.Number].Control).UpdateScriptObjectWithLatestTextInWindow();
            }
        }

        /// <summary>
        /// Tests room data for errors and compatibility with the game.
        /// </summary>
        private void CheckRoomForValidity(Room room, CompileMessages errors)
        {
            if (room.ColorDepth > 8 && _agsEditor.CurrentGame.Settings.ColorDepth == GameColorDepth.Palette)
            {
                errors.Add(new CompileWarning("This room is hi-color, but your game is currently 256-color. You will not be able to use this room in this game."));
            }
        }

        /// <summary>
        /// Update Room data to the current version, apply default values for
        /// the new features, convert obsolete settings to new ones, and so forth.
        /// </summary>
        private void UpdateRoomToCurrentVersion(Room room, CompileMessages errors, bool updateScript = true)
        {
            room.Modified |= ProjectRooms.UpgradeRoomFeatures(room);
        }

        /// <summary>
        /// Sync the Room with the current Game, copy global settings over.
        /// If loaded for editing, then merge game palette.
        /// </summary>
        private void SyncRoomWithGame(Room room, bool loadedForEditing)
        {
            room.Modified |= ProjectRooms.SyncCustomProperties(room);
            if (room.GameID != _agsEditor.CurrentGame.Settings.UniqueID)
            {
                room.Modified |= ApplyDefaultMaskResolution(room);
            }
            if (loadedForEditing)
            {
                CopyGamePalette();
            }
        }

        internal struct UpgradeOptions
        {
            public bool AdjustObjectsBy1YPixel;
        }

        /// <summary>
        /// Perform any data conversion of an older room, according to user choice.
        /// Please note that this update is likely done after the room was already
        /// converted from an older format and *saved*, which means that we
        /// cannot rely on the room's SavedXmlVersion!
        /// </summary>
        private bool UpgradeRoomOptional(Room room, UpgradeOptions options, CompileMessages errors)
        {
            bool modified = false;

            if (options.AdjustObjectsBy1YPixel)
            {
                // This version fixed a historical 1-pixel mistake in character and object display,
                // because of which objects appeared 1-pixel higher than their Y property demanded.
                // They will now be drawn 1 pixel lower...
                // For that reason update all the room objects to be placed 1 pixel higher.
                foreach (RoomObject obj in room.Objects)
                {
                    obj.StartY--;
                }
                modified = true;
            }

            return modified;
        }

        private bool ApplyDefaultMaskResolution(Room room)
        {
            int mask = _agsEditor.CurrentGame.Settings.DefaultRoomMaskResolution;
            if (mask != room.MaskResolution)
            {
                ((IRoomController)this).AdjustMaskResolution(mask);
                return true;
            }
            return false;
        }

        // askToSave: the pane of the room loaded now asks whether to save its changes (not for a reload of the
        // room read again from its file, whose changes are gone)
        private bool LoadDifferentRoom(UnloadedRoom newRoom, bool askToSave = true)
        {
            if (askToSave && (_roomSettings != null) && (_roomSettings.Visible))
            {
                // give them a chance to save the current room first
                bool cancelLoad = false;
                ((RoomSettingsEditor)_roomSettings.Control).PanelClosing(true, ref cancelLoad);
                if (cancelLoad)
                {
                    return false;
                }
            }

			// lock to stop the load proceeding until a save has finished,
			// just to make sure we don't end up with a race condition if
			// the user is madly clicking around
			lock (_roomLoadingOrSavingLock)
			{
                DockData previousDockData = GetPreviousDockData();
                UnloadCurrentRoomAndGreyOutTree();

                if (!Directory.Exists(newRoom.Directory))
                {
                    _guiController.ShowMessage($"The room directory \"{newRoom.Directory}\" could not be found. Unable to open this room.", MessageBoxIcon.Error);
                }
                else if (!File.Exists(newRoom.DataFileName))
                {
                    _guiController.ShowMessage($"The room data file \"{newRoom.DataFileName} could not be found. Unable to open this room.", MessageBoxIcon.Error);
                }
				else
				{
					CompileMessages errors = new CompileMessages();

                    // Before the room was held in memory, Modified at this point told that an image was missing
                    bool imagesMissing;
					LoadNewRoomForEditing(newRoom, errors, out imagesMissing);

					_loadedRoom.RoomModifiedChanged += _modifiedChangedHandler;

                    CreateRoomSettings(previousDockData);

					if (imagesMissing)
					{
						CreateOrShowScript(_loadedRoom);
					}

                    ContentDocument document;
					if (_roomScriptEditors.TryGetValue(_loadedRoom.Number, out document))
					{
                        ScriptEditor editor = ((ScriptEditor)document.Control);
                        editor.Room = _loadedRoom;
						if (imagesMissing)
						{
                            editor.ScriptModifiedExternally();
						}
					}

                    ProjectTree treeController = _guiController.ProjectTree;
					treeController.ChangeNodeIcon(this, TREE_PREFIX_ROOM_NODE + _loadedRoom.Number,
                        RoomNodeIcon(_loadedRoom.Number, _loadedRoom.StateSaving ? ROOM_ICON_SAVE_LOADED : ROOM_ICON));
					treeController.ChangeNodeIcon(this, TREE_PREFIX_ROOM_SETTINGS + _loadedRoom.Number, ROOM_ICON_LOADED);

					_guiController.ShowOutputPanel(errors);
                    return true;
                }

                return false;
            }
        }

        private string GetRoomSettingsTabName()
        {
            if(!string.IsNullOrEmpty(_loadedRoom.Description))
            {
                return "Room " + _loadedRoom.Number.ToString() + (_loadedRoom.Modified ? " *" : "") + ": " + _loadedRoom.Description;
            }

            return "Room " + _loadedRoom.Number + (_loadedRoom.Modified ? " *" : "");
        }

        private void CreateRoomSettings(DockData previousDockData)
        {
            string paneTitle = GetRoomSettingsTabName();

            RoomSettingsEditor editor = new RoomSettingsEditor(_loadedRoom, this);
            _roomSettings = new ContentDocument(editor,
                paneTitle, this, ROOM_ICON_LOADED, ConstructPropertyObjectList(_loadedRoom));
            if (previousDockData != null && previousDockData.DockState != DockingState.Document)
            {
                _roomSettings.PreferredDockData = previousDockData;
            }
            _roomSettings.SelectedPropertyGridObject = _loadedRoom;
            editor.SaveRoom += RoomEditor_SaveRoom;
            editor.AbandonChanges += RoomsComponent_AbandonChanges;
            RoomDesignData.LoadFromUserFile(_loadedRoom, editor);
            editor.RefreshLayersTree();
            // Reset the Modified flag in case initialization triggered some events
            editor.DesignModified = false;
        }

        // The pane's "No" to saving its changes: the pane closes, and a modified room is dropped from memory
        // with the history of its commands (DropRoom); a room whose design only changed stays held
        private void RoomsComponent_AbandonChanges(Room room)
        {
            if (room == _loadedRoom)
            {
                UnloadCurrentRoomAndGreyOutTree();
                if (room.Modified)
                {
                    DropRoom(room.Number);
                }
            }
        }

        private bool RoomEditor_SaveRoom(Room room, RoomSettingsEditor editor)
        {
            return SaveRoomAlwaysAndShowErrors(room, editor);
        }

        private void _loadedRoom_RoomModifiedChanged(bool isModified)
        {
            if (isModified)
            {
                // Prompt it to check out if necessary
                _agsEditor.AttemptToGetWriteAccess(_loadedRoom.DataFileName);
            }
            _roomSettings.Name = GetRoomSettingsTabName();
            _guiController.DocumentTitlesChanged();
        }

        private UnloadedRoom FindRoomByID(int roomNumber)
        {
			UnloadedRoom room = _agsEditor.CurrentGame.FindRoomByID(roomNumber);
			if (room == null)
			{
				throw new AGSEditorException("Internal error: Room " + roomNumber + " not found in list");
			}
			return room;
        }

        public override void PropertyChanged(string propertyName, object oldValue)
        {
            if (_guiController.ActivePane.SelectedPropertyGridObject is Room)
            {
                RoomPropertyChanged(propertyName, oldValue);
            }
            else if (_guiController.ActivePane.SelectedPropertyGridObject is Character)
            {
                // TODO: wish we could forward event to the CharacterComponent.OnPropertyChanged,
                // but its implementation relies on it being active Pane!
                CharacterPropertyChanged(propertyName, oldValue);
            }
        }

        private void RoomPropertyChanged(string propertyName, object oldValue)
        {
            if ((propertyName == UnloadedRoom.PROPERTY_NAME_DESCRIPTION || propertyName == UnloadedRoom.PROPERTY_NAME_DEBUG_ONLY) &&
                (_loadedRoom != null))
            {
                // The model's part (the game's room) is the rule's, which a set runs too
                EditRules.Applied(_agsEditor.CurrentGame, _loadedRoom, propertyName, oldValue);
                ShowListedRoomChanged(_loadedRoom.Number, propertyName == UnloadedRoom.PROPERTY_NAME_DESCRIPTION);
            }

            if ((propertyName == UnloadedRoom.PROPERTY_NAME_NUMBER) && (_loadedRoom != null))
            {
                int numberRequested = _loadedRoom.Number;
                _loadedRoom.Number = Convert.ToInt32(oldValue);
                RenameRoom(_loadedRoom.Number, numberRequested);
                RoomListTypeConverter.RefreshRoomList();
            }

            if ((propertyName == Room.PROPERTY_NAME_MASKRESOLUTION) && (_loadedRoom != null))
            {
                AdjustRoomMaskResolution(Convert.ToInt32(oldValue), _loadedRoom.MaskResolution);
            }
        }

        // A room's description or Debug only changed in the game's room: its node in the project tree, and for the
        // description the list of rooms, the room's script pane and room pane titles
        private void ShowListedRoomChanged(int roomNumber, bool descriptionChanged)
        {
            RePopulateTreeView(GetItemNodeID(FindRoomByID(roomNumber)));
            if (!descriptionChanged)
            {
                return;
            }
            RoomListTypeConverter.RefreshRoomList();
            ContentDocument doc;
            if (_roomScriptEditors.TryGetValue(roomNumber, out doc) && doc != null)
            {
                ScriptEditor scriptEditor = ((ScriptEditor)doc.Control);
                scriptEditor.UpdateWindowTitle(); // TODO: achieve this using events instead of direct call
            }
            if (_loadedRoom != null && _loadedRoom.Number == roomNumber && _roomSettings != null)
            {
                _roomSettings.Name = GetRoomSettingsTabName();
                _guiController.DocumentTitlesChanged();
            }
        }

        /// <summary>
        /// An MCP server command changed properties of a room or of its contents, or its undo took them back:
        /// the project tree, the list of rooms and the titles for a room's description or Debug only, and the
        /// room pane of the room as its edit refreshes it (RoomSettingsEditor.ShowChangedByCommand). A room
        /// pane is never opened or closed here.
        /// </summary>
        public override void PropertiesChangedByCommand(object target, IReadOnlyList<PropertyChange> changes, bool undone)
        {
            Room room = ProjectRooms.RoomOf(target);
            if (room == null)
            {
                return;
            }
            bool descriptionChanged = HasChange(changes, UnloadedRoom.PROPERTY_NAME_DESCRIPTION);
            if (target == room && (descriptionChanged || HasChange(changes, UnloadedRoom.PROPERTY_NAME_DEBUG_ONLY)))
            {
                ShowListedRoomChanged(room.Number, descriptionChanged);
            }
            RoomSettingsEditor pane = _roomSettings?.Control as RoomSettingsEditor;
            if (room == _loadedRoom && pane != null && !pane.IsDisposed)
            {
                pane.ShowChangedByCommand(changes.Select(c => c.Name));
            }
        }

        public override void ListChangedByCommand(object holder, object item, bool removed)
        {
            // A room object of the pane's room, a character whose starting room is the pane's (a removed one keeps it)
            RoomSettingsEditor pane = _roomSettings?.Control as RoomSettingsEditor;
            Character character = item as Character;
            bool ofThePanesRoom = (item is RoomObject && holder == _loadedRoom) ||
                (character != null && _loadedRoom != null && character.StartingRoom == _loadedRoom.Number);
            if (ofThePanesRoom && pane != null && !pane.IsDisposed)
            {
                pane.ListChangedByCommand(item, removed);
            }
        }

        private void CharacterPropertyChanged(string propertyName, object oldValue)
        {
            if (propertyName == Character.PROPERTY_NAME_SCRIPTNAME)
            {
                // TODO: re-investigate if we can allow this
                Character character = (Character)_guiController.ActivePane.SelectedPropertyGridObject;
                character.ScriptName = (string)oldValue;
                _guiController.ShowMessage("You cannot edit a character's script name from here. Open the Character Editor for the character then try again.", MessageBoxIcon.Information);
            }
        }

        private void RenameRoom(int currentNumber, int numberRequested)
		{
			UnloadedRoom room = _agsEditor.CurrentGame.FindRoomByID(numberRequested);
			if (room != null)
			{
				_guiController.ShowMessage("There is already a room number " + numberRequested + ". Please choose another number.", MessageBoxIcon.Warning);
			}
			else if ((numberRequested < 0) || (numberRequested > UnloadedRoom.HIGHEST_ROOM_NUMBER_ALLOWED))
			{
				_guiController.ShowMessage("The new room number must be between 0 and " + UnloadedRoom.HIGHEST_ROOM_NUMBER_ALLOWED + ".", MessageBoxIcon.Warning);
			}
			else if (UnloadedRoom.DoRoomFilesExist(numberRequested))
			{
				_guiController.ShowMessage("Your game directory already has an existing file with the target room number.", MessageBoxIcon.Warning);
			}
			else
			{
                bool wasThisRoomLoaded = (_loadedRoom != null) && (_loadedRoom.Number == currentNumber);
                if (wasThisRoomLoaded)
                {
                    if (!SaveRoomAlwaysAndShowErrors(_loadedRoom, _roomSettings?.Control as RoomSettingsEditor))
                    {
                        return;
                    }

                    CloseRoomScriptEditorIfOpen(currentNumber);
                    UnloadCurrentRoom();
                }
                else
                {
                    // A room held in memory with changes is saved first, as the room of the pane is
                    Room held;
                    if (_agsEditor.CurrentGame.HeldRooms.TryGetValue(currentNumber, out held) && held.Modified)
                    {
                        CompileMessages errors = new CompileMessages();
                        SaveRoomButDoNotShowAnyErrors(held, errors, "Please wait while the room is saved...");
                        if (errors.HasErrors)
                        {
                            _guiController.ShowMessage("The room was not renumbered, because it could not be saved: " + errors.FirstError.Message,
                                MessageBoxIcon.Warning);
                            return;
                        }
                    }
                }
                // The room held in memory has the old number and files: it is read again under the new one
                DropRoom(currentNumber);

                UnloadedRoom oldRoom = FindRoomByID(currentNumber);
                UnloadedRoom tempNewRoom = new UnloadedRoom(numberRequested);
                string oldRoomDirectory = oldRoom.Directory;
                string newRoomDirectory = tempNewRoom.Directory;

                // Rename compiled room file (it's in the project root)
                _agsEditor.RenameFileOnDisk(oldRoom.FileName, tempNewRoom.FileName);

                // Create new room directory, and move standard room files there,
                // renaming according to the new room number
                _agsEditor.CreateDirectoryInProject(tempNewRoom.Directory);
                _agsEditor.RenameFileOnDisk(oldRoom.UserFileName, tempNewRoom.UserFileName);
                _agsEditor.RenameFileOnDisk(oldRoom.ScriptFileName, tempNewRoom.ScriptFileName);
                _agsEditor.RenameFileOnDisk(oldRoom.DataFileName, tempNewRoom.DataFileName);

                for (int i = 0; i < Room.MAX_BACKGROUNDS; i++)
                {
                    string oldBackgroundFileName = oldRoom.GetBackgroundFileName(i);
                    if (File.Exists(oldBackgroundFileName))
                        _agsEditor.RenameFileOnDisk(oldBackgroundFileName, tempNewRoom.GetBackgroundFileName(i));
                }

                foreach (RoomAreaMaskType mask in Enum.GetValues(typeof(RoomAreaMaskType)).Cast<RoomAreaMaskType>().Where(t => t != RoomAreaMaskType.None))
                {
                    string oldMaskFileName = oldRoom.GetMaskFileName(mask);
                    if (File.Exists(oldMaskFileName))
                        _agsEditor.RenameFileOnDisk(oldMaskFileName, tempNewRoom.GetMaskFileName(mask));
                }

                // Load room data, change the number (and anything else if it's required),
                // and save updated data back
                oldRoom.Number = numberRequested;
                XDocument newRoomXml = XDocument.Load(tempNewRoom.DataFileName);
                newRoomXml.Element("Room").SetElementValue("Number", numberRequested);
                ProjectRooms.WriteDataXml(tempNewRoom.DataFileName, newRoomXml.Save);

                // Move any other custom files found in the old room dir, and delete the old dir
                FileOperations.SafeMoveDirectoryFiles(Path.Combine(_agsEditor.GameDirectory, oldRoomDirectory),
                    Path.Combine(_agsEditor.GameDirectory, newRoomDirectory));

                if (wasThisRoomLoaded)
                {
                    LoadDifferentRoom(oldRoom);
                    _roomSettings.TreeNodeID = TREE_PREFIX_ROOM_SETTINGS + numberRequested;
                    _guiController.AddOrShowPane(_roomSettings);
                }
				_agsEditor.CurrentGame.FilesAddedOrRemoved = true;
				RePopulateTreeView(GetItemNodeID(oldRoom));
			}
		}

        /// <summary>
        /// Resize room masks to match current MaskResolution property.
        /// </summary>
        private void AdjustRoomMaskResolution(int oldValue, int newValue)
        {
            if (newValue > oldValue) // this is a divisor
            {
                if (Factory.GUIController.ShowQuestion("The new mask resolution is smaller and this will reduce mask's precision and some pixels may be lost in the process. Do you want to proceed?") != DialogResult.Yes)
                    return;
            }
            ((IRoomController)this).AdjustMaskResolution(newValue);
            (_roomSettings?.Control as RoomSettingsEditor)?.MasksChanged();
        }

        protected override void AddNewItemCommandsToFolderContextMenu(string controlID, IList<MenuCommand> menu)
        {
            menu.Add(new MenuCommand(COMMAND_NEW_ITEM, "New room...", null));
            menu.Add(new MenuCommand(COMMAND_IMPORT_ROOM, "Import existing room...", null));
        }

        protected override void AddExtraCommandsToFolderContextMenu(string controlID, IList<MenuCommand> menu)
        {
            if (controlID == TOP_LEVEL_COMMAND_ID)
            {
                menu.Add(MenuCommand.Separator);
                MenuCommand goToCommand = new MenuCommand(COMMAND_GO_TO_ROOM_NUMBER, "Go to Room...", Keys.Control | Keys.G);
                goToCommand.Enabled = Factory.AGSEditor.CurrentGame.Rooms.Count > 0;
                menu.Add(goToCommand);
            }
            menu.Add(MenuCommand.Separator);
            menu.Add(new MenuCommand(COMMAND_SORT_BY_NUMBER, "Sort rooms by number", null));
            if (controlID != TOP_LEVEL_COMMAND_ID)
            {
                UnloadedRoomFolder folder = _folders[controlID];
                menu.Add(MenuCommand.Separator);
                menu.Add(MakeDebugOnlyCommand(COMMAND_DEBUG_ONLY_FOLDER, folder.DebugOnly,
                    GetRootFolder().FindDebugOnlyFolderOf(folder)));
            }
        }

        // The menu item that marks a room or a folder Debug only. Marked through a folder that
        // holds it, it is checked, names that folder and is disabled: the mark is unset there.
        private static MenuCommand MakeDebugOnlyCommand(string commandId, bool markedItself, UnloadedRoomFolder markedFolder)
        {
            bool throughFolder = !markedItself && markedFolder != null;
            MenuCommand command = new MenuCommand(commandId,
                throughFolder ? $"Debug only (through the folder \"{markedFolder.Name}\")" : MENU_TEXT_DEBUG_ONLY, null);
            command.Checked = markedItself || throughFolder;
            command.Enabled = !throughFolder;
            return command;
        }

        // Whether a release build leaves the room out: it is marked, or a folder that holds it is
        private bool IsRoomDebugOnly(IRoom room)
        {
            return room.DebugOnly || GetRootFolder().FindDebugOnlyFolderOf(room) != null;
        }

        // The icon of a room's node: the debug-only variant of the given one, if the room is
        private string RoomNodeIcon(IRoom room, string iconKey)
        {
            return IsRoomDebugOnly(room) ? DEBUG_ONLY_ICONS[iconKey] : iconKey;
        }

        private string RoomNodeIcon(int roomNumber, string iconKey)
        {
            UnloadedRoom room = FindRoomByID(roomNumber);
            return room != null ? RoomNodeIcon(room, iconKey) : iconKey;
        }

        protected override string GetFolderIconKey(UnloadedRoomFolder folder)
        {
            return GetRootFolder().FindDebugOnlyFolderOf(folder) != null ? FOLDER_ICON_DEBUG : base.GetFolderIconKey(folder);
        }

        public override IList<MenuCommand> GetContextMenu(string controlID)
        {
            IList<MenuCommand> menu = base.GetContextMenu(controlID);
            if ((controlID.StartsWith(TREE_PREFIX_ROOM_SETTINGS)) ||
                     (controlID.StartsWith(TREE_PREFIX_ROOM_SCRIPT)))
            {
                // No right-click menu for these
            }
            else if (controlID.StartsWith(TREE_PREFIX_ROOM_NODE))
            {
                _rightClickedRoomNumber = Convert.ToInt32(controlID.Substring(3));

                menu.Add(new MenuCommand(COMMAND_LOAD_ROOM, "Edit this room", null));
                menu.Add(MenuCommand.Separator);
                menu.Add(new MenuCommand(COMMAND_CHANGE_NUMBER, "Change room's number", null));
                menu.Add(new MenuCommand(COMMAND_DELETE_ITEM, "Delete this room", null));
                menu.Add(MenuCommand.Separator);
                menu.Add(new MenuCommand(COMMAND_CREATE_TEMPLATE, "Create template from room...", null));
                UnloadedRoom room = FindRoomByID(_rightClickedRoomNumber);
                menu.Add(MenuCommand.Separator);
                menu.Add(MakeDebugOnlyCommand(COMMAND_DEBUG_ONLY_ROOM, room.DebugOnly, GetRootFolder().FindDebugOnlyFolderOf(room)));
            }
            return menu;
        }

        public override void BeforeSaveGame()
        {
            foreach (ContentDocument doc in _roomScriptEditors.Values)
            {
                ((ScriptEditor)doc.Control).SaveChanges();
            }
        }

        public override void CopyScriptPanesIntoScripts()
        {
            foreach (ContentDocument doc in _roomScriptEditors.Values)
            {
                ((ScriptEditor)doc.Control).CopyTextIntoScriptIfModified();
            }
        }

        /// <summary>
        /// A save writes the room scripts changed in their editors, and the loaded room when it is
        /// modified (its data and images) or its design is (the room pane's user file).
        /// </summary>
        public override string FindUnsavedChange()
        {
            foreach (KeyValuePair<int, ContentDocument> editor in _roomScriptEditors)
            {
                if (!editor.Value.Control.IsDisposed && ((ScriptEditor)editor.Value.Control).IsModified)
                {
                    return "The script of room " + editor.Key + " has changes in its editor.";
                }
            }
            if (_loadedRoom != null)
            {
                if (_loadedRoom.Modified)
                {
                    return "Room " + _loadedRoom.Number + " is modified.";
                }
                RoomSettingsEditor roomPane = _roomSettings?.Control as RoomSettingsEditor;
                if (roomPane != null && roomPane.DesignModified)
                {
                    return "The design of room " + _loadedRoom.Number + " is modified.";
                }
            }
            return null;
        }

        public override void RefreshDataFromGame()
        {
            UnloadCurrentRoom();

            foreach (ContentDocument doc in _roomScriptEditors.Values)
            {
                DisposePane(doc);
            }
            _roomScriptEditors.Clear();

            RePopulateTreeView();
            RoomListTypeConverter.SetRoomList(_agsEditor.CurrentGame.Rooms);
            // Allow room mask resolutions from 1:1 to 1:4
            RoomMaskResolutionTypeConverter.SetResolutionRange(1, 4);
        }

        private int GetRoomNumberForFileName(string fileName, bool isDebugExecutionPoint)
        {
            int roomNumberToEdit = -1;
            if ((fileName == Script.CURRENT_ROOM_SCRIPT_FILE_NAME) &&
               (_loadedRoom != null))
            {
                roomNumberToEdit = _loadedRoom.Number;
            }
            else
            {
                // FIXME: backslashes will work only on MS Windows!
                Match match = Regex.Match(fileName, @"^Rooms\\+(\d+)\\+room\1\.asc$", RegexOptions.IgnoreCase);
                if ((match.Success) && (match.Groups.Count == 2))
                {
                    roomNumberToEdit = Convert.ToInt32(match.Groups[1].Captures[0].Value);
                }
            }

            // CHECKME: find out why is was necessary, and comment
            foreach (ContentDocument doc in _roomScriptEditors.Values)
            {
                if (isDebugExecutionPoint)
                {
                    ((ScriptEditor)doc.Control).RemoveExecutionPointMarker();
                }
            }

            return roomNumberToEdit;
        }

        private UnloadedRoom GetUnloadedRoom(int roomNumber)
        {
            UnloadedRoom roomToGetScriptFor;
            if ((_loadedRoom != null) && (roomNumber == _loadedRoom.Number))
            {
                roomToGetScriptFor = _loadedRoom;
            }
            else
            {
                roomToGetScriptFor = FindRoomByID(roomNumber);
            }
            return roomToGetScriptFor;
        }

        private void GUIController_OnZoomToFile(ZoomToFileEventArgs evArgs)
        {
            if (evArgs.Handled)
            {
                return; // operation has been completed by another handler
            }

            int roomNumberToEdit = GetRoomNumberForFileName(evArgs.FileName, evArgs.IsDebugExecutionPoint);
            
            if (roomNumberToEdit >= 0)
            {
                UnloadedRoom roomToGetScriptFor = GetUnloadedRoom(roomNumberToEdit);                
                ScriptEditor editor = (ScriptEditor)CreateOrShowScript(roomToGetScriptFor).Control;
                if (editor != null)
                {
                    ZoomToCorrectPositionInScript(editor, evArgs);
                    return;
                }
            }

            evArgs.Result = ZoomToFileResult.ScriptNotFound;
        }

        private void GUIController_OnGetScript(string fileName, ref Script script)
        {
            if (_loadedRoom == null)
                return;

            if ((fileName == Script.CURRENT_ROOM_SCRIPT_FILE_NAME) ||
                (fileName == _loadedRoom.ScriptFileName))
            {
                ContentDocument document;
                if (_roomScriptEditors.TryGetValue(_loadedRoom.Number, out document))
                {
                    ((ScriptEditor)document.Control).UpdateScriptObjectWithLatestTextInWindow();
                }
                script = _loadedRoom.Script;
            }
        }

        private void GUIController_OnScriptChanged(Script script)
        {
            ContentDocument document;
            if ((_loadedRoom != null) &&
                (script == _loadedRoom.Script) &&
                (_roomScriptEditors.TryGetValue(_loadedRoom.Number, out document)))
            {
                ((ScriptEditor)document.Control).ScriptModifiedExternally();
            }
        }

        /// <summary>
        /// Checks that the source files of every room exist (script, data, first background
        /// and masks), which the build reads.
        /// </summary>
        private bool CheckRoomFilesExist(CompileMessages errors)
        {
            bool success = true;
            foreach (UnloadedRoom unloadedRoom in _agsEditor.CurrentGame.RootRoomFolder.AllItemsFlat)
            {
                IEnumerable<string> missingMasks = Enum
                    .GetValues(typeof(RoomAreaMaskType))
                    .Cast<RoomAreaMaskType>()
                    .Where(m => m != RoomAreaMaskType.None)
                    .Select(m => unloadedRoom.GetMaskFileName(m))
                    .Where(f => !File.Exists(f));

                if (!File.Exists(unloadedRoom.ScriptFileName))
                {
                    errors.Add(new CompileError("File not found: " + unloadedRoom.ScriptFileName + "; If you deleted this file, delete the room in the Project Explorer using a context menu."));
                    success = false;
                }
                else if (!File.Exists(unloadedRoom.DataFileName))
                {
                    errors.Add(new CompileError("File not found: " + unloadedRoom.DataFileName + "; If you deleted this file, delete the room from the Project Explorer using a context menu."));
                    success = false;
                }
                else if (!File.Exists(unloadedRoom.GetBackgroundFileName(0)))
                {
                    errors.Add(new CompileError("File not found: " + unloadedRoom.GetBackgroundFileName(0) + "; If you deleted this file, delete the room from the Project Explorer using a context menu."));
                    success = false;
                }
                else if (missingMasks.Any())
                {
                    errors.AddRange(missingMasks.Select(f => new CompileError("File not found: " + f + "; If you deleted this file, delete the room from the Project Explorer using a context menu.")));
                    success = false;
                }
            }
            return success;
        }

		private void AGSEditor_PreDeleteSprite(PreDeleteSpriteEventArgs evArgs)
		{
			if (_loadedRoom != null)
			{
				foreach (RoomObject obj in _loadedRoom.Objects)
				{
					if (obj.Image == evArgs.SpriteNumber)
					{
						_guiController.ShowMessage("Sprite " + evArgs.SpriteNumber + " is in use by object " + obj.ID + " in this room and cannot be deleted.", MessageBoxIcon.Warning);
						evArgs.AllowDelete = false;
						return;
					}
				}
			}
		}

        private void AGSEditor_PreCompileGame(PreCompileGameEventArgs evArgs)
        {
            if (_loadedRoom != null)
            {
                evArgs.AllowCompilation = SaveRoomIfModifiedAndShowErrors(_loadedRoom, _roomSettings?.Control as RoomSettingsEditor);
            }

            if (evArgs.AllowCompilation)
            {
                evArgs.AllowCompilation = CheckRoomFilesExist(evArgs.Errors);
            }

            if (evArgs.AllowCompilation)
            {
                LinkAndCheckEventHandlersOfAllRooms(evArgs.Errors);
            }
        }

        /// <summary>
        /// Before the build, as agsbuild compiles the rooms and does not check them: links the empty
        /// events of every room but the loaded one to the functions of their default names, writing the
        /// room's data.xml (the loaded room was linked with the game before the save: AGSEditor.BuildGame),
        /// then reports the event handlers that are missing or not linked. Each room is loaded once.
        /// </summary>
        private void LinkAndCheckEventHandlersOfAllRooms(CompileMessages errors)
        {
            foreach (UnloadedRoom unloadedRoom in _agsEditor.CurrentGame.RootRoomFolder.AllItemsFlat)
            {
                bool isLoadedRoom = _loadedRoom != null && unloadedRoom.Number == _loadedRoom.Number;
                Room room;
                try
                {
                    room = isLoadedRoom ? _loadedRoom : RoomForPass(unloadedRoom, errors, doLoadScript: true);
                }
                catch (Exception ex) when (ex is IOException || ex is System.Xml.XmlException)
                {
                    // agsbuild reports what is wrong with the room's files
                    errors.Add(new CompileWarning($"Could not check the event handlers of room {unloadedRoom.Number}: {ex.Message}"));
                    continue;
                }
                AutoComplete.ConstructCacheIfStale(room.Script, null);
                if (!isLoadedRoom)
                {
                    LinkEventHandlersOfTemporaryRoom(room, errors);
                }
                ScanAndReportMissingEventHandlers(room, errors);
                if (room != _loadedRoom)
                {
                    UnloadRoom(room);
                }
            }
        }

        /// <summary>
        /// Links the room's empty events (EventLinks) and writes its data.xml at once, as the room is not
        /// kept: data.xml only, since SaveRoomData writes the component's images, which are the loaded
        /// room's. A room that cannot be written is a warning, and keeps its events.
        /// </summary>
        private void LinkEventHandlersOfTemporaryRoom(Room room, CompileMessages errors)
        {
            List<EventLink> links = EventLinks.Find(EventLinks.RoomObjects(room), EventLinks.ScriptData(null, room));
            if (links.Count == 0)
            {
                return;
            }

            // The fix-ups that SaveRoomDirectly does before a write. Not its AttemptToGetWriteAccess, which
            // shows a message box for a read-only file: here the write's own failure is the warning
            ProjectRooms.PerformPreSaveChecks(_agsEditor.CurrentGame, room);
            string notLinked = $"The event handlers of room {room.Number} were not linked: ";
            foreach (EventLink link in links)
            {
                link.Apply();
            }
            try
            {
                // A room held in memory (the build's save wrote its changes before) has its file again, and its
                // saved state is what it holds
                ProjectRooms.WriteData(room);
            }
            catch (Exception ex) when (ex is IOException || ex is UnauthorizedAccessException)
            {
                for (int i = links.Count - 1; i >= 0; --i)
                {
                    links[i].TakeBack();
                }
                errors.Add(new CompileWarning(notLinked + ex.Message));
                return;
            }
            foreach (EventLink link in links)
            {
                errors.Add(new CompileInformation(link.Description));
            }
        }

        private void AGSEditor_PreSaveGame(PreSaveGameEventArgs evArgs)
        {
            if (_loadedRoom != null)
            {
				if (!SaveRoomIfModifiedAndShowErrors(_loadedRoom, _roomSettings?.Control as RoomSettingsEditor))
				{
					evArgs.SaveSucceeded = false;
				}
            }
        }

        private void Events_GamePrepareUpgrade(UpgradeGameEventArgs args)
        {
            args.Tasks.Add(new UpgradeGameRoomsOptionalTask(UpgradeAllRoomsOptional));
        }

        private void Events_GameTextEncodingChanged(GameTextEncodingChangedArgs evArgs)
        {
            // Load and re-save (using new encoding) every room room script
            // NOTE: there's no need to resave room documents as we always have them saved with UTF-8
            IWorkProgress progress = evArgs.Progress;
            int total = evArgs.Game.Rooms.Count;
            int current = 0;
            foreach (var room in evArgs.Game.Rooms)
            {
                Script.TextEncoding = evArgs.OldEncoding;
                room.LoadScript();
                Script.TextEncoding = evArgs.Game.TextEncoding;
                room.Script.Modified = true;
                room.Script.SaveToDisk();
                room.UnloadScript();

                if (progress != null)
                    progress.SetProgress(total, current, $"Room scripts: {current} / {total}", false);
                current++;
            }
        }

        private bool CheckOutAllRoomsAndScripts()
		{
			List<string> roomFileNamesToRebuild = new List<string>();
            foreach (UnloadedRoom unloadedRoom in _agsEditor.CurrentGame.RootRoomFolder.AllItemsFlat)
			{
				roomFileNamesToRebuild.Add(unloadedRoom.DataFileName);
				roomFileNamesToRebuild.Add(unloadedRoom.ScriptFileName);
			}

			return _agsEditor.AttemptToGetWriteAccess(roomFileNamesToRebuild);
		}

        private void AGSEditor_ProcessAllGameTexts(IGameTextProcessor processor, CompileMessages errors)
        {
			if (processor.MakesChanges)
			{
				if (!CheckOutAllRoomsAndScripts())
				{
					errors.Add(new CompileError("Failed to open room files for writing"));
					return;
				}
			}

            foreach (UnloadedRoom unloadedRoom in _agsEditor.CurrentGame.RootRoomFolder.AllItemsFlat)
            {
                Room room = (_loadedRoom != null && unloadedRoom.Number == _loadedRoom.Number) ?
                    _loadedRoom
                  : RoomForPass(unloadedRoom, errors, doLoadScript: true);

                string roomContext = $"Room:{room.Number}";

                room.Script.Text = processor.ProcessText(GameTextLine.MakeScript(room.Script.Text, room.ScriptFileName, roomContext), GameTextType.Script);
                if (processor.MakesChanges)
                {
                    room.Script.SaveToDisk();
                }

                TextProcessingHelper.ProcessProperties(processor, _agsEditor.CurrentGame.PropertySchema, room.Properties, roomContext, errors);

                foreach (RoomHotspot hotspot in room.Hotspots)
                {
                    string sourceRef = $"{roomContext}/{TextProcessingHelper.NameOrID(hotspot.ScriptName, hotspot.ID)}";
                    hotspot.DisplayName = processor.ProcessText(TextProcessingHelper.MakeItemLine(hotspot.DisplayName, sourceRef, "Hotspot name"), GameTextType.ItemDescription);
                    TextProcessingHelper.ProcessProperties(processor, _agsEditor.CurrentGame.PropertySchema, hotspot.Properties, sourceRef, errors);
                }

                foreach (RoomObject obj in room.Objects)
                {
                    string sourceRef = $"{roomContext}/{TextProcessingHelper.NameOrID(obj.ScriptName, obj.ID)}";
                    obj.DisplayName = processor.ProcessText(TextProcessingHelper.MakeItemLine(obj.DisplayName, sourceRef, "Object name"), GameTextType.ItemDescription);
                    TextProcessingHelper.ProcessProperties(processor, _agsEditor.CurrentGame.PropertySchema, obj.Properties, sourceRef, errors);
                }

                if (processor.MakesChanges)
                {
                    // The names and properties set above do not mark the room modified, and only a
                    // modified room is written (its images are on disk: the game was saved first)
                    room.Modified = true;
                    CompileMessages roomErrors = new CompileMessages();
					SaveRoomButDoNotShowAnyErrors(room, roomErrors, "Saving updates to room " + room.Number + "...");

                    if (roomErrors.Count > 0)
                    {
                        errors.Add(new CompileError("Failed to save room " + room.DataFileName + "; details below"));
                        errors.Add(roomErrors[0]);
                    }
                }

                if (room != _loadedRoom)
                    UnloadRoom(room);
            }
        }

        protected override ProjectTreeItem CreateTreeItemForItem(IRoom room)
		{
            string nodeIconName = room.StateSaving ? ROOM_ICON_SAVE_UNLOADED : ROOM_ICON_UNLOADED;
            string iconName = ROOM_ICON_UNLOADED;

            if ((_loadedRoom != null) && (room.Number == _loadedRoom.Number))
			{
                nodeIconName = room.StateSaving ? ROOM_ICON_SAVE_LOADED : ROOM_ICON_LOADED;
                iconName = ROOM_ICON_LOADED;
			}

			ProjectTree treeController = _guiController.ProjectTree;
			ProjectTreeItem treeItem = treeController.AddTreeBranch(this, GetItemNodeID(room), GetItemNodeLabel(room),
                RoomNodeIcon(room, nodeIconName));
			treeController.AddTreeLeaf(this, TREE_PREFIX_ROOM_SETTINGS + room.Number, "Edit room", iconName);
            treeController.AddTreeLeaf(this, TREE_PREFIX_ROOM_SCRIPT + room.Number, "Room script", SCRIPT_ICON);
            return treeItem;
		}

        private Dictionary<string, object> ConstructPropertyObjectList(Room room)
        {
            Dictionary<string, object> list = new Dictionary<string, object>();
            list.Add(room.PropertyGridTitle, room);
            return list;
        }

        public int CurrentRoomNumber
        {
            get { return _loadedRoom != null ? _loadedRoom.Number : -1; }
        }

        #region IRoomController methods

        ILoadedRoom IRoomController.CurrentRoom
		{
			get { return _loadedRoom; }
		}

		bool IRoomController.LoadRoom(IRoom roomToLoad)
		{
			if ((_loadedRoom != null) && (_loadedRoom.Number == roomToLoad.Number))
			{
				return true;
			}
			return LoadDifferentRoom((UnloadedRoom)roomToLoad);
		}

        void IRoomController.Save()
        {
            if (_loadedRoom == null)
            {
                throw new InvalidOperationException("No room is currently loaded");
            }

            CompileMessages errors = new CompileMessages();
            SaveRoomData(_loadedRoom, errors);
            if (errors.HasErrors)
            {
                // The room's save refuses a script name that the room or the game uses, and writes nothing
                throw new AGSEditorException(errors.FirstError.Message);
            }
        }

        Bitmap IRoomController.GetBackground(int background)
        {
            if (_loadedRoom == null)
            {
                throw new InvalidOperationException("No room is currently loaded");
            }

            return _backgroundCache[background].Image.Clone() as Bitmap;
        }

        void IRoomController.SetBackground(int background, Bitmap bmp)
        {
            if (_loadedRoom == null)
            {
                throw new InvalidOperationException("No room is currently loaded");
            }
            if (bmp == null)
            {
                throw new ArgumentNullException(nameof(bmp));
            }

            // Make certain that the bitmap's color depth is compatible with the AGS
            Bitmap newBmp = bmp.CloneAsAGSCompatible();
            bool hasResolutionChanged = _loadedRoom.Width != newBmp.Width || _loadedRoom.Height != newBmp.Height;
            _loadedRoom.Width = newBmp.Width;
            _loadedRoom.Height = newBmp.Height;
            _loadedRoom.ColorDepth = newBmp.GetColorDepth();

            if (_loadedRoom.ColorDepth == 8)
            {
                int colorsImage, colorsLimit;
                CopyGamePalette(); // in case they had changes to game colors in the meantime
                PaletteUtilities.RemapBackground(newBmp, !Factory.AGSEditor.Settings.RemapPalettizedBackgrounds, _roomPalette, out colorsImage, out colorsLimit);
                if (background == 0)
                {
                    newBmp.CopyToAGSBackgroundPalette(_roomPalette); // update current room palette
                    Factory.NativeProxy.ApplyPalette(_roomPalette); // sync native palette
                }

                // TODO: not sure if it's good to report error here, in the interface impl,
                // but the existing method does not provide a "CompileMessages" arg
                if (Factory.AGSEditor.Settings.RemapPalettizedBackgrounds &&
                    (colorsImage > colorsLimit))
                {
                    _guiController.ShowMessage($"The image uses more colors ({colorsImage}) than palette slots allocated to backgrounds ({colorsLimit}). Some colors will be lost.",
                        MessageBoxIconType.Information);
                }
            }

            if (background >= _backgroundCache.Count)
            {
                _backgroundCache.Add(new RoomImage(newBmp, true));
                _fileWatchers[_loadedRoom.GetBackgroundFileName(_loadedRoom.BackgroundCount++)].Enabled = true;
            }
            else
            {
                _backgroundCache[background]?.Dispose();
                _backgroundCache[background] = new RoomImage(newBmp, true);
            }

            _loadedRoom.Modified = true;
        }

        void IRoomController.DeleteBackground(int background)
        {
            if (_loadedRoom == null)
            {
                throw new InvalidOperationException("No room is currently loaded");
            }

            _backgroundCache[background]?.Dispose();
            _backgroundCache.RemoveAt(background);
            _fileWatchers[_loadedRoom.GetBackgroundFileName(--_loadedRoom.BackgroundCount)].Enabled = false;
            _loadedRoom.Modified = true;
        }

        Bitmap IRoomController.GetMask(RoomAreaMaskType mask)
        {
            if (_loadedRoom == null)
            {
                throw new InvalidOperationException("No room is currently loaded");
            }

            return _maskCache[mask].Image.Clone() as Bitmap;
        }

        void IRoomController.SetMask(RoomAreaMaskType mask, Bitmap bmp)
        {
            if (_loadedRoom == null)
            {
                throw new InvalidOperationException("No room is currently loaded");
            }
            if (bmp == null)
            {
                throw new ArgumentNullException(nameof(bmp));
            }

            SetMaskDirect(_loadedRoom, mask, bmp.Clone() as Bitmap, true);
        }

        void SetMaskDirect(Room room, RoomAreaMaskType mask, Bitmap bmp, bool markModified)
        {
            if (ValidateMask(mask, bmp))
            {
                RoomImage toDispose;
                _maskCache.TryGetValue(mask, out toDispose);
                toDispose?.Dispose();
                _maskCache[mask] = new RoomImage(bmp, markModified);
                room.Modified |= markModified;
            }
            else // invalid source, try to recover
            {
                if (_maskCache.ContainsKey(mask) && _maskCache[mask] != null)
                    return; // there's already a previous version in cache, no need to do anything
                // create an empty mask
                _maskCache[mask] = new RoomImage(CreateMaskBitmap(mask, room.Width, room.Height), true);
            }
        }

        int IRoomController.GetAreaMaskPixel(RoomAreaMaskType maskType, int x, int y)
        {
            if (_loadedRoom == null)
            {
                throw new InvalidOperationException("No room is currently loaded");
            }

            // adjust coordinates to mask resolution
            double scale = _loadedRoom.GetMaskScale(maskType);
            x = (int)(x * scale);
            y = (int)(y * scale);

            Bitmap mask = _maskCache[maskType].Image;

            if (x < 0 || y < 0 || x > mask.Width || y > mask.Height) return 0;

            return mask.GetRawData()[(y * mask.GetStride()) + x];
        }

        void IRoomController.ResetMasks()
        {
            foreach (RoomAreaMaskType mask in Enum.GetValues(typeof(RoomAreaMaskType)))
            {
                if (mask == RoomAreaMaskType.None)
                    continue;

                if (_maskCache.ContainsKey(mask))
                {
                    _maskCache[mask]?.Dispose();
                    _maskCache[mask] = new RoomImage(CreateMaskBitmap(mask, _loadedRoom.Width, _loadedRoom.Height), true);
                }
            }
        }

        void IRoomController.ResizeMasks(bool doScale, int newWidth, int newHeight, int xOffset, int yOffset)
        {   
            if (newWidth <= 0 || newHeight <= 0)
            {
                throw new ArgumentException("Negative width or height set for mask resize.");
            }

            foreach (RoomAreaMaskType mask in Enum.GetValues(typeof(RoomAreaMaskType)))
            {
                if (mask == RoomAreaMaskType.None)
                    continue;

                if (_maskCache.ContainsKey(mask))
                {
                    var oldMaskImage = _maskCache[mask].Image;
                    _maskCache[mask].Image = ResizeMaskBitmap(_maskCache[mask].Image, mask, doScale, newWidth, newHeight, xOffset, yOffset);
                    oldMaskImage.Dispose();
                    _maskCache[mask].Modified = true;
                }
            }
        }

        void IRoomController.DrawRoomBackground(Graphics g, int x, int y, int backgroundNumber, int scaleFactor)
		{
			((IRoomController)this).DrawRoomBackground(g, new Point(x, y), backgroundNumber, (double)scaleFactor, RoomAreaMaskType.None, 0, 0);
		}

		void IRoomController.DrawRoomBackground(Graphics g, int x, int y, int backgroundNumber, int scaleFactor, RoomAreaMaskType maskType, int maskTransparency, int selectedArea)
		{
            ((IRoomController)this).DrawRoomBackground(g, new Point(x, y), backgroundNumber, (double)scaleFactor, maskType, maskTransparency, selectedArea);
        }

        void IRoomController.DrawRoomBackground(Graphics g, Point point, int backgroundNumber, double scaleFactor, RoomAreaMaskType maskType, int maskTransparency, int selectedArea)
        {
            if (_loadedRoom == null)
            {
                throw new InvalidOperationException("No room is currently loaded");
            }
            if ((maskTransparency < 0) || (maskTransparency > 100))
            {
                throw new ArgumentOutOfRangeException("maskTransparency", "Mask Transparency must be between 0 and 100");
            }

            Bitmap background = _backgroundCache[backgroundNumber].Image;

            // x and y is already scaled from outside the method call
            Rectangle drawingArea = new Rectangle(
                point.X, point.Y, (int)(background.Width * scaleFactor), (int)(background.Height * scaleFactor));

            g.DrawImage(background, drawingArea);

            if (maskType != RoomAreaMaskType.None)
            {
                Bitmap mask8bpp = _maskCache[maskType].Image;
                ColorPalette paletteBackup = mask8bpp.Palette;
                ColorPalette paletteDrawing = mask8bpp.Palette;

                // Color not selected mask areas to gray
                if (_grayOutMasks)
                {
                    for (int i = 1; i < 256; i++) // Skip i == 0 because no area should be transparent
                    {
                        const int intensity = 6; // Force the gray scale lighter so that it's easier to see
                        int gray = i < Room.MAX_HOTSPOTS && i > 0 ? ((Room.MAX_HOTSPOTS - i) % 30) * intensity : 0;
                        paletteDrawing.Entries[i] = Color.FromArgb(gray, gray, gray);
                    }

                    // Highlight the currently selected area color
                    // NOTE: we're using default game palette for displaying masks
                    if (selectedArea > 0)
                    {
                        // if a bright color, use it, else, draw in red
                        paletteDrawing.Entries[selectedArea] = selectedArea < 15 && selectedArea != 7 && selectedArea != 8
                            ? _agsEditor.CurrentGame.Palette[selectedArea].Color
                            : Color.FromArgb(255, 0, 0);
                    }
                }

                // Prepare alpha component
                float alpha = (100 - maskTransparency + 155) / 255f;
                ColorMatrix colorMatrix = new ColorMatrix { Matrix33 = alpha };
                ImageAttributes attributes = new ImageAttributes();
                attributes.SetColorMatrix(colorMatrix, ColorMatrixFlag.Default, ColorAdjustType.Bitmap);

                // Force that palette index 0 (No Area) is transparent
                paletteDrawing.Entries[0] = Color.FromArgb(0, 255, 255, 255);

                mask8bpp.Palette = paletteDrawing;
                g.DrawImage(mask8bpp, drawingArea, 0, 0, mask8bpp.Width, mask8bpp.Height, GraphicsUnit.Pixel, attributes);
                mask8bpp.Palette = paletteBackup;
            }
        }

        void IRoomController.AdjustMaskResolution(int maskResolution)
        {
            if (_loadedRoom == null)
            {
                throw new InvalidOperationException("No room is currently loaded");
            }

            _loadedRoom.MaskResolution = maskResolution;
            Bitmap bg = _backgroundCache[0].Image;
            int baseWidth = bg.Width;
            int baseHeight = bg.Height;

            foreach (RoomAreaMaskType maskType in Enum.GetValues(typeof(RoomAreaMaskType)))
            {
                if (maskType == RoomAreaMaskType.None) continue;

                using (RoomImage mask = _maskCache[maskType])
                {
                    double scale = _loadedRoom.GetMaskScale(maskType);
                    _maskCache[maskType] = new RoomImage(mask.Image.ScaleIndexed((int)(baseWidth * scale), (int)(baseHeight * scale)), true);
                }
            }

            _loadedRoom.Modified = true;
        }

		bool IRoomController.GreyOutNonSelectedMasks
		{
            set { _grayOutMasks = value; }
        }

        #endregion IRoomController

        protected override bool CanFolderBeDeleted(UnloadedRoomFolder folder)
        {
            foreach (UnloadedRoom room in folder.AllItemsFlat)
            {
                if (!EnsureNoCharactersStartInRoom(room.Number)) return false;
            }
            return true;
        }

        protected override string GetFolderDeleteConfirmationText()
        {
            return "Are you sure you want to delete this folder and all its rooms?" + Environment.NewLine + Environment.NewLine + "If any of the rooms are referenced in code by their number it could cause crashes in the game.";
        }

        protected override UnloadedRoomFolder GetRootFolder()
        {
            return _agsEditor.CurrentGame.RootRoomFolder;
        }

        protected override IList<IRoom> GetFlatList()
        {
            return null;
        }

        private string GetItemNodeID(IRoom room)
        {
            return TREE_PREFIX_ROOM_NODE + room.Number;
        }

        private string GetItemNodeLabel(IRoom room)
        {
            return room.Number.ToString() + ": " + room.Description;
        }

        public override IList<string> GetManagedScriptElements()
        {
            return new string[] { "Room", "Hotspot", "Object", "Region" };
        }

        /// <summary>
        /// This does not exactly shows a "pane", but instead selects a respective
        /// object inside the current room editor.
        /// </summary>
        public override bool ShowItemPaneByName(string name)
        {
            if (_loadedRoom == null || _roomSettings == null || _roomSettings.Control == null)
                return false;

            _guiController.AddOrShowPane(_roomSettings);
            var editor = _roomSettings.Control as RoomSettingsEditor;
            return editor.TrySelectObjectByName(name);
        }

        // Object<ID>, Hotspot<ID> and Region<ID> name an object in the messages only: the default names of
        // the handlers are GameObjectEvents'
        private void ScanAndReportMissingEventHandlers(Room room, CompileMessages errors)
        {
            _agsEditor.Tasks.ScanAndReportMissingEventHandlers(room, "Room", "Room", null, -1, room.Number, null,
                room.Script.AutoCompleteData, errors);

            foreach (var obj in room.Objects)
            {
                _agsEditor.Tasks.ScanAndReportMissingEventHandlers(obj, "Object", "Object",
                    string.IsNullOrEmpty(obj.ScriptName) ? $"Object{obj.ID}" : obj.ScriptName, obj.ID, room.Number, null, room.Script.AutoCompleteData, errors);
            }

            foreach (var hot in room.Hotspots)
            {
                _agsEditor.Tasks.ScanAndReportMissingEventHandlers(hot, "Hotspot", "Hotspot",
                    string.IsNullOrEmpty(hot.ScriptName) ? $"Hotspot{hot.ID}" : hot.ScriptName, hot.ID, room.Number, null, room.Script.AutoCompleteData, errors);

            }

            foreach (var reg in room.Regions)
            {
                _agsEditor.Tasks.ScanAndReportMissingEventHandlers(reg, "Region", "Region",
                    $"Region{reg.ID}", reg.ID, room.Number, null, room.Script.AutoCompleteData, errors);
            }
        }

        private void CopyGamePalette()
        {
            // The room palette has its own entries: loading a room's background changes
            // the colors in it, and that must not reach the game palette
            PaletteEntry[] gamePalette = Factory.AGSEditor.CurrentGame.Palette;
            _roomPalette = new PaletteEntry[gamePalette.Length];
            for (int i = 0; i < gamePalette.Length; i++)
            {
                _roomPalette[i] = gamePalette[i].Clone();
            }
        }

        /// <summary>
        /// Loads the Room's background and mask images into the cache. An image that is missing is made
        /// empty and marks the room modified (a room modified before stays so: the room held in memory may
        /// have changes of commands). Returns whether an image was missing.
        /// TODO: the cache is currently implemented as a static instance, and can hold only
        /// single Room's resources at a time. Must be reimplemented to allow multiple
        /// loaded room resources, or editing multiple rooms at once.
        /// </summary>
        private bool LoadImageCache(Room room, CompileMessages errors, bool silent = false)
        {
            ClearImageCache();
            _imageCacheRoom = room;

            for (int i = 0; i < room.BackgroundCount; i++)
            {
                if (File.Exists(room.GetBackgroundFileName(i)))
                {
                    _backgroundCache.Add(new RoomImage(LoadBackground(room, i), false));
                }
            }

            bool imageNotFound = false;

            if (!_backgroundCache.Any())
            {
                _backgroundCache.Add(new RoomImage(new Bitmap(room.Width, room.Height), true));
                room.BackgroundCount = 1;
                imageNotFound = true;
                Tasks.IssueUserWarning($"Could not to find any background images at \"{room.Directory}\", an empty " +
                    $"default image will be used instead.", errors, silent);
            }
            else if (room.BackgroundCount != _backgroundCache.Count)
            {
                room.BackgroundCount = _backgroundCache.Count;
                imageNotFound = true;
            }
            
            room.ColorDepth = _backgroundCache[0].Image.GetColorDepth();

            foreach (RoomAreaMaskType mask in Enum.GetValues(typeof(RoomAreaMaskType)))
            {
                if (mask == RoomAreaMaskType.None)
                {
                    continue;
                }

                if (File.Exists(room.GetMaskFileName(mask)))
                {
                    SetMaskDirect(room, mask, LoadMask(room, mask), false);
                }
                else
                {
                    _maskCache[mask] = new RoomImage(CreateMaskBitmap(mask, room.Width, room.Height), true);
                    imageNotFound = true;
                    Tasks.IssueUserWarning($"Could not to find mask at \"{room.GetMaskFileName(mask)}\", an empty " +
                        $"default image will be used instead.",
                        errors, silent);
                }
            }

            room.Modified |= imageNotFound;
            return imageNotFound;
        }

        private XmlNode LoadData(UnloadedRoom room)
        {
            return Utilities.LoadXml(room.DataFileName)
                ?.SelectSingleNode("Room");
        }

        // The watcher's reload of the room's data.xml, which another program changed: the room is dropped from
        // memory with its changes and the history of its commands, and read again whole into the pane
        private void RefreshData()
        {
            if (_loadedRoom == null)
            {
                return;
            }
            DropRoom(_loadedRoom.Number);
            ReloadRoomInPane();
        }

        // The rooms that the editor's refresh dropped from memory (ProjectRooms.RefreshFromDisk: unmodified, and
        // their data.xml changed on disk): the room of the pane is read again
        // After a command ran, was undone or redone: a held room back at its saved state is not modified any more
        // (ProjectRooms.ClearModifiedWhereCurrent), but the room of the pane: its own edits are not commands, and the
        // flag that they set cannot be told from a command's
        private void Changes_CommandRun(object sender, CommandRunEventArgs e)
        {
            if (_agsEditor.CurrentGame != null)
            {
                ProjectRooms.ClearModifiedWhereCurrent(_agsEditor.CurrentGame, _agsEditor.Changes, room => room == _loadedRoom);
            }
        }

        private void AGSEditor_HeldRoomsDropped(IReadOnlyList<int> roomNumbers)
        {
            if (_loadedRoom != null && roomNumbers.Contains(_loadedRoom.Number))
            {
                ReloadRoomInPane();
            }
        }

        /// <summary>
        /// Shows in the pane the room read again from its files (ProjectRooms.Open; the caller dropped the
        /// room held before): the room, its objects, hotspots and areas, its images. The pane is made again,
        /// without the question about the changes, which are gone; its design (the layers shown and locked, the
        /// selection) is kept through the room's user file.
        /// </summary>
        private void ReloadRoomInPane()
        {
            int roomNumber = _loadedRoom.Number;
            bool shown = _roomSettings != null && _roomSettings.Visible;
            RoomSettingsEditor pane = _roomSettings?.Control as RoomSettingsEditor;
            if (pane != null && !pane.IsDisposed && pane.DesignModified)
            {
                RoomDesignData.SaveToUserFile(_loadedRoom, pane, new CompileMessages());
                pane.DesignModified = false;
            }
            if (LoadDifferentRoom(FindRoomByID(roomNumber), askToSave: false) && shown)
            {
                _roomSettings.TreeNodeID = TREE_PREFIX_ROOM_SETTINGS + roomNumber;
                _guiController.AddOrShowPane(_roomSettings);
            }
        }

        private Bitmap LoadBackground(Room room, int i)
        {
            Bitmap newBmp = BitmapExtensions.LoadNonLockedBitmap(room.GetBackgroundFileName(i));
            // For 8-bit rooms - remap loaded background images
            if (room.ColorDepth == 8)
            {
                int colorsImage, colorsLimit;
                CopyGamePalette(); // in case they had changes to game colors in the meantime
                // Note we always do exact palette here, assuming that the background
                // stored in the project files is already in a wanted palette
                PaletteUtilities.RemapBackground(newBmp, true /* exact palette */, _roomPalette, out colorsImage, out colorsLimit);
                if (i == 0)
                {
                    newBmp.CopyToAGSBackgroundPalette(_roomPalette); // update current room palette
                    Factory.NativeProxy.ApplyPalette(_roomPalette); // sync native palette
                }
            }
            return newBmp;
        }

        private void RefreshBackground(int i)
        {
            if (_loadedRoom == null)
            {
                throw new InvalidOperationException("No room is currently loaded");
            }

            _backgroundCache[i]?.Dispose();
            _backgroundCache[i] = new RoomImage(LoadBackground(_loadedRoom, i), false);
            ((RoomSettingsEditor)_roomSettings.Control).InvalidateDrawingBuffer();
            _loadedRoom.Modified = true;
        }

        /// <summary>
        /// Creates mask bitmap for the given mask type of the requested size.
        /// </summary>
        private Bitmap CreateMaskBitmap(RoomAreaMaskType mask, int width, int height)
        {
            double scale = _loadedRoom.GetMaskScale(mask);
            var bitmap = new Bitmap((int)(width * scale), (int)(height * scale), PixelFormat.Format8bppIndexed);
            bitmap.SetFromAGSPalette(Factory.AGSEditor.CurrentGame.Palette); // enforce default mask palette
            return bitmap;
        }

        /// <summary>
        /// Resizes a mask bitmap for the given mask type of the requested size.
        /// </summary>
        private Bitmap ResizeMaskBitmap(Bitmap originalBitmap, RoomAreaMaskType mask, bool doScale, int newWidth, int newHeight, int xOffset, int yOffset)
        {
            // Adjust by the mask scale
            double scale = _loadedRoom.GetMaskScale(mask);

            int drawWidth = doScale ? newWidth : originalBitmap.Width;
            int drawHeight = doScale ? newHeight : originalBitmap.Height;

            try
            {
                return BitmapExtensions.ResizeScaleAndOffset8bpp(originalBitmap, drawWidth, drawHeight, (int)(newWidth * scale), (int)(newHeight * scale), xOffset, yOffset);
            }
            catch (ArgumentException ex)
            {
                throw new AGSEditorException("Room mask resize or rescale failed. If the destination size is very big, then this could be a \"out of memory\" problem.", ex);
            }
        }

        private Bitmap LoadMask(Room room, RoomAreaMaskType mask) => BitmapExtensions.LoadNonLockedBitmap(room.GetMaskFileName(mask));

        private void RefreshMask(RoomAreaMaskType mask)
        {
            if (_loadedRoom == null)
            {
                throw new InvalidOperationException("No room is currently loaded");
            }

            SetMaskDirect(_loadedRoom, mask, LoadMask(_loadedRoom, mask), false);
            ((RoomSettingsEditor)_roomSettings.Control).InvalidateDrawingBuffer();
            ((RoomSettingsEditor)_roomSettings.Control).MasksChanged();
            _loadedRoom.Modified = true;
        }

        /// <summary>
        /// Validates if the bitmap is valid to be used as a mask, or if possible, fixes it so
        /// that it can be usable. (For example by replacing illgal pixels with legal pixels)
        /// </summary>
        private bool ValidateMask(RoomAreaMaskType type, Bitmap newMask)
        {
            if (type == RoomAreaMaskType.None) throw new ArgumentException("Don't use mask type None.");
            if (newMask == null) throw new NullReferenceException($"{nameof(newMask)} is null.");
            if (newMask.GetColorDepth() != 8)
            {
                _guiController.ShowMessage($"Trying to set an invalid {type} mask, make sure it's an 8-bit image.", MessageBoxIcon.Warning);
                return false;
            }

            // normalize palette because a png can have partial palettes
            newMask.Palette = BitmapExtensions.CreateColorPalette();
            newMask.SetFromAGSPalette(Factory.AGSEditor.CurrentGame.Palette); // enforce default mask palette

            int maxColor = Room.GetMaskMaxColor(type);
            bool invalidPixel = false;

            newMask.SetRawData(newMask.GetRawData().Select(p =>
            {
                if (p >= maxColor)
                {
                    invalidPixel = true;
                    return (byte)0;
                }
                return p;
            }).ToArray());

            if (invalidPixel)
            {
                _guiController.ShowMessage(
                    $"Invalid colors were found in the {type} mask. They have now been removed." +
                    "\n\nWhen drawing a mask in an external paint package, you need to make" +
                    "sure that the image is set as 256-color (Indexed Palette), and that" +
                    "you use the first 16 colors in the palette for drawing your areas. Palette " +
                    "entry 0 corresponds to No Area, palette index 1 corresponds to area 1, and " +
                    "so forth.",
                    MessageBoxIcon.Information);
            }

            return true;
        }

        private void ClearImageCache()
        {
            ClearBackgroundCache();
            ClearMaskCache();
            _imageCacheRoom = null;
        }

        private void ClearBackgroundCache()
        {
            for (int i = 0; i < _backgroundCache.Count; i++)
            {
                _backgroundCache[i]?.Dispose();
            }
            _backgroundCache.Clear();
        }

        private void ClearMaskCache()
        {
            foreach (RoomAreaMaskType mask in Enum.GetValues(typeof(RoomAreaMaskType)))
            {
                if (mask == RoomAreaMaskType.None)
                    continue;

                if (_maskCache.ContainsKey(mask))
                {
                    _maskCache[mask]?.Dispose();
                    _maskCache[mask] = null;
                }
            }
        }

        private void SaveImages(Room room, bool forced)
        {
            lock (room)
            {
                for (int i = 0; i < Room.MAX_BACKGROUNDS; i++)
                {
                    string fileName = room.GetBackgroundFileName(i);
                    // Delete remnants of unused backgrounds
                    if (i >= room.BackgroundCount)
                    {
                        Utilities.TryDeleteFile(fileName);
                        continue;
                    }

                    if ((i < _backgroundCache.Count) && (_backgroundCache[i] != null)
                        && (forced || _backgroundCache[i].Modified))
                    {
                        _backgroundCache[i].Image.Save(fileName, ImageFormat.Png);
                        _backgroundCache[i].Modified = false;
                    }
                }

                foreach (RoomAreaMaskType mask in Enum.GetValues(typeof(RoomAreaMaskType)))
                {
                    if (mask == RoomAreaMaskType.None || !_maskCache.ContainsKey(mask))
                        continue;

                    var maskObj = _maskCache[mask];
                    if (!forced && (maskObj == null || !maskObj.Modified))
                        continue;

                    string fileName = room.GetMaskFileName(mask);
                    maskObj.Image.Save(fileName, ImageFormat.Png);
                    maskObj.Modified = false;
                }
            }
        }

        /// <summary>
        /// Saves room files without loading a room into the editor.
        /// Does no validity checks, and does not compile any data.
        /// NOTE: this is necessary to have at the moment, because RoomComponent
        /// works with only 1 loaded room at a time. Should be revisited in case
        /// we support multiple simultaneous edited rooms.
        /// </summary>
        private void SaveUnloadedRoom(Room room, List<Bitmap> backgrounds, List<Bitmap> masks,
            CompileMessages errors)
        {
            // Save room's data.xml
            ProjectRooms.WriteDataXml(room.DataFileName, room.ToXmlDocument().Save);

            // Save room's script
            if (room.Script != null)
            {
                room.Script.SaveToDisk(true);
            }

            // Save room's backgrounds and mask images
            if (backgrounds != null)
            {
                foreach (var bg in backgrounds.Select((bm, i) => new { i, bm }))
                {
                    bg.bm.Save(room.GetBackgroundFileName(bg.i));
                }
            }

            if (masks != null)
            {
                foreach (var m in 
                    Enum.GetValues(typeof(RoomAreaMaskType))
                        .Cast<RoomAreaMaskType>()
                        .Where(m => m != RoomAreaMaskType.None && (int)m < masks.Count))
                {
                    masks[(int)m].Save(room.GetMaskFileName(m));
                }
            }
        }

        private IEnumerable<FileWatcher> LoadFileWatchers()
        {
            yield return new FileWatcher(_loadedRoom.DataFileName, this, RefreshData);

            for (int i = 0; i < Room.MAX_BACKGROUNDS; i++)
            {
                // Have to make a copy otherwise i will be equal to Room.MAX_BACKGROUNDS when loadFile callback is executed
                int roomNumber = i; 
                yield return new FileWatcher(_loadedRoom.GetBackgroundFileName(roomNumber), this, () => RefreshBackground(roomNumber))
                {
                    Enabled = roomNumber < _loadedRoom.BackgroundCount
                };
            }

            foreach (RoomAreaMaskType mask in Enum.GetValues(typeof(RoomAreaMaskType)).Cast<RoomAreaMaskType>().Where(m => m != RoomAreaMaskType.None))
            {
                yield return new FileWatcher(_loadedRoom.GetMaskFileName(mask), this, () => RefreshMask(mask));
            }
        }

        #region Process All Rooms (Optional update)

        private delegate void ProcessSingleRoomAction(Room room, CompileMessages errors);

        /// <summary>
        /// Runs a action over all rooms.
        /// </summary>
        private async Task ProcessAllRooms(Game game, ProcessSingleRoomAction doProcess, string progressText,
            IWorkProgress progress, CompileMessages errors)
        {
            // Do the upgrade process
            IList<IRoom> rooms = game.Rooms;
            object progressLock = new object();
            int progressCounter = 0;
            {
                progress.SetProgress(rooms.Count, 0, progressText, autoFormatProgress: false);
                Action progressReporter = () =>
                {
                    lock (progressLock)
                    {
                        progressCounter++;
                        progress.SetProgress(progressCounter, $"{progressText} {progress} of {rooms.Count} rooms processed.");
                    }
                };

                // TODO: parallel execution!
                var roomsProcessTasks = rooms
                    .Cast<UnloadedRoom>()
                    .SelectMany(r => ProcessSingleRoom(r, doProcess, errors, progressReporter))
                    .ToArray();
                await Task.WhenAll(roomsProcessTasks);
            }
        }

        /// <summary>
        /// Converts a single room from .crm to open format.
        /// </summary>
        private IEnumerable<Task> ProcessSingleRoom(UnloadedRoom unloadedRoom, ProcessSingleRoomAction doProcess,
            CompileMessages errors, Action report = null)
        {
            // Load room data into memory
            Room room;
            try
            {
                room = new Room(LoadData(unloadedRoom));
            }
            catch (Exception e)
            {
                errors.Add(new CompileError($"Failed to load a room from {unloadedRoom.DataFileName}", e));
                report?.Invoke();
                yield break;
            }

            // Update the room to the current version first, as it will be saved in the latest format
            UpdateRoomToCurrentVersion(room, errors, false);
            // Process this room
            doProcess(room, errors);

            // Save the room data back
            yield return SaveXmlAsync(room.ToXmlDocument(), room.DataFileName);

            report?.Invoke();
        }

        private async void UpgradeAllRoomsOptional(Game game, UpgradeOptions options,
            IWorkProgress progress, CompileMessages errors)
        {
            await ProcessAllRooms(game,
                (Room r, CompileMessages e) => { UpgradeRoomOptional(r, options, e); },
                "Updating rooms.", progress, errors);
        }

        #endregion // Upgrade Rooms to a new version

        #region Upgrade Crm Format To Open Format
        /// <summary>
        /// Converts a single room from .crm to open format.
        /// </summary>
        /// <param name="room">The room to convert to open format</param>
        /// <returns>A collection of tasks that converts the room async.</returns>
        private IEnumerable<Task> ConvertRoomFromCrmToOpenFormat(UnloadedRoom unloadedRoom, CompileMessages errors,
            Action report = null, bool isNewRoom=false)
        {
            Native.NativeRoom nativeRoom = null;
            try
            {
                nativeRoom = new Native.NativeRoom(unloadedRoom.FileName, null);
            }
            catch (Exception e)
            {
                errors.Add(new CompileError($"Failed to load a room from {unloadedRoom.FileName}. {CRM_IMPORT_VERSION_NOTE}", e));
                report?.Invoke();
                yield break;
            }

            Room room = nativeRoom.ConvertToManagedRoom(unloadedRoom.Number, null);
            room.Description = unloadedRoom.Description;
            room.Script = unloadedRoom.Script;

            // Create a directory for this room
            Directory.CreateDirectory(room.Directory);

            for (int i = 0; i < room.BackgroundCount; i++)
                yield return SaveAndDisposeBitmapAsync(nativeRoom.GetBackground(i), room.GetBackgroundFileName(i));

            yield return SaveXmlAsync(room.ToXmlDocument(), room.DataFileName);

            foreach (RoomAreaMaskType type in Enum.GetValues(typeof(RoomAreaMaskType)).Cast<RoomAreaMaskType>().Where(m => m != RoomAreaMaskType.None))
                yield return SaveAndDisposeBitmapAsync(nativeRoom.GetAreaMask(type), room.GetMaskFileName(type));

            if (!isNewRoom)
            {
                string oldScriptFileName = $"room{room.Number}.asc";
                if (File.Exists(oldScriptFileName))
                    File.Move(oldScriptFileName, room.ScriptFileName);

                string oldUserFileName = $"room{room.Number}.crm.user";
                if (File.Exists(oldUserFileName))
                    File.Move(oldUserFileName, room.UserFileName);
            }

            nativeRoom.Dispose();

            report?.Invoke();
        }

        private Task SaveXmlAsync(XmlDocument document, string filename) => Task.Run(() =>
            ProjectRooms.WriteDataXml(filename, document.Save));

        private Task SaveAndDisposeBitmapAsync(Bitmap bmp, string filename) => Task.Run(() =>
        {
            using (bmp)
            {
                bmp.Save(filename, ImageFormat.Png);
            }
        });
        #endregion // Upgrade Crm Format To Open Format

        private struct ModifyRoomParameters
        {
            internal Action<Room, CompileMessages> ModifyAction { get; set; }
            internal bool ModifyImages { get; set; }
            internal bool ModifyScript { get; set; }
            internal CompileMessages Errors { get; set; }

            internal ModifyRoomParameters(Action<Room, CompileMessages> action, bool modifyImages, bool modifyScript, CompileMessages errors)
            {
                ModifyAction = action;
                ModifyImages = modifyImages;
                ModifyScript = modifyScript;
                Errors = errors;
            }
        }

        public bool ModifyAllRooms(Action<Room, CompileMessages> modifyAction, bool modifyImages, bool modifyScript)
        {
            CompileMessages errors = new CompileMessages();
            if (_loadedRoom != null)
            {
                if (!SaveRoomIfModifiedAndShowErrors(_loadedRoom, _roomSettings?.Control as RoomSettingsEditor))
                    return false; // no changes were made

                UnloadCurrentRoomAndGreyOutTree();
            }

            try
            {
                BusyDialog.Show("Please wait while the necessary operations are performed...", new BusyDialog.ProcessingHandler(ModifyRoomsOnThread),
                    new ModifyRoomParameters(modifyAction, modifyImages, modifyScript, errors));
            }
            catch (AGSEditorException ex)
            {
                errors.Add(new CompileError(ex.Message, ex));
            }

            if (errors.Count > 0)
            {
                if (errors.HasErrors)
                    _guiController.ShowMessage("There have been errors while trying to perform necessary operations over rooms. Refer to the output panel for more details.", MessageBoxIcon.Warning);
                _guiController.ShowOutputPanel(errors);
            }

            // Assume that some changes were made
            return true;
        }

        private object ModifyRoomsOnThread(IWorkProgress progress, object parameter)
        {
            ModifyRoomParameters modifyRoom = (ModifyRoomParameters)parameter;
            progress.Total = _agsEditor.CurrentGame.Rooms.Count;
            progress.Current = 0;
            foreach (UnloadedRoom unloadedRoom in _agsEditor.CurrentGame.RootRoomFolder.AllItemsFlat)
            {
                Room room = RoomForPass(unloadedRoom, modifyRoom.Errors, modifyRoom.ModifyScript);
                // If modification action promises to modify room images, then load them up into memory
                if (modifyRoom.ModifyImages)
                    LoadImageCache(room, modifyRoom.Errors, silent: true);

                if (room != null)
                {
                    CompileMessages roomErrors = new CompileMessages();
                    modifyRoom.ModifyAction.Invoke(room, roomErrors);
                    if (!roomErrors.HasErrors && room.Modified)
                    {
                        // Save room script too, in case it was modified on a room upgrade, for instance
                        if (modifyRoom.ModifyScript)
                            room.Script.SaveToDisk();
                        SaveRoomDirectly(room, roomErrors);
                        room.Modified = false;
                    }
                    UnloadRoom(room);
                }

                progress.Current++;
            }
            return null;
        }
    }
}
