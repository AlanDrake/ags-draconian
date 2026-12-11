using AGS.Editor.TextProcessing;
using AGS.Types;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Windows.Forms;
using System.Xml;

namespace AGS.Editor.Components
{
    class DialogsComponent : BaseComponentWithFolders<DialogRef, DialogFolder>
    {
        private const string DIALOGS_COMMAND_ID = "Dialogs";
        private const string COMMAND_NEW_ITEM = "NewDialog";
        private const string COMMAND_DELETE_ITEM = "DeleteDialog";
        private const string COMMAND_COPY_ITEM = "CopyDialog";
        private const string COMMAND_PASTE_ITEM = "PasteDialog";
        private const string COMMAND_CHANGE_ID = "ChangeDialogID";
        private const string COMMAND_FIND_ALL_USAGES = "FindAllUsages";
        private const string COMMAND_GO_TO_DIALOG_NUMBER = "GoToDialogNumber";
        private const string ICON_KEY = "DialogsIcon";
        
        private Dictionary<Dialog, ContentDocument> _documents;
        private DialogRef _itemRightClicked = null;

        public DialogsComponent(GUIController guiController, AGSEditor agsEditor)
            : base(guiController, agsEditor, DIALOGS_COMMAND_ID)
        {
            _documents = new Dictionary<Dialog, ContentDocument>();
            _guiController.RegisterIcon(ICON_KEY, Resources.ResourceManager.GetIcon("dialog.ico"));
            _guiController.RegisterIcon("DialogIcon", Resources.ResourceManager.GetIcon("dialog-item.ico"));
            _guiController.ProjectTree.AddTreeRoot(this, TOP_LEVEL_COMMAND_ID, "Dialogs", ICON_KEY);
			_guiController.OnZoomToFile += GUIController_OnZoomToFile;
            _guiController.OnGetScriptEditorControl += _guiController_OnGetScriptEditorControl;
            _agsEditor.PreCompileGame += _agsEditor_PreCompileGame;
            Factory.Events.GamePrepareUpgrade += Events_GamePrepareUpgrade;
            RePopulateTreeView();
        }

        private void _guiController_OnGetScriptEditorControl(GetScriptEditorControlEventArgs evArgs)
        {
            Dialog chosenItem = GetDialog(evArgs.ScriptFileName);
            if (chosenItem != null)
            {
                AddDocumentIfNeeded(evArgs.ShowEditor, chosenItem);

                evArgs.ScriptEditor = ((DialogEditor)_documents[chosenItem].Control).ScriptEditor;
            }
        }

        public override string ComponentID
        {
            get { return ComponentIDs.Dialogs; }
        }

        private void Events_GamePrepareUpgrade(UpgradeGameEventArgs args)
        {
            args.Tasks.Add(new UpgradeGameDialogsOpenFormat(ProjectDialogs.ConvertDialogsToIndividualFiles));
        }

        private Dialog AddNewDialog(Dialog newDialog, string baseScriptName)
        {
            if (!Directory.Exists(Dialog.DIALOG_FILES_DIRECTORY))
            {
                Directory.CreateDirectory(Dialog.DIALOG_FILES_DIRECTORY);
            }

            newDialog.ID = _agsEditor.CurrentGame.RootDialogFolder.GetAllItemsCount();
            newDialog.ScriptName = _agsEditor.GetFirstAvailableScriptName(baseScriptName);
            ProjectDialogs.SaveDialogToXml(newDialog);
            newDialog.Script.SaveToDisk(true);
            // NOTE: this assumes that Dialogs list always stays sorted and without gaps
            _agsEditor.CurrentGame.Dialogs.Add(newDialog);
            string newNodeID;
            if (_itemRightClicked != null)
                newNodeID = AddSingleItem(new DialogRef(newDialog), GetNodeIDForFolder(FindFolderThatContainsItem(GetRootFolder(), _itemRightClicked)));
            else
                newNodeID = AddSingleItem(new DialogRef(newDialog), _rightClickedID);
            _guiController.ProjectTree.SelectNode(this, newNodeID);
            ShowPaneForDialog(newDialog);
            return newDialog;
        }

