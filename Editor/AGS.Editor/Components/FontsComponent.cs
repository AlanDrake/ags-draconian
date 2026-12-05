using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Windows.Forms;
using AGS.Controls;
using AGS.Editor.Utils;
using AGS.Types;

namespace AGS.Editor.Components
{
    class FontsComponent : BaseComponent, IDisposable
    {
        public const string FONT_FILES_DIRECTORY = ProjectFormat.FONT_FILES_DIRECTORY;

        private const string TOP_LEVEL_COMMAND_ID = "Fonts";
        private const string FONT_FILES_FOLDER_NODE_ID = "FontFilesFolderNode";
        private const string FONTS_FOLDER_NODE_ID = "FontsFolderNode";
        private const string FONT_FILE_ITEM_PREFIX = "FntFile:";
        private const string FONT_ITEM_PREFIX = "Fnt:";
        private const string FONT_ITEM_REF_PREFIX = "Fntref:";

        private const string COMMAND_NEW_FONTFILE = "NewFontFile";
        private const string COMMAND_REPLACE_FONTFILE = "ReplaceFontFile";
        private const string COMMAND_DELETE_FONTFILE = "DeleteFontFile";
        private const string COMMAND_NEW_FONT = "NewFont";
        private const string COMMAND_NEW_FONT_FOR_FILE = "NewFontForFile";
        private const string COMMAND_DELETE_FONT = "DeleteFont";
        private const string ICON_KEY = "FontsIcon";

        private const string FONT_FILES_FILTER = "All supported fonts (*.ttf; *.wfn)|*.ttf;*.wfn|True-type font (*.ttf)|*.ttf|AGS Bitmap font (*.wfn)|*.wfn";


        private Dictionary<AGS.Types.Font, ContentDocument> _documents;
        private object _itemRightClicked = null;
        private FileSystemWatcher _fileWatcher = null;
        private Dictionary<AGS.Types.Font, Debouncer> _fontUpdaters = new Dictionary<Types.Font, Debouncer>();

        public FontsComponent(GUIController guiController, AGSEditor agsEditor)
            : base(guiController, agsEditor)
        {
            _documents = new Dictionary<AGS.Types.Font, ContentDocument>();
            _guiController.RegisterIcon("FontFileIcon", Resources.ResourceManager.GetIcon("font-file.ico"));
            _guiController.RegisterIcon(ICON_KEY, Resources.ResourceManager.GetIcon("font.ico"));
            _guiController.RegisterIcon("FontIcon", Resources.ResourceManager.GetIcon("font-item.ico"));
            _guiController.ProjectTree.AddTreeRoot(this, TOP_LEVEL_COMMAND_ID, "Fonts", ICON_KEY);
            Factory.Events.GamePrepareUpgrade += Events_GamePrepareUpgrade;
            Factory.Events.FontChanged += Events_FontChanged;
            FontSizeUIEditor.FontSizeGUI = FontImportSize;
            RePopulateTreeView();
        }

        public void Dispose()
        {
            _fileWatcher?.Dispose();
        }

        public override string ComponentID
        {
            get { return ComponentIDs.Fonts; }
        }

