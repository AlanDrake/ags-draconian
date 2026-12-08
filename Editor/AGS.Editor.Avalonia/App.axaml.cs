using AGS.Editor.ViewModels;
using AGS.Editor.Views;
using Avalonia;
using Avalonia.Controls.ApplicationLifetimes;
using Avalonia.Markup.Xaml;

namespace AGS.Editor
{
    public class App : Application
    {
        public override void Initialize()
        {
            AvaloniaXamlLoader.Load(this);
        }

        // The main window, on the project that the command line names. A test has no desktop lifetime
        // and makes its windows itself
        public override void OnFrameworkInitializationCompleted()
        {
            var desktop = ApplicationLifetime as IClassicDesktopStyleApplicationLifetime;
            if (desktop != null)
            {
                desktop.MainWindow = new MainWindow { DataContext = MainWindowViewModel.ForCommandLine(desktop.Args) };
            }
            base.OnFrameworkInitializationCompleted();
        }
    }
}