        protected override void ItemCommandClick(string controlID)
        {
            if (controlID == COMMAND_NEW_ITEM)
            {
                Dialog newItem = new Dialog();
                AddNewDialog(newItem, "dDialog");
            }
            else if (controlID == COMMAND_DELETE_ITEM)
            {
                if (MessageBox.Show("Are you sure you want to delete this dialog? Doing so will break any scripts that refer to dialogs by their number.", "Confirm delete", MessageBoxButtons.YesNo, MessageBoxIcon.Question) == DialogResult.Yes)
                {
                    DeleteSingleItem(_itemRightClicked);
                }
            }
            else if (controlID == COMMAND_COPY_ITEM)
            {
                if (!_itemRightClicked.Dialog.Script.Modified)
                    _itemRightClicked.Dialog.Script.LoadFromDisk();
                ClipboardUtils.CopyToClipboard(_itemRightClicked.Dialog);
            }
            else if (controlID == COMMAND_PASTE_ITEM)
            {
                Dialog newItem = ClipboardUtils.PasteFromClipboard(typeof(Dialog)) as Dialog;
                if (newItem == null)
                    return;
                AddNewDialog(newItem, newItem.ScriptName);
            }
            else if (controlID == COMMAND_CHANGE_ID)
            {
                int oldNumber = _itemRightClicked.ID;
                int newNumber = Factory.GUIController.ShowChangeObjectIDDialog("Dialog", oldNumber, 0, _items.Count - 1);
                if (newNumber < 0)
                    return;

                // NOTE: remember we must swap items in both Dialogs and DialogRefs list!
                if (SafeSwapItemIDs(GetFlatList(), oldNumber, newNumber) &&
                    SafeSwapItemIDs(_agsEditor.CurrentGame.Dialogs, oldNumber, newNumber))
                {
                    ShowItemIDOrNameChanged(_itemRightClicked.Dialog, false);
                    MoveDialogFiles();
                }
            }
            else if (controlID == COMMAND_FIND_ALL_USAGES)
            {
                FindAllUsages findAllUsages = new FindAllUsages(null, null, null, _agsEditor);
                findAllUsages.Find(null, _itemRightClicked.ScriptName);
            }
            else if (controlID == COMMAND_GO_TO_DIALOG_NUMBER)
            {
                ShowGoToDialogDialog();
            }
            else if ((!controlID.StartsWith(NODE_ID_PREFIX_FOLDER)) &&
                     (controlID != TOP_LEVEL_COMMAND_ID))
            {
                ShowPaneForDialog(Convert.ToInt32(controlID.Substring(ITEM_COMMAND_PREFIX.Length)));
            }
        }

        private void ShowGoToDialogDialog()
        {
            IList<Types.Dialog> dialogs = Factory.AGSEditor.CurrentGame.Dialogs;
            if (dialogs.Count == 0) return;

            GoToNumberDialog goToDialogDialog = new GoToNumberDialog()
            {
                Text = "Go To Dialog",
                NodeTypeName = "Dialog",
                List = dialogs
                    .Select(d => Tuple.Create(d.ID, d.ScriptName))
                    .ToList()
            };
            if (goToDialogDialog.ShowDialog() != System.Windows.Forms.DialogResult.OK) return;

            int dialogNumber = goToDialogDialog.Number;
            Types.Dialog dialog = dialogs.Where(i => i.ID == dialogNumber).First();
            _guiController.ProjectTree.SelectNode(this, GetNodeID(dialog));
            ShowPaneForDialog(dialogNumber);
        }

        private void DeleteDialog(Dialog dialog)
        {
            Utilities.TryDeleteFile(dialog.DataFileName);
            Utilities.TryDeleteFile(dialog.Script.FileName);

            _agsEditor.CurrentGame.Dialogs.Remove(dialog);
            // Must shift all greater IDs down to fill the gap;
            // do this both for DialogRef and Dialog
            foreach (DialogRef item in _agsEditor.CurrentGame.RootDialogFolder.AllItemsFlat)
            {
                if (item.ID > dialog.ID)
                {
                    item.ID--; // this also adjusts linked Dialog's ID
                }
            }

            MoveDialogFiles();

            ContentDocument document;
            if (_documents.TryGetValue(dialog, out document))
            {
                _guiController.RemovePaneIfExists(document);
                _documents.Remove(dialog);
            }
        }

        protected override void DeleteResourcesUsedByItem(DialogRef item)
        {
            // Delete dialog and associated project files
            DeleteDialog(item.Dialog);
        }

