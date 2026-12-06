using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Reflection;
using System.Text;

namespace AGS.Types
{
    /// <summary>
    /// InteractionEventPropertyDescriptor defines a programmatically generated property
    /// associated with a certain Interactions event element.
    /// This descriptor "tricks" its user (such as PropertyGrid) in thinking that the
    /// property belongs to another type. This type must be passed to class constructor as "component".
    /// This allows to have this event pseudo-property displayed for a type like e.g. Character,
    /// while values are read and written not in Character type directly, but in its
    /// child Interactions member.
    /// </summary>
    public class InteractionEventPropertyDescriptor : PropertyDescriptor
    {
        private Type _componentType;
        private string _eventUID;

        public InteractionEventPropertyDescriptor(object component, string eventUID,
            string eventName, string displayName, string category, string functionSuffix, string parameterList)
            :
            base(eventName, new Attribute[]{new DisplayNameAttribute(displayName),
                new EditorAttribute(EditorTypeNames.ScriptFunctionUIEditor, EditorTypeNames.UITypeEditor),
                new CategoryAttribute(category),
                new DefaultValueAttribute(string.Empty),
                new ScriptFunctionAttribute(functionSuffix, parameterList)})
        {
            _componentType = component.GetType();
            _eventUID = eventUID;
        }

        public override bool CanResetValue(object component)
        {
            return false;
        }

        public override Type ComponentType
        {
            get { return _componentType; }
        }

        /// <summary>
        /// The UID of the interaction schema's event (InteractionEvent.UID), by which the entry is written.
        /// </summary>
        public string EventUID
        {
            get { return _eventUID; }
        }

        public override object GetValue(object component)
        {
            PropertyInfo interactionsProperty = component.GetType().GetProperty("Interactions");
            Interactions interactions = (Interactions)interactionsProperty.GetValue(component, null);
            string value = null;
            interactions.ScriptFunctionNames.TryGetValue(_eventUID, out value);
            return value;
        }

        public override bool IsReadOnly
        {
            get { return false; }
        }

        public override Type PropertyType
        {
            get { return typeof(string); }
        }

        public override void ResetValue(object component)
        {
            throw new Exception("The method or operation is not implemented.");
        }

        /// <summary>
        /// Writes the event's entry, found by the event's UID: null or the empty text (a cleared cell) takes
        /// the entry away, as a project that is loaded has no empty entry (FromXml drops one); the grid,
        /// GameObjectEvents.SetFunction and the MCP server's set write here.
        /// </summary>
        public override void SetValue(object component, object value)
        {
            PropertyInfo interactionsProperty = component.GetType().GetProperty("Interactions");
            Interactions interactions = (Interactions)interactionsProperty.GetValue(component, null);
            string function = value != null ? value.ToString() : null;
            if (string.IsNullOrEmpty(function))
                interactions.ScriptFunctionNames.Remove(_eventUID);
            else
                interactions.ScriptFunctionNames[_eventUID] = function;
        }

        public override bool ShouldSerializeValue(object component)
        {
            return false;
        }
    }

}
