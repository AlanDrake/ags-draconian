using AGS.Types;
using System;
using System.Collections;
using System.Collections.Generic;
using System.ComponentModel;
using System.Drawing;
using System.Data;
using System.Text;
using System.Text.RegularExpressions;
using System.Windows.Forms;

namespace AGS.Editor
{
    public partial class GlobalVariablesEditor : EditorContentPanel
    {
        private const string MENU_ITEM_EDIT_WORD = "EditWord";
        private const string MENU_ITEM_ADD_SYNONYM = "AddSynonym";
        private const string MENU_ITEM_DELETE_WORD = "DeleteWord";
        private const string MENU_ITEM_ADD_WORD = "AddWord";
        private const string MENU_ITEM_FIND_WORD = "FindWord";
        private const int SUB_ITEM_INDEX_WORD_TEXT = 1;

        public delegate void GlobalVariableChangedHandler();
        public event GlobalVariableChangedHandler GlobalVariableChanged;

        // The model's path of the variables, whose row makes, puts in and takes out a variable (EntityPaths)
        private const string LIST_PATH = "GlobalVariables";

        private GlobalVariables _variables;
        private Game _game;

        public GlobalVariablesEditor(Game game)
        {
            InitializeComponent();
            _game = game;
            _variables = game.GlobalVariables;
            ShowVariables();
        }

        /// <summary>
        /// Lists the game's variables again, the selected one still selected: after a command changed them.
        /// </summary>
        public void ShowVariables()
        {
            object selected = lvwVars.SelectedItems.Count > 0 ? lvwVars.SelectedItems[0].Tag : null;
            lvwVars.BeginUpdate();
            lvwVars.Items.Clear();
            foreach (GlobalVariable variable in _variables.ToList())
            {
                ListViewItem item = lvwVars.Items.Add(CreateListItemFromVariable(variable));
                item.Selected = variable == selected;
            }
            lvwVars.Sort();
            lvwVars.EndUpdate();
        }

        public void SelectGlobalVariable(string variableName)
        {
            ListViewItem item = lvwVars.FindItemWithText(variableName);
            if (item == null)
            {
                Factory.GUIController.ShowMessage("Did not find " + variableName + "!", MessageBoxIcon.Exclamation);
                return;
            }
            lvwVars.FocusedItem = item;
            lvwVars.TopItem = item;
            item.Selected = true;
        }

        protected override string OnGetHelpKeyword()
        {
            return "Global variables";
        }
        
        protected override void OnPropertyChanged(string propertyName, object oldValue)
        {
            if (lvwVars.SelectedItems.Count > 0)
            {
                UpdateListItemFromVariableObject(lvwVars.SelectedItems[0]);
            }
        }

        private ListViewItem CreateListItemFromVariable(GlobalVariable variable)
        {
            ListViewItem newItem = new ListViewItem(new string[] { string.Empty, string.Empty, string.Empty });
            FillListItemFromVariable(newItem, variable);
            return newItem;
        }

        private void FillListItemFromVariable(ListViewItem item, GlobalVariable variable)
        {
            string varType;
            switch (variable.ArrayType)
            {
                case GlobalVariableArrayType.Array: varType = $"{variable.Type}[{variable.ArraySize}]"; break;
                case GlobalVariableArrayType.DynamicArray: varType = $"{variable.Type}[]"; break;
                default: varType = variable.Type; break;
            }

            item.SubItems[0].Text = variable.Name;
            item.SubItems[1].Text = varType;
            item.SubItems[2].Text = variable.DefaultValue;
            item.Tag = variable;
        }

        private void UpdateListItemFromVariableObject(ListViewItem listItem)
        {
            GlobalVariable selectedWord = ((GlobalVariable)listItem.Tag);
            //listItem.SubItems[SUB_ITEM_INDEX_WORD_TEXT].Text = selectedWord.Name;
        }

        private void OnGlobalVariableChanged()
        {
            if (GlobalVariableChanged != null)
            {
                GlobalVariableChanged();
            }
        }
        
        private void TextParserEditor_SizeChanged(object sender, EventArgs e)
        {
            if (this.ClientSize.Height > mainFrame.Top + 40)
            {
                mainFrame.Size = new Size(mainFrame.Width, this.ClientSize.Height - mainFrame.Top - 5);
                lvwVars.Size = new Size(lvwVars.Width, mainFrame.ClientSize.Height - lvwVars.Top - 10);
            }
        }

