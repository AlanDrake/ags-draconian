using System;
using System.Threading;
using Avalonia.Threading;

namespace AGS.Editor.ViewModels
{
    /// <summary>
    /// The progress view over the window while a build's work runs on another thread (IBuildHost.RunWithProgress): the
    /// title, the task's text, a bar (without a total, one that runs), and Cancel, which asks the work to stop (agsbuild
    /// is told on its input, BuildToolRunner). The work's thread reports through IWorkProgress; what it sets is shown on
    /// the UI thread.
    /// </summary>
    public sealed class BuildProgressViewModel : ViewModelBase, IWorkProgress
    {
        private readonly CancellationTokenSource _cancel = new CancellationTokenSource();
        private string _text = string.Empty;
        private int? _total;
        private int? _current;
        private bool _cancelling;

        public BuildProgressViewModel(string title)
        {
            Title = title;
            CancelCommand = new StackCommand(Cancel, () => !_cancelling);
        }

        public string Title { get; }

        /// <summary>
        /// What the work does now: its message, the lines joined.
        /// </summary>
        public string Text
        {
            get { return _text; }
            private set { SetField(ref _text, value); }
        }

        public double Value
        {
            get { return _current ?? 0; }
        }

        public double Maximum
        {
            get { return _total.HasValue && _total.Value > 0 ? _total.Value : 1; }
        }

        public bool IsIndeterminate
        {
            get { return !_total.HasValue || _total.Value <= 0; }
        }

        public bool IsCancelling
        {
            get { return _cancelling; }
        }

        public CancellationToken Token
        {
            get { return _cancel.Token; }
        }

        public StackCommand CancelCommand { get; }

        /// <summary>
        /// Asks the work to stop; it ends at its next check, the tool when it has read the request.
        /// </summary>
        public void Cancel()
        {
            if (_cancelling)
            {
                return;
            }
            _cancelling = true;
            Text = "Cancelling...";
            OnPropertyChanged(nameof(IsCancelling));
            CancelCommand.Refresh();
            _cancel.Cancel();
        }

        // IWorkProgress, from the work's thread
        int? IWorkProgress.Total
        {
            get { return _total; }
            set { Report(value, _current, null); }
        }

        int? IWorkProgress.Current
        {
            get { return _current; }
            set { Report(_total, value, null); }
        }

        string IWorkProgress.Message
        {
            get { return _text; }
            set { Report(_total, _current, value); }
        }

        bool IWorkProgress.AutoFormatProgress { get; set; }

        void IWorkProgress.SetProgress(int current, string message)
        {
            Report(_total, current, message);
        }

        void IWorkProgress.SetProgress(int total, int current, string message, bool autoFormatProgress)
        {
            Report(total, current, message);
        }

        private void Report(int? total, int? current, string message)
        {
            Dispatcher.UIThread.Post(() =>
            {
                _total = total;
                _current = current;
                if (message != null && !_cancelling)
                {
                    Text = message.Replace(Environment.NewLine, ": ");
                }
                OnPropertyChanged(nameof(Value));
                OnPropertyChanged(nameof(Maximum));
                OnPropertyChanged(nameof(IsIndeterminate));
            });
        }
    }
}
