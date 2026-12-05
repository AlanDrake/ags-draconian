using AGS.Types;

namespace AGS.Editor
{
    /// <summary>
    /// An upgrade task (IUpgradeGameTask) that has pages in the Upgrade Game Wizard. The wizard asks
    /// a task that is not implicit for its pages; a task without this interface has none.
    /// </summary>
    public interface IUpgradeGameWizardPages
    {
        /// <summary>
        /// Provides WizardPage control(s) used to represent this upgrade task.
        /// The page implementation may have this IUpgradeGameTask passed into
        /// constructor in order to assign settings right into it.
        /// </summary>
        UpgradeGameWizardPage[] CreateWizardPages(Game game);
    }
}
