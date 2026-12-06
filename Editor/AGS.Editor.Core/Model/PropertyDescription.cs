using System.Collections.Generic;

namespace AGS.Editor
{
    /// <summary>
    /// A property of an object as the property grid shows it, or would show it in another state of the
    /// object (PropertyAccess.Describe).
    /// </summary>
    public sealed class PropertyDescription
    {
        public PropertyDescription(string name, string displayName, string category, string description, string typeName,
            bool readOnly, IReadOnlyList<string> standardValues, string refusal, string kind, string kindNote, bool nullable,
            bool hiddenNow)
        {
            HiddenNow = hiddenNow;
            Kind = kind;
            KindNote = kindNote;
            Nullable = nullable;
            Name = name;
            DisplayName = displayName;
            Category = category;
            Description = description;
            TypeName = typeName;
            ReadOnly = readOnly;
            StandardValues = standardValues;
            Refusal = refusal;
        }

        public string Name { get; }

        public string DisplayName { get; }

        public string Category { get; }

        public string Description { get; }

        public string TypeName { get; }

        public bool ReadOnly { get; }

        /// <summary>
        /// The converter's standard values as invariant text; null when it has none.
        /// </summary>
        public IReadOnlyList<string> StandardValues { get; }

        /// <summary>
        /// Why a set does not take the property (EditRules.Refusal); null when it does.
        /// </summary>
        public string Refusal { get; }

        /// <summary>
        /// What the value is where the model says it (PropertyAccess.KindOf): color, sprite, view, list,
        /// function, text or file; null otherwise.
        /// </summary>
        public string Kind { get; }

        /// <summary>
        /// What a set takes for the kind, in a sentence; null without a kind.
        /// </summary>
        public string KindNote { get; }

        /// <summary>
        /// A text never set: its value is null, which a set takes back (the empty text is another value).
        /// </summary>
        public bool Nullable { get; }

        /// <summary>
        /// The grid does not show the property for the object's present state (a character's MovementSpeedX
        /// while its speed is uniform); it is read and set all the same.
        /// </summary>
        public bool HiddenNow { get; }

        public bool Settable
        {
            get { return Refusal == null; }
        }
    }
}