        public override void CommandClick(string controlID)
        {
            if (controlID == COMMAND_NEW_FONTFILE)
            {
                AddNewFontFile(_agsEditor.CurrentGame);
            }
            else if (controlID == COMMAND_REPLACE_FONTFILE)
            {
                ReplaceFontFile(_agsEditor.CurrentGame, _itemRightClicked as AGS.Types.FontFile);
            }
            else if (controlID == COMMAND_DELETE_FONTFILE)
            {
                if (MessageBox.Show("Are you sure you want to remove this font file from the project? Doing so will also remove a SourceFile from all the Fonts that were using it.", "Confirm delete", MessageBoxButtons.YesNo, MessageBoxIcon.Question) == DialogResult.Yes)
                {
                    DeleteFontFile(_agsEditor.CurrentGame, _itemRightClicked as AGS.Types.FontFile);
                }
            }
            else if (controlID == COMMAND_NEW_FONT)
            {
                AddNewFont(_agsEditor.CurrentGame);
            }
            else if (controlID == COMMAND_NEW_FONT_FOR_FILE)
            {
                AddNewFont(_agsEditor.CurrentGame, _itemRightClicked as AGS.Types.FontFile, true);
            }
            else if (controlID == COMMAND_DELETE_FONT)
            {
                if (MessageBox.Show("Are you sure you want to delete this font? Doing so could break any scripts that refer to fonts by number.", "Confirm delete", MessageBoxButtons.YesNo, MessageBoxIcon.Question) == DialogResult.Yes)
                {
                    DeleteFont(_agsEditor.CurrentGame, _itemRightClicked as AGS.Types.Font);
                }
            }
            else
            {
                if (controlID.StartsWith(FONT_FILE_ITEM_PREFIX))
                {
                    string fontFileName = controlID.Substring(FONT_FILE_ITEM_PREFIX.Length);
                    FontFile chosenFontFile = FindFontFileByName(fontFileName);
                    ShowOrAddPane(chosenFontFile);
                }
                else if (controlID.StartsWith(FONT_ITEM_PREFIX))
                {
                    AGS.Types.Font chosenFont = _agsEditor.CurrentGame.Fonts[Convert.ToInt32(controlID.Substring(FONT_ITEM_PREFIX.Length))];
                    ShowOrAddPane(chosenFont);
                }
                else if (controlID.StartsWith(FONT_ITEM_REF_PREFIX))
                {
                    AGS.Types.Font chosenFont = _agsEditor.CurrentGame.Fonts[Convert.ToInt32(controlID.Substring(FONT_ITEM_REF_PREFIX.Length))];
                    ShowOrAddPane(chosenFont);
                }
            }
        }

        private FontFile FindFontFileByName(string fontFileName)
        {
            return ProjectFonts.FindFontFileByName(_agsEditor.CurrentGame, fontFileName);
        }

        private void ShowOrAddPane(FontFile chosenFontFile)
        {
            // TODO: add a FontFile preview pane
        }

        private void ShowOrAddPane(AGS.Types.Font chosenFont)
        {
            ContentDocument document;
            if (!_documents.TryGetValue(chosenFont, out document)
                || document.Control.IsDisposed)
            {
                Dictionary<string, object> list = new Dictionary<string, object>();
                list.Add(chosenFont.PropertyGridTitle, chosenFont);

                FontEditor editor = new FontEditor(chosenFont);
                document = new ContentDocument(editor,
                    chosenFont.WindowTitle, this, ICON_KEY, list);
                _documents[chosenFont] = document;
                document.SelectedPropertyGridObject = chosenFont;
            }
            document.TreeNodeID = GetNodeID(chosenFont);
            _guiController.AddOrShowPane(document);
        }

        public override IList<string> GetManagedScriptElements()
        {
            return new string[] { "FontType" };
        }

        public override bool ShowItemPaneByName(string name)
        {
            foreach(AGS.Types.Font f in _agsEditor.CurrentGame.Fonts)
            {
                if(f.ScriptID == name)
                {
                    AGS.Types.Font chosenFont = f;
                    _guiController.ProjectTree.SelectNode(this, GetNodeID(chosenFont));
                    ShowOrAddPane(chosenFont);
                    return true;
                }
            }
            return false;
        }

        public override void PropertiesChangedByCommand(object target, IReadOnlyList<PropertyChange> changes, bool undone)
        {
            AGS.Types.Font font = target as AGS.Types.Font;
            if (font == null)
            {
                return;
            }
            if (HasChange(changes, "Name"))
            {
                RePopulateTreeView(GetNodeID(font));
                foreach (ContentDocument doc in _documents.Values)
                {
                    doc.Name = ((FontEditor)doc.Control).ItemToEdit.WindowTitle;
                }
                FontTypeConverter.SetFontList(_agsEditor.CurrentGame.Fonts);
            }
            // Every other property changes the font's glyphs, as PropertyChanged says
            bool fontStyleChanged = HasChange(changes, "PointSize") || HasChange(changes, "SizeMultiplier");
            Factory.NativeProxy.OnFontUpdated(_agsEditor.CurrentGame, font.ID, false);
            foreach (ContentDocument doc in _documents.Values.Where(d => ((FontEditor)d.Control).ItemToEdit == font))
            {
                ((FontEditor)doc.Control).OnFontUpdated(fontStyleChanged, true);
            }
        }

