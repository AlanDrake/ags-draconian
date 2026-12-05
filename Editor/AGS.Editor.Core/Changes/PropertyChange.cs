namespace AGS.Editor
{
    /// <summary>
    /// A property that a SetPropertiesCommand changes, with its value before and the value it writes.
    /// </summary>
    public sealed class PropertyChange
    {
        public PropertyChange(string name, object oldValue, object newValue)
        {
            Name = name;
            OldValue = oldValue;
            NewValue = newValue;
        }

        public string Name { get; }

        public object OldValue { get; }

        public object NewValue { get; }
    }
}
