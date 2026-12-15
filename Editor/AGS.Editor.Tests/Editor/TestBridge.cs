using AGS.Native;
using AGS.Types;
using NUnit.Framework;
using System.IO;

namespace AGS.Editor
{
    /// <summary>
    /// The C++/CLI bridge (AGS.Native) of the tests' process, which starts once in a process: a second Initialize
    /// fails. Every fixture that needs it takes it from here, in any order, and points it at its own folder
    /// (NativeMethods.NewWorkingDirSet, LoadNewSpriteFile); when the fixture ends it gives it back (Release), which
    /// lets the folder's sprite file go. The bridge stops after the last test of the assembly (StopTheTestBridge).
    /// </summary>
    internal static class TestBridge
    {
        private static NativeMethods _native;
        private static string _home;

        /// <summary>
        /// The bridge, started at the first use in a folder of its own that holds the editor's default sprite file.
        /// </summary>
        public static NativeMethods Native
        {
            get
            {
                if (_native == null)
                {
                    Start();
                }
                return _native;
            }
        }

        private static void Start()
        {
            _home = Path.Combine(Path.GetTempPath(), "ags-native-bridge-" + Path.GetRandomFileName());
            Directory.CreateDirectory(_home);
            // The bridge opens the sprite file of the current directory when it starts, the editor's own
            File.Copy(Path.Combine(TestContext.CurrentContext.TestDirectory, ProjectFormat.SPRITE_FILE_NAME),
                Path.Combine(_home, ProjectFormat.SPRITE_FILE_NAME));
            string oldDirectory = Directory.GetCurrentDirectory();
            Directory.SetCurrentDirectory(_home);
            try
            {
                var native = new NativeMethods(AGS.Types.Version.AGS_EDITOR_VERSION);
                native.Initialize();
                _native = native;
            }
            finally
            {
                Directory.SetCurrentDirectory(oldDirectory);
            }
        }

        /// <summary>
        /// Points the bridge back at its own folder and sprite file, so that the folder of the fixture that used it
        /// can be deleted.
        /// </summary>
        public static void Release()
        {
            if (_native == null)
            {
                return;
            }
            string oldDirectory = Directory.GetCurrentDirectory();
            Directory.SetCurrentDirectory(_home);
            try
            {
                _native.NewWorkingDirSet(_home);
                _native.LoadNewSpriteFile();
            }
            finally
            {
                Directory.SetCurrentDirectory(oldDirectory);
            }
        }

        public static void Stop()
        {
            if (_native == null)
            {
                return;
            }
            _native.Shutdown();
            _native = null;
            Directory.Delete(_home, true);
        }
    }
}

/// <summary>
/// Stops the tests' bridge after the last test of the assembly (a SetUpFixture outside any namespace).
/// </summary>
[NUnit.Framework.SetUpFixture]
public class StopTheTestBridge
{
    [NUnit.Framework.OneTimeTearDown]
    public void StopTheBridge()
    {
        AGS.Editor.TestBridge.Stop();
    }
}