        public override void PropertyChanged(string propertyName, object oldValue)
        {
            FontEditor editor = ((FontEditor)_guiController.ActivePane.Control);
            AGS.Types.Font itemBeingEdited = editor.ItemToEdit;

            if (propertyName == "Name")
            {
                RePopulateTreeView(GetNodeID(itemBeingEdited));

                foreach (ContentDocument doc in _documents.Values)
                {
                    doc.Name = ((FontEditor)doc.Control).ItemToEdit.WindowTitle;
                }

                FontTypeConverter.SetFontList(_agsEditor.CurrentGame.Fonts);
                return;
            }

            if (propertyName == "Source FontFile")
            {
                RePopulateTreeView(GetNodeID(itemBeingEdited));

                ProjectFonts.UpdateFont(_agsEditor.CurrentGame, itemBeingEdited); // update font which has a new source file
            }
            
            bool fontStyleChanged =
                (propertyName == "Source FontFile" || propertyName == "Font Size"
                || propertyName == "SizeMultiplier" || propertyName == "TTF font adjustment");
            bool fontGlyphPositionChanged = true; // any other property changes this
            Factory.NativeProxy.OnFontUpdated(Factory.AGSEditor.CurrentGame, itemBeingEdited.ID, (propertyName == "SourceFilename"));
            if (fontStyleChanged || fontGlyphPositionChanged)
                editor.OnFontUpdated(fontStyleChanged, fontGlyphPositionChanged);
        }

        public override IList<MenuCommand> GetContextMenu(string controlID)
        {
            if (controlID == TOP_LEVEL_COMMAND_ID)
            {
                return null;
            }

            IList<MenuCommand> menu = new List<MenuCommand>();
            
            if (controlID == FONT_FILES_FOLDER_NODE_ID)
            {
                menu.Add(new MenuCommand(COMMAND_NEW_FONTFILE, "New Font File", null));
            }
            else if (controlID == FONTS_FOLDER_NODE_ID)
            {
                menu.Add(new MenuCommand(COMMAND_NEW_FONT, "New Font", null));
            }
            else if (controlID.StartsWith(FONT_FILE_ITEM_PREFIX))
            {
                string fontFileName = controlID.Substring(FONT_FILE_ITEM_PREFIX.Length);
                _itemRightClicked = FindFontFileByName(fontFileName);
                if (_itemRightClicked != null)
                {
                    menu.Add(new MenuCommand(COMMAND_NEW_FONT_FOR_FILE, "New Font", null));
                    menu.Add(new MenuCommand(COMMAND_REPLACE_FONTFILE, "Replace this font file", null));
                    menu.Add(new MenuCommand(COMMAND_DELETE_FONTFILE, "Delete this font file", null));
                }
            }
            else if (controlID.StartsWith(FONT_ITEM_PREFIX))
            {
                int fontID = Convert.ToInt32(controlID.Substring(FONT_ITEM_PREFIX.Length));
                _itemRightClicked = _agsEditor.CurrentGame.Fonts.GetByIndexOrDefault(fontID, null);
                if (_itemRightClicked != null)
                {
                    menu.Add(new MenuCommand(COMMAND_DELETE_FONT, "Delete this font", null));
                }
            }
            else if (controlID.StartsWith(FONT_ITEM_REF_PREFIX))
            {
                int fontID = Convert.ToInt32(controlID.Substring(FONT_ITEM_REF_PREFIX.Length));
                _itemRightClicked = _agsEditor.CurrentGame.Fonts.GetByIndexOrDefault(fontID, null);
                if (_itemRightClicked != null)
                {
                    menu.Add(new MenuCommand(COMMAND_DELETE_FONT, "Delete this font", null));
                }
            }
            return menu;
        }

