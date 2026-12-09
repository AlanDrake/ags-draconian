using System;
using AGS.Editor.ViewModels;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Interactivity;

namespace AGS.Editor.Views
{
    /// <summary>
    /// A room's document (RoomDocumentView.axaml) over a RoomDocumentViewModel. What a binding cannot say is
    /// here: Ctrl with the wheel over the picture zooms by a step.
    /// </summary>
    public partial class RoomDocumentView : UserControl
    {
        public RoomDocumentView()
        {
            InitializeComponent();
            Scroller.AddHandler(PointerWheelChangedEvent, PictureWheel, RoutingStrategies.Tunnel);
        }

        private void PictureWheel(object sender, PointerWheelEventArgs e)
        {
            if (DataContext is RoomDocumentViewModel document && e.KeyModifiers.HasFlag(KeyModifiers.Control) && e.Delta.Y != 0)
            {
                document.ZoomSteps += Math.Sign(e.Delta.Y);
                e.Handled = true;
            }
        }
    }
}
