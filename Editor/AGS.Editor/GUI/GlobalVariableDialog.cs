using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Data;
using System.Drawing;
using System.Text;
using System.Text.RegularExpressions;
using System.Windows.Forms;
using AGS.Types;

namespace AGS.Editor
{
    public partial class GlobalVariableDialog : Form
    {
        private GlobalVariable _variable;
        private Game _game;

        public GlobalVariableDialog(GlobalVariable variable, Game game)
        {
            InitializeComponent();
            _variable = variable;
            _game = game;
            PopulateTypeList();
            txtName.Text = variable.Name ?? string.Empty;
            txtDefaultValue.Text = variable.DefaultValue ?? string.Empty;

            foreach (GlobalVariableType varType in cmbType.Items)
            {
                if (varType.TypeName == variable.Type)
                {
                    cmbType.SelectedItem = varType;
                    break;
                }
            }

            cmbArray.SelectedIndex = (int)variable.ArrayType;
            udArraySize.Value = MathExtra.Clamp(variable.ArraySize, 1, Int32.MaxValue);

            Utilities.CheckLabelWidthsOnForm(this);
        }

        // The model's list of types (GlobalVariableTypes)
        private void PopulateTypeList()
        {
            cmbType.Items.Clear();
            foreach (string type in GlobalVariableTypes.Names)
            {
                cmbType.Items.Add(new GlobalVariableType(type));
            }
            cmbType.SelectedIndex = 0;
        }

        public static DialogResult Show(GlobalVariable variable, Game game)
        {
            GlobalVariableDialog dialog = new GlobalVariableDialog(variable, game);
            DialogResult result = dialog.ShowDialog();
            dialog.Dispose();
            return result;
        }

        // The checks of the model's rules (EditRules, GlobalVariableTypes), which a set of the variable's properties runs too
        private void btnOK_Click(object sender, EventArgs e)
        {
            string defaultValueRefusal = GlobalVariableTypes.DefaultValueRefusal(cmbType.SelectedItem.ToString(), txtDefaultValue.Text);
            string nameRefusal = EditRules.GlobalVariableNameRefusal(_game, _variable, txtName.Text);
            if (defaultValueRefusal != null)
            {
                MessageBox.Show(defaultValueRefusal, "Invalid default value", MessageBoxButtons.OK, MessageBoxIcon.Warning);
            }
            else if (nameRefusal != null)
            {
                MessageBox.Show(nameRefusal, "Invalid variable name", MessageBoxButtons.OK, MessageBoxIcon.Warning);
            }
            else
            {
                _variable.Name = txtName.Text;
                _variable.DefaultValue = txtDefaultValue.Text;
                _variable.Type = cmbType.SelectedItem.ToString();
                _variable.ArrayType = (GlobalVariableArrayType)cmbArray.SelectedIndex;
                _variable.ArraySize = _variable.ArrayType == GlobalVariableArrayType.Array ? (int)udArraySize.Value : 0;
                this.DialogResult = DialogResult.OK;
                this.Close();
            }
        }

        private void cmbType_SelectedIndexChanged(object sender, EventArgs e)
        {
            bool defaultValid = GlobalVariableTypes.HasDefaultValue(cmbType.SelectedItem.ToString());
            txtDefaultValue.Enabled = defaultValid;
            if (!defaultValid)
            {
                txtDefaultValue.Text = string.Empty;
            }
        }

        private void cmbArray_SelectedIndexChanged(object sender, EventArgs e)
        {
            GlobalVariableArrayType arrType = (GlobalVariableArrayType)cmbArray.SelectedIndex;
            if (arrType == GlobalVariableArrayType.None)
            {
                label5.Enabled = false;
                udArraySize.Enabled = false;
                txtDefaultValue.Enabled = GlobalVariableTypes.HasDefaultValue(cmbType.SelectedItem.ToString());
            }
            else
            {
                label5.Enabled = arrType == GlobalVariableArrayType.Array;
                udArraySize.Enabled = arrType == GlobalVariableArrayType.Array;
                // TODO: maybe support array initialization? although it's not convenient to do with a single textbox
                txtDefaultValue.Enabled = false;
                txtDefaultValue.Text = string.Empty;
            }
        }

        private class GlobalVariableType
        {
            public string TypeName;

            public GlobalVariableType(string typeName)
            {
                this.TypeName = typeName;
            }

            public override string ToString()
            {
                return TypeName;
            }
        }
    }
}