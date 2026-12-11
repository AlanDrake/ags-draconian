using System;
using System.Collections.Generic;
using System.Drawing;
using System.Text;
using System.Windows.Forms;
using System.Xml;
using AGS.Types;

namespace AGS.Editor.Components
{
    class CursorsComponent : BaseComponent
    {
        private const string TOP_LEVEL_COMMAND_ID = "Cursors";
        private const string COMMAND_NEW_ITEM = "NewCursor";
        private const string COMMAND_DELETE_ITEM = "DeleteCursor";
        private const string COMMAND_COPY_ITEM = "CopyCursor";
        private const string COMMAND_PASTE_ITEM = "PasteCursor";
        private const string ICON_KEY = "CursorsIcon";

        private Dictionary<MouseCursor, ContentDocument> _documents;
        private MouseCursor _itemRightClicked = null;

        public CursorsComponent(GUIController guiController, AGSEditor agsEditor)
            : base(guiController, agsEditor)
        {
            _documents = new Dictionary<MouseCursor, ContentDocument>();
            _guiController.RegisterIcon(ICON_KEY, Resources.ResourceManager.GetIcon("cursor.ico"));
            _guiController.RegisterIcon("CursorIcon", Resources.ResourceManager.GetIcon("cursor-item.ico"));
            _guiController.ProjectTree.AddTreeRoot(this, TOP_LEVEL_COMMAND_ID, "Mouse cursors", ICON_KEY);
            RePopulateTreeView();
        }

        public override string ComponentID
        {
            get { return ComponentIDs.Cursors; }
        }

        // Puts the cursor that the model's row made (EntityPaths.New, AsNewCursor) at the end of the list: the counter of
        // the event UIDs and the interaction schema follow it
        private MouseCursor AddNewCursor(MouseCursor newItem)
        {
            Game game = _agsEditor.CurrentGame;
            EntityPaths.Insert(game, TOP_LEVEL_COMMAND_ID, newItem, EntityPaths.PlaceAtEnd(game, TOP_LEVEL_COMMAND_ID, newItem, null));
            _guiController.ProjectTree.StartFromNode(this, TOP_LEVEL_COMMAND_ID);
            _guiController.ProjectTree.AddTreeLeaf(this, GetNodeID(newItem), GetNodeLabel(newItem), "CursorIcon");
            _guiController.ProjectTree.SelectNode(this, GetNodeID(newItem));
            ShowOrAddPane(newItem);
            return newItem;
        }

        public override void CommandClick(string controlID)
        {
            if (controlID == COMMAND_NEW_ITEM)
            {
                AddNewCursor((MouseCursor)EntityPaths.New(_agsEditor.CurrentGame, TOP_LEVEL_COMMAND_ID, null));
            }
            else if (controlID == COMMAND_DELETE_ITEM)
            {
                string refusal = EntityPaths.RemoveRefusal(_agsEditor.CurrentGame, _itemRightClicked);
                if (refusal != null)
                {
                    _guiController.ShowMessage(refusal, MessageBoxIconType.Warning);
                }
                else if (MessageBox.Show("Are you sure you want to delete this cursor? Doing so will break any scripts that refer to cursors by their number.", "Confirm delete", MessageBoxButtons.YesNo, MessageBoxIcon.Question) == DialogResult.Yes)
                {
                    RemovePane(_itemRightClicked);
                    // The cursors above it move down, the interaction schema follows
                    EntityPaths.Remove(_agsEditor.CurrentGame, TOP_LEVEL_COMMAND_ID, _itemRightClicked);
                    RePopulateTreeView();
                }
            }
            else if (controlID == COMMAND_COPY_ITEM)
            {
                ClipboardUtils.CopyToClipboard(_itemRightClicked);
            }
            else if (controlID == COMMAND_PASTE_ITEM)
            {
                MouseCursor newItem = ClipboardUtils.PasteFromClipboard(typeof(MouseCursor)) as MouseCursor;
                if (newItem == null)
                    return;
                AddNewCursor(EntityPaths.AsNewCursor(_agsEditor.CurrentGame, newItem));
            }
            else if (controlID != TOP_LEVEL_COMMAND_ID)
            {
                MouseCursor chosenCursor = _agsEditor.CurrentGame.Cursors[Convert.ToInt32(controlID.Substring(3))];
				ShowOrAddPane(chosenCursor);
			}
        }

		private void ShowOrAddPane(MouseCursor chosenCursor)
		{
            ContentDocument document;
			if (!_documents.TryGetValue(chosenCursor, out document)
                || document.Control.IsDisposed)
			{
                document = new ContentDocument(new CursorEditor(chosenCursor),
                    chosenCursor.WindowTitle, this, ICON_KEY, 
                    ConstructPropertyObjectList(chosenCursor));
                
                _documents[chosenCursor] = document;
                document.SelectedPropertyGridObject = chosenCursor;
			}
            document.TreeNodeID = GetNodeID(chosenCursor);
            _guiController.AddOrShowPane(document);
		}

        public override IList<string> GetManagedScriptElements()
        {
            return new string[] { "CursorMode" };
        }

        public override bool ShowItemPaneByName(string name)
        {
            foreach (MouseCursor mc in _agsEditor.CurrentGame.Cursors)
            {
                if (mc.ScriptID == name)
                {
                    MouseCursor chosenCursor = mc;
                    _guiController.ProjectTree.SelectNode(this, GetNodeID(chosenCursor));
                    ShowOrAddPane(chosenCursor);
                    return true;
                }
            }
            return false;
        }

