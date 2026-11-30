using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Text;

namespace AGS.Types
{
    public enum GameColorDepth
    {
        [Description("8-bit color")]
        Palette = 1,
        [Obsolete]
        [Browsable(false)]
        [Description("16-bit (hi-color)")]
        HighColor = 2,
        [Description("32-bit (true-color)")]
        TrueColor = 4
    }
}
