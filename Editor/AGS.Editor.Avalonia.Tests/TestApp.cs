using Avalonia;
using Avalonia.Headless;

[assembly: AvaloniaTestApplication(typeof(AGS.Editor.TestApp))]

namespace AGS.Editor
{
    /// <summary>
    /// The program's application without a display: a test marked [AvaloniaTest] runs on its UI thread,
    /// makes the program's windows and reads what they hold. Nothing is drawn (the headless platform's
    /// own drawing), so a test compares what a view holds, not pixels.
    /// </summary>
    public static class TestApp
    {
        public static AppBuilder BuildAvaloniaApp()
        {
            return AppBuilder.Configure<App>().UseHeadless(new AvaloniaHeadlessPlatformOptions());
        }
    }
}
