using AGS.Editor.ViewModels;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Interactivity;

namespace AGS.Editor.Views
{
    /// <summary>
    /// A dialog's document (DialogDocumentView.axaml). What a binding cannot say: an option's text box commits its text
    /// on Enter and when it loses the focus, Escape puts the option's text back (the grid's text cell's rules); the model
    /// is told whether its script part has the focus.
    /// </summary>
    public partial class DialogDocumentView : UserControl
    {
        public DialogDocumentView()
        {
            InitializeComponent();
            OptionList.AddHandler(KeyDownEvent, OptionKeyDown, RoutingStrategies.Tunnel);
            OptionList.AddHandler(LostFocusEvent, OptionLostFocus, RoutingStrategies.Bubble);
            ScriptView.PropertyChanged += (sender, e) =>
            {
                if (e.Property == IsKeyboardFocusWithinProperty)
                {
                    ScriptFocusChanged();
                }
            };
        }

        private void ScriptFocusChanged()
        {
            if (DataContext is DialogDocumentViewModel model)
            {
                model.ScriptFocused = ScriptView.IsKeyboardFocusWithin;
            }
        }

        private static PropertyRowViewModel TextRowOf(RoutedEventArgs e)
        {
            return e.Source is TextBox box && box.DataContext is DialogOptionRowViewModel option ? option.Text : null;
        }

        private void OptionKeyDown(object sender, KeyEventArgs e)
        {
            PropertyRowViewModel row = TextRowOf(e);
            if (row == null)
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

        private void OptionLostFocus(object sender, RoutedEventArgs e)
        {
            TextRowOf(e)?.CommitEdit();
        }
    }
}
