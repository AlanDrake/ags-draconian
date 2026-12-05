using AGS.Types;
using NUnit.Framework;
using System;
using System.Collections.Generic;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// UpgradeGameTasks: which upgrade tasks apply to a project and in which order
    /// (SelectForGame), and how a run of them treats a task that fails (Run), with fake tasks, a
    /// fake progress and a fake user. The editor's UpgradeGameManager gives them its tasks, its
    /// backup task, the busy dialog's progress and GUIController.
    /// </summary>
    [TestFixture]
    public class UpgradeGameTasksTests
    {
        private class FakeTask : UpgradeGameTaskBase
        {
            private readonly List<string> _log;
            public bool Applies = true;
            public Exception Throws;
            public List<CompileMessage> Adds = new List<CompileMessage>();

            public FakeTask(string id, List<string> log = null) : base(id)
            {
                _log = log;
                Title = "Task " + id;
                Implicit = true;
                Enabled = true;
            }

            public FakeTask ForVersion(string version, int? versionIndex = null)
            {
                GameVersion = new System.Version(version);
                GameVersionIndex = versionIndex;
                return this;
            }

            public FakeTask Explicit()
            {
                Implicit = false;
                return this;
            }

            public FakeTask AtStage(UpgradeGameTaskStage stage)
            {
                Stage = stage;
                return this;
            }

            public FakeTask MayBeSkipped(bool askFirst)
            {
                AllowToSkipIfHadErrors = true;
                RequestConfirmationOnErrors = askFirst;
                return this;
            }

            public override bool ShouldApplyToGame(Game game)
            {
                return Applies;
            }

            public override void Execute(Game game, IWorkProgress progress, CompileMessages errors)
            {
                if (_log != null)
                {
                    _log.Add(ID);
                }
                if (Throws != null)
                {
                    throw Throws;
                }
                errors.AddRange(Adds);
            }
        }

        private class FakeProgress : IWorkProgress
        {
            public List<string> Steps = new List<string>();

            public int? Total { get; set; }
            public int? Current { get; set; }
            public string Message { get; set; }
            public bool AutoFormatProgress { get; set; }

            public void SetProgress(int current, string message)
            {
                Steps.Add(current + " " + message);
            }

            public void SetProgress(int total, int current, string message, bool autoFormatProgress)
            {
                Steps.Add(current + "/" + total + " " + message);
            }
        }

        private class FakeUser : IUserMessages
        {
            // "<icon>: <text>", in the order they came
            public List<string> Shown = new List<string>();
            public List<string> Asked = new List<string>();
            public Queue<bool> Answers = new Queue<bool>();

            public void ShowMessage(string message, MessageBoxIconType icon)
            {
                Shown.Add(icon + ": " + message);
            }

            public bool Confirm(string message, MessageBoxIconType icon)
            {
                Asked.Add(icon + ": " + message);
                return Answers.Dequeue();
            }
        }

        private static readonly string NL = Environment.NewLine;

        private static Game GameAt(string version, int? versionIndex = null)
        {
            var game = new Game();
            game.SavedXmlVersion = new System.Version(version);
            game.SavedXmlVersionIndex = versionIndex;
            return game;
        }

        private static string[] IDs(IEnumerable<IUpgradeGameTask> tasks)
        {
            return tasks.Select(t => t.ID).ToArray();
        }

        // --- SelectForGame ---

        [Test]
        public void SelectsATaskOfANewerVersionOnly()
        {
            var tasks = new[]
            {
                new FakeTask("older").ForVersion("4.0.0.29"),
                new FakeTask("same").ForVersion("4.0.0.30"),
                new FakeTask("newer").ForVersion("4.0.0.31"),
            };

            Assert.That(IDs(UpgradeGameTasks.SelectForGame(GameAt("4.0.0.30"), tasks, null)), Is.EqualTo(new[] { "newer" }));
        }

        [Test]
        public void SelectsATaskOfANewerVersionIndex()
        {
            // from 3.0.3.2 to 4.0.0.19 the editors froze the version and wrote an index
            var tasks = new[]
            {
                new FakeTask("olderIndex").ForVersion("3.0.3.2", 4000015),
                new FakeTask("sameIndex").ForVersion("3.0.3.2", 4000016),
                new FakeTask("newerIndex").ForVersion("3.0.3.2", 4000017),
                new FakeTask("noIndex").ForVersion("3.0.3.2"),
            };

            Assert.That(IDs(UpgradeGameTasks.SelectForGame(GameAt("3.0.3.2", 4000016), tasks, null)),
                Is.EqualTo(new[] { "newerIndex" }));
        }

        [Test]
        public void AVersionIndexCountsOnlyWhenTheGameHasOne()
        {
            var tasks = new[] { new FakeTask("newerIndex").ForVersion("3.0.3.2", 4000017) };

            Assert.That(UpgradeGameTasks.SelectForGame(GameAt("4.0.0.30"), tasks, null), Is.Empty);
        }

        [Test]
        public void SelectsATaskWithoutAVersionAlways()
        {
            var tasks = new[] { new FakeTask("always") };

            Assert.That(IDs(UpgradeGameTasks.SelectForGame(GameAt("99.0.0.0"), tasks, null)), Is.EqualTo(new[] { "always" }));
        }

        [Test]
        public void ATaskCanRefuseTheGame()
        {
            var refusing = new FakeTask("refusing").ForVersion("4.0.0.31");
            refusing.Applies = false;
            var tasks = new[] { refusing, new FakeTask("always") };

            Assert.That(IDs(UpgradeGameTasks.SelectForGame(GameAt("4.0.0.30"), tasks, null)), Is.EqualTo(new[] { "always" }));
        }

        [Test]
        public void PreStageTasksComeFirstInReverseOrderAndPostStageTasksLast()
        {
            var tasks = new[]
            {
                new FakeTask("post1").AtStage(UpgradeGameTaskStage.PostStage),
                new FakeTask("main1"),
                new FakeTask("pre1").AtStage(UpgradeGameTaskStage.PreStage),
                new FakeTask("main2"),
                new FakeTask("pre2").AtStage(UpgradeGameTaskStage.PreStage),
                new FakeTask("post2").AtStage(UpgradeGameTaskStage.PostStage),
            };

            Assert.That(IDs(UpgradeGameTasks.SelectForGame(GameAt("4.0.0.30"), tasks, null)),
                Is.EqualTo(new[] { "pre2", "pre1", "main1", "main2", "post1", "post2" }));
        }

        [Test]
        public void TheBackupTaskComesFirstWhenATaskThatIsNotImplicitApplies()
        {
            var backup = new FakeTask("backup").Explicit().AtStage(UpgradeGameTaskStage.PreStage);
            var tasks = new[]
            {
                new FakeTask("implicit"),
                new FakeTask("explicit").Explicit(),
                new FakeTask("pre").AtStage(UpgradeGameTaskStage.PreStage),
            };

            Assert.That(IDs(UpgradeGameTasks.SelectForGame(GameAt("4.0.0.30"), tasks, backup)),
                Is.EqualTo(new[] { "backup", "pre", "implicit", "explicit" }));
        }

        [Test]
        public void NoBackupTaskWhenOnlyImplicitTasksApply()
        {
            var backup = new FakeTask("backup").Explicit();
            var notApplying = new FakeTask("explicitNotApplying").Explicit();
            notApplying.Applies = false;
            var tasks = new[] { new FakeTask("implicit"), notApplying, new FakeTask("explicitOld").Explicit().ForVersion("4.0.0.1") };

            Assert.That(IDs(UpgradeGameTasks.SelectForGame(GameAt("4.0.0.30"), tasks, backup)), Is.EqualTo(new[] { "implicit" }));
        }

        [Test]
        public void NoBackupTaskWhenNoneIsGiven()
        {
            var tasks = new[] { new FakeTask("explicit").Explicit() };

            Assert.That(IDs(UpgradeGameTasks.SelectForGame(GameAt("4.0.0.30"), tasks, null)), Is.EqualTo(new[] { "explicit" }));
        }

        // --- Run ---

        private List<string> _log;
        private FakeProgress _progress;
        private FakeUser _user;
        private CompileMessages _messages;

        [SetUp]
        public void SetUp()
        {
            _log = new List<string>();
            _progress = new FakeProgress();
            _user = new FakeUser();
            _messages = new CompileMessages();
        }

        private UpgradeGameRunResult Run(params IUpgradeGameTask[] tasks)
        {
            return UpgradeGameTasks.Run(tasks, GameAt("4.0.0.30"), _messages, _progress, _user);
        }

        private FakeTask Throwing(string id)
        {
            var task = new FakeTask(id, _log);
            task.Throws = new InvalidOperationException("boom");
            return task;
        }

        private FakeTask Failing(string id)
        {
            var task = new FakeTask(id, _log);
            task.Adds.Add(new CompileError("bad"));
            return task;
        }

        private static string ExceptionText(string title)
        {
            return $"An error occured whilst performing operation: \"{title}\".{NL}{NL}Error: boom";
        }

        private static string ErrorsText(string title)
        {
            return $"One or more errors have occured whilst performing operation: \"{title}\".{NL}{NL}First error: bad";
        }

        private static readonly string Cancelled = $"{NL}{NL}The upgrade process will be cancelled.";
        private static readonly string Proceed = $"{NL}{NL}Do you want to proceed and upgrade the game anyway?";

        [Test]
        public void RunsTheTasksInOrderAndTellsTheProgress()
        {
            var result = Run(new FakeTask("a", _log), new FakeTask("b", _log));

            Assert.That(result, Is.EqualTo(UpgradeGameRunResult.Completed));
            Assert.That(_log, Is.EqualTo(new[] { "a", "b" }));
            Assert.That(_progress.Steps, Is.EqualTo(new[] { "0/2 Task a", "1/2 Task b" }));
            Assert.That(_user.Shown, Is.Empty);
            Assert.That(_user.Asked, Is.Empty);
        }

        [Test]
        public void MergesTheMessagesOfEveryTask()
        {
            var warns = new FakeTask("a", _log);
            warns.Adds.Add(new CompileWarning("careful"));
            var informs = new FakeTask("b", _log);
            informs.Adds.Add(new CompileInformation("done"));

            Assert.That(Run(warns, informs), Is.EqualTo(UpgradeGameRunResult.Completed));
            Assert.That(_messages.Select(m => m.Message), Is.EqualTo(new[] { "careful", "done" }));
            Assert.That(_user.Shown, Is.Empty);
        }

        [Test]
        public void ATaskThatThrowsAndMayNotBeSkippedAbortsTheRun()
        {
            var result = Run(Throwing("a"), new FakeTask("b", _log));

            Assert.That(result, Is.EqualTo(UpgradeGameRunResult.AbortedOnError));
            Assert.That(_log, Is.EqualTo(new[] { "a" }));
            Assert.That(_user.Shown, Is.EqualTo(new[] { "Error: " + ExceptionText("Task a") + Cancelled }));
            Assert.That(_user.Asked, Is.Empty);
            Assert.That(_messages, Is.Empty);
        }

        [Test]
        public void ATaskThatThrowsAndMayBeSkippedAddsAnErrorAndTheRunGoesOn()
        {
            var result = Run(Throwing("a").MayBeSkipped(askFirst: false), new FakeTask("b", _log));

            Assert.That(result, Is.EqualTo(UpgradeGameRunResult.Completed));
            Assert.That(_log, Is.EqualTo(new[] { "a", "b" }));
            Assert.That(_messages.Select(m => m.GetType().Name + ": " + m.Message),
                Is.EqualTo(new[] { "CompileError: An error occured whilst performing operation: \"Task a\".\nError: boom" }));
            Assert.That(_user.Shown, Is.Empty);
            Assert.That(_user.Asked, Is.Empty);
        }

        [Test]
        public void ATaskThatThrowsAsksOnceAndTheRunGoesOnWhenTheUserSaysYes()
        {
            _user.Answers.Enqueue(true);

            var result = Run(Throwing("a").MayBeSkipped(askFirst: true), new FakeTask("b", _log));

            Assert.That(result, Is.EqualTo(UpgradeGameRunResult.Completed));
            Assert.That(_log, Is.EqualTo(new[] { "a", "b" }));
            // the error the exception became is not asked about again
            Assert.That(_user.Asked, Is.EqualTo(new[] { "Warning: " + ExceptionText("Task a") + Proceed }));
            Assert.That(_messages.Count, Is.EqualTo(1));
            Assert.That(_user.Shown, Is.Empty);
        }

        [Test]
        public void ATaskThatThrowsCancelsTheRunWhenTheUserSaysNo()
        {
            _user.Answers.Enqueue(false);

            var result = Run(Throwing("a").MayBeSkipped(askFirst: true), new FakeTask("b", _log));

            Assert.That(result, Is.EqualTo(UpgradeGameRunResult.CancelledByUser));
            Assert.That(_log, Is.EqualTo(new[] { "a" }));
            Assert.That(_user.Asked.Count, Is.EqualTo(1));
            Assert.That(_messages, Is.Empty);
        }

        [Test]
        public void ATaskWithErrorsThatMayNotBeSkippedAbortsTheRun()
        {
            var result = Run(new FakeTask("ok", _log), Failing("a"), new FakeTask("b", _log));

            Assert.That(result, Is.EqualTo(UpgradeGameRunResult.AbortedOnError));
            Assert.That(_log, Is.EqualTo(new[] { "ok", "a" }));
            Assert.That(_user.Shown, Is.EqualTo(new[] { "Error: " + ErrorsText("Task a") + Cancelled }));
            // the failed task's messages are not merged
            Assert.That(_messages, Is.Empty);
        }

        [Test]
        public void ATaskWithErrorsThatMayBeSkippedKeepsItsErrorsAndTheRunGoesOn()
        {
            var result = Run(Failing("a").MayBeSkipped(askFirst: false), new FakeTask("b", _log));

            Assert.That(result, Is.EqualTo(UpgradeGameRunResult.Completed));
            Assert.That(_log, Is.EqualTo(new[] { "a", "b" }));
            Assert.That(_messages.Select(m => m.Message), Is.EqualTo(new[] { "bad" }));
            Assert.That(_user.Shown, Is.Empty);
            Assert.That(_user.Asked, Is.Empty);
        }

        [Test]
        public void ATaskWithErrorsAsksAndTheRunGoesOnWhenTheUserSaysYes()
        {
            _user.Answers.Enqueue(true);

            var result = Run(Failing("a").MayBeSkipped(askFirst: true), new FakeTask("b", _log));

            Assert.That(result, Is.EqualTo(UpgradeGameRunResult.Completed));
            Assert.That(_log, Is.EqualTo(new[] { "a", "b" }));
            Assert.That(_user.Asked, Is.EqualTo(new[] { "Warning: " + ErrorsText("Task a") + Proceed }));
            Assert.That(_messages.Select(m => m.Message), Is.EqualTo(new[] { "bad" }));
        }

        [Test]
        public void ATaskWithErrorsCancelsTheRunWhenTheUserSaysNo()
        {
            _user.Answers.Enqueue(false);

            var result = Run(Failing("a").MayBeSkipped(askFirst: true), new FakeTask("b", _log));

            Assert.That(result, Is.EqualTo(UpgradeGameRunResult.CancelledByUser));
            Assert.That(_log, Is.EqualTo(new[] { "a" }));
            Assert.That(_messages, Is.Empty);
        }

        [Test]
        public void AWarningDoesNotStopATaskThatMayNotBeSkipped()
        {
            var warns = new FakeTask("a", _log);
            warns.Adds.Add(new CompileWarning("careful"));

            var result = Run(warns, new FakeTask("b", _log));

            Assert.That(result, Is.EqualTo(UpgradeGameRunResult.Completed));
            Assert.That(_log, Is.EqualTo(new[] { "a", "b" }));
            Assert.That(_user.Shown, Is.Empty);
        }
    }
}
