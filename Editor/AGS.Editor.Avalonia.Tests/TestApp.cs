using Avalonia;
using Avalonia.Headless;

[assembly: AvaloniaTestApplication(typeof(AGS.Editor.TestApp))]

namespace AGS.Editor
{
    /// <summary>
    /// The program's application without a display: a test marked [AvaloniaTest] runs on its UI thread,
    /// makes the program's windows and reads what they hold. Skia draws them, not the headless platform's
    /// own drawing, so that a test can read the pixels of a picture it rendered (CaptureRenderedFrame); it
    /// compares those of the picture's area only, never a whole frame, whose text differs between systems.
    /// </summary>
    public static class TestApp
    {
        public static AppBuilder BuildAvaloniaApp()
        {
            return AppBuilder.Configure<App>().UseSkia()
                .UseHeadless(new AvaloniaHeadlessPlatformOptions { UseHeadlessDrawing = false });
        }
    }
}
