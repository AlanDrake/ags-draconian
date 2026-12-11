using AGS.Types;
using System;
using System.Collections;
using System.Collections.Generic;
using System.ComponentModel;
using System.Drawing;
using System.Data;
using System.Text;
using System.Windows.Forms;
using AGS.Controls;

namespace AGS.Editor
{
    public partial class TextParserEditor : EditorContentPanel
    {
        private const string MENU_ITEM_EDIT_WORD = "EditWord";
        private const string MENU_ITEM_ADD_SYNONYM = "AddSynonym";
        private const string MENU_ITEM_DELETE_WORD = "DeleteWord";
        private const string MENU_ITEM_ADD_WORD = "AddWord";
        private const string MENU_ITEM_FIND_WORD = "FindWord";
        private const int SUB_ITEM_INDEX_WORD_TEXT = 1;

        private TextParser _parser;

        public TextParserEditor(TextParser parser)
        {
            InitializeComponent();
            lvwWords.ListViewItemSorter = new TextParserWordComparer();
            _parser = parser;

            lvwWords.Sorting = SortOrder.Ascending;
            ShowWords();
        }

        // The model's path of the words, whose row makes, puts in and takes out a word (EntityPaths)
        private const string LIST_PATH = "TextParser";

        /// <summary>
        /// Lists the parser's words again, the selected one still selected: after a command changed them.
        /// </summary>
        public void ShowWords()
        {
            object selected = lvwWords.SelectedItems.Count > 0 ? lvwWords.SelectedItems[0].Tag : null;
            lvwWords.BeginUpdate();
            lvwWords.Items.Clear();
            foreach (TextParserWord word in _parser.Words)
            {
                ListViewItem item = lvwWords.Items.Add(CreateListItemFromWord(word));
                item.Selected = word == selected;
            }
            lvwWords.Sort();
            lvwWords.EndUpdate();
        }


        protected override string OnGetHelpKeyword()
        {
            return "Text Parser";
        }

        protected override void OnPropertyChanged(string propertyName, object oldValue)
        {
            if (lvwWords.SelectedItems.Count > 0)
            {
                UpdateListItemFromWordObject(lvwWords.SelectedItems[0]);
            }
        }

        private ListViewItem CreateListItemFromWord(TextParserWord word)
        {
            ListViewItem newItem = new ListViewItem(new string[] { word.WordGroup.ToString(), word.Word, word.Type.ToString() });
            newItem.Tag = word;
            return newItem;
        }

        private void UpdateListItemFromWordObject(ListViewItem listItem)
        {
            TextParserWord selectedWord = ((TextParserWord)listItem.Tag);
            listItem.SubItems[SUB_ITEM_INDEX_WORD_TEXT].Text = selectedWord.Word;
        }

        private void TextParserEditor_SizeChanged(object sender, EventArgs e)
        {
            if (this.ClientSize.Height > mainFrame.Top + 40)
            {
                mainFrame.Size = new Size(mainFrame.Width, this.ClientSize.Height - mainFrame.Top - 5);
                lvwWords.Size = new Size(lvwWords.Width, mainFrame.ClientSize.Height - lvwWords.Top - 10);
            }
        }

        private void EditSelectedWord()
        {
            Factory.GUIController.SelectPropertyByName("Word");
        }

        private void ContextMenuEventHandler(object sender, EventArgs e)
        {
            ToolStripMenuItem item = (ToolStripMenuItem)sender;
            TextParserWord selectedWord = null;
            if (lvwWords.SelectedItems.Count > 0)
            {
                selectedWord = ((TextParserWord)lvwWords.SelectedItems[0].Tag);
            }
            if (item.Name == MENU_ITEM_EDIT_WORD)
            {
                EditSelectedWord();
            }
            else if (item.Name == MENU_ITEM_ADD_SYNONYM)
            {
                AddNewWordToList(EntityPaths.NewSynonym(selectedWord));
            }
            else if (item.Name == MENU_ITEM_ADD_WORD)
            {
                AddNewWordToList((TextParserWord)EntityPaths.New(Factory.AGSEditor.CurrentGame, LIST_PATH, null));
            }
            else if (item.Name == MENU_ITEM_DELETE_WORD)
            {
                // The model's row refuses the last word of a group that the parser needs, which the menu leaves out
                string refusal = EntityPaths.RemoveRefusal(Factory.AGSEditor.CurrentGame, selectedWord);
                if (refusal != null)
                {
                    Factory.GUIController.ShowMessage(refusal, MessageBoxIcon.Warning);
                    return;
                }
                lvwWords.Items.RemoveAt(lvwWords.SelectedIndices[0]);
                EntityPaths.Remove(Factory.AGSEditor.CurrentGame, LIST_PATH, selectedWord);
            }
            else if (item.Name == MENU_ITEM_FIND_WORD)
            {
                string searchFor = TextEntryDialog.Show("Find word", "Type the word that you want to find into the list below.", "");
                if (searchFor != null)
                {
                    searchFor = searchFor.ToLower();
                    bool found = false;
                    foreach (ListViewItem listItem in lvwWords.Items)
                    {
                        if (listItem.SubItems[SUB_ITEM_INDEX_WORD_TEXT].Text.ToLower() == searchFor)
                        {
                            listItem.Selected = true;
                            listItem.EnsureVisible();
                            found = true;
                            break;
                        }
                    }
                    if (!found)
                    {
                        Factory.GUIController.ShowMessage("The word '" + searchFor + "' could not be found.", MessageBoxIcon.Information);
                    }
                }
            }
        }

