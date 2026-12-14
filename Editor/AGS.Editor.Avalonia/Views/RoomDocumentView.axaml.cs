using System;
using AGS.Editor.ViewModels;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Interactivity;

namespace AGS.Editor.Views
{
    /// <summary>
    /// A room's document (RoomDocumentView.axaml) over a RoomDocumentViewModel. What a binding cannot say is
    /// here: Ctrl with the wheel over the picture zooms by a step; the buttons that run the document's asynchronous
    /// work (the background's and the mask's files).
    /// </summary>
    public partial class RoomDocumentView : UserControl
    {
        public RoomDocumentView()
        {
            InitializeComponent();
            Scroller.AddHandler(PointerWheelChangedEvent, PictureWheel, RoutingStrategies.Tunnel);
        }

        private RoomDocumentViewModel Document
        {
            get { return DataContext as RoomDocumentViewModel; }
        }

        private void PictureWheel(object sender, PointerWheelEventArgs e)
        {
            if (Document is RoomDocumentViewModel document && e.KeyModifiers.HasFlag(KeyModifiers.Control) && e.Delta.Y != 0)
            {
                document.ZoomSteps += Math.Sign(e.Delta.Y);
                e.Handled = true;
            }
        }

        private void ImportBackgroundClick(object sender, RoutedEventArgs e)
        {
            _ = Document?.ImportBackground();
        }

        private void AddBackgroundClick(object sender, RoutedEventArgs e)
        {
            _ = Document?.AddBackground();
        }

        private void DeleteBackgroundClick(object sender, RoutedEventArgs e)
        {
            Document?.DeleteBackground();
        }

        private void ExportBackgroundClick(object sender, RoutedEventArgs e)
        {
            _ = Document?.ExportBackground();
        }

        private void ImportMaskClick(object sender, RoutedEventArgs e)
        {
            _ = Document?.ImportMask();
        }

        private void ExportMaskClick(object sender, RoutedEventArgs e)
        {
            _ = Document?.ExportMask();
        }
    }
}
