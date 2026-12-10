using System.Linq;
using AGS.Editor.ViewModels;
using Avalonia.Controls;
using Avalonia.Headless.NUnit;
using Avalonia.VisualTree;
using NUnit.Framework;

namespace AGS.Editor
{
    /// <summary>
    /// The names' column of the property grid: a share of the rows' width, half at first, which the splitter changes
    /// and a resize keeps, each column at least MIN_COLUMN_WIDTH where the width allows.
    /// </summary>
    [TestFixture]
    public class PropertyGridLayoutTests
    {
        private static PropertyGridViewModel Grid()
        {
            return new PropertyGridViewModel(null, null);
        }

        [Test]
        public void AWidthGivesHalfToTheNames()
        {
            PropertyGridViewModel grid = Grid();
            Assert.That(grid.NameWidth, Is.EqualTo(PropertyGridViewModel.DEFAULT_NAME_WIDTH), "before the view tells its width");

            grid.ViewWidth = 300;

            Assert.That(grid.NameWidth, Is.EqualTo(150));
        }

        [Test]
        public void AMovedSplitterKeepsItsShareAtAnotherWidth()
        {
            PropertyGridViewModel grid = Grid();
            grid.ViewWidth = 400;

            grid.MoveSplitter(-100);

            Assert.That(grid.NameWidth, Is.EqualTo(100));
            Assert.That(grid.NameShare, Is.EqualTo(0.25));
            grid.ViewWidth = 800;
            Assert.That(grid.NameWidth, Is.EqualTo(200));
        }

        [Test]
        public void EachColumnKeepsItsLeastWidthWhereTheWidthAllows()
        {
            PropertyGridViewModel grid = Grid();
            grid.ViewWidth = 400;

            grid.MoveSplitter(-1000);
            Assert.That(grid.NameWidth, Is.EqualTo(PropertyGridViewModel.MIN_COLUMN_WIDTH));
            grid.MoveSplitter(2000);
            Assert.That(grid.NameWidth, Is.EqualTo(400 - PropertyGridViewModel.MIN_COLUMN_WIDTH));

            grid.ViewWidth = 100;
            Assert.That(grid.NameWidth, Is.InRange(0, 100), "too narrow for both: the share, within the width");
        }
    }

    public partial class ProjectViewsTests
    {
        private double NamePanelWidth(PropertyRowViewModel row)
        {
            return RowView(row).GetVisualDescendants().OfType<StackPanel>().First(panel => panel.Name == "NamePanel").Bounds.Width;
        }

        // The grid made wider: the names take half of the difference
        [AvaloniaTest]
        public void AWiderGridGivesTheNamesHalfOfTheDifference()
        {
            Show();
            ClickNode(CharacterNode("cOne"));
            PropertyRowViewModel row = Grid.FindRow("AnimationDelay");
            double list = _window.Properties.PropertyList.Bounds.Width;
            double names = NamePanelWidth(row);
            Assert.That(names, Is.EqualTo(list / 2).Within(1));

            _window.Width += 400;
            Settle();

            double wider = _window.Properties.PropertyList.Bounds.Width;
            Assert.That(wider, Is.GreaterThan(list + 50));
            Assert.That(NamePanelWidth(row), Is.EqualTo(names + (wider - list) / 2).Within(1));
        }
    }
}
