using Avalonia.Controls;
using Avalonia.Interactivity;

namespace AGS.Editor.Views
{
    /// <summary>
    /// A message or a question of the program (MessageWindow.axaml); a choice's button closes it with the choice.
    /// </summary>
    public partial class MessageWindow : Window
    {
        public MessageWindow()
        {
            InitializeComponent();
        }

        private void ChoiceClick(object sender, RoutedEventArgs e)
        {
            Close((sender as Button)?.Content as string);
        }
    }
}
