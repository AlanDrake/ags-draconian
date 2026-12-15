using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using System.Text.RegularExpressions;
using AGS.Types;
using NUnit.Framework;

namespace AGS.Editor
{
    /// <summary>
    /// The wrapper's declarations against the library's header, Editor/Native/ags_editor_native.h, read as text: every
    /// typedef struct has a C# struct of its name in PascalCase (agsn_image_info, AgsnImageInfo), sequential and
    /// blittable, whose fields are the C fields in their order, of their names in PascalCase and of their types
    /// (int32_t an int, uint8_t a byte, a pointer an IntPtr, char[n] a fixed buffer of n bytes), and no struct is
    /// declared on one side only; the constants and the enums that the wrapper names have the header's values, and an
    /// enum that the header says has the values of an AGS.Types enum has them. The library answers with the version
    /// of the interface that the wrapper follows.
    /// </summary>
    [TestFixture]
    public class EditorNativeApiTests
    {
        private const string HEADER = "Editor/Native/ags_editor_native.h";

        private static string _header;

        // The header without its comments
        private static string Header
        {
            get
            {
                if (_header == null)
                {
                    string text = File.ReadAllText(ProjectSamples.FindFile(HEADER));
                    _header = Regex.Replace(Regex.Replace(text, @"/\*.*?\*/", "", RegexOptions.Singleline), "//[^\n]*", "");
                }
                return _header;
            }
        }

        private static Assembly Core
        {
            get { return typeof(NativeImage).Assembly; }
        }

        private static string Pascal(string cName)
        {
            return string.Concat(cName.Split('_').Where(p => p.Length > 0)
                .Select(p => char.ToUpperInvariant(p[0]) + p.Substring(1)));
        }

        // The header's structs: name, then each field as "name:type", type one of int, byte, IntPtr, byte[n]
        private static Dictionary<string, List<string>> HeaderStructs()
        {
            var structs = new Dictionary<string, List<string>>();
            foreach (Match match in Regex.Matches(Header, @"typedef\s+struct\s+(\w+)\s*\{(.*?)\}\s*(\w+)\s*;",
                RegexOptions.Singleline))
            {
                Assert.That(match.Groups[3].Value, Is.EqualTo(match.Groups[1].Value), "the typedef's name");
                var fields = new List<string>();
                foreach (string declaration in match.Groups[2].Value.Split(';').Select(d => d.Trim()).Where(d => d.Length > 0))
                {
                    Match decl = Regex.Match(declaration, @"^(const\s+)?(\w+)\s*(\*?)\s*(.*)$", RegexOptions.Singleline);
                    Assert.That(decl.Success, declaration);
                    foreach (string declarator in decl.Groups[4].Value.Split(',').Select(d => d.Trim()))
                    {
                        Match name = Regex.Match(declarator, @"^(\*?)\s*(\w+)\s*(\[(\d+)\])?$");
                        Assert.That(name.Success, "a field of " + match.Groups[1].Value + ": " + declarator);
                        bool pointer = decl.Groups[3].Value == "*" || name.Groups[1].Value == "*";
                        string type = decl.Groups[2].Value;
                        string mapped = pointer ? "IntPtr"
                            : name.Groups[3].Success && type == "char" ? "byte[" + name.Groups[4].Value + "]"
                            : type == "int32_t" ? "int"
                            : type == "uint8_t" ? "byte"
                            : "unknown " + type;
                        fields.Add(Pascal(name.Groups[2].Value) + ":" + mapped);
                    }
                }
                structs.Add(match.Groups[1].Value, fields);
            }
            return structs;
        }

        private static string FieldType(FieldInfo field)
        {
            var buffer = field.GetCustomAttribute<FixedBufferAttribute>();
            if (buffer != null)
            {
                return (buffer.ElementType == typeof(byte) ? "byte" : buffer.ElementType.Name) + "[" + buffer.Length + "]";
            }
            return field.FieldType == typeof(int) ? "int"
                : field.FieldType == typeof(byte) ? "byte"
                : field.FieldType == typeof(IntPtr) ? "IntPtr"
                : field.FieldType.Name;
        }

