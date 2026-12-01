using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Text;

namespace AGS.Types
{
    // The levels below 3.99 are gone: the script API header declares nothing that only they have.
    // A project that names one is read as the lowest level there is.
    /// <summary>
    /// Defines a version of Script API, corresponding to particular AGS release
    /// </summary>
    [DeserializeConvertValue("v321", "v399")]
    [DeserializeConvertValue("v330", "v399")]
    [DeserializeConvertValue("v334", "v399")]
    [DeserializeConvertValue("v335", "v399")]
    [DeserializeConvertValue("v340", "v399")]
    [DeserializeConvertValue("v341", "v399")]
    [DeserializeConvertValue("v350", "v399")]
    [DeserializeConvertValue("v3507", "v399")]
    [DeserializeConvertValue("v351", "v399")]
    [DeserializeConvertValue("v360", "v399")]
    [DeserializeConvertValue("v36026", "v399")]
    [DeserializeConvertValue("v361", "v399")]
    [DeserializeConvertValue("v362", "v399")]
    [DeserializeConvertValue("v363", "v399")]
    public enum ScriptAPIVersion
    {
        // Define API constant value as AGS version represented as NN,NN,NN,NN:
        // e.g. 3.6.0     is 03,06,00,00 (3060000),
        //      4.12.3.25 is 04,12,03,25 (4120325), and so on
        // TODO: invent better names for 399/400 versions, for user convenience;
        // maybe hide some of the early alpha values from selection?
        [Description("3.99.x Alpha")]
        v399 = 3990000,
        [Description("4.0.0 Alpha 8")]
        v400 = 4000003,
        [Description("4.0.0 Alpha 12")]
        v400_07 = 4000007,
        [Description("4.0.0 Alpha 18")]
        v400_14 = 4000014,
        [Description("4.0.0 Alpha 20")]
        v400_16 = 4000016,
        [Description("4.0.0 Alpha 22")]
        v400_18 = 4000018,
        [Description("4.0.0 Alpha 28")]
        v400_24 = 4000024,
        [Description("4.0.0 Beta")]
        v400_33 = 4000033,
        [Description("4.0.0.34 Draconian")]
        v400_34 = 4000034,
        // Highest constant is used for automatic upgrade to new API when
        // the game is loaded in the newer version of the Editor
        [Description("Latest version")]
        Highest = Int32.MaxValue,
    }
}
