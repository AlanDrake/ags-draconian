namespace AGS.Editor
{
    /// <summary>
    /// The library ags_editor_native itself: its interface's version, which must be the one that this wrapper
    /// follows (ExpectedApiVersion), and the version of AGS that it was built from. A program that cannot find the
    /// library gets a DllNotFoundException at the first call.
    /// </summary>
    public static class EditorNativeLibrary
    {
        /// <summary>
        /// The version of the library's interface (AGSN_API_VERSION) that this wrapper follows.
        /// </summary>
        public const int ExpectedApiVersion = NativeApi.ApiVersion;

        /// <summary>
        /// The version of the interface of the library that answers.
        /// </summary>
        public static int ApiVersion
        {
            get { return NativeApi.agsn_api_version(); }
        }

        /// <summary>
        /// The version of AGS that the library was built from, as "4.00.00.34".
        /// </summary>
        public static string AgsVersion
        {
            get { return NativeApi.FromUtf8(NativeApi.agsn_ags_version()); }
        }
    }
}
