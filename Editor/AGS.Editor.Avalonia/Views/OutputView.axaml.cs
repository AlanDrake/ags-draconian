using AGS.Editor.ViewModels;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Interactivity;

namespace AGS.Editor.Views
{
    /// <summary>
    /// The output panel (OutputView.axaml) over an OutputViewModel; a double click or Enter on a message opens its script
    /// (OutputViewModel.Open).
    /// </summary>
    public partial class OutputView : UserControl
    {
        public OutputView()
        {
            InitializeComponent();
            List.DoubleTapped += (sender, e) => OpenSelected();
            List.AddHandler(KeyDownEvent, ListKeyDown, RoutingStrategies.Tunnel);
        }

        /// <summary>
        /// Opens the selected message's script, as a double click or Enter does; whether it did.
        /// </summary>
        public bool OpenSelected()
        {
            var model = DataContext as OutputViewModel;
            return model != null && model.Open(model.Selected);
        }

        private void ListKeyDown(object sender, KeyEventArgs e)
        {
            if (e.Key == Key.Enter && e.KeyModifiers == KeyModifiers.None && OpenSelected())
            {
                e.Handled = true;
            }
        }
    }
}
