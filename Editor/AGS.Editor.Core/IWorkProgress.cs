namespace AGS.Editor
{
    public interface IWorkProgress
    {
        int? Total { get; set; }
        int? Current { get; set; }
        string Message { get; set; }
        bool AutoFormatProgress { get; set; }

        void SetProgress(int current, string message);
        void SetProgress(int total, int current, string message, bool autoFormatProgress);
    }
}
