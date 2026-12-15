using System;
using NUnit.Framework;

namespace AGS.Editor
{
    /// <summary>
    /// Loads ags_editor_native for the wrapper's tests, or fails them with what to build: the library is not optional
    /// for them, a missing one is a failure and never a skip.
    /// </summary>
    internal static class NativeLibraryCheck
    {
        private const string HowToBuild =
            "ags_editor_native was not found beside the tests ({0}). Build it first: on Windows the solution "
            + "Solutions/AGS.Editor.Full.sln (its project EditorNative.Lib) puts it beside the editor, from where the "
            + "build of the tests copies it; elsewhere `cmake --build <tree> --target ags_editor_native` in a tree "
            + "configured with -DAGS_BUILD_EDITOR_NATIVE=ON, then build the tests with "
            + "-p:AgsEditorNativeDir=<tree>/Editor/Native (Script/linux_jobs.sh editor does both).";

        public static void Require()
        {
            int version;
            try
            {
                version = EditorNativeLibrary.ApiVersion;
            }
            catch (DllNotFoundException e)
            {
                Assert.Fail(string.Format(HowToBuild, e.Message));
                return;
            }
            catch (BadImageFormatException e)
            {
                Assert.Fail(string.Format(HowToBuild, e.Message));
                return;
            }
            Assert.That(version, Is.EqualTo(EditorNativeLibrary.ExpectedApiVersion),
                "the library beside the tests has another interface than the wrapper: build it again");
        }
    }
}
