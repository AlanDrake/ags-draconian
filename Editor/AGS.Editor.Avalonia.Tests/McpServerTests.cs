using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Text;
using System.Threading.Tasks;
using AGS.Editor.ViewModels;
using AGS.Types;
using Avalonia.Headless.NUnit;
using Newtonsoft.Json.Linq;
using NUnit.Framework;

namespace AGS.Editor
{
    /// <summary>
    /// The MCP server over the program's front end (ProgramFrontEnd), on the same copy of the sample, called through
    /// McpServer.Handle as the pipe calls it: get_state; set of a character's name shows in the tree and the grid and the
    /// program's Undo takes it back; create and delete show in the tree; save_all writes an open script document's text;
    /// build with the stand-in tool returns its messages, which the output panel shows; a call while a build's progress
    /// view is up is refused; picture answers that there are no sprites; the menu item starts and ends the pipe.
    /// </summary>
    public partial class ProjectViewsTests
    {
        // The result of a tools/call through the server, as the pipe's line gives it
        private JObject Tool(string name, string argumentsJson = "{}")
        {
            string line = new McpServer(Model.FrontEnd).Handle("{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"tools/call\",\"params\":{\"name\":\"" +
                name + "\",\"arguments\":" + argumentsJson + "}}");
            Settle();
            return (JObject)JObject.Parse(line)["result"];
        }

        private JObject ToolOk(string name, string argumentsJson = "{}")
        {
            JObject result = Tool(name, argumentsJson);
            Assert.That(result["isError"], Is.Null, result.ToString());
            return (JObject)result["structuredContent"];
        }

        private static string ToolError(JObject result)
        {
            Assert.That((bool?)result["isError"], Is.True, result.ToString());
            return (string)result["content"][0]["text"];
        }

        private IEnumerable<string> CharacterLabels()
        {
            return Descendants(Model.TreeRoots.Single(root => root.Label == "Characters")).Where(n => n.Item is Character).Select(n => n.Label);
        }

        [AvaloniaTest]
        public void GetStateAnswersAndReadsAScriptChangedOnDisk()
        {
            WriteScripts();
            Show();
            ScriptDocumentViewModel document = OpenModule("GlobalScript", "Edit Script");
            Assert.That(ToolOk("get_state")["scriptsReadAgain"], Is.Empty);
            string file = Path.Combine(_projectDir, "GlobalScript.asc");
            File.WriteAllText(file, "// edited outside, a longer text\r\n");
            File.SetLastWriteTimeUtc(file, new DateTime(2021, 6, 7, 8, 9, 10, DateTimeKind.Utc));

            JObject state = ToolOk("get_state");

            Assert.That(state["scriptsReadAgain"].Select(f => (string)f), Is.EqualTo(new[] { "GlobalScript.asc" }));
            Assert.That(document.Document.Text, Is.EqualTo("// edited outside, a longer text\r\n"), "the document shows it");
        }

        [AvaloniaTest]
        public void SetShowsInTheTreeAndTheGridAndUndoTakesItBack()
        {
            Show();
            Character one = Model.Project.Game.Characters.Single(c => c.ScriptName == "cOne");
            Model.SelectTreeNodes(new[] { CharacterNode("cOne") });
            Settle();

            ToolOk("set", "{\"path\":\"Characters/cOne\",\"values\":{\"ScriptName\":\"cRenamed\",\"AnimationDelay\":17}}");

            // AfterCommand's refresh, as for the program's own edits
            Assert.That(CharacterLabels(), Does.Contain(one.ID + ": cRenamed"));
            Assert.That(Grid.Rows.First(row => row.Name == "AnimationDelay").Value, Is.EqualTo("17"));
            Assert.That(Model.UndoText, Does.Contain("cOne").Or.Contain("cRenamed"));

            Model.Undo();
            Settle();

            Assert.That(one.ScriptName, Is.EqualTo("cOne"));
            Assert.That(CharacterLabels(), Does.Contain(one.ID + ": cOne"));
        }

        [AvaloniaTest]
        public void CreateAndDeleteShowInTheTree()
        {
            Show();

            ToolOk("create", "{\"path\":\"Characters\",\"values\":{\"ScriptName\":\"cGuard\"}}");
            Assert.That(CharacterLabels().Any(label => label.EndsWith(": cGuard", StringComparison.Ordinal)), Is.True);

            ToolOk("delete", "{\"path\":\"Characters/cGuard\"}");
            Assert.That(CharacterLabels().Any(label => label.EndsWith(": cGuard", StringComparison.Ordinal)), Is.False);
        }

