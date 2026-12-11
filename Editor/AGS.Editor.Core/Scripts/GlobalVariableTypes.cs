using System.Collections.Generic;
using System.Linq;
using System.Text.RegularExpressions;

namespace AGS.Editor
{
    /// <summary>
    /// The types of a global variable as the editor offers them: int, String, float and bool, then each managed struct
    /// of the script API's header (GeneratedHeaders.BuiltIn) but String, in the order of their names: by its name where
    /// the header declares it autoptr, else as a pointer (Name*). A type of the first four takes a default value of its
    /// form; a managed type takes none.
    /// </summary>
    public static class GlobalVariableTypes
    {
        // The types that take a default value, with the form it has
        private static readonly KeyValuePair<string, string>[] WithDefaultValue =
        {
            new KeyValuePair<string, string>("int", @"^\-?[0-9]+$"),
            new KeyValuePair<string, string>("String", @"^.*$"),
            new KeyValuePair<string, string>("float", @"^\-?[0-9]+(\.[0-9]+)?$"),
            new KeyValuePair<string, string>("bool", @"^true$|^false$"),
        };

        private static IReadOnlyList<string> _names;

        /// <summary>
        /// The types' names, as the editor lists them.
        /// </summary>
        public static IReadOnlyList<string> Names
        {
            get
            {
                if (_names == null)
                {
                    var managed = new SortedSet<APITypeDef>();
                    string api = GeneratedHeaders.BuiltIn().Text;
                    var regex = new Regex(@"\b(?:(internalstring|autoptr|builtin|managed)\s+)+struct\s+(\w+)");
                    for (Match m = regex.Match(api); m.Success; m = m.NextMatch())
                    {
                        string[] keywords = m.Groups[1].Captures.Cast<Capture>().Select(c => c.Value).ToArray();
                        managed.Add(new APITypeDef(m.Groups[2].Value, keywords.Contains("autoptr"), keywords.Contains("managed"),
                            keywords.Contains("internalstring")));
                    }
                    _names = WithDefaultValue.Select(t => t.Key)
                        .Concat(managed.Where(t => t.Managed && !t.String).Select(t => t.Autoptr ? t.Name : t.Name + "*"))
                        .ToList().AsReadOnly();
                }
                return _names;
            }
        }

        /// <summary>
        /// Whether a variable of the type takes a default value (int, String, float, bool).
        /// </summary>
        public static bool HasDefaultValue(string type)
        {
            return WithDefaultValue.Any(t => t.Key == type);
        }

        /// <summary>
        /// The message that refuses the default value for a variable of the type, or null: a value not of the type's form
        /// (an int's digits, a float's, true or false for a bool, letters in either case), any value for a type that
        /// takes none. The empty text is no default value, which every type takes.
        /// </summary>
        public static string DefaultValueRefusal(string type, string value)
        {
            if (string.IsNullOrEmpty(value))
            {
                return null;
            }
            KeyValuePair<string, string> form = WithDefaultValue.FirstOrDefault(t => t.Key == type);
            if (form.Key == null)
            {
                return "A variable of the type " + type + " has no default value.";
            }
            return Regex.IsMatch(value, form.Value, RegexOptions.IgnoreCase | RegexOptions.CultureInvariant) ? null :
                "The default value '" + value + "' is not valid for a variable of the type " + type + ".";
        }
    }
}
