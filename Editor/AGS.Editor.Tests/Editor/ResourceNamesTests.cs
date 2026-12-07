using NUnit.Framework;
using System.Collections.Generic;
using System.Linq;
using System.Reflection;

namespace AGS.Editor
{
    /// <summary>
    /// A form's or control's resources are looked up by its type: ComponentResourceManager(typeof(X)) reads the
    /// manifest resource "&lt;X's full name&gt;.resources". The name comes from the project, not from the code: an
    /// SDK-style project on .NET Framework names a .resx by its folder unless
    /// EmbeddedResourceUseDependentUponConvention is set (Editor/Directory.Build.props), and the forms then throw
    /// when they open.
    /// </summary>
    [TestFixture]
    public class ResourceNamesTests
    {
        private const string Suffix = ".resources";

        private static string[] ResourcesOf(Assembly assembly)
        {
            return assembly.GetManifestResourceNames().Where(n => n.EndsWith(Suffix)).OrderBy(n => n).ToArray();
        }

        private static string[] ResourcesNamedAfterNoType(Assembly assembly)
        {
            var typeNames = new HashSet<string>(assembly.GetTypes().Select(t => t.FullName));
            return ResourcesOf(assembly)
                .Where(n => !typeNames.Contains(n.Substring(0, n.Length - Suffix.Length)))
                .ToArray();
        }

        [Test]
        public void TheEditorsResourcesAreNamedAfterTheirTypes()
        {
            Assembly editor = typeof(GifDecoder).Assembly;

            Assert.That(editor.GetName().Name, Is.EqualTo("AGSEditor"));
            Assert.That(ResourcesOf(editor).Length, Is.GreaterThan(50));
            Assert.That(ResourcesNamedAfterNoType(editor), Is.Empty);
        }

        [Test]
        public void TheControlsResourcesAreNamedAfterTheirTypes()
        {
            Assembly controls = typeof(AGS.Controls.ContextMenuTriggerEventArgs).Assembly;

            Assert.That(controls.GetName().Name, Is.EqualTo("AGS.Controls"));
            Assert.That(ResourcesNamedAfterNoType(controls), Is.Empty);
        }
    }
}
