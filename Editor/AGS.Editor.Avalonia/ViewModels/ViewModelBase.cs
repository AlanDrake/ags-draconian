using System.Collections.Generic;
using System.ComponentModel;
using System.Runtime.CompilerServices;

namespace AGS.Editor.ViewModels
{
    /// <summary>
    /// What a view model shares: it tells its views when a property changed.
    /// </summary>
    public abstract class ViewModelBase : INotifyPropertyChanged
    {
        public event PropertyChangedEventHandler PropertyChanged;

        protected void OnPropertyChanged([CallerMemberName] string name = null)
        {
            PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(name));
        }

        // Sets the field and tells the views, when the value is another one; returns whether it was
        protected bool SetField<T>(ref T field, T value, [CallerMemberName] string name = null)
        {
            if (EqualityComparer<T>.Default.Equals(field, value))
            {
                return false;
            }
            field = value;
            OnPropertyChanged(name);
            return true;
        }
    }
}
