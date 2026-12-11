namespace AGS.Editor
{
    public enum CustomPropertyDefChangeType
    {
        None,
        Add,
        Edit,
        Remove
    }

    public struct CustomPropertyDefChange
    {
        public CustomPropertyDefChangeType Type;
        public string OriginalName;
        public string NewName;

        public CustomPropertyDefChange(CustomPropertyDefChangeType type, string originalName, string newName)
        {
            Type = type;
            OriginalName = originalName;
            NewName = newName;
        }
    }
}