        private void ContextMenuEventHandler(object sender, EventArgs e)
        {
            ToolStripMenuItem item = (ToolStripMenuItem)sender;
            GlobalVariable selectedVariable = null;
            if (lvwVars.SelectedItems.Count > 0)
            {
                selectedVariable = ((GlobalVariable)lvwVars.SelectedItems[0].Tag);
            }
            if ((item.Name == MENU_ITEM_EDIT_WORD) && (selectedVariable != null))
            {
                EditSelectedVariable(selectedVariable);
            }
            else if ((item.Name == MENU_ITEM_FIND_WORD) && (selectedVariable != null))
            {
                FindSelectedVariable(selectedVariable);
            }
            else if (item.Name == MENU_ITEM_ADD_WORD)
            {
                // As the model's row makes it: the first free name, the first type
                var variable = (GlobalVariable)EntityPaths.New(_game, LIST_PATH, null);
                if (GlobalVariableDialog.Show(variable, _game) == DialogResult.OK)
                {
                    AddNewVariableToList(variable);
                }
            }
            else if (item.Name == MENU_ITEM_DELETE_WORD)
            {
                if (Factory.GUIController.ShowQuestion("Are you sure you want to remove the variable '" + selectedVariable.Name + "'? If you are using it in your scripts, your game will no longer compile.", MessageBoxIcon.Warning) == DialogResult.Yes)
                {
                    lvwVars.Items.RemoveAt(lvwVars.SelectedIndices[0]);
                    EntityPaths.Remove(_game, LIST_PATH, selectedVariable);
                    OnGlobalVariableChanged();
                }
            }
        }

        private void EditSelectedVariable(GlobalVariable variable)
        {
            string nameWas = variable.Name;
            if (GlobalVariableDialog.Show(variable, _game) == DialogResult.OK)
            {
                if (variable.Name != nameWas)
                {
                    _variables.VariableRenamed(variable, nameWas);
                }

                FillListItemFromVariable(lvwVars.SelectedItems[0], variable);
                OnGlobalVariableChanged();
            }
        }

        private void FindSelectedVariable(GlobalVariable variable)
        {
            TextProcessing.FindAllUsages findAllUsages = new TextProcessing.FindAllUsages(null,
                null, null, AGSEditor.Instance);
            findAllUsages.Find(null, variable.Name);
        }

        private void AddNewVariableToList(GlobalVariable variable)
        {
            EntityPaths.Insert(_game, LIST_PATH, variable, EntityPaths.PlaceAtEnd(_game, LIST_PATH, variable, null));
            int addAtIndex = 0;
            if (lvwVars.SelectedIndices.Count > 0)
            {
                addAtIndex = lvwVars.SelectedIndices[0] + 1;
            }
            ListViewItem addedItem = lvwVars.Items.Insert(addAtIndex, CreateListItemFromVariable(variable));
            addedItem.Selected = true;
            addedItem.EnsureVisible();
            OnGlobalVariableChanged();
        }

        private void ShowContextMenu(Point menuPosition)
        {
            EventHandler onClick = new EventHandler(ContextMenuEventHandler);
            ContextMenuStrip menu = new ContextMenuStrip();
            if (lvwVars.SelectedItems.Count > 0)
            {
                menu.Items.Add(new ToolStripMenuItem("Edit...", null, onClick, MENU_ITEM_EDIT_WORD));
                menu.Items.Add(new ToolStripMenuItem("Delete", null, onClick, MENU_ITEM_DELETE_WORD));
                menu.Items.Add(new ToolStripMenuItem("Find All Usages", null, onClick, MENU_ITEM_FIND_WORD));
                menu.Items.Add(new ToolStripSeparator());
            }
            menu.Items.Add(new ToolStripMenuItem("Add new variable...", null, onClick, MENU_ITEM_ADD_WORD));

            menu.Show(lvwVars, menuPosition);
        }

        private void LvwVars_ContextMenuTrigger(object sender, Controls.ListViewContextMenuEventArgs e)
        {
            ShowContextMenu(e.Position);
        }

        private void lvwVars_ItemActivate(object sender, EventArgs e)
        {
            if (lvwVars.SelectedItems.Count > 0)
            {
                EditSelectedVariable((GlobalVariable)lvwVars.SelectedItems[0].Tag);
            }
        }

        private void LoadColorTheme(ColorTheme t)
        {
            t.ControlHelper(this, "global-variables-editor");
            t.GroupBoxHelper(mainFrame, "global-variables-editor/box");
            t.ListViewHelper(lvwVars, "global-variables-editor/list");
        }

        private void GlobalVariablesEditor_Load(object sender, EventArgs e)
        {
            if (!DesignMode)
            {
                Factory.GUIController.ColorThemes.Apply(LoadColorTheme);
            }
        }
    }
}