        private void AddNewWordToList(TextParserWord word)
        {
            Game game = Factory.AGSEditor.CurrentGame;
            EntityPaths.Insert(game, LIST_PATH, word, EntityPaths.PlaceAtEnd(game, LIST_PATH, word, null));
            int addAtIndex = 0;
            if (lvwWords.SelectedIndices.Count > 0)
            {
                addAtIndex = lvwWords.SelectedIndices[0] + 1;
            }
            ListViewItem addedItem = lvwWords.Items.Insert(addAtIndex, CreateListItemFromWord(word));
            addedItem.Selected = true;
            addedItem.EnsureVisible();
            EditSelectedWord();
        }

        private void ShowContextMenu(Point menuPosition)
        {
            EventHandler onClick = new EventHandler(ContextMenuEventHandler);
            ContextMenuStrip menu = new ContextMenuStrip();
            if (lvwWords.SelectedItems.Count > 0)
            {
                int selectedWordGroup = Convert.ToInt32(lvwWords.SelectedItems[0].Text);
                menu.Items.Add(new ToolStripMenuItem("Edit word", null, onClick, MENU_ITEM_EDIT_WORD));
                menu.Items.Add(new ToolStripMenuItem("Add synonym", null, onClick, MENU_ITEM_ADD_SYNONYM));
                menu.Items.Add(new ToolStripSeparator());
                bool canDelete = true;
                if ((selectedWordGroup == TextParser.WORD_GROUP_ID_ANYWORD) ||
                    (selectedWordGroup == TextParser.WORD_GROUP_ID_IGNORE) ||
                    (selectedWordGroup == TextParser.WORD_GROUP_ID_REST_OF_LINE))
                {
                    if (_parser.CountWordsInWordGroup(selectedWordGroup) <= 1)
                    {
                        canDelete = false;
                    }
                }
                if (canDelete)
                {
                    menu.Items.Add(new ToolStripMenuItem("Delete word", null, onClick, MENU_ITEM_DELETE_WORD));
                    menu.Items.Add(new ToolStripSeparator());
                }
            }
            menu.Items.Add(new ToolStripMenuItem("Add new word", null, onClick, MENU_ITEM_ADD_WORD));
            menu.Items.Add(new ToolStripMenuItem("Find word...", null, onClick, MENU_ITEM_FIND_WORD));

            menu.Show(lvwWords, menuPosition);
        }

        private void LvwWords_ContextMenuTrigger(object sender, ListViewContextMenuEventArgs e)
        {
            ShowContextMenu(e.Position);
        }

        private void lvwWords_ItemActivate(object sender, EventArgs e)
        {
            if (lvwWords.SelectedItems.Count == 0)
                return;

            EditSelectedWord();
        }

        private void lvwWords_SelectedIndexChanged(object sender, EventArgs e)
        {
            TextParserWord selected = null;
            if (lvwWords.SelectedItems.Count > 0)
            {
                selected = ((TextParserWord)lvwWords.SelectedItems[0].Tag);
            }
            Factory.GUIController.SetPropertyGridObject(selected);
        }

        private class TextParserWordComparer : IComparer
        {
            public int Compare(object x, object y)
            {
                return ((TextParserWord)((ListViewItem)x).Tag).WordGroup - ((TextParserWord)((ListViewItem)y).Tag).WordGroup;
            }
        }

        private void LoadColorTheme(ColorTheme t)
        {
            t.ControlHelper(this, "text-parser-editor");
            t.GroupBoxHelper(mainFrame, "text-parser-editor/box");
            t.ListViewHelper(lvwWords, "text-parser-editor/list-view");
        }

        private void TextParserEditor_Load(object sender, EventArgs e)
        {
            if (!DesignMode)
            {
                Factory.GUIController.ColorThemes.Apply(LoadColorTheme);
            }
        }
    }
}
