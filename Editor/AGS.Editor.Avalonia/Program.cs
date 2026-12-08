using System;
using Avalonia;

namespace AGS.Editor
{
    public static class Program
    {
        /// <summary>
        /// The application on the system's windowing platform. The headless tests configure App
        /// themselves, without a platform.
        /// </summary>
        public static AppBuilder BuildAvaloniaApp()
        {
            return AppBuilder.Configure<App>().UsePlatformDetect().WithInterFont().LogToTrace();
        }

        // AGSEditor [<Game.agf>]
        [STAThread]
        public static int Main(string[] args)
        {
            return BuildAvaloniaApp().StartWithClassicDesktopLifetime(args);
        }
    }
}