        [Test]
        public void TheStructsAreTheHeadersFieldByField()
        {
            Dictionary<string, List<string>> structs = HeaderStructs();
            Assert.That(structs.Count, Is.GreaterThanOrEqualTo(11), "the header's structs");
            foreach (KeyValuePair<string, List<string>> c in structs)
            {
                Type type = Core.GetType("AGS.Editor." + Pascal(c.Key));
                Assert.That(type, Is.Not.Null, "no C# struct for " + c.Key);
                Assert.That(type.IsValueType && type.IsLayoutSequential, Is.True, type.Name + " is a sequential struct");
                FieldInfo[] fields = type.GetFields(BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic)
                    .OrderBy(f => Marshal.OffsetOf(type, f.Name).ToInt64())
                    .ToArray();
                Assert.That(fields.Select(f => f.Name + ":" + FieldType(f)), Is.EqualTo(c.Value), type.Name);
                // blittable: a GC handle pins only a blittable struct
                GCHandle pinned = GCHandle.Alloc(Activator.CreateInstance(type), GCHandleType.Pinned);
                pinned.Free();
            }
            string[] declared = Core.GetTypes().Where(t => t.IsValueType && t.Name.StartsWith("Agsn"))
                .Select(t => t.Name).OrderBy(n => n).ToArray();
            Assert.That(declared, Is.EqualTo(structs.Keys.Select(Pascal).OrderBy(n => n).ToArray()),
                "a C# struct that the header does not have");
        }

        // The header's enumerators and their values
        private static Dictionary<string, int> HeaderConstants()
        {
            var values = new Dictionary<string, int>();
            foreach (Match match in Regex.Matches(Header, @"\b(AGSN_[A-Z0-9_]+)\s*=\s*(-?\d+)"))
            {
                values.Add(match.Groups[1].Value, int.Parse(match.Groups[2].Value));
            }
            foreach (Match match in Regex.Matches(Header, @"#define\s+(AGSN_API_VERSION)\s+(\d+)"))
            {
                values.Add(match.Groups[1].Value, int.Parse(match.Groups[2].Value));
            }
            return values;
        }

        [Test]
        public void TheConstantsHaveTheHeadersValues()
        {
            Dictionary<string, int> header = HeaderConstants();
            Type api = Core.GetType("AGS.Editor.NativeApi");
            FieldInfo[] constants = api.GetFields(BindingFlags.Static | BindingFlags.Public | BindingFlags.NonPublic)
                .Where(f => f.IsLiteral && f.Name.StartsWith("AGSN_")).ToArray();
            Assert.That(constants.Length, Is.GreaterThanOrEqualTo(14));
            foreach (FieldInfo constant in constants)
            {
                Assert.That(header.ContainsKey(constant.Name), constant.Name + " is not in the header");
                Assert.That(constant.GetValue(null), Is.EqualTo(header[constant.Name]), constant.Name);
            }
            Assert.That(EditorNativeLibrary.ExpectedApiVersion, Is.EqualTo(header["AGSN_API_VERSION"]));
            foreach (NativePixelFormat format in Enum.GetValues(typeof(NativePixelFormat)))
            {
                string name = "AGSN_PXFMT_" + format.ToString().ToUpperInvariant();
                Assert.That(header.ContainsKey(name), name);
                Assert.That((int)format, Is.EqualTo(header[name]), name);
            }
            Assert.That(Enum.GetValues(typeof(NativePixelFormat)).Length,
                Is.EqualTo(header.Keys.Count(k => k.StartsWith("AGSN_PXFMT_"))));
        }

        [TestCase(typeof(SpriteImportTransparency))]
        [TestCase(typeof(FontHeightDefinition))]
        [TestCase(typeof(FontOutlineStyle))]
        [TestCase(typeof(ButtonColorStyle))]
        public void AnEnumOfTheModelHasTheHeadersValues(Type model)
        {
            Match match = Regex.Match(File.ReadAllText(ProjectSamples.FindFile(HEADER)),
                @"// The values of AGS\.Types\." + model.Name + @"\s*\n\s*enum\s+\w+\s*\{(.*?)\}", RegexOptions.Singleline);
            Assert.That(match.Success, "the header has no enum with the values of " + model.Name);
            int[] header = Regex.Matches(match.Groups[1].Value, @"=\s*(-?\d+)").Cast<Match>()
                .Select(m => int.Parse(m.Groups[1].Value)).OrderBy(v => v).ToArray();
            int[] values = Enum.GetValues(model).Cast<object>().Select(v => Convert.ToInt32(v)).OrderBy(v => v).ToArray();
            Assert.That(header, Is.EqualTo(values));
        }

        [Test]
        public void TheLibraryHasTheWrappersInterface()
        {
            NativeLibraryCheck.Require();
            Assert.That(EditorNativeLibrary.AgsVersion, Does.Match(@"^\d+\.\d+\.\d+\.\d+$"));
        }
    }
}
