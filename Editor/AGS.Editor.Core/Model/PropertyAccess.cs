using AGS.Types;
using System;
using System.Collections;
using System.Collections.Generic;
using System.ComponentModel;
using System.Globalization;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// The properties of an object as the property grid shows them: the browsable properties of the
    /// object (the grid's main tab), with those that a type hides from the grid by the object's state (its
    /// ICustomTypeDescriptor.GetProperties(Attribute[]), the grid's call), which are marked so (HiddenNow)
    /// and read and set all the same; then the rows of the grid's Events tab
    /// (GameObjectEvents.EventsTabProperties): the object's events, each a property of the kind event whose
    /// value is the name of its function, and the module of the functions.
    /// Values are read as plain .NET values or as the converter's invariant text, and converted from
    /// text through the property's converter with the invariant culture. Top-level properties only: an
    /// expandable value is its converter's text.
    /// </summary>
    public static class PropertyAccess
    {
        private static readonly Attribute[] GridFilter = { BrowsableAttribute.Yes };

        // What a converter is given: the object and the property, as the grid gives its GridEntry
        private sealed class Context : ITypeDescriptorContext
        {
            private readonly object _instance;
            private readonly PropertyDescriptor _descriptor;

            public Context(object instance, PropertyDescriptor descriptor)
            {
                _instance = instance;
                _descriptor = descriptor;
            }

            public IContainer Container
            {
                get { return null; }
            }

            public object Instance
            {
                get { return _instance; }
            }

            public PropertyDescriptor PropertyDescriptor
            {
                get { return _descriptor; }
            }

            public object GetService(Type serviceType)
            {
                return null;
            }

            public bool OnComponentChanging()
            {
                return true;
            }

            public void OnComponentChanged()
            {
            }
        }

        public static ITypeDescriptorContext ContextOf(object target, PropertyDescriptor descriptor)
        {
            return new Context(target, descriptor);
        }

        /// <summary>
        /// The names of the properties that the grid shows for the object's present state.
        /// </summary>
        public static ISet<string> ShownNow(object target)
        {
            return new HashSet<string>(TypeDescriptor.GetProperties(target, GridFilter).Cast<PropertyDescriptor>().Select(d => d.Name));
        }

        /// <summary>
        /// Throws an AGSEditorException that names the two when two events of the object have one name, which
        /// GameObjectEvents.GetEvents cannot hold and a name cannot tell apart: a cursor's event, which is named
        /// after the cursor, named like a fixed event of the object or like another cursor's event. Describe,
        /// get and set of such an object fail with it.
        /// </summary>
        public static void CheckEventNames(object target)
        {
            var seen = new Dictionary<string, PropertyDescriptor>();
            foreach (PropertyDescriptor row in GameObjectEvents.EventsTabProperties(target).Cast<PropertyDescriptor>().Where(GameObjectEvents.IsEvent))
            {
                PropertyDescriptor first;
                if (seen.TryGetValue(row.Name, out first))
                {
                    throw new AGSEditorException(target.GetType().Name + " has two events named " + row.Name + ", " + EventOrigin(first) +
                        " and " + EventOrigin(row) + ": describe, get and set cannot tell them apart and refuse the object. A cursor's " +
                        "event is named after the cursor's Name: give the cursor another name (set of its Name).");
                }
                seen[row.Name] = row;
            }
        }

        // Where an event of the Events tab comes from, in CheckEventNames' message
        private static string EventOrigin(PropertyDescriptor row)
        {
            InteractionEventPropertyDescriptor cursorRow = row as InteractionEventPropertyDescriptor;
            if (cursorRow == null)
            {
                return "the fixed event " + row.Name;
            }
            InteractionEvent evt = InteractionSchema.Instance.Events.FirstOrDefault(e => e.UID == cursorRow.EventUID);
            return evt != null ? "the event of the cursor " + evt.Index + " (Cursors/" + evt.Index + ")" :
                "the cursor event " + cursorRow.EventUID;
        }

        public static IReadOnlyList<PropertyDescription> Describe(object target)
        {
            CheckEventNames(target);
            var properties = new List<PropertyDescription>();
            ISet<string> shownNow = ShownNow(target);
            foreach (PropertyDescriptor descriptor in TypeDescriptor.GetProperties(target).Cast<PropertyDescriptor>().Where(d => d.IsBrowsable))
            {
                properties.Add(DescribeOne(target, descriptor, descriptor.Name, KindOf(descriptor), !shownNow.Contains(descriptor.Name), null));
            }
            PropertyDescriptorCollection eventsTab = GameObjectEvents.EventsTabProperties(target);
            if (eventsTab.Count > 0)
            {
                string prefix = GameObjectEvents.HandlerPrefix(target);
                string scriptFile = GameObjectEvents.HandlerScriptFile(target);
                foreach (PropertyDescriptor row in eventsTab)
                {
                    if (!GameObjectEvents.IsEvent(row))
                    {
                        properties.Add(DescribeOne(target, row, row.Name, KindOf(row), false, null));
                        continue;
                    }
                    ScriptFunctionAttribute function = row.Attributes.OfType<ScriptFunctionAttribute>().FirstOrDefault();
                    var handler = new EventDescription(function != null ? function.Parameters : string.Empty,
                        GameObjectEvents.DefaultHandlerName(prefix, function != null ? function.Suffix : null), scriptFile);
                    properties.Add(DescribeOne(target, row, EventName(target, row), KIND_EVENT, false, handler));
                }
            }
            return properties.AsReadOnly();
        }

        private static PropertyDescription DescribeOne(object target, PropertyDescriptor descriptor, string name, string kind, bool hiddenNow,
            EventDescription handler)
        {
            // A text never set: null, which a set takes back; not an event, which is null whenever it runs no function
            bool nullable = descriptor.PropertyType == typeof(string) && HasDefaultConverter(descriptor) &&
                ValueOf(target, descriptor) == null && kind != KIND_EVENT;
            DefaultValueAttribute defaultValue = descriptor is CustomPropertyDescriptor ?
                descriptor.Attributes.OfType<DefaultValueAttribute>().FirstOrDefault() : null;
            return new PropertyDescription(name, descriptor.DisplayName, descriptor.Category,
                descriptor.Description, descriptor.PropertyType.Name, descriptor.IsReadOnly,
                StandardValues(target, descriptor), EditRules.Refusal(target, descriptor), kind,
                KindNote(descriptor, kind), nullable, hiddenNow,
                GameObjectEvents.IsEventsTabRow(descriptor), handler, defaultValue != null ? defaultValue.Value : null);
        }

        /// <summary>
        /// The value that the property holds (PropertyDescriptor.GetValue), but for a custom property whose
        /// stored text does not read under its type (a text that is no number under a Number, as after a
        /// change of the schema's type), that text as it is stored (Unreadable says why).
        /// </summary>
        public static object ValueOf(object target, PropertyDescriptor descriptor)
        {
            try
            {
                return descriptor.GetValue(target);
            }
            catch (Exception ex) when (descriptor is CustomPropertyDescriptor && (ex is FormatException || ex is OverflowException))
            {
                return ((CustomProperties)target).StoredValue(descriptor.Name);
            }
        }

        /// <summary>
        /// Why the value of a custom property is the text it is stored as (ValueOf): the text does not read
        /// under the property's type; null for a value that reads, and for any other property.
        /// </summary>
        public static string Unreadable(object target, PropertyDescriptor descriptor)
        {
            CustomProperties properties = target as CustomProperties;
            if (properties == null || !(descriptor is CustomPropertyDescriptor) || !(ValueOf(target, descriptor) is string) ||
                descriptor.PropertyType == typeof(string))
            {
                return null;
            }
            string type = descriptor.PropertyType == typeof(int) ? "Number" : "Boolean";
            return "The stored value \"" + properties.StoredValue(descriptor.Name) + "\" does not read as a " + type + " (the editor's " +
                "grid cannot show it); get gives it as it is stored, and set replaces it with a value of the type.";
        }

        /// <summary>
        /// The name of an event's row that describe, get and set use: the event's name, or EVENT_PREFIX and
        /// the name when the object has a property of the grid of that name (the property keeps the plain
        /// name), as a cursor's name, which names its event, is free.
        /// </summary>
        private static string EventName(object target, PropertyDescriptor row)
        {
            PropertyDescriptor named = Named(target, row.Name);
            bool taken = named != null && !GameObjectEvents.IsEvent(named) && (named.IsBrowsable || GameObjectEvents.IsEventsTabRow(named));
            return taken ? EVENT_PREFIX + row.Name : row.Name;
        }

        /// <summary>
        /// The event of the object by its name (GameObjectEvents.GetEvents), or null.
        /// </summary>
        private static PropertyDescriptor Event(object target, string name)
        {
            return GameObjectEvents.EventsTabProperties(target).Cast<PropertyDescriptor>()
                .FirstOrDefault(row => GameObjectEvents.IsEvent(row) && row.Name == name);
        }

        /// <summary>
        /// The prefix of an event's name where a property of the grid has the event's name: event:Look.
        /// </summary>
        public const string EVENT_PREFIX = "event:";

        public const string KIND_EVENT = "event";

        private const string EVENT_NOTE =
            "The name of the script function that the event runs, null for none; null or \"\" takes the link away. set writes no " +
            "function into a script (see set).";

        public const string KIND_COLOR = "color";
        public const string KIND_SPRITE = "sprite";
        public const string KIND_VIEW = "view";
        public const string KIND_LIST = "list";
        public const string KIND_FUNCTION = "function";
        public const string KIND_TEXT = "text";
        public const string KIND_FILE = "file";
        public const string KIND_CHILD = "child";
        public const string KIND_FONT_SIZE = "fontsize";
        public const string KIND_RESOLUTION = "resolution";
        public const string KIND_BUILD_TARGETS = "buildtargets";
        public const string KIND_DATE = "date";

        /// <summary>
        /// The name of an object's custom properties, its child object (EntityPaths: the owner's path and
        /// /Properties).
        /// </summary>
        public const string CUSTOM_PROPERTIES = "Properties";

        // The kinds of the grid's editors (EditorAttribute), by their type names
        private static readonly Dictionary<string, string> KindsOfEditors = new Dictionary<string, string>
        {
            { EditorTypeNames.ColorUIEditor, KIND_COLOR },
            { EditorTypeNames.SpriteSelectUIEditor, KIND_SPRITE },
            { EditorTypeNames.ViewUIEditor, KIND_VIEW },
            { EditorTypeNames.ScriptFunctionUIEditor, KIND_FUNCTION },
            { EditorTypeNames.MultiLineStringUIEditor, KIND_TEXT },
            { EditorTypeNames.SpriteFileNameEditor, KIND_FILE },
            { EditorTypeNames.AudioClipSourceFileUIEditor, KIND_FILE },
            { EditorTypeNames.FontSizeUIEditor, KIND_FONT_SIZE },
            { EditorTypeNames.CustomResolutionUIEditor, KIND_RESOLUTION },
            { EditorTypeNames.BuildTargetUIEditor, KIND_BUILD_TARGETS },
        };

        /// <summary>
        /// What the property's value is where the model says it: the kind of the grid's editor of the
        /// property, or list for a property whose converter is a list (BaseListSelectTypeConverter);
        /// null otherwise (a plain number or text, an enum, whose allowed values say what it takes).
        /// </summary>
        public static string KindOf(PropertyDescriptor descriptor)
        {
            if (descriptor.PropertyType == typeof(CustomProperties))
            {
                return KIND_CHILD;
            }
            foreach (EditorAttribute editor in descriptor.Attributes.OfType<EditorAttribute>())
            {
                string kind;
                if (KindsOfEditors.TryGetValue(editor.EditorTypeName, out kind))
                {
                    return kind;
                }
            }
            for (Type type = descriptor.Converter.GetType(); type != null; type = type.BaseType)
            {
                if (type.IsGenericType && type.GetGenericTypeDefinition() == typeof(BaseListSelectTypeConverter<,>))
                {
                    return KIND_LIST;
                }
            }
            if (descriptor.PropertyType == typeof(DateTime))
            {
                return KIND_DATE;
            }
            return null;
        }

        // The note of the property: its kind's, and for a character's normal view what a build requires
        // (AGSEditor.RunPreCompilationChecks)
        private static string KindNote(PropertyDescriptor descriptor, string kind)
        {
            string note = KindNote(kind);
            return kind == KIND_VIEW && typeof(Character).IsAssignableFrom(descriptor.ComponentType) && descriptor.Name == nameof(Character.NormalView) ?
                note + " A character needs a normal view: a build reports a character whose normal view is 0." :
                note;
        }

        /// <summary>
        /// What a set takes for a value of the kind, the same for every property of the kind (a property may say
        /// more: PropertyDescription.KindNote); null for no kind. A color's text depends on the game's colors.
        /// </summary>
        public static string KindNote(string kind)
        {
            switch (kind)
            {
                case KIND_EVENT:
                    return EVENT_NOTE;
                case KIND_COLOR:
                    return CustomColorConverter.ColorMode == GameColorDepth.Palette ?
                        "A color: a palette index from 0 to 255, as get gives it." :
                        COLOR_NOTE;
                case KIND_SPRITE:
                    return "A sprite's number, as list Sprites gives them.";
                case KIND_VIEW:
                    return VIEW_NOTE;
                case KIND_LIST:
                    return "One of the allowed values, as describe gives them, or its key: the number before the colon of a numbered entry.";
                case KIND_FUNCTION:
                    return "The name of a script function.";
                case KIND_TEXT:
                    return "Text, which may have several lines.";
                case KIND_FILE:
                    return "A file name.";
                case KIND_FONT_SIZE:
                    return "A TTF font's size in points; a font of another format has none and shows N/A.";
                case KIND_RESOLUTION:
                    return "A width and a height in pixels: \"640 x 480\".";
                case KIND_BUILD_TARGETS:
                    return "The platforms the game is built for, by name, separated by commas: \"Windows, Linux\"; the data file is always built.";
                case KIND_DATE:
                    return "A date and time, in ISO 8601 as get gives it (2027-01-02T00:00:00.0000000); a date alone (2027-01-02) is taken.";
                case KIND_CHILD:
                    return "The object's custom properties: the child object at its path with /" + CUSTOM_PROPERTIES + " added, which describe, " +
                        "get and set take; get gives that path.";
                default:
                    return null;
            }
        }

        /// <summary>
        /// What a set takes for a color in a game of more than 256 colors, in one sentence; set's description
        /// names every form (ProjectTools).
        /// </summary>
        public const string COLOR_NOTE =
            "A color as get gives it, \"R; G; B\"; digits alone are a hexadecimal RGB, not an AGS color number (set lists " +
            "every form).";

        private const string VIEW_NOTE = "A view's number, as list Views gives them; 0 is none where the property allows none.";

        private static IReadOnlyList<string> StandardValues(object target, PropertyDescriptor descriptor)
        {
            ITypeDescriptorContext context = ContextOf(target, descriptor);
            TypeConverter converter = descriptor.Converter;
            if (!converter.GetStandardValuesSupported(context))
            {
                return null;
            }
            ICollection values = converter.GetStandardValues(context);
            if (values == null)
            {
                return null;
            }
            return values.Cast<object>()
                .Select(value => converter.ConvertToString(context, CultureInfo.InvariantCulture, value))
                .ToList().AsReadOnly();
        }

        /// <summary>
        /// The property of the object by its name (PropertyDescriptor.Name), whatever the object's state
        /// shows in the grid, browsable or not; null when the object has none. The one lookup of a
        /// property by name: a description, a set, the rules and the grid's check read it.
        /// </summary>
        public static PropertyDescriptor Named(object target, string name)
        {
            return TypeDescriptor.GetProperties(target).Find(name, false);
        }

        /// <summary>
        /// The property of the grid by its name (PropertyDescriptor.Name, not the display name), also when
        /// the object's state hides it from the grid now: a property of the main tab, else a row of the
        /// Events tab (the module's row, an event); an event by EVENT_PREFIX and its name too, which is
        /// how an event named like a property of the main tab is reached. Throws an AGSEditorException when
        /// the grid never shows it: unknown, or not browsable.
        /// </summary>
        public static PropertyDescriptor Find(object target, string name)
        {
            string typeName = target.GetType().Name;
            if (name.StartsWith(EVENT_PREFIX, StringComparison.Ordinal))
            {
                PropertyDescriptor prefixed = Event(target, name.Substring(EVENT_PREFIX.Length));
                if (prefixed == null)
                {
                    throw new AGSEditorException(typeName + " has no event " + name.Substring(EVENT_PREFIX.Length) + " (" + name +
                        "); describe gives the object's events.");
                }
                return prefixed;
            }
            PropertyDescriptor descriptor = Named(target, name);
            if (descriptor != null && (descriptor.IsBrowsable || GameObjectEvents.IsEventsTabRow(descriptor)))
            {
                return descriptor;
            }
            // A cursor event, which no property of the object is
            descriptor = Event(target, name);
            if (descriptor != null)
            {
                return descriptor;
            }
            if (target is CustomProperties)
            {
                throw new AGSEditorException(typeName + " has no property " + name + ": the game's custom property schema has no such " +
                    "property for this object; describe gives those it has. " + SCHEMA_SENTENCE);
            }
            throw new AGSEditorException(typeName + " has no property " + name + " in the property grid; describe gives the object's properties " +
                "and events.");
        }

        /// <summary>
        /// Where the custom properties that an object can have are made.
        /// </summary>
        public const string SCHEMA_SENTENCE =
            "A custom property is added to the schema with create PropertySchema, and made to apply to more kinds of objects " +
            "with set of its AppliesTo... switches (PropertySchema/<name>), or in the editor's window: the project tree's " +
            "Custom Properties, Edit Schema....";

        /// <summary>
        /// The value of the property as the grid's cell shows it, with the invariant culture: the
        /// converter's text, except for an int, bool, string or double of a property with the default
        /// converter of its type, which is the value as it is. A value whose text the converter does not
        /// read back (a list that is not filled) is the value as it is.
        /// </summary>
        public static object Get(object target, string name)
        {
            PropertyDescriptor descriptor = Find(target, name);
            return Plain(target, descriptor, ValueOf(target, descriptor));
        }

        /// <summary>
        /// A value of the property as Get gives it; for an event that runs no function null, whether the
        /// model holds null or the empty text for it.
        /// </summary>
        public static object Plain(object target, PropertyDescriptor descriptor, object value)
        {
            if (value == null || (string.Empty.Equals(value) && GameObjectEvents.IsEvent(descriptor)))
            {
                return null;
            }
            if (value is DateTime)
            {
                // ISO 8601, which Convert reads back; the converter's invariant text is month first
                return ((DateTime)value).ToString("o", CultureInfo.InvariantCulture);
            }
            bool primitive = value is int || value is bool || value is string || value is double;
            if (!primitive)
            {
                return ToText(target, descriptor, value);
            }
            if (HasDefaultConverter(descriptor))
            {
                return value;
            }
            try
            {
                string text = ToText(target, descriptor, value);
                object readBack = descriptor.Converter.ConvertFrom(ContextOf(target, descriptor), CultureInfo.InvariantCulture, text);
                return SameValue(readBack, value) ? (object)text : value;
            }
            catch (Exception)
            {
                // Converters throw what they like (see Convert)
                return value;
            }
        }

        // The converter is the framework's for the property's type (Int32Converter for an int), not one
        // that the property names with TypeConverterAttribute
        private static bool HasDefaultConverter(PropertyDescriptor descriptor)
        {
            return descriptor.Converter.GetType() == TypeDescriptor.GetConverter(descriptor.PropertyType).GetType();
        }

        /// <summary>
        /// The converter's invariant text of a value of the property, which Convert reads back.
        /// </summary>
        public static string ToText(object target, PropertyDescriptor descriptor, object value)
        {
            return descriptor.Converter.ConvertToString(ContextOf(target, descriptor), CultureInfo.InvariantCulture, value);
        }

        /// <summary>
        /// A value for the property: a string goes through the property's converter with the invariant
        /// culture, and so does a number or a bool for a property with a converter of its own, as its
        /// invariant text, as if typed into the grid's cell. A number or a bool that fits the property's
        /// type is taken as it is when the property has the default converter of its type, or when the
        /// converter does not take its text (the key of a list), and so are the digits of such a key given
        /// as text; so is a text that is one of the standard values of a text property, and a value equal
        /// to the property's own, which Get may give as it is when its text does not read back. null, a
        /// text never set, is taken by a text property of the framework's converter only. An event that
        /// runs no function (null or the empty text) takes null and the empty text as its own value: a clear
        /// of it changes nothing. A converter with exclusive standard values takes one of them only.
        /// Anything else is an AGSEditorException that names the property and what it takes.
        /// </summary>
        public static object Convert(object target, PropertyDescriptor descriptor, object value)
        {
            ITypeDescriptorContext context = ContextOf(target, descriptor);
            TypeConverter converter = descriptor.Converter;
            object own = ValueOf(target, descriptor);
            if ((value == null || string.Empty.Equals(value)) && string.IsNullOrEmpty(own as string) && GameObjectEvents.IsEvent(descriptor))
            {
                return own;
            }
            object ownAsItIs = value is string || value == null ? value : FromNumberOrBool(descriptor.PropertyType, value);
            if ((ownAsItIs != null || value == null) && Equals(ownAsItIs, own))
            {
                return own;
            }
            if (value == null)
            {
                // A text never set, which a text property of the framework's converter takes back; the
                // setter may still need a text (SetPropertiesCommand says so)
                if (descriptor.PropertyType == typeof(string) && HasDefaultConverter(descriptor))
                {
                    return null;
                }
                throw NotTaken(target, descriptor, value, null);
            }
            ICollection exclusiveValues = converter.GetStandardValuesSupported(context) && converter.GetStandardValuesExclusive(context) ?
                converter.GetStandardValues(context) : null;
            object result;
            string text = value as string;
            if (text != null && descriptor.PropertyType == typeof(string) && exclusiveValues != null &&
                exclusiveValues.Cast<object>().Contains(text))
            {
                result = text;
            }
            else if (text != null && descriptor.PropertyType == typeof(DateTime) && IsoDate(text) != null)
            {
                result = IsoDate(text);
            }
            else if (text != null)
            {
                if (!converter.CanConvertFrom(context, typeof(string)))
                {
                    throw NotTaken(target, descriptor, value, null);
                }
                try
                {
                    result = converter.ConvertFrom(context, CultureInfo.InvariantCulture, text);
                }
                catch (Exception ex)
                {
                    // Converters throw what they like: FormatException, InvalidOperationException,
                    // NotSupportedException, or Exception around the parser's (BaseNumberConverter).
                    // A list that does not know the text takes it as its key, as it takes a number
                    result = ListKey(context, converter, descriptor.PropertyType, text);
                    if (result == null)
                    {
                        throw NotTaken(target, descriptor, value, ex.InnerException ?? ex);
                    }
                }
            }
            else
            {
                object asItIs = FromNumberOrBool(descriptor.PropertyType, value);
                result = null;
                if (!HasDefaultConverter(descriptor) && converter.CanConvertFrom(context, typeof(string)))
                {
                    result = FromTextOfNumberOrBool(context, converter, descriptor.PropertyType, value, exclusiveValues);
                }
                // Taken as it is with the default converter, or as the key of a list whose converter does not
                // read its digits; a converter of its own that refuses the digits refuses the number
                if (result == null && (HasDefaultConverter(descriptor) || converter.GetStandardValuesSupported(context) ||
                    !converter.CanConvertFrom(context, typeof(string))))
                {
                    result = asItIs;
                }
                if (result == null)
                {
                    throw NotTaken(target, descriptor, value, null);
                }
            }

            if (exclusiveValues != null && !exclusiveValues.Cast<object>().Any(v => SameValue(v, result)))
            {
                throw NotTaken(target, descriptor, value, null);
            }
            return result;
        }

        // The text as a key of a list (a converter with standard values) whose keys are whole numbers of the
        // property's type, or null; the check that it is one of the list's comes after
        private static object ListKey(ITypeDescriptorContext context, TypeConverter converter, Type type, string text)
        {
            long number;
            if (!converter.GetStandardValuesSupported(context) ||
                !long.TryParse(text, NumberStyles.Integer, CultureInfo.InvariantCulture, out number))
            {
                return null;
            }
            return FromNumberOrBool(type, number);
        }

        // What the converter makes of the invariant text of a number or bool, as the grid of digits typed
        // into the cell; null when it refuses the text or gives no value of the type it takes
        private static object FromTextOfNumberOrBool(ITypeDescriptorContext context, TypeConverter converter, Type type,
            object value, ICollection exclusiveValues)
        {
            object result;
            try
            {
                result = converter.ConvertFrom(context, CultureInfo.InvariantCulture, System.Convert.ToString(value, CultureInfo.InvariantCulture));
            }
            catch (Exception)
            {
                return null;
            }
            if (result == null || !type.IsInstanceOfType(result))
            {
                return null;
            }
            if (exclusiveValues != null && !exclusiveValues.Cast<object>().Any(v => SameValue(v, result)))
            {
                return null;
            }
            return result;
        }

        // A date in ISO 8601 (Get's text, or a date alone), or null
        private static object IsoDate(string text)
        {
            DateTime date;
            string[] formats = { "o", "yyyy-MM-dd'T'HH:mm:ss", "yyyy-MM-dd" };
            if (DateTime.TryParseExact(text, formats, CultureInfo.InvariantCulture, DateTimeStyles.RoundtripKind, out date))
            {
                return date;
            }
            return null;
        }

        // EnumTypeConverter's standard values are the enum's numbers, its conversions give the enum
        private static bool SameValue(object standardValue, object value)
        {
            if (Equals(standardValue, value))
            {
                return true;
            }
            bool bothNumbers = (standardValue is Enum || IsWholeNumber(standardValue)) && (value is Enum || IsWholeNumber(value));
            return bothNumbers && System.Convert.ToInt64(standardValue, CultureInfo.InvariantCulture) ==
                System.Convert.ToInt64(value, CultureInfo.InvariantCulture);
        }

        private static bool IsWholeNumber(object value)
        {
            return value != null && WholeNumberTypes.Contains(value.GetType());
        }

        private static readonly Type[] WholeNumberTypes =
        {
            typeof(int), typeof(long), typeof(short), typeof(byte), typeof(sbyte), typeof(uint), typeof(ulong), typeof(ushort)
        };

        private static bool IsNumber(object value)
        {
            return value != null && (WholeNumberTypes.Contains(value.GetType()) || value is double || value is float || value is decimal);
        }

        // The number or bool as a value of the type, or null when it does not fit
        private static object FromNumberOrBool(Type type, object value)
        {
            if (value is bool)
            {
                return type == typeof(bool) ? value : null;
            }
            if (!IsNumber(value))
            {
                return null;
            }
            if (type == typeof(double))
            {
                return System.Convert.ToDouble(value, CultureInfo.InvariantCulture);
            }
            if (type == typeof(float))
            {
                return System.Convert.ToSingle(value, CultureInfo.InvariantCulture);
            }
            if (!WholeNumberTypes.Contains(type))
            {
                return null;
            }
            try
            {
                decimal number = System.Convert.ToDecimal(value, CultureInfo.InvariantCulture);
                if (number != decimal.Truncate(number))
                {
                    return null;
                }
                return System.Convert.ChangeType(number, type, CultureInfo.InvariantCulture);
            }
            catch (OverflowException)
            {
                return null;
            }
        }

        private static AGSEditorException NotTaken(object target, PropertyDescriptor descriptor, object value, Exception cause)
        {
            ITypeDescriptorContext context = ContextOf(target, descriptor);
            TypeConverter converter = descriptor.Converter;
            Type type = descriptor.PropertyType;
            string takes;
            if (converter.GetStandardValuesSupported(context) && converter.GetStandardValuesExclusive(context))
            {
                takes = "one of: " + string.Join(", ", StandardValues(target, descriptor) ?? new string[0]);
            }
            else if (KindOf(descriptor) == KIND_COLOR)
            {
                takes = CustomColorConverter.ColorMode == GameColorDepth.Palette ? "a palette index from 0 to 255" :
                    "a color: " + CustomColorConverter.TEXT_FORMS;
            }
            else if (type == typeof(bool))
            {
                takes = "true or false";
            }
            else if (WholeNumberTypes.Contains(type))
            {
                takes = "a whole number";
            }
            else if (type == typeof(double) || type == typeof(float))
            {
                takes = "a number";
            }
            else if (type == typeof(string) && HasDefaultConverter(descriptor))
            {
                takes = "a text, given as a JSON string (\"5\", not 5)";
            }
            else
            {
                takes = "text that converts to " + type.Name;
            }
            string given = value == null ? "null" : value is string ? "\"" + value + "\"" : System.Convert.ToString(value, CultureInfo.InvariantCulture);
            return new AGSEditorException(target.GetType().Name + "." + descriptor.Name + " does not take " + given +
                "; it takes " + takes + ".", cause);
        }
    }
}