        // Shows a dialog's new name or ID: the tree, and the open dialog panes' titles and property grid lists
        private void ShowItemIDOrNameChanged(Dialog item, bool name_only)
        {
            if (name_only)
                ChangeItemLabel(GetNodeID(item), GetNodeLabel(item));
            else
                RePopulateTreeView(GetNodeID(item)); // currently this is the only way to update tree item ids

            foreach (ContentDocument doc in _documents.Values)
            {
                var docItem = ((DialogEditor)doc.Control).ItemToEdit;
                doc.Name = docItem.WindowTitle;
                _guiController.SetPropertyGridObjectList(ConstructPropertyObjectList(docItem), doc, docItem);
            }
        }

        /// <summary>
        /// Makes the dialogs' files match their names and IDs after a change of IDs (ProjectDialogs.MoveFilesToCurrentNames);
        /// a move that fails has put every file back and is shown.
        /// </summary>
        private void MoveDialogFiles()
        {
            try
            {
                ProjectDialogs.MoveFilesToCurrentNames(_agsEditor.CurrentGame);
            }
            catch (AGSEditorException ex)
            {
                _guiController.ShowMessage(ex.Message, MessageBoxIcon.Warning);
            }
        }

        public override void PropertyChanged(string propertyName, object oldValue)
        {
            Dialog itemBeingEdited = ((DialogEditor)_guiController.ActivePane.Control).ItemToEdit;

            if (propertyName == "ScriptName")
            {
                // A name that EditRules.Check refuses was taken back before (GridEdits). The rule's follow-up: the
                // reference and the files moved; a move that fails has put every file back, and the old name goes
                // back too
                try
                {
                    EditRules.Applied(_agsEditor.CurrentGame, itemBeingEdited, "ScriptName", oldValue);
                }
                catch (AGSEditorException ex)
                {
                    itemBeingEdited.ScriptName = (string)oldValue;
                    _guiController.RefreshPropertyGrid();
                    _guiController.ShowMessage(ex.Message, MessageBoxIcon.Warning);
                }
                ShowItemIDOrNameChanged(itemBeingEdited, true);
            }
        }

        /// <summary>
        /// A command made or deleted an option of a dialog (its holder): the dialog's open pane shows its options again.
        /// </summary>
        public override void ListChangedByCommand(object holder, object item, bool removed)
        {
            ShowOptionsChanged(holder as Dialog);
            // A dialog that a command made or deleted (its files are the next save's): the tree; a removed one's pane
            // closed, as the editor's delete closes it; the IDs of others moved
            Dialog dialog = item as Dialog;
            if (dialog != null)
            {
                ContentDocument document;
                if (removed && _documents.TryGetValue(dialog, out document))
                {
                    _guiController.RemovePaneIfExists(document);
                    _documents.Remove(dialog);
                }
                ShowItemIDOrNameChanged(dialog, false);
            }
        }

        private void ShowOptionsChanged(Dialog dialog)
        {
            ContentDocument document;
            if (dialog != null && _documents.TryGetValue(dialog, out document))
            {
                ((DialogEditor)document.Control).OptionsChangedByCommand();
            }
        }

        /// <summary>
        /// An MCP server command renamed a dialog, or its undo named it back (EditRules.Applied moved its files): the
        /// tree, and the open dialog panes' titles and property grid lists. A change of an option: its dialog's pane.
        /// </summary>
        public override void PropertiesChangedByCommand(object target, IReadOnlyList<PropertyChange> changes, bool undone)
        {
            base.PropertiesChangedByCommand(target, changes, undone);
            DialogOption option = target as DialogOption;
            if (option != null)
            {
                ShowOptionsChanged(_agsEditor.CurrentGame.Dialogs.FirstOrDefault(d => d.Options.Contains(option)));
            }
            Dialog dialog = target as Dialog;
            if (dialog != null && HasChange(changes, "ScriptName"))
            {
                ShowItemIDOrNameChanged(dialog, true);
            }
        }

        protected override void AddNewItemCommandsToFolderContextMenu(string controlID, IList<MenuCommand> menu)
        {
            menu.Add(new MenuCommand(COMMAND_NEW_ITEM, "New Dialog", null));
            if (ClipboardUtils.IsAvailableOnClipboard(typeof(Dialog)))
                menu.Add(new MenuCommand(COMMAND_PASTE_ITEM, "Paste Dialog", null));
        }

        protected override void AddExtraCommandsToFolderContextMenu(string controlID, IList<MenuCommand> menu)
        {
            if (controlID == TOP_LEVEL_COMMAND_ID)
            {
                menu.Add(MenuCommand.Separator);
                MenuCommand goToCommand = new MenuCommand(COMMAND_GO_TO_DIALOG_NUMBER, "Go to Dialog...", Keys.Control | Keys.G);
                goToCommand.Enabled = Factory.AGSEditor.CurrentGame.Dialogs.Count > 0;
                menu.Add(goToCommand);
            }
        }

