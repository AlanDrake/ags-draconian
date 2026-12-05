using System;

namespace AGS.Editor
{
    /// <summary>
    /// The texts of the messages that the editor shows the user, where more than one place makes them.
    /// </summary>
    public static class UserMessageText
    {
        /// <summary>
        /// A message followed by the exception's message and its details (GUIController.ShowError).
        /// </summary>
        public static string WithException(string message, Exception ex)
        {
            return string.Format($"{message}{Environment.NewLine}Error: {ex.Message}{Environment.NewLine}{Environment.NewLine}Error details:{Environment.NewLine}{ex.ToString()}");
        }
    }
}
