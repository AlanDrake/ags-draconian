using AGS.Types;
using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Drawing;
using System.Drawing.Design;
using System.Reflection;
using System.Text;
using System.Windows.Forms;
using System.Windows.Forms.Design;

namespace AGS.Controls
{
    public class ScriptFunctionUIEditor : UITypeEditor
    {
        public delegate void OpenScriptFunctionHandler(OpenScriptFunctionArgs args);
        public static OpenScriptFunctionHandler OpenScriptFunction;
        public delegate bool CreateScriptFunctionHandler(CreateScriptFunctionArgs args);
        public static CreateScriptFunctionHandler CreateScriptFunction;

        public ScriptFunctionUIEditor()
        {
        }

        public override UITypeEditorEditStyle GetEditStyle(ITypeDescriptorContext context)
        {
            return UITypeEditorEditStyle.Modal;
        }

        public override object EditValue(ITypeDescriptorContext context, IServiceProvider provider, object value)
        {
            // The handler's default name and its script: the rule the build's links follow too
            string itemName = GameObjectEvents.HandlerPrefix(context.Instance);
            string scriptModule = GameObjectEvents.HandlerScriptFile(context.Instance);

            ScriptFunctionAttribute scriptFunctionAttribute = ((ScriptFunctionAttribute)context.PropertyDescriptor.Attributes[typeof(ScriptFunctionAttribute)]);

			return CreateOrOpenScriptFunction((string)value, itemName, context.PropertyDescriptor.Name, scriptFunctionAttribute, scriptModule);
        }

        // itemName and scriptModule: GameObjectEvents.HandlerPrefix and HandlerScriptFile of the object
		public static string CreateOrOpenScriptFunction(string stringValue, string itemName, string eventName, ScriptFunctionAttribute scriptFunctionAttribute, string scriptModule)
		{
            if (string.IsNullOrEmpty(stringValue))
            {
                if (string.IsNullOrEmpty(itemName))
                {
                    MessageBox.Show("You must give this object a name before creating scripts for it. Set the Name property on the main properties page.", "Name needed", MessageBoxButtons.OK, MessageBoxIcon.Warning);
                    return stringValue;
                }

                if (CreateScriptFunction != null)
                {
                    string suffix = eventName, parameters = string.Empty;
                    if (scriptFunctionAttribute != null)
                    {
                        suffix = scriptFunctionAttribute.Suffix;
                        parameters = scriptFunctionAttribute.Parameters;
                    }
                    string newStringValue = GameObjectEvents.DefaultHandlerName(itemName, suffix);
                    if (CreateScriptFunction.Invoke(new CreateScriptFunctionArgs(scriptModule, newStringValue, parameters)))
                    {
                        stringValue = newStringValue;
                    }
                    else
                    {
                        return stringValue;
                    }
                }
            }

            OpenScriptFunction?.Invoke(new OpenScriptFunctionArgs(scriptModule, stringValue, scriptFunctionAttribute.Parameters, true));
            return stringValue;
		}
    }
}
