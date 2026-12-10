using System;
using System.Linq;
using AGS.Editor.ViewModels;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.Primitives;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.LogicalTree;
using Avalonia.Platform.Storage;
using Avalonia.Threading;
using Avalonia.VisualTree;

namespace AGS.Editor.Views
{
    /// <summary>
    /// The property grid (PropertyGridView.axaml) over a PropertyGridViewModel. What a binding cannot say is here: a
    /// text cell commits on Enter and when it loses the focus, Escape puts the value back; the focus in a row selects
    /// it; the multi-line flyout's OK commits; a file cell's button opens the system's file dialog; the splitter moves
    /// the share of the names' column, whose width follows the lists' width; the lists keep their scroll offsets when the
    /// grid makes them again for the same objects.
    /// </summary>
    public partial class PropertyGridView : UserControl
    {
        private PropertyGridViewModel _grid;
        private Vector _propertyOffset;
        private Vector _eventOffset;

        public PropertyGridView()
        {
            InitializeComponent();
            AddHandler(KeyDownEvent, CellKeyDown, RoutingStrategies.Tunnel);
            AddHandler(LostFocusEvent, CellLostFocus, RoutingStrategies.Bubble);
            AddHandler(GotFocusEvent, RowGotFocus, RoutingStrategies.Bubble);
            AddHandler(Button.ClickEvent, ButtonClick, RoutingStrategies.Bubble);
            AddHandler(Thumb.DragDeltaEvent, SplitterDragged, RoutingStrategies.Bubble);
            PropertyList.SizeChanged += ListSizeChanged;
            EventList.SizeChanged += ListSizeChanged;
        }

        protected override void OnDataContextChanged(EventArgs e)
        {
            base.OnDataContextChanged(e);
            if (_grid != null)
            {
                _grid.ItemsRebuilding -= ItemsRebuilding;
                _grid.ItemsRebuilt -= ItemsRebuilt;
            }
            _grid = DataContext as PropertyGridViewModel;
            if (_grid != null)
            {
                _grid.ItemsRebuilding += ItemsRebuilding;
                _grid.ItemsRebuilt += ItemsRebuilt;
            }
        }

        private static ScrollViewer ScrollerOf(ListBox list)
        {
            return list.GetVisualDescendants().OfType<ScrollViewer>().FirstOrDefault();
        }

        private void ItemsRebuilding(object sender, EventArgs e)
        {
            _propertyOffset = ScrollerOf(PropertyList)?.Offset ?? default;
            _eventOffset = ScrollerOf(EventList)?.Offset ?? default;
        }

        // The same objects: the lists stay where they were, once they hold their items again
        private void ItemsRebuilt(object sender, bool sameObjects)
        {
            if (!sameObjects)
            {
                return;
            }
            Vector propertyOffset = _propertyOffset, eventOffset = _eventOffset;
            Dispatcher.UIThread.Post(() =>
            {
                if (ScrollerOf(PropertyList) is ScrollViewer properties)
                {
                    properties.Offset = propertyOffset;
                }
                if (ScrollerOf(EventList) is ScrollViewer events)
                {
                    events.Offset = eventOffset;
                }
            }, DispatcherPriority.Loaded);
        }

        private static PropertyRowViewModel RowOf(object source)
        {
            return (source as Control)?.DataContext as PropertyRowViewModel;
        }

        private static bool IsCell(object source)
        {
            return source is TextBox box && box.Classes.Contains("cell");
        }

        private void CellKeyDown(object sender, KeyEventArgs e)
        {
            PropertyRowViewModel row = RowOf(e.Source);
            if (row == null || !IsCell(e.Source))
            {
                return;
            }
            if (e.Key == Key.Enter)
            {
                row.CommitEdit();
                e.Handled = true;
            }
            else if (e.Key == Key.Escape)
            {
                row.ResetEdit();
                e.Handled = true;
            }
        }

        private void CellLostFocus(object sender, RoutedEventArgs e)
        {
            PropertyRowViewModel row = RowOf(e.Source);
            if (row != null && IsCell(e.Source) && row.EditText != row.Value)
            {
                row.CommitEdit();
            }
        }

        private void RowGotFocus(object sender, FocusChangedEventArgs e)
        {
            PropertyRowViewModel row = RowOf(e.Source);
            if (row != null && DataContext is PropertyGridViewModel grid)
            {
                grid.SelectedRow = row;
            }
        }

        private async void ButtonClick(object sender, RoutedEventArgs e)
        {
            var button = e.Source as Button;
            PropertyRowViewModel row = RowOf(button);
            if (row == null)
            {
                return;
            }
            if (button.Classes.Contains("commitLines"))
            {
                row.CommitEdit();
                button.FindLogicalAncestorOfType<Popup>()?.SetCurrentValue(Popup.IsOpenProperty, false);
                e.Handled = true;
            }
            else if (button.Classes.Contains("function"))
            {
                e.Handled = true;
                row.MakeOrOpenFunction();
            }
            else if (button.Classes.Contains("browse"))
            {
                e.Handled = true;
                TopLevel top = TopLevel.GetTopLevel(this);
                if (top == null)
                {
                    return;
                }
                var files = await top.StorageProvider.OpenFilePickerAsync(new FilePickerOpenOptions { Title = row.DisplayName, AllowMultiple = false });
                string path = files.FirstOrDefault()?.TryGetLocalPath();
                if (path != null)
                {
                    row.EditText = path;
                    row.CommitEdit();
                }
            }
        }

        // The names' column is a share of the rows' width: the grid is told the width of the list that is shown
        private void ListSizeChanged(object sender, SizeChangedEventArgs e)
        {
            if (DataContext is PropertyGridViewModel grid && e.NewSize.Width > 0)
            {
                grid.ViewWidth = e.NewSize.Width;
            }
        }

        private void SplitterDragged(object sender, VectorEventArgs e)
        {
            if (e.Source is Thumb thumb && thumb.Classes.Contains("splitter") && DataContext is PropertyGridViewModel grid)
            {
                grid.MoveSplitter(e.Vector.X);
            }
        }
    }
}
