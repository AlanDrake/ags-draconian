using System;
using System.Diagnostics;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Threading;
using System.Threading.Tasks;
using AGS.Editor.Build;
using AGS.Editor.ViewModels;
using AGS.Editor.Views;
using AGS.Types;
using Avalonia.Controls;
using Avalonia.Headless;
using Avalonia.Headless.NUnit;
using Avalonia.Input;
using Avalonia.Threading;
using Avalonia.VisualTree;
using AvaloniaEdit.Search;
using NUnit.Framework;

namespace AGS.Editor
{
    /// <summary>
    /// The output panel, the build and the run on the same copy of the sample, with a stand-in of agsbuild and of the
    /// engine (FakeTool) in a tools folder named by --tools-dir: the panel lists a message with its script and line and
    /// opens it; a build shows its progress, lists its messages and says its result; Cancel ends it with the core's
    /// message; a modified document's text is what the tool reads; a folder without agsbuild gives one error; Run starts
    /// the engine, Stop ends it; --compile prints the messages and returns 0. Also the status area's caret and the search
    /// panel's replace.
    /// </summary>
    public partial class ProjectViewsTests
    {
        private const string WARNING_TEXT = "a warning of the test";

        private static readonly string[] SuccessWithWarning =
        {
            @"{""event"":""start"",""tasks"":1}",
            @"{""event"":""task"",""task"":""agscc:GlobalScript.asc"",""state"":""running""}",
            @"{""event"":""diagnostic"",""severity"":""warning"",""tool"":""agscc"",""task"":""agscc:GlobalScript.asc""," +
                @"""file"":""GlobalScript.asc"",""line"":3,""message"":""" + WARNING_TEXT + @"""}",
            @"{""event"":""task"",""task"":""agscc:GlobalScript.asc"",""state"":""success""}",
            @"{""event"":""progress"",""done"":1,""total"":1}",
            @"{""event"":""end"",""result"":""success"",""errors"":0,""warnings"":1}",
        };

        // The files the sample's audio clips name, which a build copies into the audio cache, and the rooms' scripts,
        // backgrounds and masks, which a build checks (the sample has none)
        private void WriteSounds()
        {
            Directory.CreateDirectory(Path.Combine(_projectDir, "Sounds"));
            File.WriteAllBytes(Path.Combine(_projectDir, "Sounds", "silence-1sec.ogg"), new byte[] { 0x4F, 0x67, 0x67, 0x53 });
            byte[] background = PngFiles.Palette(640, 400, 8, new byte[640 * 400], PngFiles.Colors(256), null, 0);
            byte[] mask = PngFiles.Palette(320, 200, 8, new byte[320 * 200], PngFiles.Colors(256), null, 0);
            foreach (string room in new[] { "1", "2" })
            {
                string folder = Path.Combine(_projectDir, "Rooms", room);
                File.WriteAllText(Path.Combine(folder, "room" + room + ".asc"), "// room " + room + "\r\n");
                File.WriteAllBytes(Path.Combine(folder, "background0.png"), background);
                foreach (string name in new[] { "hotspots", "walkbehinds", "walkableareas", "regions" })
                {
                    File.WriteAllBytes(Path.Combine(folder, name + ".png"), mask);
                }
            }
        }

        // A tools folder in the project's copy with the stand-in under agsbuild's and the engine's names, each told
        // what to do by its lines (FakeTool)
        private string ToolsFolder(IEnumerable<string> agsbuild, IEnumerable<string> engine = null)
        {
            WriteSounds();
            string tools = Path.Combine(_projectDir, "tools");
            Directory.CreateDirectory(tools);
            string fake = Path.Combine(AppContext.BaseDirectory, "FakeTool");
            foreach (string file in Directory.GetFiles(fake, "faketool.*"))
            {
                File.Copy(file, Path.Combine(tools, Path.GetFileName(file)), true);
            }
            string host = Path.Combine(fake, OperatingSystem.IsWindows() ? "faketool.exe" : "faketool");
            CopyTool(host, tools, ToolFiles.FileName("agsbuild"), agsbuild);
            CopyTool(host, tools, ToolFiles.EngineFileName, engine ?? new[] { "exit 0" });
            return tools;
        }

        private static void CopyTool(string host, string tools, string name, IEnumerable<string> lines)
        {
            File.Copy(host, Path.Combine(tools, name), true);
            File.WriteAllLines(Path.Combine(tools, Path.GetFileNameWithoutExtension(name) + ".lines"), lines);
        }

        // The window on the project with the tools' folder, its messages recorded
        private MainWindow ShowWithTools(string tools)
        {
            MainWindowViewModel model = MainWindowViewModel.ForCommandLine(new[] { _gameFile, ProgramOptions.TOOLS_DIR, tools });
            _dialogs = new RecordingDialogs();
            model.Dialogs = _dialogs;
            _window = new MainWindow { DataContext = model, Width = 1400, Height = 900 };
            _window.Show();
            Dispatcher.UIThread.RunJobs();
            return _window;
        }

        // Settles the window until the condition holds, for at most the time given
        private static bool SettleUntil(Func<bool> condition, int milliseconds = 20000)
        {
            var clock = Stopwatch.StartNew();
            while (!condition())
            {
                if (clock.ElapsedMilliseconds > milliseconds)
                {
                    return false;
                }
                Thread.Sleep(20);
                Settle();
            }
            return true;
        }

        [AvaloniaTest]
        public void TheOutputPanelListsAMessageWithItsScriptAndLineAndOpensIt()
        {
            WriteScripts();
            Show();
            var output = Model.Output;
            output.Show(new CompileMessage[]
            {
                new CompileInformation("a note"),
                new CompileError("an error of the test", "GlobalScript.asc", 4),
            });
            Settle();

            Assert.That(output.Lines.Select(line => line.Kind), Is.EqualTo(new[] { "Error", "Information" }), "the errors first");
            OutputLineViewModel error = output.Lines[0];
            Assert.That((error.Text, error.ScriptName, error.LineText), Is.EqualTo(("an error of the test", "GlobalScript.asc", "4")));
            Assert.That(output.Lines[1].CanOpen, Is.False);
            Assert.That(_window.Docking.OutputShown, Is.True);
            Assert.That(_window.Output.List.ItemCount, Is.EqualTo(2));

            // Enter on the selected message opens the script at the line
            _window.Output.List.SelectedItem = error;
            _window.Output.List.ContainerFromIndex(0).Focus();
            Settle();
            _window.KeyPress(Key.Enter, RawInputModifiers.None, PhysicalKey.Enter, null);
            _window.KeyRelease(Key.Enter, RawInputModifiers.None, PhysicalKey.Enter, null);
            Settle();
            var document = Model.ActiveDocument as ScriptDocumentViewModel;
            Assert.That(document, Is.Not.Null, "a script's document, focused: " + _window.FocusManager?.GetFocusedElement());
            Assert.That(document.Script.FileName, Is.EqualTo("GlobalScript.asc"));
            Assert.That(document.Document.GetLineByOffset(document.CaretOffset).LineNumber, Is.EqualTo(4));

            // the double click's way (OutputView.OpenSelected), on a script that is not open
            output.Show(new[] { new CompileWarning("a warning of tap", "tap.asc", 2) });
            _window.Output.List.SelectedItem = output.Lines[0];
            Assert.That(_window.Output.OpenSelected(), Is.True);
            Settle();
            var tap = (ScriptDocumentViewModel)Model.ActiveDocument;
            Assert.That(tap.Script.FileName, Is.EqualTo("tap.asc"));
            Assert.That(tap.Document.GetLineByOffset(tap.CaretOffset).LineNumber, Is.EqualTo(2));
            Assert.That(_window.Output.OpenSelected(), Is.True, "again: the same document");
            Assert.That(Model.Documents.Count, Is.EqualTo(2));
        }

        [AvaloniaTest]
        public void ABuildShowsItsProgressListsItsMessagesAndSaysItsResult()
        {
            WriteScripts();
            string tools = ToolsFolder(SuccessWithWarning.Take(2).Concat(new[] { "sleep 1500" }).Concat(SuccessWithWarning.Skip(2)));
            ShowWithTools(tools);
            var seen = new List<string>();
            bool overlayShown = false, buildDisabled = false, saveDisabled = false;
            Model.PropertyChanged += (sender, e) =>
            {
                if (e.PropertyName == nameof(MainWindowViewModel.Progress) && Model.Progress != null)
                {
                    Model.Progress.PropertyChanged += (s, args) =>
                    {
                        if (args.PropertyName == nameof(BuildProgressViewModel.Text))
                        {
                            seen.Add(Model.Progress?.Text);
                            Settle();
                            overlayShown |= _window.ProgressView.IsVisible;
                            buildDisabled |= !Model.BuildCommand.CanExecute(null) && !_window.BuildItem.IsEffectivelyEnabled;
                            saveDisabled |= !Model.SaveCommand.CanExecute(null);
                        }
                    };
                }
            };

            CompileMessages messages = Model.Build(false);
            Settle();

            Assert.That(messages.Select(m => m.Message), Does.Contain(WARNING_TEXT));
            Assert.That(messages.HasErrors, Is.False, string.Join(Environment.NewLine, messages.Select(m => m.AsString)));
            Assert.That(seen, Has.Some.Contains("agscc:GlobalScript.asc"), "the tool's task in the progress view");
            Assert.That(overlayShown, Is.True, "the progress view over the window");
            Assert.That(buildDisabled && saveDisabled, Is.True, "the build commands and the save while it ran");
            Assert.That(Model.Progress, Is.Null);
            Assert.That(_window.ProgressView.IsVisible, Is.False);
            Assert.That(Model.BuildCommand.CanExecute(null) && Model.SaveCommand.CanExecute(null), Is.True);
            OutputLineViewModel warning = Model.Output.Lines.Single(line => line.Text == WARNING_TEXT);
            Assert.That((warning.Kind, warning.ScriptName, warning.LineNumber), Is.EqualTo(("Warning", "GlobalScript.asc", 3)));
            Assert.That(_window.Docking.OutputShown, Is.True);
            Assert.That(Model.StatusText, Is.EqualTo("The game compiled with 1 warning"));
            Assert.That(_window.StatusText.Text, Is.EqualTo(Model.StatusText));
        }

        [AvaloniaTest]
        public void CancelEndsTheBuildWithTheEditorsMessage()
        {
            WriteScripts();
            string tools = ToolsFolder(new[]
            {
                @"{""event"":""start"",""tasks"":1}",
                @"{""event"":""task"",""task"":""agscc:GlobalScript.asc"",""state"":""running""}",
                "waitcancel",
                @"{""event"":""task"",""task"":""agscc:GlobalScript.asc"",""state"":""cancelled""}",
                @"{""event"":""end"",""result"":""cancelled"",""errors"":0,""warnings"":0}",
                "exit 2",
            });
            ShowWithTools(tools);
            // Cancel is pressed once the tool told its task: from another thread, as the user's click comes in the frame
            Model.PropertyChanged += (sender, e) =>
            {
                BuildProgressViewModel progress = Model.Progress;
                if (e.PropertyName == nameof(MainWindowViewModel.Progress) && progress != null)
                {
                    Task.Run(() =>
                    {
                        var clock = Stopwatch.StartNew();
                        while (!(progress.Text ?? string.Empty).Contains("agscc:") && clock.ElapsedMilliseconds < 20000)
                        {
                            Thread.Sleep(20);
                        }
                        Dispatcher.UIThread.Post(() => progress.CancelCommand.Execute(null));
                    });
                }
            };
            var clock = Stopwatch.StartNew();

            CompileMessages messages = Model.Build(false);

            Assert.That(messages.Select(m => m.Message), Does.Contain("The build was cancelled."));
            Assert.That(clock.Elapsed, Is.LessThan(TimeSpan.FromSeconds(15)), "the tool ended on its own, not by the timeout");
            Assert.That(Model.StatusText, Does.StartWith("The game was not built: 1 error"));
            Assert.That(Model.IsBuilding, Is.False);
        }

        // While the tool runs, the window's content is disabled: a key typed into the focused script, and Ctrl+Z, change
        // nothing
        [AvaloniaTest]
        public void NothingIsEditedWhileTheToolRuns()
        {
            WriteScripts();
            string tools = ToolsFolder(SuccessWithWarning.Take(2).Concat(new[] { "sleep 1500" }).Concat(SuccessWithWarning.Skip(2)));
            ShowWithTools(tools);
            ScriptDocumentViewModel document = OpenModule("GlobalScript", "Edit Script");
            CaretAt(document, InGameStart(document));
            string before = document.Document.Text;
            bool typed = false, contentDisabled = false;
            Model.PropertyChanged += (sender, e) =>
            {
                if (e.PropertyName == nameof(MainWindowViewModel.Progress) && Model.Progress != null)
                {
                    Model.Progress.PropertyChanged += (s, args) =>
                    {
                        if (typed || args.PropertyName != nameof(BuildProgressViewModel.Text))
                        {
                            return;
                        }
                        typed = true;
                        Settle();
                        contentDisabled = !_window.MainContent.IsEnabled && !_window.MainMenu.IsEffectivelyEnabled;
                        _window.KeyTextInput("x");
                        _window.KeyPress(Key.Z, RawInputModifiers.Control, PhysicalKey.Z, "z");
                        _window.KeyRelease(Key.Z, RawInputModifiers.Control, PhysicalKey.Z, "z");
                        Settle();
                    };
                }
            };

            CompileMessages messages = Model.Build(false);
            Settle();

            Assert.That(messages.HasErrors, Is.False, string.Join(Environment.NewLine, messages.Select(m => m.AsString)));
            Assert.That(typed && contentDisabled, Is.True, "the keys came while the content was disabled");
            Assert.That(document.Document.Text, Is.EqualTo(before));
            Assert.That(document.IsModified, Is.False);
            Assert.That(_window.MainContent.IsEnabled, Is.True, "enabled again after the build");
        }

        [AvaloniaTest]
        public void ABuildReadsTheTextOfAModifiedDocument()
        {
            WriteScripts();
            string tools = ToolsFolder(new[] { "copy GlobalScript.asc seen.asc" }.Concat(SuccessWithWarning));
            ShowWithTools(tools);
            ScriptDocumentViewModel document = OpenModule("GlobalScript", "Edit Script");
            CaretAt(document, InGameStart(document));
            Type("Wait(1);");
            Assert.That(document.IsModified, Is.True);

            CompileMessages messages = Model.Build(false);

            Assert.That(messages.HasErrors, Is.False, string.Join(Environment.NewLine, messages.Select(m => m.AsString)));
            Assert.That(File.ReadAllText(Path.Combine(tools, "seen.asc")), Does.Contain("Wait(1);"), "the file had the text before the tool ran");
            Assert.That(document.IsUnsaved, Is.False, "the build saved it");
            Assert.That(document.Title, Is.EqualTo("GlobalScript.asc"));
        }

        [AvaloniaTest]
        public void AToolsFolderWithoutAgsbuildGivesOneError()
        {
            string tools = Path.Combine(_projectDir, "no-tools");
            Directory.CreateDirectory(tools);
            ShowWithTools(tools);

            CompileMessages messages = Model.Build(false);

            Assert.That(messages.Count, Is.EqualTo(1));
            Assert.That(messages[0], Is.InstanceOf<CompileError>());
            Assert.That(messages[0].Message, Does.Contain(tools).And.Contain(ProgramOptions.TOOLS_DIR).And.Contain(ToolFiles.FileName("agsbuild")));
            Assert.That(Model.Output.Lines.Count, Is.EqualTo(1));
            Assert.That(Model.Run().Count, Is.EqualTo(1), "Run too");
            Assert.That(Model.GameIsRunning, Is.False);
        }

        [AvaloniaTest]
        public void RunStartsTheEngineAndStopEndsIt()
        {
            WriteScripts();
            string tools = ToolsFolder(SuccessWithWarning, new[] { "args engine-args.txt", "sleep 60000" });
            ShowWithTools(tools);
            Model.RunArguments = "--windowed";

            CompileMessages messages = Model.Run();

            try
            {
                Assert.That(messages.HasErrors, Is.False, string.Join(Environment.NewLine, messages.Select(m => m.AsString)));
                Assert.That(Model.GameIsRunning, Is.True);
                Assert.That(Model.StatusText, Is.EqualTo(MainWindowViewModel.GAME_RUNNING));
                Assert.That(Model.RunCommand.CanExecute(null) || Model.BuildCommand.CanExecute(null), Is.False);
                Assert.That(Model.StopCommand.CanExecute(null), Is.True);
                string argsFile = Path.Combine(tools, "engine-args.txt");
                Assert.That(SettleUntil(() => File.Exists(argsFile)), Is.True, "the engine started");
                Assert.That(SettleUntil(() => new FileInfo(argsFile).Length > 0), Is.True);
                string[] arguments = File.ReadAllLines(argsFile);
                Assert.That(arguments[0], Is.EqualTo("--windowed"));
                Assert.That(arguments, Does.Contain("--runfromide"));
                Assert.That(arguments.Last(), Does.EndWith(".ags"));
                Assert.That(Model.CanClose().Result, Is.False, "no close while the game runs");
                Assert.That(_dialogs.Shown, Does.Contain(MainWindowViewModel.CLOSE_WHILE_RUNNING));

                Model.StopCommand.Execute(null);

                Assert.That(SettleUntil(() => !Model.GameIsRunning), Is.True, "the exit came back");
                Assert.That(Model.RunCommand.CanExecute(null) && Model.BuildCommand.CanExecute(null), Is.True);
                Assert.That(Model.StopCommand.CanExecute(null), Is.False);
            }
            finally
            {
                Model.Stop();
                SettleUntil(() => !Model.GameIsRunning, 5000);
            }
        }

        [AvaloniaTest]
        public void CompileBuildsWithTheToolsAndPrintsTheMessages()
        {
            WriteScripts();
            string tools = ToolsFolder(SuccessWithWarning);
            var output = new StringWriter();

            int exitCode = Program.Compile(_gameFile, tools, output);

            string[] lines = output.ToString().Split(Environment.NewLine, StringSplitOptions.RemoveEmptyEntries);
            Assert.That(exitCode, Is.EqualTo(0), output.ToString());
            // each message after the prefix, as the WinForms editor's StdConsoleWriter writes it (a message of more lines
            // too: its first line has it)
            Assert.That(lines[0], Does.StartWith("AGS: "));
            Assert.That(lines, Does.Contain("AGS: " + WARNING_TEXT + " at line 3 in GlobalScript.asc."));
            Assert.That(lines.Last(), Is.EqualTo("AGS: The game compiled with warnings. See the output window for more details."));
        }

        [AvaloniaTest]
        public void CompileWithoutAgsbuildReturnsOne()
        {
            var output = new StringWriter();

            int exitCode = Program.Compile(_gameFile, Path.Combine(_projectDir, "Speech"), output);

            Assert.That(exitCode, Is.EqualTo(1));
            Assert.That(output.ToString(), Does.Contain(ProgramOptions.TOOLS_DIR));
        }

        [AvaloniaTest]
        public void TheOptionsReadTheToolsFolderInEveryMode()
        {
            ProgramOptions options = ProgramOptions.Parse(new[] { "/compile", "Game.agf", "--tools-dir", "tools" });
            Assert.That((options.Compile, options.Resave, options.GameFile), Is.EqualTo((true, false, "Game.agf")));
            Assert.That(options.ToolsDirectory, Is.EqualTo(Path.GetFullPath("tools")));
            Assert.That(ProgramOptions.Parse(new[] { "Game.agf" }).ToolsDirectory, Is.EqualTo(AppContext.BaseDirectory));
            Assert.That(ProgramOptions.Parse(new[] { "--resave", "Game.agf" }).Resave, Is.True);
            Assert.That(ProgramOptions.Parse(new[] { "Game.agf", "--tools-dir" }).Error, Does.Contain("--tools-dir"));
        }

        [AvaloniaTest]
        public void TheStatusAreaShowsTheCaretsLineAndColumn()
        {
            WriteScripts();
            Show();
            ScriptDocumentViewModel document = OpenModule("GlobalScript", "Edit Script");

            CaretAt(document, document.Document.GetLineByNumber(2).Offset + 2);

            Assert.That(document.PositionText, Is.EqualTo("Line 2, Column 3"));
            Assert.That(_window.CaretText.Text, Is.EqualTo("Line 2, Column 3"));
            Model.ActiveDocument = null;
            Settle();
            Assert.That(_window.CaretText.Text, Is.Empty.Or.Null);
        }

        [AvaloniaTest]
        public void CtrlHOpensTheSearchPanelsReplace()
        {
            WriteScripts();
            Show();
            ScriptDocumentViewModel document = OpenModule("GlobalScript", "Edit Script");
            ScriptDocumentView view = CaretAt(document, 0);

            _window.KeyPress(Key.H, RawInputModifiers.Control, PhysicalKey.H, "h");
            _window.KeyRelease(Key.H, RawInputModifiers.Control, PhysicalKey.H, "h");
            Settle();

            SearchPanel panel = view.GetVisualDescendants().OfType<SearchPanel>().Single();
            Assert.That(panel.IsReplaceMode, Is.True);
            panel.SearchPattern = "global";
            panel.ReplacePattern = "whole";
            Settle();
            Button replaceAll = panel.GetVisualDescendants().OfType<Button>()
                .Single(button => button.Command == SearchCommands.ReplaceAll);
            replaceAll.Command.Execute(replaceAll.CommandParameter);
            Settle();

            Assert.That(document.Document.Text, Does.StartWith("// the whole script"));
            Assert.That(document.IsModified, Is.True);
        }
    }
}
