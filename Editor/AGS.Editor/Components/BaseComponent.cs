using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;
using AGS.Editor.Resources;
using AGS.Types;

namespace AGS.Editor.Components
{
    public abstract class BaseComponent : IEditorComponent
    {
        public abstract string ComponentID { get; }

        protected GUIController _guiController;
        protected AGSEditor _agsEditor;

        protected BaseComponent(GUIController guiController, AGSEditor agsEditor)
        {
            _guiController = guiController;
            _agsEditor = agsEditor;

            _guiController.RegisterIcon("FixedFolderIcon", ResourceManager.GetIcon("folder_locked.ico"));
        }

        public virtual void CommandClick(string controlID)
        {
        }

        public virtual IList<MenuCommand> GetContextMenu(string controlID)
        {
            return null;
        }

        public virtual void PropertyChanged(string propertyName, object oldValue)
        {
        }

        /// <summary>
        /// An MCP server command (SetPropertiesCommand) changed properties of the object, or its undo
        /// took them back (undone): the component shows the change as its PropertyChanged does after an
        /// edit in the grid. The checks and the model's follow-ups ran in the command (EditRules).
        /// </summary>
        public virtual void PropertiesChangedByCommand(object target, IReadOnlyList<PropertyChange> changes, bool undone)
        {
        }

        /// <summary>
        /// A command (ListChangeCommand, run by the MCP server or its undo and redo) put the item into the list that the
        /// holder holds (the game for a root list) or took it out (removed); the IDs of the others moved with it. The
        /// component shows it as after its own create or delete: its tree, its panes; the model is changed already.
        /// </summary>
        public virtual void ListChangedByCommand(object holder, object item, bool removed)
        {
        }

        /// <summary>
        /// Copies the text of the component's script panes into their scripts where a pane's text is
        /// modified, so that the scripts in memory are what the panes show: before an MCP server call
        /// compares the scripts with their files (EditorFrontEnd). Nothing is written, and the panes stay
        /// modified.
        /// </summary>
        public virtual void CopyScriptPanesIntoScripts()
        {
        }

        protected static bool HasChange(IReadOnlyList<PropertyChange> changes, string propertyName)
        {
            return changes.Any(c => c.Name == propertyName);
        }

        // The property's value before the command ran this time
        protected static object ValueBefore(PropertyChange change, bool undone)
        {
            return undone ? change.NewValue : change.OldValue;
        }

        public virtual void BeforeSaveGame()
        {
        }

        /// <summary>
        /// What a save would write for this component that is not written yet, as a short reason, or
        /// null; the game file's own bytes are compared by the editor (AGSEditor.FindUnsavedChange).
        /// Writes nothing to disk; may bring the game up to date in memory as BeforeSaveGame does.
        /// </summary>
        public virtual string FindUnsavedChange()
        {
            return null;
        }

        public virtual void RefreshDataFromGame()
        {
        }

        public virtual void GameSettingsChanged()
        {
        }

        public virtual void ToXml(System.Xml.XmlTextWriter writer)
        {
        }

        public virtual void FromXml(System.Xml.XmlNode node)
        {
        }

        public virtual void EditorShutdown()
        {
        }

        public virtual bool ShowItemPaneByName(string name)
        {
            return false;
        }

        public virtual IList<string> GetManagedScriptElements()
        {
            return new string[] {};
        }

        // TODO: we need a intermediate class of BaseComponent of ObjectType,
        // which could be a parent to both BaseComponentWithFolders and any
        // other specific Component that does not have folders (e.g. CursorsComponent).
        // When we have one: move the SafeSwapItemIDs (and any similar helpers) there.

        /// <summary>
        /// A helper method for Components, that swaps two game objects in the flat list,
        /// exchanging their IDs. If any of the two objects does not exist, but its index
        /// is valid (within List), then swaps the only existing object with empty slot.
        /// If at least one of the indexes is invalid (outside of List's contents), then fails.
        /// If neither objects exist, then fails.
        /// Returns whether the swap (or ID reassignment) was successful.
        /// </summary>
        protected bool SafeSwapItemIDs<TItem>(IList<TItem> items, int index1, int index2)
            where TItem : IHasID
        {
            var item1 = items.FirstOrDefault((TItem item) => { return item != null && item.ID == index1; });
            var item2 = items.FirstOrDefault((TItem item) => { return item != null && item.ID == index2; });
            if (item1 == null && item2 == null)
                return false; // nothing to swap

            // Swap positions first, reassign IDs only if successful;
            // note that this may swap a single existing object with null.
            if (!items.Swap(index1, index2))
                return false;
            if (item1 != null)
                item1.ID = index2;
            if (item2 != null)
                item2.ID = index1;
            return true;
        }
    }
}
