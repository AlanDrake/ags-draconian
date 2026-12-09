using AGS.Types;
using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Text;
using System.Windows.Forms;

namespace AGS.Controls
{
    public class BuildTargetUIEditor : StringListUIEditor
    {
        public BuildTargetUIEditor()
            : base()
        {
            editor.ItemCheck += editor_ItemCheck;
        }

        void editor_ItemCheck(object sender, ItemCheckEventArgs e)
        {
            CheckedListBox list = (sender as CheckedListBox);
            if (list == null) return;
            if ((list.Items[e.Index].ToString() == BuildTargetsInfo.DATAFILE_TARGET_NAME) &&
                (e.NewValue == CheckState.Unchecked))
            {
                e.NewValue = CheckState.Checked;
                MessageBox.Show("Data file cannot be deselected!", "Invalid selection", MessageBoxButtons.OK, MessageBoxIcon.Warning);
            }
        }

        public override object EditValue(ITypeDescriptorContext context, IServiceProvider provider, object value)
        {
            List<string> offered = new List<string>(BuildTargetsInfo.GetAvailableBuildTargetNames());
            List<string> chosen = new List<string>(base.EditValueHelper(context, provider, string.Format("{0}{1}{2}",
                BuildTargetsInfo.DATAFILE_TARGET_NAME, StringListUIEditor.Separators[0], value.ToString()), offered)
                .Split(StringListUIEditor.Separators, StringSplitOptions.RemoveEmptyEntries));
            // A selected target that this editor cannot build is not offered, and stays selected
            foreach (string name in value.ToString().Split(StringListUIEditor.Separators, StringSplitOptions.RemoveEmptyEntries))
            {
                if (!offered.Contains(name) && !chosen.Contains(name))
                {
                    chosen.Add(name);
                }
            }
            return string.Join(StringListUIEditor.Separators[0], chosen.ToArray());
        }
    }
}
