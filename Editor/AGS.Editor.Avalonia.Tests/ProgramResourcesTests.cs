using System.IO;
using System.Linq;
using System.Text.RegularExpressions;
using AGS.Editor.Views;
using Avalonia.Headless.NUnit;
using Avalonia.Media;
using NUnit.Framework;

namespace AGS.Editor
{
    /// <summary>
    /// What the program's views rest on: an icon for every key the core's tree can give, for the layer tree's
    /// marks and for the room document's tools (Icons/ProjectIcons.axaml), and the docking package named in one class only (decision 12), read from
    /// the program's source files as ProgramAssemblyTests reads its project file.
    /// </summary>
    [TestFixture]
    public class ProgramResourcesTests
    {
        private const string DOCK_BRIDGE = "Docking/DockBridge.cs";

        [AvaloniaTest]
        public void EveryIconKeyHasAnImage()
        {
            string[] keys = ProjectTreeNodes.IconKeys.Concat(new[] { IconImages.LAYER_VISIBLE, IconImages.LAYER_HIDDEN, IconImages.LAYER_LOCKED,
                IconImages.LAYER_UNLOCKED }).Concat(IconImages.RoomToolIcons).ToArray();

            Assert.That(keys.Where(key => !(IconImages.Find(key) is DrawingImage)), Is.Empty);
            Assert.That(IconImages.Find("NoSuchIcon"), Is.Null);
            Assert.That(IconImages.Converter.Convert("RoomIcon", typeof(IImage), null, null), Is.SameAs(IconImages.Find("RoomIcon")));
        }

        // The completion list's entries: an icon for each kind (Icons/ScriptIcons.axaml)
        [AvaloniaTest]
        public void EveryKindOfCompletionEntryHasAnImage()
        {
            CompletionKind[] kinds = (CompletionKind[])System.Enum.GetValues(typeof(CompletionKind));
            Assert.That(kinds.Length, Is.EqualTo(12));
            Assert.That(kinds.Where(kind => !(IconImages.Find(ScriptCompletionData.ICON_PREFIX + kind) is DrawingImage)), Is.Empty);
        }

        [Test]
        public void OnlyTheBridgeNamesTheDockingPackage()
        {
            string program = Path.GetDirectoryName(AGS.Types.ProjectSamples.FindFile("Editor/AGS.Editor.Avalonia/AGS.Editor.Avalonia.csproj"));
            var dock = new Regex(@"\bDock\.(Model|Avalonia|Settings|Controls|MarkupExtension|Serializer)\b|\busing\s+Dock\b|xmlns:\w+=""[^""]*Dock\.");
            string[] sources = Directory.GetFiles(program, "*.cs", SearchOption.AllDirectories)
                .Concat(Directory.GetFiles(program, "*.axaml", SearchOption.AllDirectories))
                .Select(file => file.Substring(program.Length + 1).Replace('\\', '/'))
                .Where(file => !file.StartsWith("obj/") && !file.StartsWith("bin/"))
                .ToArray();

            Assert.That(sources, Does.Contain(DOCK_BRIDGE));
            Assert.That(sources.Where(file => dock.IsMatch(File.ReadAllText(Path.Combine(program, file)))), Is.EqualTo(new[] { DOCK_BRIDGE }));
        }
    }
}
