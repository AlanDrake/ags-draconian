using NUnit.Framework;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text.RegularExpressions;

namespace AGS.Editor
{
    /// <summary>
    /// What the Avalonia program may reference (docs/refactor/AVALONIA.md 3.0): of the editor's
    /// assemblies the model and the core only, and nothing of WinForms. Read from the references that
    /// the compiler wrote into the built assembly, which holds what the code uses, and from the project
    /// file, which holds what it could use. The WinForms editor's assembly is named AGSEditor as the
    /// program is, so the first cannot name it: the project file's references do.
    /// </summary>
    [TestFixture]
    public class ProgramAssemblyTests
    {
        private static readonly Assembly ProgramAssembly = typeof(App).Assembly;

        [Test]
        public void TheProgramUsesNoAssemblyOfTheWinFormsEditor()
        {
            string[] forbidden = { "AGS.Types.WinForms", "AGS.Controls", "AGS.Native", "System.Windows.Forms" };
            string[] references = ProgramAssembly.GetReferencedAssemblies().Select(a => a.Name).ToArray();

            Assert.That(references.Where(name => forbidden.Contains(name) || name.StartsWith("WeifenLuo.")), Is.Empty);
            Assert.That(references.Where(name => name.StartsWith("AGS")).OrderBy(name => name),
                Is.EqualTo(new[] { "AGS.Editor.Core", "AGS.Types" }));
        }

        [Test]
        public void TheProgramsProjectReferencesTheModelAndTheCoreOnly()
        {
            string project = File.ReadAllText(AGS.Types.ProjectSamples.FindFile("Editor/AGS.Editor.Avalonia/AGS.Editor.Avalonia.csproj"));
            string[] projects = Regex.Matches(project, "<ProjectReference Include=\"([^\"]+)\"").Cast<Match>()
                .Select(m => Path.GetFileNameWithoutExtension(m.Groups[1].Value.Replace('\\', '/')))
                .OrderBy(name => name)
                .ToArray();

            Assert.That(projects, Is.EqualTo(new[] { "AGS.Editor.Core", "AGS.Types" }));
            Assert.That(Regex.IsMatch(project, "<Reference\\b"), Is.False, "an assembly referenced by its file");
        }
    }
}
