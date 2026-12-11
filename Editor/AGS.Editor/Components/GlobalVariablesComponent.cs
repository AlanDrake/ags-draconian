using System;
using System.Collections.Generic;
using System.Drawing;
using System.Windows.Forms;
using System.Xml;
using AGS.Types;

namespace AGS.Editor.Components
{
    class GlobalVariablesComponent : BaseComponent, IGlobalVariablesController
    {
        private const string TOP_LEVEL_COMMAND_ID = "GlobalVariables";
        private const string ICON_KEY = "GlobalVarsIcon";
        
        private GlobalVariablesEditor _editor;
        private ContentDocument _document;

        public GlobalVariablesComponent(GUIController guiController, AGSEditor agsEditor)
            : base(guiController, agsEditor)
        {
            RecreateDocument();
            _guiController.RegisterIcon(ICON_KEY, Resources.ResourceManager.GetIcon("globalvars.ico"));
            _guiController.ProjectTree.AddTreeRoot(this, TOP_LEVEL_COMMAND_ID, "Global variables", ICON_KEY);
            _agsEditor.GetScriptHeaderList += _agsEditor_GetScriptHeaderList;
        }

        public void SelectGlobalVariable(string variableName)
        {
            ShowGlobalVariablesPane(TOP_LEVEL_COMMAND_ID);
            _editor.SelectGlobalVariable(variableName);
        }

        private void _agsEditor_GetScriptHeaderList(GetScriptHeaderListEventArgs evArgs)
        {
            Script header = GeneratedHeaders.GlobalVariablesHeader(_agsEditor.CurrentGame.GlobalVariables.ToList());
            if (header != null)
            {
                evArgs.ScriptHeaders.Add(header);
            }
        }

        private void RecreateDocument()
        {
            if (_document != null)
            {
                _document.Dispose();
            }
            _editor = new GlobalVariablesEditor(_agsEditor.CurrentGame);
            _document = new ContentDocument(_editor, "Global Variables", this, ICON_KEY);
        }

        public override string ComponentID
        {
            get { return ComponentIDs.GlobalVariables; }
        }

        public override void CommandClick(string controlID)
        {
            ShowGlobalVariablesPane(controlID);
		}

        private void ShowGlobalVariablesPane(string controlID)
        {
            if (_document.Control.IsDisposed)
            {
                RecreateDocument();
            }
            _document.TreeNodeID = controlID;
            _guiController.AddOrShowPane(_document);
        }

        public override void ListChangedByCommand(object holder, object item, bool removed)
        {
            if (item is GlobalVariable && !_editor.IsDisposed)
            {
                _editor.ShowVariables();
            }
        }

        public override void PropertiesChangedByCommand(object target, IReadOnlyList<PropertyChange> changes, bool undone)
        {
            if (target is GlobalVariable && !_editor.IsDisposed)
            {
                _editor.ShowVariables();
            }
        }

        public override void RefreshDataFromGame()
        {
            _guiController.RemovePaneIfExists(_document);
            RecreateDocument();
        }

    }
}
