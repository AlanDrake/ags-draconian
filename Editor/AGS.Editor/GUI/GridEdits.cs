using AGS.Types;
using System.ComponentModel;
using System.Windows.Forms;

namespace AGS.Editor
{
    /// <summary>
    /// The property grid's side of the model's rules (EditRules.Check), which a set of the MCP server
    /// checks before it writes: the grid has written the value into the objects it shows when its
    /// PropertyValueChanged comes, so a value that a rule refuses is written back to the old one there,
    /// before any component hears of the change.
    /// </summary>
    public static class GridEdits
    {
        /// <summary>
        /// Checks the value that the grid wrote into the property of each target (the grid's selected
        /// objects); when a rule refuses it, writes the old value back into every target and returns the
        /// refusal, else returns null. A part of an expanded property is not checked: no rule names one.
        /// With several objects whose values differed, the grid gives no old value, and the value stays.
        /// </summary>
        public static string TakeBackRefused(Game game, object[] targets, GridItem item, object oldValue)
        {
            PropertyDescriptor descriptor = item != null ? item.PropertyDescriptor : null;
            if (game == null || targets == null || descriptor == null ||
                (item.Parent != null && item.Parent.GridItemType == GridItemType.Property))
            {
                return null;
            }
            foreach (object target in targets)
            {
                PropertyDescriptor own = TypeDescriptor.GetProperties(target)[descriptor.Name];
                string message = own != null ? EditRules.Check(game, target, descriptor.Name, own.GetValue(target)) : null;
                if (message == null)
                {
                    continue;
                }
                if (oldValue != null)
                {
                    foreach (object written in targets)
                    {
                        PropertyDescriptor writtenProperty = TypeDescriptor.GetProperties(written)[descriptor.Name];
                        if (writtenProperty != null)
                        {
                            writtenProperty.SetValue(written, oldValue);
                        }
                    }
                }
                return message;
            }
            return null;
        }
    }
}
