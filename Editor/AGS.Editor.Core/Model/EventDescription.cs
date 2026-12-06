namespace AGS.Editor
{
    /// <summary>
    /// What an event of an object needs of its handler (PropertyAccess.Describe): the parameters of the
    /// function, its default name (GameObjectEvents.DefaultHandlerName; null for an object without a
    /// name) and the script file it is in (GameObjectEvents.HandlerScriptFile).
    /// </summary>
    public sealed class EventDescription
    {
        public EventDescription(string parameters, string defaultName, string scriptFile)
        {
            Parameters = parameters;
            DefaultName = defaultName;
            ScriptFile = scriptFile;
        }

        public string Parameters { get; }

        public string DefaultName { get; }

        public string ScriptFile { get; }

        /// <summary>
        /// The first line of the function that the editor's Events tab creates for the event
        /// (ScriptGeneration.InsertFunction): "function cEgo_Look(Character *theCharacter, CursorMode mode)";
        /// null without a default name.
        /// </summary>
        public string Signature
        {
            get { return DefaultName != null ? "function " + DefaultName + "(" + Parameters + ")" : null; }
        }
    }
}
