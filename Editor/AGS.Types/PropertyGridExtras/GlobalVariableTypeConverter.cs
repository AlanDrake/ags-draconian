using System.Collections.Generic;
using System.ComponentModel;

namespace AGS.Types
{
    /// <summary>
    /// The types that a global variable may have (GlobalVariable.Type), by name, as the editor's list gives them.
    /// </summary>
    public class GlobalVariableTypeConverter : BaseListSelectTypeConverter<string, string>
    {
        private static Dictionary<string, string> _possibleValues = new Dictionary<string, string>();

        protected override Dictionary<string, string> GetValueList(ITypeDescriptorContext context)
        {
            return _possibleValues;
        }

        public static void SetTypeList(IEnumerable<string> types)
        {
            _possibleValues.Clear();
            foreach (string type in types)
            {
                _possibleValues.Add(type, type);
            }
        }
    }
}
