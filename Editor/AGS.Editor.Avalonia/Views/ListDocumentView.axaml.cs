using System;
using System.ComponentModel;
using System.Linq;
using AGS.Editor.ViewModels;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.Threading;
using Avalonia.VisualTree;

namespace AGS.Editor.Views
{
    /// <summary>
    /// A list document (ListDocumentView.axaml). What a binding cannot say: the selected rows go to the model
    /// (ListDocumentViewModel.Select), and the model's selection comes back after it changed or the rows were read
    /// again; Insert is New, Del deletes the selected rows.
    /// </summary>
    public partial class ListDocumentView : UserControl
    {
        private ListDocumentViewModel _model;
        private bool _showing;

        public ListDocumentView()
        {
            InitializeComponent();
            Rows.SelectionChanged += RowsSelectionChanged;
            Rows.AddHandler(KeyDownEvent, RowsKeyDown, RoutingStrategies.Tunnel);
        }

        protected override void OnDataContextChanged(EventArgs e)
        {
            base.OnDataContextChanged(e);
            if (_model != null)
            {
                _model.SelectionChanged -= ModelSelectionChanged;
                _model.PropertyChanged -= ModelPropertyChanged;
            }
            _model = DataContext as ListDocumentViewModel;
            if (_model != null)
            {
                _model.SelectionChanged += ModelSelectionChanged;
                _model.PropertyChanged += ModelPropertyChanged;
                ShowSelection();
            }
        }

        private void ModelSelectionChanged(object sender, EventArgs e)
        {
            ShowSelection();
        }

        private void ModelPropertyChanged(object sender, PropertyChangedEventArgs e)
        {
            if (e.PropertyName == nameof(ListDocumentViewModel.Rows))
            {
                ShowSelection();
                // the rows made again took the focused row away: the selected row takes the focus, so that Del and
                // Insert go on working
                Dispatcher.UIThread.Post(FocusSelectedRowIfFocusLost);
            }
        }

        private void FocusSelectedRowIfFocusLost()
        {
            var focused = TopLevel.GetTopLevel(this)?.FocusManager?.GetFocusedElement() as Visual;
            if (_model == null || _model.SelectedItems.Count == 0 || (focused != null && !(focused is TopLevel) &&
                TopLevel.GetTopLevel(focused) != null))
            {
                return;
            }
            Rows.UpdateLayout();
            int index = _model.Rows.Select(row => row.Item).ToList().IndexOf(_model.SelectedItems[0]);
            if (index >= 0)
            {
                Rows.ContainerFromIndex(index)?.Focus();
            }
        }

        // The rows of the model's selected elements, selected
        private void ShowSelection()
        {
            if (_model == null)
            {
                return;
            }
            _showing = true;
            try
            {
                Rows.SelectedItems.Clear();
                foreach (ListRowViewModel row in _model.Rows.Where(row => _model.SelectedItems.Contains(row.Item)))
                {
                    Rows.SelectedItems.Add(row);
                }
                if (_model.SelectedItems.Count > 0)
                {
                    ListRowViewModel first = _model.Rows.FirstOrDefault(row => row.Item == _model.SelectedItems[0]);
                    if (first != null)
                    {
                        Rows.ScrollIntoView(first);
                    }
                }
            }
            finally
            {
                _showing = false;
            }
        }

        private void RowsSelectionChanged(object sender, SelectionChangedEventArgs e)
        {
            if (!_showing && _model != null)
            {
                _model.Select(Rows.SelectedItems.OfType<ListRowViewModel>().Select(row => row.Item));
            }
        }

        private void RowsKeyDown(object sender, KeyEventArgs e)
        {
            if (_model == null || e.KeyModifiers != KeyModifiers.None)
            {
                return;
            }
            if (e.Key == Key.Insert)
            {
                _model.New();
                e.Handled = true;
            }
            else if (e.Key == Key.Delete)
            {
                _model.Delete();
                e.Handled = true;
            }
        }
    }
}
