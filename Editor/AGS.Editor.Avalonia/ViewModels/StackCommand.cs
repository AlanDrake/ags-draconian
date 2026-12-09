using System;
using System.Windows.Input;

namespace AGS.Editor.ViewModels
{
    /// <summary>
    /// A menu command of the main window: what it runs, and whether it can run now, which the window's model tells
    /// again when it changed (Refresh).
    /// </summary>
    public sealed class StackCommand : ICommand
    {
        private readonly Action _run;
        private readonly Func<bool> _canRun;

        public StackCommand(Action run, Func<bool> canRun)
        {
            _run = run;
            _canRun = canRun;
        }

        public event EventHandler CanExecuteChanged;

        public bool CanExecute(object parameter)
        {
            return _canRun();
        }

        public void Execute(object parameter)
        {
            if (_canRun())
            {
                _run();
            }
        }

        public void Refresh()
        {
            CanExecuteChanged?.Invoke(this, EventArgs.Empty);
        }
    }
}
