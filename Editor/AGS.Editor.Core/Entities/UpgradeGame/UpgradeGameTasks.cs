using System;
using System.Collections.Generic;
using AGS.Types;

namespace AGS.Editor
{
    /// <summary>
    /// How a run of upgrade tasks ended (UpgradeGameTasks.Run).
    /// </summary>
    public enum UpgradeGameRunResult
    {
        /// <summary>
        /// Every task ran; the messages may still hold errors of tasks that may be skipped.
        /// </summary>
        Completed,
        /// <summary>
        /// A task that may not be skipped failed; the user was told.
        /// </summary>
        AbortedOnError,
        /// <summary>
        /// A task failed and the user chose not to go on.
        /// </summary>
        CancelledByUser
    }

    /// <summary>
    /// The selection, order and run of the tasks that upgrade a game project. The tasks come from the
    /// editor (the common task and those that its components add); the wizard that lets the user
    /// review them, and the dialog that shows the progress, stay with the editor.
    /// </summary>
    public static class UpgradeGameTasks
    {
        /// <summary>
        /// Selects the tasks of allTasks that apply to the game: those without a version, or for a
        /// newer version or version index than the game's, whose ShouldApplyToGame agrees. The tasks
        /// of the pre-stage come first (the last of them first), those of the post-stage last. When
        /// a task that is not implicit applies and backupTask is not null, backupTask is inserted
        /// before all of them.
        /// </summary>
        public static IUpgradeGameTask[] SelectForGame(Game game, IEnumerable<IUpgradeGameTask> allTasks,
            IUpgradeGameTask backupTask)
        {
            List<IUpgradeGameTask> tasks = new List<IUpgradeGameTask>();
            List<IUpgradeGameTask> preTasks = new List<IUpgradeGameTask>();
            List<IUpgradeGameTask> postTasks = new List<IUpgradeGameTask>();
            var gameVersion = game.SavedXmlVersion;
            var gameVersionIndex = game.SavedXmlVersionIndex;
            bool needBackup = false;
            foreach (var task in allTasks)
            {
                if (((task.GameVersion == null) || // if no version is defined, then run always
                    (gameVersion < task.GameVersion) ||
                    (task.GameVersionIndex.HasValue && gameVersionIndex.HasValue && gameVersionIndex < task.GameVersionIndex))
                    && task.ShouldApplyToGame(game))
                {
                    switch (task.Stage)
                    {
                        case UpgradeGameTaskStage.PreStage: preTasks.Add(task); break;
                        case UpgradeGameTaskStage.PostStage: postTasks.Add(task); break;
                        default: tasks.Add(task); break;
                    }

                    // We request Backup task whenever there's a non-implicit upgrade task;
                    // the reasoning here is that explicit tasks define sensitive updates
                    // that either changes project format, or may potentially alter the game's behavior.
                    needBackup |= !task.Implicit;
                }
            }

            // Insert pre- post- tasks either at the beginning or end of the main task list
            foreach (var task in preTasks)
                tasks.Insert(0, task);
            foreach (var task in postTasks)
                tasks.Add(task);

            // If need a project backup task, always insert one at the beginning of the list
            if (needBackup && backupTask != null)
            {
                tasks.Insert(0, backupTask);
            }

            return tasks.ToArray();
        }

        /// <summary>
        /// Runs the tasks in their order on the game, adding the messages of each task that does not
        /// end the run to errors. A task that throws or reports errors ends the run with
        /// AbortedOnError, after a message to the user, unless it may be skipped
        /// (AllowToSkipIfHadErrors); then, if it asks for it (RequestConfirmationOnErrors), the user
        /// is asked whether to go on, and a no ends the run with CancelledByUser.
        /// </summary>
        public static UpgradeGameRunResult Run(IUpgradeGameTask[] upgradeTasks, Game game, CompileMessages allErrors,
            IWorkProgress progress, IUserMessages user)
        {
            int current = 0;
            int total = upgradeTasks.Length;

            foreach (IUpgradeGameTask task in upgradeTasks)
            {
                progress.SetProgress(total, current, task.Title, autoFormatProgress: true);

                CompileMessages errors = new CompileMessages();
                bool notifiedUserOfError = false;
                try
                {
                    task.Execute(game, progress, errors);
                }
                catch (Exception ex)
                {
                    // Deal with exception
                    string errorMessage = $"An error occured whilst performing operation: \"{task.Title}\".{Environment.NewLine}{Environment.NewLine}Error: {ex.Message}";
                    if (task.AllowToSkipIfHadErrors)
                    {
                        if (task.RequestConfirmationOnErrors)
                        {
                            if (!user.Confirm(errorMessage +
                                $"{Environment.NewLine}{Environment.NewLine}Do you want to proceed and upgrade the game anyway?", MessageBoxIconType.Warning))
                            {
                                return UpgradeGameRunResult.CancelledByUser;
                            }
                            notifiedUserOfError = true;
                        }
                        errors.Add(new CompileError($"An error occured whilst performing operation: \"{task.Title}\".\nError: {ex.Message}"));
                    }
                    else
                    {
                        user.ShowMessage(errorMessage +
                            $"{Environment.NewLine}{Environment.NewLine}The upgrade process will be cancelled.", MessageBoxIconType.Error);
                        return UpgradeGameRunResult.AbortedOnError;
                    }
                }

                // Deal with the errors which occured during this task
                if (errors.HasErrors)
                {
                    string errorMessage = $"One or more errors have occured whilst performing operation: \"{task.Title}\".{Environment.NewLine}{Environment.NewLine}First error: {errors.FirstError.AsString}";
                    if (task.AllowToSkipIfHadErrors)
                    {
                        if (!notifiedUserOfError && task.RequestConfirmationOnErrors)
                        {
                            if (!user.Confirm(errorMessage +
                                $"{Environment.NewLine}{Environment.NewLine}Do you want to proceed and upgrade the game anyway?", MessageBoxIconType.Warning))
                            {
                                return UpgradeGameRunResult.CancelledByUser;
                            }
                        }
                    }
                    else
                    {
                        user.ShowMessage(errorMessage +
                            $"{Environment.NewLine}{Environment.NewLine}The upgrade process will be cancelled.", MessageBoxIconType.Error);
                        return UpgradeGameRunResult.AbortedOnError;
                    }
                }

                // Still running? Merge messages and go to the next task
                allErrors.AddRange(errors);
                current++;
            }

            return UpgradeGameRunResult.Completed;
        }
    }
}