        public override void RefreshDataFromGame()
        {
            foreach (ContentDocument doc in _documents.Values)
            {
                _guiController.RemovePaneIfExists(doc);
                doc.Dispose();
            }
            _documents.Clear();

            _fileWatcher?.Dispose();
            _fileWatcher = new FileSystemWatcher(Path.Combine(_agsEditor.GameDirectory, FONT_FILES_DIRECTORY));
            _fileWatcher.NotifyFilter = NotifyFilters.LastWrite;
            _fileWatcher.Changed += OnFontFileChanged;
            _fileWatcher.EnableRaisingEvents = true;

            RePopulateTreeView();
            FontFileTypeConverter.SetFontFileList(_agsEditor.CurrentGame.FontFiles);
            FontTypeConverter.SetFontList(_agsEditor.CurrentGame.Fonts);
        }
        
        public override void GameSettingsChanged()
        {
            foreach (ContentDocument doc in _documents.Values)
            {
                var fontEditor = doc.Control as FontEditor;
                if (fontEditor != null)
                {
                    fontEditor.OnTextFormatUpdated();
                    fontEditor.UpdatePreviewScaling();
                }
            }
        }

        private string GetNodeID(AGS.Types.FontFile item)
        {
            return FONT_FILE_ITEM_PREFIX + item.FileName;
        }

        private string GetNodeLabel(AGS.Types.FontFile item)
        {
            return item.FileName;
        }

        private string GetNodeID(AGS.Types.Font item, bool isRefNode = false)
        {
            return isRefNode ?
                FONT_ITEM_REF_PREFIX + item.ID :
                FONT_ITEM_PREFIX + item.ID;
        }

        private string GetNodeLabel(AGS.Types.Font item)
        {
            return item.ID.ToString() + ": " + item.Name;
        }

        private void AddFontNode(AGS.Types.Font item)
        {
            // Add font node in the dedicated folder
            _guiController.ProjectTree.StartFromNode(this, FONTS_FOLDER_NODE_ID);
            _guiController.ProjectTree.AddTreeLeaf(this, GetNodeID(item), GetNodeLabel(item), "FontIcon");

            // Add font node as a sub-node to the FontFile
            // NOTE: this meant as an UI experiment, review later
            if (item.FontFileName != null)
            {
                FontFile ff = FindFontFileByName(item.FontFileName);
                if (ff != null)
                {
                    _guiController.ProjectTree.StartFromNode(this, GetNodeID(ff));
                    _guiController.ProjectTree.AddTreeLeaf(this, GetNodeID(item, true), GetNodeLabel(item), "FontIcon");
                }
            }
        }

        private void RePopulateTreeView(string selectedNodeID = null)
        {
            bool restoreNodeStates = !string.IsNullOrEmpty(selectedNodeID);
            List<string> savedExpansionState = null;
            if (restoreNodeStates)
                savedExpansionState = _guiController.ProjectTree.GetExpansionState();

            _guiController.ProjectTree.BeginUpdate();
            _guiController.ProjectTree.RemoveAllChildNodes(this, TOP_LEVEL_COMMAND_ID);
            _guiController.ProjectTree.StartFromNode(this, TOP_LEVEL_COMMAND_ID);

            _guiController.ProjectTree.AddTreeBranch(this, FONT_FILES_FOLDER_NODE_ID, "Font Files", "FixedFolderIcon");
            foreach (AGS.Types.FontFile item in _agsEditor.CurrentGame.FontFiles)
            {
                _guiController.ProjectTree.AddTreeLeaf(this, GetNodeID(item), GetNodeLabel(item), "FontFileIcon");
            }

            _guiController.ProjectTree.StartFromNode(this, TOP_LEVEL_COMMAND_ID);
            _guiController.ProjectTree.AddTreeBranch(this, FONTS_FOLDER_NODE_ID, "Fonts", "FixedFolderIcon");
            foreach (AGS.Types.Font item in _agsEditor.CurrentGame.Fonts)
            {
                AddFontNode(item);
            }

            if (restoreNodeStates)
                _guiController.ProjectTree.SetExpansionState(savedExpansionState);
            _guiController.ProjectTree.EndUpdate();

            if (!string.IsNullOrEmpty(selectedNodeID))
                _guiController.ProjectTree.SelectNode(this, selectedNodeID);
        }

