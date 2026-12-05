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
    /// Not checked yet: that AGS.Types references no System.Windows.Forms (PLAN.md 6.0 step 2 removes
    /// its last uses).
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
                "System.Windows.Forms", "AGS.Controls", "AGSEditor", "AGS.Native", "WeifenLuo.*");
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

        [Test]
        public void CoreSourcesUseOnlyTheDrawingPrimitives()
        {
            // The core references System.Drawing for Color, Point, Size and Rectangle only; on .NET
            // Framework that assembly holds Bitmap, Graphics and the rest too, so its sources are read
            // instead: a type name, not a member of the same name (a GUI button's Image), outside comments
            const string types = "(Bitmap|Graphics|Icon|Image|Brush|Brushes|SolidBrush|Pen|Pens)";
            var forbidden = new Regex(@"(?<![\w.])" + types + @"\b|System\.Drawing\." + types + @"\b|System\.Windows\.Forms");
            string[] files = Directory.GetFiles(AGS.Types.ProjectSamples.FindFile(@"Editor\AGS.Editor.Core"), "*.cs",
                SearchOption.AllDirectories);
            string[] found = files
                .SelectMany(f => File.ReadAllLines(f).Select((line, i) =>
                    Path.GetFileName(f) + "(" + (i + 1) + "): " + Regex.Replace(line, "//.*$", "").Trim()))
                .Where(line => forbidden.IsMatch(line.Substring(line.IndexOf("): ") + 3)))
                .ToArray();

            Assert.That(files.Length, Is.GreaterThan(10));
            Assert.That(found, Is.Empty);
        }

        [Test]
        public void ControlsReferenceNoEditorAssembly()
        {
            AssertReferencesNone(typeof(AGS.Controls.ContextMenuTriggerEventArgs).Assembly,
                "AGSEditor", "AGS.Editor.Core");
        }

        [Test]
        public void TypesReferenceNoEditorAssembly()
        {
            AssertReferencesNone(typeof(AGS.Types.Game).Assembly,
                "AGSEditor", "AGS.Editor.Core", "AGS.Controls");
        }

        [Test]
        public void TheAssembliesAreTheEditorsOwn()
        {
            // guards the tests above against a type that moved to another assembly
            Assert.That(typeof(IWorkProgress).Assembly.GetName().Name, Is.EqualTo("AGS.Editor.Core"));
            Assert.That(typeof(AGS.Controls.ContextMenuTriggerEventArgs).Assembly.GetName().Name, Is.EqualTo("AGS.Controls"));
            Assert.That(typeof(AGS.Types.Game).Assembly.GetName().Name, Is.EqualTo("AGS.Types"));
        }
    }
}