        private void RemovePane(MouseCursor cursor)
        {
            if (_documents.ContainsKey(cursor))
            {
                _guiController.RemovePaneIfExists(_documents[cursor]);
                _documents.Remove(cursor);
            }
        }

        public override void ListChangedByCommand(object holder, object item, bool removed)
        {
            MouseCursor cursor = item as MouseCursor;
            if (cursor == null)
            {
                return;
            }
            if (removed)
            {
                RemovePane(cursor);
            }
            // The others' IDs moved with it, and the titles of their panes
            RePopulateTreeView();
            foreach (ContentDocument doc in _documents.Values)
            {
                doc.Name = ((CursorEditor)doc.Control).ItemToEdit.WindowTitle;
            }
        }

        public override void PropertiesChangedByCommand(object target, IReadOnlyList<PropertyChange> changes, bool undone)
        {
            if (target is MouseCursor && HasChange(changes, "Name"))
            {
                RePopulateTreeView();
                foreach (ContentDocument doc in _documents.Values)
                {
                    doc.Name = ((CursorEditor)doc.Control).ItemToEdit.WindowTitle;
                }
            }
        }

        public override void PropertyChanged(string propertyName, object oldValue)
        {
            if (propertyName == "Name")
            {
                RePopulateTreeView();

                foreach (ContentDocument doc in _documents.Values)
                {
                    doc.Name = ((CursorEditor)doc.Control).ItemToEdit.WindowTitle;
                }
            }

            // TODO: if we had a reference to the current object (why we dont have one in PropertyChanged??),
            // then we could also check the current state of CreateEvent property and optimize following a bit.
            if (propertyName == "CreateEvent" ||
                (propertyName == "Name" || propertyName == "EventLabel" || propertyName == "EventFunctionName"))
            {
                MouseCursor cursor = ((CursorEditor)_guiController.ActivePane.Control).ItemToEdit;
                EditRules.Applied(_agsEditor.CurrentGame, cursor, propertyName, oldValue);
            }
        }

        public override IList<MenuCommand> GetContextMenu(string controlID)
        {
            IList<MenuCommand> menu = new List<MenuCommand>();
            _itemRightClicked = null;
            if (controlID == TOP_LEVEL_COMMAND_ID)
            {
                menu.Add(new MenuCommand(COMMAND_NEW_ITEM, "New Cursor", null));
                if (ClipboardUtils.IsAvailableOnClipboard(typeof(MouseCursor)))
                    menu.Add(new MenuCommand(COMMAND_PASTE_ITEM, "Paste Cursor", null));
            }
            else
            {
                int cursorID = Convert.ToInt32(controlID.Substring(3));
                _itemRightClicked = _agsEditor.CurrentGame.Cursors.GetByIndexOrDefault(cursorID, null);
                if (_itemRightClicked != null)
                {
                    menu.Add(new MenuCommand(COMMAND_COPY_ITEM, "Copy cursor", null));
                    if (ClipboardUtils.IsAvailableOnClipboard(typeof(MouseCursor)))
                        menu.Add(new MenuCommand(COMMAND_PASTE_ITEM, "Paste cursor", null));
                    menu.Add(new MenuCommand(COMMAND_DELETE_ITEM, "Delete this cursor", null));
                    if (cursorID < EntityPaths.BUILT_IN_CURSORS)
                    {
                        // can't delete built-in cursors
                        menu[menu.Count - 1].Enabled = false;
                    }
                }
            }
            return menu;
        }

        public override void BeforeSaveGame()
        {
            foreach (ContentDocument doc in _documents.Values)
            {
                ((CursorEditor)doc.Control).SaveData();
            }
        }

        public override void RefreshDataFromGame()
        {
            SyncCursorsWithInteractionSchema();

            foreach (ContentDocument doc in _documents.Values)
            {
                _guiController.RemovePaneIfExists(doc);
                doc.Dispose();
            }
            _documents.Clear();

            RePopulateTreeView();
        }

        private string GetNodeID(MouseCursor item)
        {
            return ProjectTreeNodes.ID(item);
        }

        private string GetNodeLabel(MouseCursor item)
        {
            return ProjectTreeNodes.Label(item);
        }

        private void RePopulateTreeView()
        {
            _guiController.ProjectTree.RemoveAllChildNodes(this, TOP_LEVEL_COMMAND_ID);
            _guiController.ProjectTree.StartFromNode(this, TOP_LEVEL_COMMAND_ID);
            foreach (MouseCursor item in _agsEditor.CurrentGame.Cursors)
            {
                _guiController.ProjectTree.AddTreeLeaf(this, GetNodeID(item), GetNodeLabel(item), "CursorIcon");
            }

            if (_documents.ContainsValue(_guiController.ActivePane))
            {
                CursorEditor editor = (CursorEditor)_guiController.ActivePane.Control;
                _guiController.ProjectTree.SelectNode(this, GetNodeID(editor.ItemToEdit));
            }
            else if (_agsEditor.CurrentGame.Cursors.Count > 0)
            {
                _guiController.ProjectTree.SelectNode(this, "Cur0");
            }
        }

        private Dictionary<string, object> ConstructPropertyObjectList(MouseCursor cursor)
        {
            Dictionary<string, object> list = new Dictionary<string, object>();
            list.Add(cursor.PropertyGridTitle, cursor);
            return list;
        }

        private void SyncCursorsWithInteractionSchema()
        {
            var cursors = _agsEditor.CurrentGame.Cursors;
            var schema = InteractionSchema.Instance;
            EditRules.SyncCursorsWithInteractionSchema(cursors, schema);
        }
    }
}