        private void AddNewFontFile(Game game)
        {
            string selectedFile = _guiController.ShowOpenFileDialog("Select font file to add", FONT_FILES_FILTER);
            if (string.IsNullOrEmpty(selectedFile))
                return;

            string fontFileName;
            if (!AddFontFileToProjectDirectory(game, selectedFile, out fontFileName))
                return;

            IList<FontFile> items = game.FontFiles;
            FontFile newItem = ProjectFonts.NewFontFile(fontFileName, Utilities.GetRelativeToProjectPath(selectedFile));
            items.Add(newItem);
            _guiController.ProjectTree.StartFromNode(this, FONT_FILES_FOLDER_NODE_ID);
            _guiController.ProjectTree.AddTreeLeaf(this, GetNodeID(newItem), GetNodeLabel(newItem), "FontFileIcon");
            _guiController.ProjectTree.SelectNode(this, GetNodeID(newItem));
            ShowOrAddPane(newItem);
            FontFileTypeConverter.SetFontFileList(game.FontFiles);
        }

        /// <summary>
        /// Runs few checks prior to actually adding a new font file,
        /// then if no problems were met, or user confirms the operation,
        /// copies source file into the project's Fonts directory.
        /// </summary>
        private bool AddFontFileToProjectDirectory(Game game, string sourceFile, out string registerFileName, string replaceFileName = null)
        {
            string fontsDirectory = Path.Combine(game.DirectoryPath, FONT_FILES_DIRECTORY);
            string fontFileName = Path.GetFileName(sourceFile);
            string destFilePath = Path.Combine(game.DirectoryPath, FONT_FILES_DIRECTORY, fontFileName);
            string oldFilePath = !string.IsNullOrEmpty(replaceFileName) ?
                Path.Combine(game.DirectoryPath, FONT_FILES_DIRECTORY, replaceFileName) : null;

            if (!Directory.Exists(FONT_FILES_DIRECTORY))
            {
                Directory.CreateDirectory(FONT_FILES_DIRECTORY);
            }

            // Test if they selected a file which is already registered
            if (Utilities.PathIsParentOf(fontsDirectory, sourceFile))
            {
                if (FindFontFileByName(fontFileName) != null)
                {
                    _guiController.ShowMessage("Selected font file is already added to the project.", MessageBoxIconType.Warning);
                    registerFileName = null;
                    return false;
                }
            }
            // Test if a file of such name already exists
            else if (File.Exists(destFilePath))
            {
                if (!string.IsNullOrEmpty(oldFilePath))
                {
                    if (_guiController.ShowQuestion("The font file is already registered under this name in the project folder. Would you like to replace it?", MessageBoxIcon.Warning)
                        == System.Windows.Forms.DialogResult.No)
                    {
                        registerFileName = null;
                        return false;
                    }
                }
                else
                {
                    if (_guiController.ShowQuestion("The font file of the same name already exists in the project folder. Would you like to still add this file under the different name?", MessageBoxIcon.Warning)
                        == System.Windows.Forms.DialogResult.No)
                    {
                        registerFileName = null;
                        return false;
                    }
                    fontFileName = Utilities.MakeUniqueFileName(fontsDirectory, fontFileName, "-", 2);
                    destFilePath = Path.Combine(game.DirectoryPath, FONT_FILES_DIRECTORY, fontFileName);
                }
            }

            if (!Utilities.PathsAreEqual(sourceFile, destFilePath))
            {
                if (!Utilities.SafeCopyFileOverwrite(sourceFile, destFilePath))
                {
                    _guiController.ShowMessage("Failed to overwrite the font, operation cancelled.", MessageBoxIcon.Error);
                    registerFileName = null;
                    return false;
                }
            }

            if (!string.IsNullOrEmpty(oldFilePath) && !Utilities.PathsAreEqual(oldFilePath, destFilePath))
            {
                // FIXME: TryDeleteFile should not throw?, see comment to the function
                try
                {
                    Utilities.TryDeleteFile(oldFilePath);
                }
                catch (Exception e)
                {
                    _guiController.ShowMessage($"Replacement succeeded, but failed to delete the old font file from the project folder. The error was:{Environment.NewLine}{Environment.NewLine}{e.Message}", MessageBoxIcon.Warning);
                }
            }

            registerFileName = fontFileName;
            return true;
        }

