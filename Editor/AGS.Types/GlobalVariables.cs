using System;
using System.Collections.Generic;
using System.Text;
using System.Xml;

namespace AGS.Types
{
    /// <summary>
    /// The game's global variables, by name, in their order: the order of Game.agf, a new one at the end.
    /// </summary>
    public class GlobalVariables
    {
        private Dictionary<string, GlobalVariable> _variables = new Dictionary<string,GlobalVariable>();
        private List<GlobalVariable> _ordered = new List<GlobalVariable>();

        public GlobalVariables() { }

        public GlobalVariable this[string varName]
        {
            get
            {
                if (_variables.ContainsKey(varName))
                {
                    return _variables[varName];
                }
                return null;
            }
        }

        public void Add(GlobalVariable variable)
        {
            Insert(_ordered.Count, variable);
        }

        /// <summary>
        /// Puts the variable at the index of the order.
        /// </summary>
        public void Insert(int index, GlobalVariable variable)
        {
            _variables.Add(variable.Name, variable);
            _ordered.Insert(index, variable);
        }

        public void Remove(GlobalVariable variable)
        {
            _variables.Remove(variable.Name);
            _ordered.Remove(variable);
        }

        public int IndexOf(GlobalVariable variable)
        {
            return _ordered.IndexOf(variable);
        }

        public void VariableRenamed(GlobalVariable variable, string oldName)
        {
            _variables.Remove(oldName);
            _variables.Add(variable.Name, variable);
        }

        public IList<GlobalVariable> ToList()
        {
            return new List<GlobalVariable>(_ordered);
        }

        public GlobalVariables(XmlNode node)
        {
            foreach (XmlNode childNode in SerializeUtils.GetChildNodes(node, "Variables"))
            {
                Add(new GlobalVariable(childNode));
            }
        }

        public void ToXml(XmlTextWriter writer)
        {
            writer.WriteStartElement("Variables");
            foreach (GlobalVariable variable in _ordered)
            {
                variable.ToXml(writer);
            }
            writer.WriteEndElement();
        }
    }
}
