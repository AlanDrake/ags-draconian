using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Drawing;
using System.Globalization;

namespace AGS.Editor
{
    /// <summary>
    /// Values other than a property's current one for the tests that set every property: the other
    /// standard values of its converter, else values made from the current one by its type. A value is
    /// a candidate only: the setter or a rule may refuse it, and the test then takes the next.
    /// </summary>
    internal static class SweepValues
    {
        // Type.Property: why the sample has no other value for it
        public static readonly Dictionary<string, string> NoOtherValue = new Dictionary<string, string>
        {
            { "RuntimeSetup.Translation", "the sample has no translation: the list has the default language only" },
            { "AudioClip.SourceFileName", "the sample's copy has no audio file: a source is a file on disk" },
            { "Settings.BuildTargets", "a test program without the editor's or the program's targets registers none (BuildTargetsInfo): the " +
                "check refuses a name that is no target, and the sample names the data file alone" },
        };

        public static IEnumerable<object> Candidates(object target, PropertyDescription description)
        {
            PropertyDescriptor descriptor = PropertyAccess.Find(target, description.Name);
            object current = PropertyAccess.ValueOf(target, descriptor);
            if (description.Kind == PropertyAccess.KIND_BUILD_TARGETS)
            {
                // The targets registered in the test's program, each alone
                foreach (string name in AGS.Types.BuildTargetsInfo.GetRegisteredBuildTargetNames(true))
                {
                    if (!Equals(name, current))
                    {
                        yield return name;
                    }
                }
                yield break;
            }
            if (description.StandardValues != null)
            {
                object currentText = PropertyAccess.Get(target, description.Name);
                foreach (string text in description.StandardValues)
                {
                    if (!Equals(text, Convert.ToString(currentText, CultureInfo.InvariantCulture)))
                    {
                        yield return text;
                    }
                }
                yield break;
            }

            Type type = descriptor.PropertyType;
            if (type == typeof(bool))
            {
                yield return !(bool)current;
            }
            else if (type == typeof(int))
            {
                int value = (int)current;
                yield return value + 1;
                yield return value - 1;
                yield return 1;
                yield return 0;
            }
            else if (type == typeof(float) || type == typeof(double))
            {
                double value = Convert.ToDouble(current, CultureInfo.InvariantCulture);
                yield return value + 0.5;
                yield return value - 0.5;
                yield return 1.0;
            }
            else if (type == typeof(string))
            {
                string value = (string)current ?? string.Empty;
                Version version;
                if (Version.TryParse(value, out version) && version.Revision >= 0)
                {
                    yield return new Version(version.Major, version.Minor, version.Build, version.Revision + 1).ToString();
                }
                if (value.Length > 0)
                {
                    yield return value + "Z";
                    yield return value.Substring(0, value.Length - 1);
                }
                yield return "Z";
                yield return "Sweep";
                // A text of digits, for a text that holds a number or a switch (a custom property's default value)
                yield return value == "1" ? "0" : "1";
            }
            else if (type == typeof(DateTime))
            {
                yield return Text(target, descriptor, ((DateTime)current).AddDays(1));
            }
            else if (type == typeof(Point))
            {
                Point value = (Point)current;
                yield return Text(target, descriptor, new Point(value.X + 1, value.Y));
            }
            else if (type == typeof(Size))
            {
                Size value = (Size)current;
                yield return Text(target, descriptor, new Size(value.Width + 1, value.Height));
                yield return Text(target, descriptor, new Size(value.Width - 1, value.Height));
            }
            else if (type == typeof(Rectangle))
            {
                Rectangle value = (Rectangle)current;
                yield return Text(target, descriptor, new Rectangle(value.X, value.Y, value.Width + 1, value.Height));
            }
            else if (type == typeof(Color))
            {
                Color value = (Color)current;
                yield return Text(target, descriptor, Color.FromArgb(value.A, value.R ^ 8, value.G, value.B));
            }
        }

        private static string Text(object target, PropertyDescriptor descriptor, object value)
        {
            return PropertyAccess.ToText(target, descriptor, value);
        }
    }
}