        private void ReplaceFontFile(Game game, FontFile fontFile)
        {
            string selectedFile = _guiController.ShowOpenFileDialog("Select font file to replace selected file with", FONT_FILES_FILTER);
            if (string.IsNullOrEmpty(selectedFile))
                return;

            // Must unload fonts data, because apparently it locks the font file
            foreach (var font in game.Fonts)
            {
                if (font.FontFile == fontFile)
                {
                    Factory.NativeProxy.UnloadFont(font.ID);
                }
            }

            string fontFileName;
            if (AddFontFileToProjectDirectory(game, selectedFile, out fontFileName, fontFile.FileName))
            {
                fontFile.SourceFilename = selectedFile;
                fontFile.FileName = fontFileName;
                ProjectFonts.UpdateFontFile(fontFile);

                // Update all font instances that reference this font file object
                // TODO: this should be done automatically, if the FontFile object changes?
                foreach (var font in game.Fonts)
                {
                    if (font.FontFile == fontFile)
                    {
                        font.FontFileName = fontFile.FileName;
                        font.SourceFilename = fontFile.SourceFilename;
                    }
                }

                game.FilesAddedOrRemoved = true;
                RePopulateTreeView(GetNodeID(fontFile));
                FontFileTypeConverter.SetFontFileList(game.FontFiles);
            }

            // Notify components about updated font(s).
            // Do this even if failed to replace, because we have unloaded font data earlier.
            UpdateAllFontsForFile(fontFile.FileName);
        }

        private void DeleteFontFile(Game game, FontFile removedFile)
        {
            foreach (AGS.Types.Font font in game.Fonts)
            {
                if (font.FontFileName == removedFile.FileName)
                {
                    ProjectFonts.AssignFontFileToFont(font, null);
                    Factory.NativeProxy.OnFontUpdated(game, font.ID, true);
                }
            }

            _agsEditor.DeleteFileOnDisk(Path.Combine(FONT_FILES_DIRECTORY, removedFile.FileName));
            game.FontFiles.Remove(removedFile);
            game.FilesAddedOrRemoved = true;
            RePopulateTreeView(FONT_FILES_FOLDER_NODE_ID);
            FontFileTypeConverter.SetFontFileList(game.FontFiles);
        }

        private void AddNewFont(Game game, FontFile sourceFontFile = null, bool selectRefNode = false)
        {
            IList<AGS.Types.Font> items = game.Fonts;
            AGS.Types.Font newItem = ProjectFonts.NewFont(game, items.Count, "Font " + items.Count, sourceFontFile);
            items.Add(newItem);
            Factory.NativeProxy.OnFontAdded(game, newItem.ID);
            AddFontNode(newItem);
            _guiController.ProjectTree.SelectNode(this, GetNodeID(newItem, selectRefNode));
            ShowOrAddPane(newItem);
            FontTypeConverter.SetFontList(game.Fonts);
        }

