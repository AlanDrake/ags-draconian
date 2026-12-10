using AGS.Editor.ViewModels;
using Avalonia.Controls;
using Avalonia.Interactivity;

namespace AGS.Editor.Views
{
    /// <summary>
    /// A line the program asks for (PromptWindow.axaml): OK closes it with the value, Cancel without one.
    /// </summary>
    public partial class PromptWindow : Window
    {
        public PromptWindow()
        {
            InitializeComponent();
            Opened += (sender, e) =>
            {
                ValueBox.Focus();
                ValueBox.SelectAll();
            };
        }

        private void OkClick(object sender, RoutedEventArgs e)
        {
            Close((DataContext as PromptViewModel)?.Value);
        }

        private void CancelClick(object sender, RoutedEventArgs e)
        {
            Close(null);
        }
    }
}