        [AvaloniaTest]
        public void SaveAllWritesAnOpenScriptDocumentsText()
        {
            WriteScripts();
            Show();
            ScriptDocumentViewModel document = OpenModule("GlobalScript", "Edit Script");
            document.Document.Insert(InGameStart(document), "Wait(2);");

            JObject saved = ToolOk("save_all");

            Assert.That((bool)saved["saved"], Is.True, saved.ToString());
            Assert.That(File.ReadAllText(Path.Combine(_projectDir, "GlobalScript.asc")), Does.Contain("Wait(2);"));
            Assert.That(document.IsUnsaved, Is.False);
        }

        [AvaloniaTest]
        public void BuildReturnsTheToolsMessagesAndTheOutputPanelShowsThem()
        {
            WriteScripts();
            ShowWithTools(ToolsFolder(SuccessWithWarning));

            JObject build = ToolOk("build");

            Assert.That((bool)build["succeeded"], Is.True, build.ToString());
            Assert.That(build["messages"].Select(m => (string)m["text"]), Does.Contain(WARNING_TEXT));
            Assert.That(Model.Output.Lines.Select(line => line.Text), Does.Contain(WARNING_TEXT));
            Assert.That(Model.StatusText, Is.Empty, "no summary line for a call");
        }

        [AvaloniaTest]
        public void ACallWhileABuildRunsIsRefused()
        {
            WriteScripts();
            ShowWithTools(ToolsFolder(SuccessWithWarning.Take(2).Concat(new[] { "sleep 1500" }).Concat(SuccessWithWarning.Skip(2))));
            string refusal = null;
            Model.PropertyChanged += (sender, e) =>
            {
                if (e.PropertyName == nameof(MainWindowViewModel.Progress) && Model.Progress != null)
                {
                    Model.Progress.PropertyChanged += (s, args) =>
                    {
                        if (refusal == null && args.PropertyName == nameof(BuildProgressViewModel.Text))
                        {
                            refusal = ToolError(Tool("get_state"));
                        }
                    };
                }
            };

            Model.Build(false);

            Assert.That(refusal, Is.EqualTo("The editor is busy: " + ProgramFrontEnd.BUILD_RUNNING));
            Assert.That(ToolOk("get_state"), Is.Not.Null, "after the build");
        }

        [AvaloniaTest]
        public void PictureAnswersThatThereAreNoSprites()
        {
            Show();

            Assert.That(ToolError(Tool("picture", "{\"path\":\"Sprites/0\"}")), Is.EqualTo("This editor cannot read or change sprites yet."));
        }

        [AvaloniaTest]
        public void TheMenuItemStartsAndEndsThePipe()
        {
            Show();
            string pipe = PipeTransport.PipeName(Model.Project.Game.DirectoryPath);
            string line = "{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"tools/call\",\"params\":{\"name\":\"get_state\",\"arguments\":{}}}";
            Assert.That(Model.McpServerOn, Is.False, "off at the start");

            _window.McpServerItem.IsChecked = true;
            Settle();
            Assert.That(Model.McpServerOn, Is.True);
            // the client waits on another thread while the window takes the call
            Task<string> call = Task.Run(() => PipeTransport.Call(pipe, line, 5000));
            Assert.That(SettleUntil(() => call.IsCompleted), Is.True);
            Assert.That(call.Result, Is.Not.Null);
            Assert.That(JObject.Parse(call.Result)["result"]["isError"], Is.Null, call.Result);

            _window.McpServerItem.IsChecked = false;
            Settle();
            Assert.That(Model.McpServerOn, Is.False);
            Task<string> none = Task.Run(() => PipeTransport.Call(pipe, line, 1000));
            Assert.That(SettleUntil(() => none.IsCompleted), Is.True);
            Assert.That(none.Result, Is.Null, "no server");
        }