        private void DeleteFont(Game game, AGS.Types.Font removedFont)
        {
            int removingID = removedFont.ID;
            foreach (AGS.Types.Font item in _agsEditor.CurrentGame.Fonts)
            {
                if (item.ID > removingID)
                {
                    item.ID--;
                }
            }
            if (_documents.ContainsKey(removedFont))
            {
                _guiController.RemovePaneIfExists(_documents[removedFont]);
                _documents.Remove(removedFont);
            }
            game.Fonts.Remove(removedFont);
            Factory.NativeProxy.OnFontDeleted(game, removingID);
            RePopulateTreeView(FONTS_FOLDER_NODE_ID);
            FontTypeConverter.SetFontList(game.Fonts);
        }

        private int FontImportSize(AGS.Types.Font font)
        {
            if (!(font.FontFile != null && font.FontFile.FileFormat == FontFileFormat.TTF))
            {
                _guiController.ShowMessage("You can only directly modify Font Size for TTF fonts. For bitmap fonts try adjusting Size Multiplier instead.", MessageBoxIconType.Information);
                return font.PointSize;
            }

            FontHeightDefinition sizeType;
            int sizeValue;
            if (!ImportTTFDialog.Show(out sizeType, out sizeValue,
                    font.PointSize > 0 ? font.PointSize : ProjectFonts.DEFAULT_IMPORTED_FONT_SIZE, Int32.MaxValue))
                return font.PointSize;

            // If user asked to get a certain pixel height, then try to change the font's
            // point size, until found the closest result
            if (sizeType == FontHeightDefinition.PixelHeight)
            {
                sizeValue = Factory.NativeProxy.FindTTFSizeForHeight(font.FontFileName, sizeValue);
            }

            return sizeValue;
        }

        private void Events_GamePrepareUpgrade(UpgradeGameEventArgs args)
        {
            args.Tasks.Add(new UpgradeGameFontsToFontFilesTask(ProjectFonts.ConvertAllFontsToFontAndFilePairs));
        }

        private void ReloadFontAfterFileChanged(Game game, Font font)
        {
            try
            {
                // OnFontUpdated must be called in case font's filename has changed.
                // It both updates the font properties on native side, and reloads the font.
                NativeProxy.Instance.OnFontUpdated(game, font.ID, true);
            }
            catch (Exception ex)
            {
                Factory.GUIController.ShowError("There was a problem updating the font after its file was modified externally.", ex, MessageBoxIcon.Warning);
            }
            Factory.Events.OnFontChanged(font);
        }

        private void UpdateAllFontsForFile(string fontFileName)
        {
            foreach (var font in _agsEditor.CurrentGame.Fonts)
            {
                if (string.Compare(font.FontFileName, fontFileName, true) == 0)
                {
                    // Remember that multiple fonts can reference same font file, so update all linked fonts
                    if (!_fontUpdaters.ContainsKey(font))
                        _fontUpdaters[font] = new Debouncer();
                    var updater = _fontUpdaters[font];
                    // Invoke inside Debounce inside Invoke... sadly Debouncer implementation requires to be run from GUI thread.
                    if (_guiController.InvokeRequired)
                    {
                        Action debounceTrigger = () => { updater.Debounce(() => { ReloadFontAfterFileChanged(_agsEditor.CurrentGame, font); }); };
                        _guiController.Invoke(debounceTrigger);
                    }
                    else
                    {
                        updater.Debounce(() => { ReloadFontAfterFileChanged(_agsEditor.CurrentGame, font); });
                    }
                }
            }
        }

        private void OnFontFileChanged(object sender, FileSystemEventArgs e)
        {
            UpdateAllFontsForFile(e.Name);
        }

        private void Events_FontChanged(Types.Font font)
        {
            // Notify any open preview with this font
            ContentDocument doc;
            if (_documents.TryGetValue(font, out doc))
            {
                var editor = (doc.Control as FontEditor);
                if (editor.InvokeRequired)
                {
                    Action updateEditor = () => editor.OnFontUpdated();
                    editor.Invoke(updateEditor);
                }
                else
                {
                    editor.OnFontUpdated();
                }
            }
        }
    }
}