        public override IList<MenuCommand> GetContextMenu(string controlID)
        {
            IList<MenuCommand> menu = base.GetContextMenu(controlID);
            _itemRightClicked = null;
            if ((controlID.StartsWith(ITEM_COMMAND_PREFIX)) &&
                (!IsFolderNode(controlID)))            
            {
                int dialogID = Convert.ToInt32(controlID.Substring(ITEM_COMMAND_PREFIX.Length));
                _itemRightClicked = _agsEditor.CurrentGame.RootDialogFolder.FindDialogByID(dialogID, true);
                if (_itemRightClicked != null)
                {
                    menu.Add(new MenuCommand(COMMAND_CHANGE_ID, "Change dialog ID", null));
                    menu.Add(new MenuCommand(COMMAND_COPY_ITEM, "Copy dialog", null));
                    if (ClipboardUtils.IsAvailableOnClipboard(typeof(Dialog)))
                        menu.Add(new MenuCommand(COMMAND_PASTE_ITEM, "Paste dialog", null));
                    menu.Add(new MenuCommand(COMMAND_DELETE_ITEM, "Delete this dialog", null));
                    menu.Add(new MenuCommand(COMMAND_FIND_ALL_USAGES, "Find All Usages of " + _itemRightClicked.ScriptName, null));
                }
            }
            return menu;
        }

        private void _agsEditor_PreCompileGame(PreCompileGameEventArgs evArgs)
        {
            foreach (ContentDocument doc in _documents.Values)
            {
                ((DialogEditor)doc.Control).SaveChanges();
            }
        }

        public override void BeforeSaveGame()
        {
            foreach (ContentDocument doc in _documents.Values)
            {
                ((DialogEditor)doc.Control).SaveChanges();
            }
        }

        public override void CopyScriptPanesIntoScripts()
        {
            foreach (ContentDocument doc in _documents.Values)
            {
                ((DialogEditor)doc.Control).CopyTextIntoScriptIfModified();
            }
        }

        /// <summary>
        /// The text of a dialog's pane that is not in the dialog yet: a save puts it there and writes it.
        /// The dialogs themselves are compared with their files by the editor
        /// (ProjectDialogs.FindUnsavedChange).
        /// </summary>
        public override string FindUnsavedChange()
        {
            foreach (KeyValuePair<Dialog, ContentDocument> document in _documents)
            {
                if (!document.Value.Control.IsDisposed && ((DialogEditor)document.Value.Control).IsModified)
                {
                    return "The script of dialog " + document.Key.ScriptName + " has changes.";
                }
            }
            return null;
        }

        public override void RefreshDataFromGame()
        {
            foreach (ContentDocument doc in _documents.Values)
            {
                _guiController.RemovePaneIfExists(doc);
                doc.Dispose();
            }
            _documents.Clear();

            RePopulateTreeView();
        }

        private void AddDocumentIfNeeded(bool showEditor, Dialog chosenItem)
        {
            ContentDocument document;
            if (!_documents.TryGetValue(chosenItem, out document)
                || document.Control.IsDisposed)
            {
                DialogEditor dialogEditor = new DialogEditor(chosenItem, _agsEditor, ProjectDialogs.SaveDialogToXml);
                dialogEditor.DockingContainer = new DockingContainer(dialogEditor);
                document = new ContentDocument(dialogEditor, chosenItem.WindowTitle,
                    this, ICON_KEY, ConstructPropertyObjectList(chosenItem));
                _documents[chosenItem] = document;
                document.SelectedPropertyGridObject = chosenItem;
                document.MainMenu = dialogEditor.ExtraMenu;
            }
            if (showEditor)
            {
                document.TreeNodeID = GetNodeID(chosenItem);
                _guiController.AddOrShowPane(document);
            }
        }

        public override IList<string> GetManagedScriptElements()
        {
            return new string[] { "Dialog" };
        }

        public override bool ShowItemPaneByName(string name)
        {
            IList<Dialog> dialogs = _agsEditor.CurrentGame.Dialogs;
            foreach (Dialog d in dialogs)
            {
                if (d.ScriptName == name)
                {
                    _guiController.ProjectTree.SelectNode(this, GetNodeID(d));
                    ShowPaneForDialog(d);
                    return true;
                }
            }
            return false;
        }

