using NUnit.Framework;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text.RegularExpressions;

namespace AGS.Editor
{
    /// <summary>
    /// The direction of the dependencies between the editor's assemblies (docs/refactor/PLAN.md 6.3),
    /// read from the references the compiler wrote into the built assemblies: the editor's logic in
    /// AGS.Editor.Core and the project model in AGS.Types know no user interface, and the controls know
    /// no editor. A reference that the code does not use is not written by the compiler, so a project
    /// reference alone does not fail these tests; a use does.
    ///
    /// What the WinForms editor shows to its components and plugins (panes, menu commands, templates, the
    /// controller interfaces) is in AGS.Types.WinForms, which only the editor and AGS.Native use
    /// (PLAN.md 6.0 step 2).
    /// </summary>
    [TestFixture]
    public class CoreAssemblyTests
    {
        private static void AssertReferencesNone(Assembly assembly, params string[] forbidden)
        {
            string[] references = assembly.GetReferencedAssemblies().Select(a => a.Name).ToArray();
            string[] found = references
                .Where(name => forbidden.Any(f => f.EndsWith(".*") ? name.StartsWith(f.Substring(0, f.Length - 1)) : name == f))
                .ToArray();
            Assert.That(found, Is.Empty, assembly.GetName().Name + " references " + string.Join(", ", found));
        }

        [Test]
        public void CoreReferencesNoUserInterfaceAndNoEditor()
        {
            AssertReferencesNone(typeof(IWorkProgress).Assembly,
                "System.Windows.Forms", "AGS.Types.WinForms", "AGS.Controls", "AGSEditor", "AGS.Native", "WeifenLuo.*");
        }

        // The framework's assemblies are signed with one of Microsoft's two keys
        private static readonly string[] FrameworkKeys = { "b77a5c561934e089", "b03f5f7f11d50a3a" };

        [Test]
        public void CoreReferencesOnlyTheFrameworkTheTypesAndNewtonsoftJson()
        {
            string[] others = typeof(IWorkProgress).Assembly.GetReferencedAssemblies()
                .Where(a => !FrameworkKeys.Contains(string.Concat(a.GetPublicKeyToken().Select(b => b.ToString("x2")))))
                .Select(a => a.Name)
                .OrderBy(n => n)
                .ToArray();

            Assert.That(others, Is.EqualTo(new[] { "AGS.Types", "Newtonsoft.Json" }));
        }

        // The lines of a project's sources that name a type of System.Drawing other than Color, Point, Size
        // and Rectangle, or System.Windows.Forms. On .NET Framework the assembly System.Drawing holds Bitmap,
        // Graphics and the rest beside those four, so the sources are read instead of the references,
        // outside comments and texts. 'ambiguous' are type names that a member of the model has too (a GUI button's
        // Image, a compile message's Icon): they count where a declaration, a 'new', a 'typeof' or a type
        // argument uses them.
        private static string[] LinesThatDraw(string projectFolder, out int fileCount)
        {
            const string types = "(Bitmap|Graphics|Brush|Brushes|SolidBrush|Pen|Pens)";
            const string ambiguous = "(Icon|Image)";
            var forbidden = new Regex(@"(?<![\w.])" + types + @"\b"
                + @"|(?<![\w.])" + ambiguous + @"\s+_?[A-Za-z]\w*\s*([;=,)({]|in\b|$)"
                + @"|\b(new|typeof\s*\()\s*" + ambiguous + @"\b|<\s*" + ambiguous + @"\s*[>,]"
                + @"|System\.Drawing\.(" + types + "|" + ambiguous + @"|Font)\b"
                + @"|System\.Windows\.Forms");
            string[] files = Directory.GetFiles(AGS.Types.ProjectSamples.FindFile(projectFolder), "*.cs",
                    SearchOption.AllDirectories)
                .Where(f => !f.Contains(@"\obj\") && !f.Contains(@"\bin\"))
                .ToArray();
            fileCount = files.Length;
            return files
                .SelectMany(f => File.ReadAllLines(f).Select((line, i) =>
                    Path.GetFileName(f) + "(" + (i + 1) + "): "
                    + Regex.Replace(Regex.Replace(line, "\"[^\"]*\"", "\"\""), "//.*$", "").Trim()))
                .Where(line => forbidden.IsMatch(line.Substring(line.IndexOf("): ") + 3)))
                .ToArray();
        }

        [Test]
        public void CoreSourcesUseOnlyTheDrawingPrimitives()
        {
            int fileCount;
            string[] found = LinesThatDraw(@"Editor\AGS.Editor.Core", out fileCount);

            Assert.That(fileCount, Is.GreaterThan(10));
            Assert.That(found, Is.Empty);
        }

        [Test]
        public void TypesSourcesUseOnlyTheDrawingPrimitives()
        {
            int fileCount;
            string[] found = LinesThatDraw(@"Editor\AGS.Types", out fileCount);

            Assert.That(fileCount, Is.GreaterThan(100));
            Assert.That(found, Is.Empty);
        }

        [Test]
        public void ControlsReferenceNoEditorAssembly()
        {
            AssertReferencesNone(typeof(AGS.Controls.ContextMenuTriggerEventArgs).Assembly,
                "AGSEditor", "AGS.Editor.Core", "AGS.Types.WinForms");
        }

        [Test]
        public void TypesReferenceNoUserInterfaceAndNoEditor()
        {
            AssertReferencesNone(typeof(AGS.Types.Game).Assembly,
                "System.Windows.Forms", "AGS.Types.WinForms", "AGSEditor", "AGS.Editor.Core", "AGS.Controls");
        }

        [Test]
        public void TheWinFormsTypesReferenceOnlyTheFrameworkAndTheTypes()
        {
            string[] others = typeof(AGS.Types.MenuCommand).Assembly.GetReferencedAssemblies()
                .Where(a => !FrameworkKeys.Contains(string.Concat(a.GetPublicKeyToken().Select(b => b.ToString("x2")))))
                .Select(a => a.Name)
                .ToArray();

            Assert.That(others, Is.EqualTo(new[] { "AGS.Types" }));
        }

        [Test]
        public void TheAssembliesAreTheEditorsOwn()
        {
            // guards the tests above against a type that moved to another assembly
            Assert.That(typeof(IWorkProgress).Assembly.GetName().Name, Is.EqualTo("AGS.Editor.Core"));
            Assert.That(typeof(AGS.Controls.ContextMenuTriggerEventArgs).Assembly.GetName().Name, Is.EqualTo("AGS.Controls"));
            Assert.That(typeof(AGS.Types.Game).Assembly.GetName().Name, Is.EqualTo("AGS.Types"));
            Assert.That(typeof(AGS.Types.MenuCommand).Assembly.GetName().Name, Is.EqualTo("AGS.Types.WinForms"));
        }
    }
}