        [AvaloniaTest]
        public void TheCommandLineStartsTheServer()
        {
            MainWindowViewModel model = MainWindowViewModel.ForCommandLine(new[] { _gameFile, ProgramOptions.MCP_SERVER });
            _dialogs = new RecordingDialogs();
            model.Dialogs = _dialogs;
            _window = new Views.MainWindow { DataContext = model };
            _window.Show();
            Settle();

            Assert.That(model.McpServerOn, Is.True);
            Assert.That(_window.McpServerItem.IsChecked, Is.True);
            _window.Close();
            _window = null;
            Assert.That(model.McpServerOn, Is.False, "ended with the window");
        }
    }

    /// <summary>
    /// The program's MCP bridge as a client starts it: AGSEditor --mcp &lt;project folder&gt;, the built program beside
    /// the tests, without a program that holds the project: it answers initialize, says that no editor holds the
    /// project, ends at the end of its input, and loaded no Avalonia assembly.
    /// </summary>
    [TestFixture]
    public class ProgramBridgeProcessTests
    {
        [Test]
        public void TheBridgeAnswersWithoutAnEditor()
        {
            string folder = Path.Combine(Path.GetTempPath(), "ags-avalonia-bridge-" + Path.GetRandomFileName());
            Directory.CreateDirectory(folder);
            try
            {
                File.WriteAllText(Path.Combine(folder, "Game.agf"), "<AGSEditorDocument />");
                string exe = Path.Combine(AppContext.BaseDirectory, OperatingSystem.IsWindows() ? "AGSEditor.exe" : "AGSEditor");
                Assert.That(File.Exists(exe), Is.True, exe);
                string assembliesFile = Path.Combine(folder, "assemblies.txt");
                var info = new ProcessStartInfo(exe)
                {
                    UseShellExecute = false,
                    RedirectStandardInput = true,
                    RedirectStandardOutput = true,
                    RedirectStandardError = true,
                    CreateNoWindow = true,
                    StandardOutputEncoding = new UTF8Encoding(false),
                    StandardErrorEncoding = new UTF8Encoding(false),
                };
                info.ArgumentList.Add("--mcp");
                info.ArgumentList.Add(folder);
                info.Environment["AGS_MCP_BRIDGE_ASSEMBLIES"] = assembliesFile;
                using (Process bridge = Process.Start(info))
                {
                    try
                    {
                        Task<string> error = bridge.StandardError.ReadToEndAsync();
                        Stream input = bridge.StandardInput.BaseStream;
                        void Send(string text)
                        {
                            byte[] bytes = new UTF8Encoding(false).GetBytes(text + "\n");
                            input.Write(bytes, 0, bytes.Length);
                            input.Flush();
                        }
                        string Receive()
                        {
                            Task<string> read = bridge.StandardOutput.ReadLineAsync();
                            Assert.That(read.Wait(TimeSpan.FromSeconds(30)), Is.True, "an answer from the bridge");
                            return read.Result;
                        }

                        Send("{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"initialize\",\"params\":{\"protocolVersion\":\"2025-06-18\",\"capabilities\":{}}}");
                        JObject initialize = JObject.Parse(Receive());
                        Send("{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/call\",\"params\":{\"name\":\"get_state\",\"arguments\":{}}}");
                        JObject call = JObject.Parse(Receive());
                        input.Close();

                        Assert.That(bridge.WaitForExit(30000), Is.True, "the bridge ends at the end of its input");
                        Assert.That(bridge.ExitCode, Is.EqualTo(0));
                        Assert.That((string)initialize["result"]["protocolVersion"], Is.EqualTo("2025-06-18"));
                        Assert.That((bool)call["result"]["isError"], Is.True);
                        Assert.That((string)call["result"]["content"][0]["text"], Is.EqualTo(StdioBridge.NOT_OPEN));
                        Assert.That(error.Result, Does.Contain("no answer"));
                        string[] assemblies = File.ReadAllLines(assembliesFile);
                        TestContext.Progress.WriteLine("bridge assemblies: " + string.Join(", ", assemblies));
                        Assert.That(assemblies, Does.Contain("AGS.Editor.Core"));
                        Assert.That(assemblies.Where(a => a.StartsWith("Avalonia", StringComparison.Ordinal)), Is.Empty, "no Avalonia assembly");
                    }
                    finally
                    {
                        if (!bridge.HasExited)
                        {
                            bridge.Kill();
                        }
                    }
                }
            }
            finally
            {
                Directory.Delete(folder, true);
            }
        }
    }
}