        private DialogEditor ShowPaneForDialog(int dialogNumber)
		{
            DialogRef chosenItem = _agsEditor.CurrentGame.RootDialogFolder.FindDialogByID(dialogNumber, true);
            return ShowPaneForDialog(chosenItem.Dialog);
		}

        private DialogEditor ShowPaneForDialog(Dialog chosenItem)
        {
            if (File.Exists(chosenItem.Script.FileName))
            {
                if (!chosenItem.Script.Modified)
                    chosenItem.Script.LoadFromDisk();
            }
            else
            {
                // Recreate file if it does not exist for some reason
                // TODO: regenerate default script based on existing Dialog options
                chosenItem.Script.SaveToDisk(true);
            }

            AddDocumentIfNeeded(true, chosenItem);
            return (DialogEditor)_documents[chosenItem].Control;
        }

        private int GetDialogNumber(string name)
        {
            const string dialogPrefix = "Dialog ";
            if (name.StartsWith(dialogPrefix))
            {
                int num;
                return Int32.TryParse(name.Substring(dialogPrefix.Length), out num) ?
                    num : -1;
            }
            return -1;
        }

        private Dialog GetDialog(string name)
        {
            int dialogNumber = GetDialogNumber(name);
            if (dialogNumber < 0) return null;
            DialogRef dialogRef = _agsEditor.CurrentGame.RootDialogFolder.FindDialogByID(dialogNumber, true);
            return dialogRef?.Dialog;
        }

        private void RemoveExecutionPointFromAllScripts()
        {
            foreach (ContentDocument doc in _documents.Values)
            {
                ((DialogEditor)doc.Control).RemoveExecutionPointMarker();
            }
        }

        private void GUIController_OnZoomToFile(ZoomToFileEventArgs evArgs)
		{
            if (evArgs.IsDebugExecutionPoint)
            {
                RemoveExecutionPointFromAllScripts();
            }

            if (evArgs.Handled)
            {
                return; // operation has been completed by another handler
            }

            Dialog dialog = GetDialog(evArgs.FileName);
            if (dialog != null)
            {
                DialogEditor dialogEditor = ShowPaneForDialog(dialog);

                // has dialogEditor has already taken the area available?
                if (dialogEditor.Parent.ClientSize == dialogEditor.Size)
                {
                    // the Dialog Editor be already on screen!
                    dialogEditor.GoToScriptLine(evArgs);
                } 
                else
                {
                    // GoToScriptLine uses the size of scintilla control to calculate what lines are visibile and scroll accordingly
                    // since this is not the case, we will advance once the paint events happens, which is after layout adjustment
                    PaintEventHandler paintEvent = null;
                    paintEvent = (s, e1) =>
                    {
                        dialogEditor.GoToScriptLine(evArgs);
                        dialogEditor.Paint -= paintEvent;
                    };
                    dialogEditor.Paint += paintEvent;
                    dialogEditor.Invalidate();
                }
                evArgs.Result = ZoomToFileResult.Success;
            }
            else
            {
                evArgs.Result = ZoomToFileResult.ScriptNotFound;
            }
		}

        private string GetNodeID(Dialog item)
        {
            return ProjectTreeNodes.ID(item);
        }

        private string GetNodeLabel(Dialog item)
        {
            return ProjectTreeNodes.Label(item);
        }

        protected override ProjectTreeItem CreateTreeItemForItem(DialogRef item)
        {
            ProjectTreeItem treeItem = (ProjectTreeItem)_guiController.ProjectTree.AddTreeLeaf
                (this, GetNodeID(item.Dialog), GetNodeLabel(item.Dialog), "DialogIcon");
            return treeItem;
        }
        
        private Dictionary<string, object> ConstructPropertyObjectList(Dialog item)
        {
            Dictionary<string, object> list = new Dictionary<string, object>();
            list.Add(item.PropertyGridTitle, item);
            return list;
        }

        protected override bool CanFolderBeDeleted(DialogFolder folder)
        {
            return true;
        }

        protected override string GetFolderDeleteConfirmationText()
        {
            return "Are you sure you want to delete this folder and all its dialogs?" + Environment.NewLine + Environment.NewLine + "If any of the dialogs are referenced in code by their number it could cause crashes in the game.";
        }

        protected override DialogFolder GetRootFolder()
        {
            return _agsEditor.CurrentGame.RootDialogFolder;
        }

        protected override IList<DialogRef> GetFlatList()
        {
            return _agsEditor.CurrentGame.DialogFlatList;
        }

    }
}
