using AGS.Types;
using Newtonsoft.Json.Linq;
using NUnit.Framework;
using System;
using System.IO;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// The MCP server's tools (ProjectTools) over a front end of the test's own (TestFrontEnd) on the
    /// sample project loaded with ProjectFile.Load and saved once: each tool's result and refusals, the
    /// checks of the arguments against the input schemas, the refresh of the scripts before each call,
    /// and what save_all refuses.
    /// </summary>
    [TestFixture]
    public class ProjectToolsTests
    {
        private string _oldDirectory;
        private string _testDir;
        private TestProject _project;
        private TestFrontEnd _frontEnd;

        [SetUp]
        public void SetUp()
        {
            _oldDirectory = Directory.GetCurrentDirectory();
            _testDir = Path.Combine(Path.GetTempPath(), "ags-tools-test-" + Path.GetRandomFileName());
            _project = TestProject.Load(Path.Combine(_testDir, "Project"));
            _frontEnd = new TestFrontEnd(_project);
        }

        [TearDown]
        public void TearDown()
        {
            Directory.SetCurrentDirectory(_oldDirectory);
            foreach (string file in Directory.GetFiles(_testDir, "*", SearchOption.AllDirectories))
            {
                File.SetAttributes(file, FileAttributes.Normal);
            }
            Directory.Delete(_testDir, true);
            ProjectSamples.ResetSharedState();
        }

        private JObject Call(string tool, string argumentsJson = "{}")
        {
            JObject result = ProjectTools.Call(_frontEnd, tool, JObject.Parse(argumentsJson));
            Assert.That(result["content"][0]["type"].ToString(), Is.EqualTo("text"));
            return result;
        }

        // The structured result of a call that succeeded; its text is the same JSON
        private JObject Ok(string tool, string argumentsJson = "{}")
        {
            JObject result = Call(tool, argumentsJson);
            Assert.That(result["isError"], Is.Null, (string)result["content"][0]["text"]);
            JObject structured = (JObject)result["structuredContent"];
            Assert.That(JToken.DeepEquals(JObject.Parse((string)result["content"][0]["text"]), structured), Is.True);
            return structured;
        }

        private string Error(string tool, string argumentsJson = "{}")
        {
            JObject result = Call(tool, argumentsJson);
            Assert.That((bool?)result["isError"], Is.True, result.ToString());
            return (string)result["content"][0]["text"];
        }

        private Character Character(string name)
        {
            return _project.Game.Characters.Single(c => c.ScriptName == name);
        }

        private static void EditOutside(string file, string text)
        {
            File.WriteAllText(file, text);
            File.SetLastWriteTimeUtc(file, new DateTime(2021, 6, 7, 8, 9, 10, DateTimeKind.Utc));
        }

        // --- what every call does ---

        [Test]
        public void ABusyEditorRefusesEveryCall()
        {
            _frontEnd.BusyReason = "a dialog is open";

            Assert.That(Error("get_state"), Is.EqualTo("The editor is busy: a dialog is open"));
            Assert.That(Error("set", "{\"path\":\"Characters/cOne\",\"values\":{\"AnimationDelay\":5}}"), Does.StartWith("The editor is busy"));
        }

        [Test]
        public void WithoutAGameEveryCallIsRefused()
        {
            _frontEnd.NoGame = true;
            Assert.That(Error("list"), Is.EqualTo("No project is open in the editor."));
        }

        [Test]
        public void EveryCallReadsAgainTheScriptsEditedOnDisk()
        {
            _project.Enter();
            Script script = _project.Game.RootScriptFolder.AllScriptsFlat.First();
            EditOutside(script.FileName, "// edited outside, a longer text\n");

            JObject state = Ok("get_state");

            Assert.That(script.Text, Is.EqualTo("// edited outside, a longer text\n"));
            Assert.That(_frontEnd.Calls, Does.Contain("Refresh"));
            Assert.That(state["scriptsReadAgain"].Select(f => (string)f), Is.EqualTo(new[] { script.FileName }));
        }

        // A client sees its edit of a script arrive: the result of the call whose refresh read it says so
        [Test]
        public void AResultNamesTheScriptsItsRefreshReadAgain()
        {
            _project.Enter();
            Script script = _project.Game.RootScriptFolder.AllScriptsFlat.First();
            Assert.That(Ok("get_state")["scriptsReadAgain"], Is.Empty, "get_state always has the member");
            Assert.That(Ok("list")["scriptsReadAgain"], Is.Null, "another tool has it when a script was read");

            EditOutside(script.FileName, "// edited outside, a longer text\n");
            JObject list = Ok("list");
            Assert.That(list["scriptsReadAgain"].Select(f => (string)f), Is.EqualTo(new[] { script.FileName }));

            EditOutside(script.FileName, "// edited outside again, a longer text still\n");
            JObject error = Call("get", "{\"path\":\"Characters/cNobody\"}");
            Assert.That((bool)error["isError"], Is.True);
            Assert.That(error["content"].Select(c => (string)c["text"]), Has.Some.Contain(script.FileName), "an error result names them in its text");
        }

        // --- what a call shows ---

        // The editor shows the change of a set (McpServerHost: the components' refresh); a message of
        // that refresh is the call's, and the change stays done
        [Test]
        public void AMessageShownDuringASetComesBackWithItsResult()
        {
            _frontEnd.Changes.CommandRun += (sender, e) => _frontEnd.Show("The editor could not show the change.");

            JObject result = Ok("set", "{\"path\":\"Characters/cOne\",\"values\":{\"AnimationDelay\":14}}");

            Assert.That(result["messages"].Select(m => (string)m), Is.EqualTo(new[] { "The editor could not show the change." }));
            Assert.That(Character("cOne").AnimationDelay, Is.EqualTo(14));
            Assert.That(_frontEnd.Changes.CanUndo, Is.True, "no command is lost");
            Assert.That(_frontEnd.Shown, Is.Empty, "no message box");
        }

        [Test]
        public void AToolErrorKeepsTheMessagesShownBeforeIt()
        {
            _frontEnd.MessageAtRefresh = "A script could not be read.";

            JObject result = Call("undo");

            Assert.That((bool)result["isError"], Is.True);
            Assert.That(result["content"].Select(c => (string)c["text"]), Is.EqualTo(new[] { "There is no change to undo.", "A script could not be read." }),
                "the error first, the messages after it");
            Assert.That(_frontEnd.Shown, Is.Empty);
        }

        [Test]
        public void AResultWithoutMessagesHasNoMessagesMember()
        {
            Assert.That(Ok("get_state")["messages"], Is.Null);
            Assert.That(Ok("save_all")["messages"], Is.Empty, "save_all keeps its member");
        }

        [Test]
        public void TheMessagesOfABuildFollowItsOwn()
        {
            _frontEnd.MessageAtRefresh = "A script could not be read.";
            _frontEnd.BuildResult.Add(new CompileWarning("A warning"));

            JObject build = Ok("build");

            Assert.That(build["messages"].Select(m => (string)m["kind"] + ": " + (string)m["text"]),
                Is.EqualTo(new[] { "warning: A warning", "message: A script could not be read." }));
        }

        // A call that throws ends its capture: the next call begins its own
        [Test]
        public void TheCaptureEndsWithACallThatThrows()
        {
            var messages = new System.Collections.Generic.List<string>();
            string reason;

            Assert.Throws<InvalidOperationException>(() => _frontEnd.TryRun(() =>
            {
                _frontEnd.Show("before the throw");
                throw new InvalidOperationException("the call failed");
            }, messages, out reason));

            Assert.That(messages, Is.EqualTo(new[] { "before the throw" }));
            Assert.That(Ok("get_state")["messages"], Is.Null, "the next call has a capture of its own");
            Assert.That(_frontEnd.Shown, Is.Empty);
        }

        [Test]
        public void AnArgumentThatTheSchemaDoesNotHaveIsRefused()
        {
            Assert.That(Error("get_state", "{\"verbose\":true}"), Does.Contain("verbose"));
            Assert.That(Error("describe", "{}"), Does.Contain("path"), "a required one missing");
            Assert.That(Error("list", "{\"offset\":\"ten\"}"), Does.Contain("offset"), "of another type");
            Assert.That(Error("get", "{\"path\":\"Settings\",\"properties\":[1]}"), Does.Contain("properties"));
            Assert.That(Error("list", "{\"limit\":0}"), Does.Contain("limit"));
        }

        // The tools' input schemas are object schemas that take no other argument (the MCP specification
        // recommends additionalProperties false for a tool without arguments)
        [Test]
        public void EveryInputSchemaIsAClosedObjectSchema()
        {
            foreach (JObject tool in ProjectTools.ListTools())
            {
                JObject schema = (JObject)tool["inputSchema"];
                string name = (string)tool["name"];
                Assert.That((string)schema["type"], Is.EqualTo("object"), name);
                Assert.That((bool)schema["additionalProperties"], Is.False, name);
                JObject properties = (JObject)schema["properties"] ?? new JObject();
                foreach (JToken required in (JArray)schema["required"] ?? new JArray())
                {
                    Assert.That(properties[(string)required], Is.Not.Null, name + " requires " + required);
                }
                Assert.That((string)tool["description"], Is.Not.Empty, name);
                Assert.That((bool)tool["annotations"]["openWorldHint"], Is.False, name);
            }
        }

        [Test]
        public void TheReadOnlyToolsSayIt()
        {
            string[] readOnly = ProjectTools.ListTools().Where(t => (bool)t["annotations"]["readOnlyHint"]).Select(t => (string)t["name"]).ToArray();
            Assert.That(readOnly, Is.EqualTo(new[] { "get_state", "list", "describe", "get", "picture" }));
        }

        // --- get_state, list, describe, get ---

        [Test]
        public void TheStateOfANewlyLoadedProject()
        {
            JObject state = Ok("get_state");

            Assert.That((string)state["projectFolder"], Is.EqualTo(_project.Directory));
            Assert.That((string)state["title"], Is.EqualTo(_project.Game.Settings.GameName));
            Assert.That((string)state["gameFileName"], Is.EqualTo(_project.Game.Settings.GameFileName));
            Assert.That((bool)state["gameRunning"], Is.False);
            Assert.That(state["unsaved"], Is.Empty);
            Assert.That(state["lastChanges"], Is.Empty);
            Assert.That((bool)state["canUndo"], Is.False);
            Assert.That((bool)state["canRedo"], Is.False);
            Assert.That(state["nextRedo"].Type, Is.EqualTo(JTokenType.Null));
            Assert.That(state["changedOnDisk"], Is.Empty);
            Assert.That(state["conflicts"], Is.Empty);
        }

        [Test]
        public void TheStateAfterChanges()
        {
            Ok("set", "{\"path\":\"Characters/cOne\",\"values\":{\"AnimationDelay\":5}}");
            Ok("set", "{\"path\":\"Dialogs/dDialog1\",\"values\":{\"ShowTextParser\":true}}");
            Ok("undo");
            _frontEnd.Running = true;

            JObject state = Ok("get_state");

            Assert.That(state["unsaved"].Select(d => (string)d), Is.EqualTo(new[] { "Game.agf" }));
            Assert.That(state["lastChanges"].Select(d => (string)d), Is.EqualTo(new[] { "Set Characters/cOne AnimationDelay to 5" }));
            Assert.That((bool)state["canUndo"], Is.True);
            Assert.That((bool)state["canRedo"], Is.True);
            Assert.That((string)state["nextRedo"], Is.EqualTo("Set Dialogs/dDialog1 ShowTextParser to True"));
            Assert.That((bool)state["gameRunning"], Is.True);
        }

        [Test]
        public void ListGivesTheChildrenOfAPath()
        {
            JObject roots = Ok("list");
            Assert.That(Column(roots, "path").Select(p => (string)p), Does.Contain("Characters").And.Contain("Settings"));

            JObject palette = Ok("list", "{\"path\":\"Palette\",\"offset\":10,\"limit\":5}");
            Assert.That(Column(palette, "path").Select(p => (string)p), Is.EqualTo(Enumerable.Range(10, 5).Select(i => "Palette/" + i)));
            Assert.That((int)palette["total"], Is.EqualTo(256));
            Assert.That((bool)palette["cut"], Is.True);

            JObject characters = Ok("list", "{\"path\":\"Characters\"}");
            Assert.That((string)characters["entryType"], Is.EqualTo("Character"));
            Assert.That((int)Cell(characters, "Characters/cOne", "id"), Is.EqualTo(1));
            Assert.That((string)Cell(characters, "Characters/cOne", "name"), Is.EqualTo("cOne"));

            Assert.That(Error("list", "{\"path\":\"Characters/cNobody\"}"), Does.Contain("cNobody"));
        }

        [Test]
        public void DescribeGivesTheProperties()
        {
            JObject description = Ok("describe", "{\"path\":\"Characters/1\"}");

            Assert.That((string)description["path"], Is.EqualTo("Characters/1"));
            Assert.That((string)description["type"], Is.EqualTo("Character"));
            JToken scriptName = description["properties"].Single(p => (string)p["name"] == "ScriptName");
            Assert.That((bool)scriptName["settable"], Is.True);
            JToken id = description["properties"].Single(p => (string)p["name"] == "ID");
            Assert.That((bool)id["settable"], Is.False);
            Assert.That((string)id["refusal"], Does.Contain("read-only"));
            JToken blendMode = description["properties"].Single(p => (string)p["name"] == "BlendMode");
            Assert.That(blendMode["allowedValues"], Is.Not.Empty);
            Assert.That(blendMode["allowedValuesCut"], Is.Null);
            JToken speechColor = description["properties"].Single(p => (string)p["name"] == "SpeechColor");
            Assert.That((string)speechColor["kind"], Is.EqualTo("color"));
            Assert.That((string)description["kindNotes"]["color"], Does.Contain("R; G; B"), "the kind's note, once");
            Assert.That(speechColor["kindNote"], Is.Null);
            Assert.That((string)description["properties"].Single(p => (string)p["name"] == "NormalView")["kind"], Is.EqualTo("view"));
            Assert.That(description["properties"].Single(p => (string)p["name"] == "AnimationDelay")["kind"], Is.Null);
            Assert.That((string)description["properties"].Single(p => (string)p["name"] == "OnAnyClick")["kind"], Is.EqualTo("event"));
        }

        // About 600 languages: the list is cut, and describe of the one property gives it whole
        [Test]
        public void ALongListOfAllowedValuesIsCutAndOnePropertyGivesItWhole()
        {
            JObject settings = Ok("describe", "{\"path\":\"Settings\"}");
            JToken language = settings["properties"].Single(p => (string)p["name"] == "GameTextLanguage");
            int count = (int)language["allowedValuesCount"];

            Assert.That(count, Is.GreaterThan(40));
            Assert.That(language["allowedValues"].Count(), Is.EqualTo(40));
            Assert.That((bool)language["allowedValuesCut"], Is.True);
            Assert.That(settings["properties"].Where(p => p["allowedValues"] != null && p["allowedValuesCut"] == null), Is.Not.Empty);

            JObject one = Ok("describe", "{\"path\":\"Settings\",\"properties\":[\"GameTextLanguage\"]}");
            Assert.That(one["properties"].Count(), Is.EqualTo(1));
            Assert.That(one["properties"][0]["allowedValues"].Count(), Is.EqualTo(count));
            Assert.That(one["properties"][0]["allowedValuesCut"], Is.Null);
            Assert.That(Error("describe", "{\"path\":\"Settings\",\"properties\":[\"NoSuch\"]}"), Does.Contain("NoSuch").And.Contain("describe"));
        }

        [Test]
        public void GetGivesTheValues()
        {
            JObject all = Ok("get", "{\"path\":\"Characters/cOne\"}");
            Assert.That((int)all["values"]["AnimationDelay"], Is.EqualTo(Character("cOne").AnimationDelay));
            Assert.That((string)all["values"]["ScriptName"], Is.EqualTo("cOne"));
            Assert.That(all["values"]["Clickable"].Type, Is.EqualTo(JTokenType.Boolean));

            JObject some = Ok("get", "{\"path\":\"Characters/cOne\",\"properties\":[\"ScriptName\"]}");
            Assert.That(((JObject)some["values"]).Properties().Select(p => p.Name), Is.EqualTo(new[] { "ScriptName" }));

            Assert.That(Error("get", "{\"path\":\"Characters/cOne\",\"properties\":[\"NoSuch\"]}"), Does.Contain("NoSuch"));
        }

        // --- set, undo, redo ---

        [Test]
        public void SetThenGet()
        {
            JObject set = Ok("set", "{\"path\":\"Characters/cOne\",\"values\":{\"AnimationDelay\":14,\"DisplayName\":\"Somebody\"}}");

            Assert.That(set["changes"].Select(c => (string)c["property"]), Is.EqualTo(new[] { "AnimationDelay", "DisplayName" }));
            Assert.That((int)set["changes"][0]["new"], Is.EqualTo(14));
            Assert.That(set["unsaved"].Select(d => (string)d), Is.EqualTo(new[] { "Game.agf" }));
            JObject get = Ok("get", "{\"path\":\"Characters/cOne\",\"properties\":[\"AnimationDelay\",\"DisplayName\"]}");
            Assert.That((int)get["values"]["AnimationDelay"], Is.EqualTo(14));
            Assert.That((string)get["values"]["DisplayName"], Is.EqualTo("Somebody"));
        }

        [Test]
        public void ASetOfSeveralValuesIsOneUndoStep()
        {
            Character one = Character("cOne");
            int delay = one.AnimationDelay;
            string name = one.DisplayName;
            Ok("set", "{\"path\":\"Characters/cOne\",\"values\":{\"AnimationDelay\":14,\"DisplayName\":\"Somebody\"}}");

            JObject undo = Ok("undo");

            Assert.That((string)undo["undone"], Does.StartWith("Set Characters/cOne AnimationDelay to 14, DisplayName to Somebody"));
            Assert.That(one.AnimationDelay, Is.EqualTo(delay));
            Assert.That(one.DisplayName, Is.EqualTo(name));
            Assert.That(undo["unsaved"], Is.Empty);
            Assert.That((string)Ok("redo")["redone"], Does.StartWith("Set Characters/cOne"));
            Assert.That(one.AnimationDelay, Is.EqualTo(14));
        }

        [Test]
        public void ARefusedValueChangesNothing()
        {
            Character one = Character("cOne");
            int delay = one.AnimationDelay;

            Assert.That(Error("set", "{\"path\":\"Characters/cOne\",\"values\":{\"AnimationDelay\":3,\"ID\":5}}"), Does.Contain("ID"));
            Assert.That(Error("set", "{\"path\":\"Characters/cOne\",\"values\":{\"AnimationDelay\":3,\"ScriptName\":\"cZero\"}}"), Does.Contain("already used"));

            Assert.That(one.AnimationDelay, Is.EqualTo(delay));
            Assert.That(_frontEnd.Changes.CanUndo, Is.False);
        }

        [Test]
        public void ASetOfAViewOrAColorThatTheGameCannotHaveChangesNothing()
        {
            Character one = Character("cOne");
            int delay = one.AnimationDelay;
            int view = one.NormalView;
            int color = one.SpeechColor;

            Assert.That(Error("set", "{\"path\":\"Characters/cOne\",\"values\":{\"AnimationDelay\":9,\"NormalView\":999}}"),
                Does.Contain("There is no view 999."));
            Assert.That(Error("set", "{\"path\":\"Characters/cOne\",\"values\":{\"AnimationDelay\":9,\"SpeechColor\":\"300; 0; 0\"}}"),
                Does.Contain("SpeechColor").And.Contain("R; G; B"));

            Assert.That(one.AnimationDelay, Is.EqualTo(delay));
            Assert.That(one.NormalView, Is.EqualTo(view));
            Assert.That(one.SpeechColor, Is.EqualTo(color));
            Assert.That(_frontEnd.Changes.CanUndo, Is.False);
        }

        // A character's view setter makes -1 0, which is none: set reports 0, and when it was 0, unchanged
        [Test]
        public void ANegativeViewThatTheSetterMakesNoneIsReportedAsNone()
        {
            Character one = Character("cOne");
            Assert.That(one.NormalView, Is.Not.EqualTo(0));

            JObject result = Ok("set", "{\"path\":\"Characters/cOne\",\"values\":{\"NormalView\":-1}}");

            Assert.That((int)result["changes"][0]["new"], Is.EqualTo(0));
            Assert.That(one.NormalView, Is.EqualTo(0));
            Assert.That((bool)Ok("set", "{\"path\":\"Characters/cOne\",\"values\":{\"NormalView\":-1}}")["unchanged"], Is.True);
        }

        // A text never set is null in get, set takes null to put it back, and a save writes it as never set
        [Test]
        public void NullPutsATextBackToNeverSet()
        {
            _project.Enter();
            Assert.That(Ok("get", "{\"path\":\"Settings\",\"properties\":[\"DialogScriptSayFunction\"]}")["values"]["DialogScriptSayFunction"].Type,
                Is.EqualTo(JTokenType.Null));
            Assert.That((bool)Ok("set", "{\"path\":\"Settings\",\"values\":{\"DialogScriptSayFunction\":null}}")["unchanged"], Is.True);
            string name = Character("cOne").DisplayName;

            JObject set = Ok("set", "{\"path\":\"Characters/cOne\",\"values\":{\"DisplayName\":null}}");
            Assert.That(set["changes"][0]["new"].Type, Is.EqualTo(JTokenType.Null));
            Assert.That((bool)Ok("save_all")["saved"], Is.True);
            Assert.That(File.ReadAllText(Path.Combine(_project.Directory, "Game.agf")), Does.Contain("<DisplayName IsNull=\"True\" />"));

            Ok("undo");
            Assert.That(Character("cOne").DisplayName, Is.EqualTo(name));
            Assert.That(Error("set", "{\"path\":\"Characters/cOne\",\"values\":{\"AnimationDelay\":null}}"), Does.Contain("AnimationDelay"));
        }

        [Test]
        public void DescribeSaysWhichTextIsNeverSet()
        {
            JObject settings = Ok("describe", "{\"path\":\"Settings\"}");

            Assert.That((bool)settings["properties"].Single(p => (string)p["name"] == "DialogScriptSayFunction")["nullable"], Is.True);
            Assert.That(settings["properties"].Single(p => (string)p["name"] == "GameName")["nullable"], Is.Null);
        }

        [Test]
        public void AListKeyGivenAsTextIsTaken()
        {
            JObject result = Ok("set", "{\"path\":\"Characters/cOne\",\"values\":{\"StartingRoom\":\"2\"}}");

            Assert.That((string)result["changes"][0]["new"], Is.EqualTo("2: run test stage 2"));
            Assert.That(Character("cOne").StartingRoom, Is.EqualTo(2));
        }

        // A refusal says what the property is, that set does not change it, and where it is changed; not
        // how the editor is built
        [Test]
        public void TheRefusalsSayWhereAPropertyIsChanged()
        {
            int refusals = 0;
            foreach (System.Collections.Generic.KeyValuePair<string, object> entry in _project.AllObjects(byID: true))
            {
                foreach (PropertyDescription property in PropertyAccess.Describe(entry.Value).Where(p => p.Refusal != null))
                {
                    string where = entry.Key + " " + property.Name + ": " + property.Refusal;
                    Assert.That(property.Refusal, Does.Contain("set does not change"), where);
                    Assert.That(property.Refusal, Does.Not.Contain("slice").And.Not.Contain("native").And.Not.Contain("(").And.Not.Contain("Component"), where);
                    refusals++;
                }
            }
            Assert.That(refusals, Is.GreaterThan(10));
            Assert.That(Error("set", "{\"path\":\"Characters/cOne\",\"values\":{\"GraphicAnchor\":\"f\"}}"), Does.Not.Contain("slice"));
        }

        [Test]
        public void TheInstructionsSayWhatIsOutOfReachAndNameTheRoomScript()
        {
            Assert.That(ProjectTools.Instructions, Does.Contain("room<N>.asc"));
            Assert.That(ProjectTools.Instructions, Does.Contain("custom properties").And.Contain("hotspots"));
            Assert.That(ProjectTools.Instructions, Does.Contain("scriptsReadAgain"));
        }

        [TestCase("[1,2]")]
        [TestCase("{\"a\":1}")]
        public void AValueThatIsNotAStringANumberABoolOrNullIsRefused(string json)
        {
            Assert.That(Error("set", "{\"path\":\"Characters/cOne\",\"values\":{\"DisplayName\":" + json + "}}"), Does.Contain("DisplayName"));
            Assert.That(_frontEnd.Changes.CanUndo, Is.False);
        }

        [Test]
        public void NumbersAndTextConvert()
        {
            Ok("set", "{\"path\":\"DefaultSetup\",\"values\":{\"MouseSpeed\":1.5}}");
            Assert.That(_project.Game.DefaultSetup.MouseSpeed, Is.EqualTo(1.5f));
            Ok("set", "{\"path\":\"Characters/cOne\",\"values\":{\"Clickable\":false,\"BlendMode\":\"Add\",\"GraphicOffset\":\"3, 4\"}}");
            Assert.That(Character("cOne").Clickable, Is.False);
            Assert.That(Character("cOne").GraphicOffset, Is.EqualTo(new System.Drawing.Point(3, 4)));
        }

        // Opacity is kept from 0 to 255 by its setter: 300 leaves 255, which it was
        [Test]
        public void ASetThatASetterTakesBackToTheOldValueIsUnchanged()
        {
            Character one = Character("cOne");
            Assert.That(one.Opacity, Is.EqualTo(255));

            JObject result = Ok("set", "{\"path\":\"Characters/cOne\",\"values\":{\"Opacity\":300}}");

            Assert.That((bool)result["unchanged"], Is.True);
            Assert.That(result["changes"], Is.Empty);
            Assert.That(one.Opacity, Is.EqualTo(255));
            Assert.That(_frontEnd.Changes.CanUndo, Is.False, "no step");
            Assert.That(Ok("get_state")["unsaved"], Is.Empty);
        }

        [Test]
        public void ASetIsReportedWithTheValuesThePropertiesGot()
        {
            Character one = Character("cOne");
            one.Opacity = 100;

            JObject result = Ok("set", "{\"path\":\"Characters/cOne\",\"values\":{\"Opacity\":300,\"AnimationDelay\":7}}");

            Assert.That((int)result["changes"][0]["old"], Is.EqualTo(100));
            Assert.That((int)result["changes"][0]["new"], Is.EqualTo(255));
            Assert.That((int)result["changes"][1]["new"], Is.EqualTo(7));
            const string description = "Set Characters/cOne Opacity to 255, AnimationDelay to 7";
            Assert.That((string)result["description"], Is.EqualTo(description));
            Assert.That(Ok("get_state")["lastChanges"].Select(d => (string)d), Is.EqualTo(new[] { description }));
            Assert.That((string)Ok("undo")["undone"], Is.EqualTo(description));
            Assert.That(one.Opacity, Is.EqualTo(100));
            Assert.That((string)Ok("redo")["redone"], Is.EqualTo(description));
            Assert.That(one.Opacity, Is.EqualTo(255));
        }

        // The z-order's follow-up keeps it below the count of the GUI's controls
        [Test]
        public void AZOrderBeyondTheControlsIsReportedAsTheFollowUpLeftIt()
        {
            GUI gui = _project.Game.GUIs.First(g => g.Controls.Count > 1);
            GUIControl control = gui.Controls.First(c => c.ZOrder < gui.Controls.Count - 1);
            string path = "GUIs/" + gui.ID + "/Controls/" + control.ID;

            JObject result = Ok("set", "{\"path\":\"" + path + "\",\"values\":{\"ZOrder\":99}}");

            Assert.That((int)result["changes"][0]["new"], Is.EqualTo(gui.Controls.Count - 1));
            Assert.That(control.ZOrder, Is.EqualTo(gui.Controls.Count - 1));
        }

        [Test]
        public void ASetThatChangesNothingSaysSoAndRunsNoCommand()
        {
            JObject result = Ok("set", "{\"path\":\"Characters/cOne\",\"values\":{\"ScriptName\":\"cOne\"}}");

            Assert.That((bool)result["unchanged"], Is.True);
            Assert.That(result["changes"], Is.Empty);
            Assert.That(_frontEnd.Changes.CanUndo, Is.False);
        }

        // The first slice's defect: the result read each property again from the grid's list of the object's
        // new state, which a uniform speed turned off no longer shows MovementSpeed in; the call failed after
        // the command was on the stack, and the client got an error for a change that was made
        [Test]
        public void ASetThatHidesOneOfItsOwnPropertiesGivesItsChanges()
        {
            Character one = Character("cOne");
            Assert.That(one.UniformMovementSpeed, Is.True);

            JObject result = Ok("set", "{\"path\":\"Characters/cOne\",\"values\":{\"MovementSpeed\":5,\"UniformMovementSpeed\":false}}");

            Assert.That(result["changes"].Select(c => (string)c["property"] + " " + c["old"] + " " + c["new"]),
                Is.EqualTo(new[] { "MovementSpeed 3 5", "UniformMovementSpeed True False" }));
            Assert.That(_frontEnd.Changes.Done.Count, Is.EqualTo(1));
            Assert.That((string)result["description"], Is.EqualTo(_frontEnd.Changes.Done[0].Description));
            Assert.That(result["unsaved"].Select(d => (string)d), Is.EqualTo(new[] { "Game.agf" }));
            Ok("undo");
            Assert.That(one.UniformMovementSpeed, Is.True);
            Assert.That(one.MovementSpeed, Is.EqualTo(3));
            Assert.That(one.MovementSpeedX, Is.EqualTo(0), "what the setter wrote is taken back");
            Assert.That(_project.GameFileIsCurrent(), Is.True);
        }

        // A property that the object's state hides from the grid is taken, whatever the order: the values of
        // the properties hidden when the call starts are written after the others, as the grid can change them
        // only after the switch that shows them, so the setter of UniformMovementSpeed, which starts the speeds
        // on the axes from the uniform speed when the X speed is 0, fills the Y speed in both orders (cut 0
        // wrote the values in the order given, and the second order left the Y speed at 0). The result lists
        // the changes in the order written
        [TestCase("{\"UniformMovementSpeed\":false,\"MovementSpeedX\":7}")]
        [TestCase("{\"MovementSpeedX\":7,\"UniformMovementSpeed\":false}")]
        public void ASetTakesAPropertyThatTheStateHides(string values)
        {
            Character one = Character("cOne");
            Assert.That(one.MovementSpeedX, Is.EqualTo(0));

            JObject result = Ok("set", "{\"path\":\"Characters/cOne\",\"values\":" + values + "}");

            Assert.That(result["changes"].Select(c => (string)c["property"]), Is.EqualTo(new[] { "UniformMovementSpeed", "MovementSpeedX" }));
            Assert.That((string)result["description"], Is.EqualTo("Set Characters/cOne UniformMovementSpeed to False, MovementSpeedX to 7"));
            Assert.That(result["alsoChanged"].Select(c => (string)c["property"] + " " + c["old"] + " " + c["new"]),
                Is.EqualTo(new[] { "MovementSpeedY 0 3" }), "what the setter filled, not asked for");
            Assert.That(one.UniformMovementSpeed, Is.False);
            Assert.That(one.MovementSpeedX, Is.EqualTo(7));
            Assert.That(one.MovementSpeedY, Is.EqualTo(3), "the uniform speed, as the grid's path gives it");
            Ok("undo");
            Assert.That(one.UniformMovementSpeed, Is.True);
            Assert.That(one.MovementSpeedX, Is.EqualTo(0));
            Assert.That(one.MovementSpeedY, Is.EqualTo(0));
            Assert.That(_project.GameFileIsCurrent(), Is.True);
        }

        // The result names apart the properties of the object that changed and were not asked for: what a setter
        // filled (the speeds on the axes after UniformMovementSpeed false); none for a plain set; the other
        // objects that a follow-up changed (the z-order of the other controls) are not named
        [Test]
        public void ASetNamesWhatElseChangedOnTheObject()
        {
            JObject uniform = Ok("set", "{\"path\":\"Characters/cOne\",\"values\":{\"UniformMovementSpeed\":false}}");
            Assert.That(uniform["alsoChanged"].Select(c => (string)c["property"] + " " + c["old"] + " " + c["new"]),
                Is.EquivalentTo(new[] { "MovementSpeedX 0 3", "MovementSpeedY 0 3" }));

            Assert.That(Ok("set", "{\"path\":\"Characters/cOne\",\"values\":{\"AnimationDelay\":14}}")["alsoChanged"], Is.Empty);

            GUI gui = _project.Game.GUIs.Single(g => g.ScriptName == "gGui2");
            GUIControl first = gui.Controls.OrderBy(c => c.ZOrder).First();
            JObject zOrder = Ok("set", "{\"path\":\"GUIs/gGui2/Controls/" + first.ID + "\",\"values\":{\"ZOrder\":" + (gui.Controls.Count - 1) + "}}");
            Assert.That(zOrder["alsoChanged"], Is.Empty, "the other controls moved, and are not named");
            Assert.That(zOrder["changes"].Single()["property"].ToString(), Is.EqualTo("ZOrder"));
        }

        [Test]
        public void DescribeAndGetGiveAPropertyThatTheStateHides()
        {
            JObject description = Ok("describe", "{\"path\":\"Characters/cOne\"}");
            JToken speedX = description["properties"].Single(p => (string)p["name"] == "MovementSpeedX");
            Assert.That((bool)speedX["hiddenNow"], Is.True);
            Assert.That((bool)speedX["settable"], Is.True);
            Assert.That(description["properties"].Single(p => (string)p["name"] == "MovementSpeed")["hiddenNow"], Is.Null, "shown now");
            Assert.That(description["properties"].Select(p => (string)p["name"]), Does.Not.Contain("EffectiveBaseline"), "never shown");
            Assert.That((bool)Ok("describe", "{\"path\":\"Characters/cOne\",\"properties\":[\"MovementSpeedY\"]}")["properties"][0]["hiddenNow"], Is.True);

            Assert.That((int)Ok("get", "{\"path\":\"Characters/cOne\"}")["values"]["MovementSpeedX"], Is.EqualTo(0));
            Assert.That((int)Ok("get", "{\"path\":\"Characters/cOne\",\"properties\":[\"MovementSpeedY\"]}")["values"]["MovementSpeedY"], Is.EqualTo(0));
            Assert.That(Error("get", "{\"path\":\"Characters/cOne\",\"properties\":[\"EffectiveBaseline\"]}"), Does.Contain("EffectiveBaseline"));
        }

        // The GUI editor gives a button the size of its new image (EditRules.Applied); an undo takes both back
        [Test]
        public void ASetOfAButtonsImageGivesItTheSpritesSize()
        {
            GUIButton button = _project.Game.GUIs.SelectMany(g => g.Controls).OfType<GUIButton>().First();
            Sprite sprite = _project.Game.RootSpriteFolder.GetAllSpritesFromAllSubFolders()
                .First(s => s.Number > 0 && s.Number != button.Image && (s.Width != button.Width || s.Height != button.Height));
            int width = button.Width;
            int height = button.Height;
            string path = "GUIs/" + button.Parent.ID + "/Controls/" + button.ID;

            JObject result = Ok("set", "{\"path\":\"" + path + "\",\"values\":{\"Image\":" + sprite.Number + "}}");

            Assert.That((int)result["changes"][0]["new"], Is.EqualTo(sprite.Number));
            Assert.That(button.Width, Is.EqualTo(sprite.Width));
            Assert.That(button.Height, Is.EqualTo(sprite.Height));
            // The size that the follow-up gave is named apart from what was asked
            Assert.That(result["alsoChanged"].Select(c => (string)c["property"] + " " + c["old"] + " " + c["new"]),
                Is.EquivalentTo(new[] { "Height " + height + " " + sprite.Height, "Width " + width + " " + sprite.Width }));
            Ok("undo");
            Assert.That(button.Width, Is.EqualTo(width));
            Assert.That(button.Height, Is.EqualTo(height));
            Assert.That(_project.GameFileIsCurrent(), Is.True);
        }

        // A folder-based kind gives each element its folder, from the root down without the root's own name, and
        // none for an element in the root (round 3: an empty folder is left out; round 5: a null cell, no column
        // when no element has a folder); the sample has its sprites in a folder, and scripts in folders and in the root
        [Test]
        public void ListGivesTheFolderOfAnElement()
        {
            JObject sprites = Ok("list", "{\"path\":\"Sprites\",\"limit\":1000}");
            Assert.That(Column(sprites, "folder").Select(f => (string)f), Is.All.EqualTo("DrawingSurfaceTests"));
            JObject scripts = Ok("list", "{\"path\":\"Scripts\",\"limit\":1000}");
            Assert.That(Column(scripts, "folder").Select(f => (string)f), Does.Contain("modules").And.Contain(null));
            Assert.That(Columns(Ok("list", "{\"path\":\"Characters\"}")), Does.Not.Contain("folder"), "all in the root");
            Assert.That(Columns(Ok("list", "{\"path\":\"Cursors\"}")), Does.Not.Contain("folder"), "no folders");
            Assert.That(Columns(Ok("list")), Does.Not.Contain("folder"));
        }

        // What cut 0 made set, describe, get and list do, the tools' texts say
        [Test]
        public void TheToolTextsSayWhatCutZeroAdded()
        {
            JObject[] tools = ProjectTools.ListTools().Cast<JObject>().ToArray();
            Func<string, string> text = name => (string)tools.Single(t => (string)t["name"] == name)["description"];
            Assert.That(text("describe"), Does.Contain("hiddenNow"));
            Assert.That(text("get"), Does.Contain("hidden"));
            Assert.That(text("set"), Does.Contain("hidden").And.Contain("written after the others").And.Contain("sprite's size"));
            Assert.That(text("set"), Does.Not.Contain("in the order given"));
            Assert.That(text("list"), Does.Contain("folder"));
            Assert.That(ProjectTools.Instructions, Does.Not.Contain("a button's image"));
        }

        // --- rooms ---

        [Test]
        public void ARoomIsDescribedReadAndSet()
        {
            JObject description = Ok("describe", "{\"path\":\"Rooms/1\"}");
            Assert.That((string)description["type"], Is.EqualTo("Room"));
            JToken number = description["properties"].Single(p => (string)p["name"] == "Number");
            Assert.That((bool)number["settable"], Is.False);
            Assert.That((string)number["refusal"], Does.StartWith("a room's number"));
            Assert.That((bool)description["properties"].Single(p => (string)p["name"] == "Description")["settable"], Is.True);
            Assert.That((int)Ok("get", "{\"path\":\"Rooms/1\",\"properties\":[\"BackgroundAnimationDelay\"]}")["values"]["BackgroundAnimationDelay"],
                Is.EqualTo(7));

            JObject set = Ok("set", "{\"path\":\"Rooms/1/Objects/oDoor\",\"values\":{\"DisplayName\":\"A set door\",\"Opacity\":100}}");

            Assert.That(set["unsaved"].Select(d => (string)d), Is.EqualTo(new[] { "room 1" }));
            Room room = _project.Room(1);
            Assert.That(room.Objects[0].DisplayName, Is.EqualTo("A set door"));
            Assert.That(room.Modified, Is.True);
            Ok("undo");
            Assert.That(room.Objects[0].DisplayName, Is.EqualTo("A door"));
            Assert.That(_project.RoomIsCurrent(room), Is.True);
        }

        [Test]
        public void ListGivesARoomsContents()
        {
            Assert.That((string)Ok("list", "{\"path\":\"Rooms\"}")["entryType"], Is.EqualTo("Room"));
            Assert.That(_project.Game.HeldRooms, Is.Empty, "list Rooms reads no file");
            Assert.That(Column(Ok("list", "{\"path\":\"Rooms/1\"}"), "path").Select(p => (string)p), Does.Contain("Rooms/1/Hotspots"));
            Assert.That(Column(Ok("list", "{\"path\":\"Rooms/1/Objects\"}"), "path").Select(p => (string)p), Does.Contain("Rooms/1/Objects/oKey"));
            Assert.That(Error("list", "{\"path\":\"Rooms/2\"}"), Does.Contain(_project.Game.FindRoomByID(2).DataFileName));
        }

        [Test]
        public void ARoomsDescriptionGoesIntoTheGameFileToo()
        {
            JObject set = Ok("set", "{\"path\":\"Rooms/1\",\"values\":{\"Description\":\"A new name\"}}");

            Assert.That(set["unsaved"].Select(d => (string)d), Is.EqualTo(new[] { "Game.agf", "room 1" }));
            Assert.That(_project.Game.FindRoomByID(1).Description, Is.EqualTo("A new name"));
            Assert.That((bool)Ok("save_all")["saved"], Is.True);
            Assert.That(File.ReadAllText(Path.Combine(_project.Directory, "Game.agf")), Does.Contain("A new name"));
            Assert.That(File.ReadAllText(Path.Combine(_project.Directory, "Rooms", "1", "data.xml")), Does.Contain("A new name"));
            Assert.That(Ok("get_state")["unsaved"], Is.Empty);
        }

        [Test]
        public void ADuplicateNameInARoomIsRefused()
        {
            Assert.That(Error("set", "{\"path\":\"Rooms/1/Objects/oKey\",\"values\":{\"ScriptName\":\"hWindow\"}}"), Does.Contain(EditRules.SCRIPT_NAME_USED));
            Assert.That(Error("set", "{\"path\":\"Rooms/1/Hotspots/hFloor\",\"values\":{\"ScriptName\":\"cOne\"}}"), Does.Contain(EditRules.SCRIPT_NAME_USED));
            Assert.That(_frontEnd.Changes.CanUndo, Is.False);
        }

        // A room modified without a command (in its pane) is unsaved too
        [Test]
        public void GetStateListsARoomModifiedOutsideTheStack()
        {
            _project.Room(1).Modified = true;

            JObject state = Ok("get_state");

            Assert.That(state["unsaved"].Select(d => (string)d), Is.EqualTo(new[] { "room 1" }));
            Assert.That(_frontEnd.Changes.CanUndo, Is.False);
        }

        // An unmodified room whose file changed is read again before the call: the call sees the file
        [Test]
        public void ARoomChangedOnDiskIsReadAgainBeforeACall()
        {
            Room room = _project.Room(1);
            _project.EditRoomOutside(1, outside => outside.BackgroundAnimationDelay = 33);

            JObject state = Ok("get_state");

            Assert.That(state["changedOnDisk"], Is.Empty);
            Assert.That(state["conflicts"], Is.Empty);
            Assert.That((int)Ok("get", "{\"path\":\"Rooms/1\",\"properties\":[\"BackgroundAnimationDelay\"]}")["values"]["BackgroundAnimationDelay"],
                Is.EqualTo(33));
            Assert.That(_project.Game.HeldRooms[1], Is.Not.SameAs(room));
        }

        // A modified room whose file changed is a conflict: listed, and save_all refuses
        [Test]
        public void AModifiedRoomChangedOnDiskIsAConflictThatSaveAllRefuses()
        {
            Ok("set", "{\"path\":\"Rooms/1\",\"values\":{\"BackgroundAnimationDelay\":9}}");
            _project.EditRoomOutside(1, outside => outside.BackgroundAnimationDelay = 33);
            string dataFile = _project.Game.FindRoomByID(1).DataFileName;

            JObject state = Ok("get_state");

            Assert.That(state["conflicts"].Select(f => (string)f), Is.EqualTo(new[] { dataFile }));
            Assert.That(state["changedOnDisk"], Is.Empty, "a conflict is listed once");
            Assert.That(Error("save_all"), Does.Contain(dataFile).And.Contain("reload"));
            Assert.That(_frontEnd.Calls, Does.Not.Contain("SaveAll"));
            Assert.That(_project.Room(1).BackgroundAnimationDelay, Is.EqualTo(9), "the memory's change stays");
        }

        // A read of a room never makes it unsaved: a room whose file is in an older form (an older version with
        // its region ranges, a stale cursor event name, an event entry without a function) is read by get and
        // describe, and save_all leaves its file; a set then writes it in the current form
        [Test]
        public void ReadingARoomInAnOlderFormWritesNothing()
        {
            string dataFile = Path.Combine(_project.Directory, "Rooms", "1", "data.xml");
            TestProject.WriteInAnotherForm(dataFile);
            byte[] before = File.ReadAllBytes(dataFile);

            Ok("get", "{\"path\":\"Rooms/1/Regions/1\"}");
            Ok("describe", "{\"path\":\"Rooms/1\"}");

            Assert.That(Ok("get_state")["unsaved"], Is.Empty);
            Assert.That((bool)Ok("save_all")["saved"], Is.True);
            Assert.That(File.ReadAllBytes(dataFile), Is.EqualTo(before));

            Ok("set", "{\"path\":\"Rooms/1/Objects/oDoor\",\"values\":{\"Opacity\":100}}");
            Assert.That((bool)Ok("save_all")["saved"], Is.True);
            string text = File.ReadAllText(dataFile);
            Assert.That(text, Does.Contain("Version=\"" + Room.LATEST_XML_VERSION + "\"").And.Contain("Name=\"Look_at\"")
                .And.Not.Contain("Look_old").And.Not.Contain("Curs0099"));
            Assert.That(Ok("get_state")["unsaved"], Is.Empty);
        }

        // An undo back to the saved state leaves the room unsaved no more, but the room of the pane, which the pane
        // may have changed too
        [Test]
        public void AnUndoBackToTheSavedStateLeavesNoRoomUnsavedButThePanes()
        {
            Ok("set", "{\"path\":\"Rooms/1\",\"values\":{\"BackgroundAnimationDelay\":9}}");
            Assert.That(Ok("get_state")["unsaved"].Select(d => (string)d), Is.EqualTo(new[] { "room 1" }));

            Ok("undo");
            Assert.That(Ok("get_state")["unsaved"], Is.Empty);
            Assert.That(_project.Room(1).Modified, Is.False);

            _frontEnd.PaneRoom = _project.Room(1);
            Ok("redo");
            Ok("undo");
            Assert.That(Ok("get_state")["unsaved"].Select(d => (string)d), Is.EqualTo(new[] { "room 1" }));
        }

        // --- a dialog's script name ---

        private bool DialogFilesAre(string name)
        {
            _project.Enter();
            return File.Exists(@"Dialogs\" + name + ".xml") && File.Exists(@"Dialogs\" + name + ".dasc") &&
                Directory.GetFiles("Dialogs").Length == 4;
        }

        // A dialog's rename moves its files at once, as the grid's does; Game.agf is unsaved (its reference); undo
        // and redo move the files back and forth; after a save, and after an undo and a save, the files are current
        [Test]
        public void ADialogsRenameMovesItsFilesAndUndoMovesThemBack()
        {
            _project.Enter();
            Dialog dialog = _project.Game.Dialogs[0];
            File.WriteAllText(dialog.ScriptFileName, "// dDialog1\r\n");
            File.WriteAllText(_project.Game.Dialogs[1].ScriptFileName, "// dDialogWithParser\r\n");

            JObject set = Ok("set", "{\"path\":\"Dialogs/dDialog1\",\"values\":{\"ScriptName\":\"dRenamed\"}}");

            Assert.That(set["unsaved"].Select(d => (string)d), Does.Contain("Game.agf"));
            Assert.That(DialogFilesAre("dRenamed"), Is.True);
            Assert.That(File.ReadAllText(@"Dialogs\dRenamed.dasc"), Is.EqualTo("// dDialog1\r\n"));
            Assert.That(_project.Game.DialogFlatList.Single(r => r.Dialog == dialog).ScriptName, Is.EqualTo("dRenamed"));
            Assert.That(_project.DialogIsCurrent(dialog), Is.True);
            Assert.That(_project.GameFileIsCurrent(), Is.False);
            Assert.That(Ok("get_state")["changedOnDisk"], Is.Empty);

            Ok("undo");
            Assert.That(DialogFilesAre("dDialog1"), Is.True);
            Assert.That(_project.AllFilesCurrent(), Is.True);
            Assert.That(Ok("get_state")["unsaved"], Is.Empty);

            Ok("redo");
            Assert.That(DialogFilesAre("dRenamed"), Is.True);
            Assert.That((bool)Ok("save_all")["saved"], Is.True);
            Assert.That(_project.AllFilesCurrent(), Is.True);

            Ok("undo");
            Assert.That(DialogFilesAre("dDialog1"), Is.True);
            Assert.That(_project.GameFileIsCurrent(), Is.False, "Game.agf names dRenamed");
            Assert.That((bool)Ok("save_all")["saved"], Is.True);
            Assert.That(_project.AllFilesCurrent(), Is.True);
            Assert.That(File.ReadAllText(@"Dialogs\dDialog1.dasc"), Is.EqualTo("// dDialog1\r\n"));
        }

        // A name whose file is on disk, and a .bkp left beside one of the dialog's files: refused with the file's
        // name, nothing moved
        [Test]
        public void ADialogsNameWhoseFilesAreInTheWayIsRefused()
        {
            _project.Enter();
            File.WriteAllText(@"Dialogs\dTaken.dasc", "// left over");
            Assert.That(Error("set", "{\"path\":\"Dialogs/dDialog1\",\"values\":{\"ScriptName\":\"dTaken\"}}"), Does.Contain(@"Dialogs\dTaken.dasc"));

            File.Delete(@"Dialogs\dTaken.dasc");
            File.WriteAllText(@"Dialogs\dDialog1.xml.bkp", "left over");
            Assert.That(Error("set", "{\"path\":\"Dialogs/dDialog1\",\"values\":{\"ScriptName\":\"dFree\"}}"), Does.Contain(@"Dialogs\dDialog1.xml.bkp"));

            Assert.That(_project.Game.Dialogs[0].ScriptName, Is.EqualTo("dDialog1"));
            Assert.That(File.Exists(@"Dialogs\dDialog1.xml"), Is.True);
            Assert.That(_frontEnd.Changes.CanUndo, Is.False);
            Assert.That(_project.AllFilesCurrent(), Is.True);
        }

        // A move that fails part-way (the old script held open by another program): refused, every file back, the
        // name and the reference too
        [Test]
        public void ADialogsRenameThatFailsPartWayChangesNothing()
        {
            _project.Enter();
            Dialog dialog = _project.Game.Dialogs[0];
            File.WriteAllText(dialog.ScriptFileName, "// dDialog1\r\n");
            File.WriteAllText(_project.Game.Dialogs[1].ScriptFileName, "// dDialogWithParser\r\n");

            string error;
            using (new FileStream(dialog.ScriptFileName, FileMode.Open, FileAccess.Read, FileShare.Read))
            {
                error = Error("set", "{\"path\":\"Dialogs/dDialog1\",\"values\":{\"ScriptName\":\"dRenamed\"}}");
            }

            Assert.That(error, Does.Contain(@"Dialogs\dDialog1.dasc"));
            Assert.That(dialog.ScriptName, Is.EqualTo("dDialog1"));
            Assert.That(_project.Game.DialogFlatList.Single(r => r.Dialog == dialog).ScriptName, Is.EqualTo("dDialog1"));
            Assert.That(DialogFilesAre("dDialog1"), Is.True);
            Assert.That(_frontEnd.Changes.CanUndo, Is.False);
            Assert.That(Ok("get_state")["unsaved"], Is.Empty);
            Assert.That(_project.AllFilesCurrent(), Is.True);
        }

        // save_all writes a room that no pane holds, which only a command changed
        [Test]
        public void SaveAllWritesAHeldRoom()
        {
            Ok("set", "{\"path\":\"Rooms/1/Regions/1\",\"values\":{\"LightLevel\":-77}}");

            Assert.That((bool)Ok("save_all")["saved"], Is.True);

            Assert.That(File.ReadAllText(Path.Combine(_project.Directory, "Rooms", "1", "data.xml")), Does.Contain("<LightLevel>-77</LightLevel>"));
            Assert.That(Ok("get_state")["unsaved"], Is.Empty);
            Assert.That(_project.Room(1).Modified, Is.False);
        }

        // What the tools' texts say now that rooms are in reach, and what stays out of it
        [Test]
        public void TheToolTextsSayWhatOfARoomIsInReach()
        {
            JObject[] tools = ProjectTools.ListTools().Cast<JObject>().ToArray();
            Func<string, string> text = name => (string)tools.Single(t => (string)t["name"] == name)["description"];
            Assert.That(text("list"), Does.Contain("a room's Objects").And.Contain("Hotspots").And.Contain("WalkBehinds"));
            Assert.That(text("list"), Does.Not.Contain("number and description only"));
            Assert.That(text("get_state"), Does.Contain("rooms"));
            Assert.That(text("save_all"), Does.Contain("data.xml"));
            Assert.That(ProjectTools.Instructions, Does.Contain("data.xml").And.Contain("mask resolution").And.Contain("backgrounds"));
            Assert.That(ProjectTools.Instructions, Does.Not.Contain("Rooms appear in list with their number and description only"));
        }

        // What cut 2 put in reach, the tools' texts and the instructions say; what stays out of reach is the
        // custom property schema
        [Test]
        public void TheToolTextsSayThatEventsAndCustomPropertiesAreInReach()
        {
            JObject[] tools = ProjectTools.ListTools().Cast<JObject>().ToArray();
            Func<string, string> text = name => (string)tools.Single(t => (string)t["name"] == name)["description"];
            Assert.That(text("describe"), Does.Not.Contain("Events and custom properties are not among them"));
            Assert.That(text("describe"), Does.Contain("kind event").And.Contain("signature").And.Contain("defaultName").And.Contain("scriptFile")
                .And.Contain("scriptHasDefaultHandler").And.Contain("scriptHasFunction").And.Contain("event:").And.Contain("ScriptModule")
                .And.Contain("/Properties").And.Contain("default"));
            Assert.That(text("get"), Does.Contain("event").And.Contain("the path of the object's custom properties").And.Contain("notes"));
            // What an event takes is its kind's note, to which set points (kindNotes)
            Assert.That(PropertyAccess.KindNote(PropertyAccess.KIND_EVENT), Does.Contain("null or \"\" takes the link away").And.Contain("writes no function"));
            Assert.That(text("set"), Does.Contain("kindNotes").And.Contain("also one that the script lacks")
                .And.Contain("/Properties").And.Contain("stored").And.Contain("alsoChanged").And.Contain("other objects"));
            Assert.That(text("list"), Does.Contain("Properties"));
            Assert.That(ProjectTools.Instructions, Does.Not.Contain("the events of any object"));
            Assert.That(ProjectTools.Instructions, Does.Contain("custom property schema").And.Contain("/Properties")
                .And.Contain("signature").And.Contain("next compile or build links"));
        }

        // What the tools' texts say of cut 3: a dialog's rename moves its files at once, the change stays unsaved until
        // save_all; the room editor's changes are unsaved too
        [Test]
        public void TheToolTextsSayWhatCutThreeAdded()
        {
            JObject[] tools = ProjectTools.ListTools().Cast<JObject>().ToArray();
            Func<string, string> text = name => (string)tools.Single(t => (string)t["name"] == name)["description"];
            Assert.That(text("set"), Does.Contain("a dialog's ScriptName").And.Contain("at once").And.Contain("until save_all")
                .And.Contain("a file already on disk"));
            Assert.That(text("get_state"), Does.Contain("room editor"));
            Assert.That(text("undo"), Does.Contain("refused").And.Contain("changed since"));
            Assert.That(text("redo"), Does.Contain("refused").And.Contain("changed since"));
            Assert.That(ProjectTools.Instructions, Does.Contain("File menu"));
        }

        // An undo or a redo after a write that is not the command's (the grid's): refused as the tool's error, which
        // names the property; nothing is written, and the change can still be undone once its value is back. A fixed
        // event, a cursor event and a custom property's stored entry
        [Test]
        public void AnUndoOrARedoAfterALaterEditIsRefused()
        {
            string look = CursorEvent("Look").EventName;
            Character one = Character("cOne");
            Ok("set", "{\"path\":\"Characters/cOne\",\"values\":{\"OnAnyClick\":\"cOne_Clicked\",\"" + look + "\":\"cOne_Look\"}}");
            Ok("set", "{\"path\":\"Characters/cOne/Properties\",\"values\":{\"Weight\":9}}");

            one.Properties.StoreValue("Weight", "12");
            Assert.That(Error("undo"), Does.Contain("Weight").And.Contain("changed since"));
            Assert.That(one.Properties.StoredValue("Weight"), Is.EqualTo("12"));
            one.Properties.StoreValue("Weight", "9");
            Ok("undo");

            GameObjectEvents.SetFunction(one, look, null);
            Assert.That(Error("undo"), Does.Contain(look).And.Contain("changed since"));
            Assert.That(one.OnAnyClick, Is.EqualTo("cOne_Clicked"), "nothing was written");
            GameObjectEvents.SetFunction(one, look, "cOne_Look");
            one.OnAnyClick = "Mine";
            Assert.That(Error("undo"), Does.Contain("OnAnyClick"));
            one.OnAnyClick = "cOne_Clicked";
            Ok("undo");
            Assert.That(one.OnAnyClick, Is.Null);

            one.OnAnyClick = "Mine";
            Assert.That(Error("redo"), Does.Contain("OnAnyClick").And.Contain("changed since"));
            Assert.That((bool)Ok("get_state")["canRedo"], Is.True);
        }

        [Test]
        public void UndoOrRedoWithNothingToDoIsRefused()
        {
            Assert.That(Error("undo"), Is.EqualTo("There is no change to undo."));
            Assert.That(Error("redo"), Is.EqualTo("There is no change to redo."));
        }

        // --- save_all ---

        [Test]
        public void SaveAllSavesAndMarksTheChangesSaved()
        {
            Ok("set", "{\"path\":\"Characters/cOne\",\"values\":{\"AnimationDelay\":14}}");

            JObject saved = Ok("save_all");

            Assert.That((bool)saved["saved"], Is.True);
            Assert.That(saved["unsaved"], Is.Empty);
            Assert.That(_frontEnd.Calls.Count(c => c == "SaveAll"), Is.EqualTo(1));
            Assert.That(_project.GameFileIsCurrent(), Is.True);
        }

        // The save says that the game file is read-only; under the call's capture the message is the
        // result's and no message box is shown
        [Test]
        public void SaveAllGivesTheMessagesOfTheSave()
        {
            Ok("set", "{\"path\":\"Characters/cOne\",\"values\":{\"AnimationDelay\":14}}");
            _project.Enter();
            File.SetAttributes(ProjectFormat.GAME_FILE_NAME, FileAttributes.ReadOnly);

            JObject result = Call("save_all");

            Assert.That((bool)result["isError"], Is.True, "not saved");
            JObject saved = (JObject)result["structuredContent"];
            Assert.That((bool)saved["saved"], Is.False);
            Assert.That(saved["messages"].Select(m => (string)m).Single(), Does.Contain("read-only").And.Contain(ProjectFormat.GAME_FILE_NAME));
            Assert.That(saved["unsaved"].Select(d => (string)d), Is.EqualTo(new[] { "Game.agf" }));
            Assert.That(_frontEnd.Shown, Is.Empty, "nothing shown outside the capture");
        }

        [Test]
        public void SaveAllRefusesAfterAnEditOfTheGameFileOutside()
        {
            _project.Enter();
            EditOutside(ProjectFormat.GAME_FILE_NAME, File.ReadAllText(ProjectFormat.GAME_FILE_NAME) + "<!-- -->");

            string message = Error("save_all");

            Assert.That(message, Does.Contain(ProjectFormat.GAME_FILE_NAME).And.Contain("reload"));
            Assert.That(_frontEnd.Calls, Does.Not.Contain("SaveAll"));
            Assert.That(Ok("get_state")["changedOnDisk"].Select(f => (string)f), Is.EqualTo(new[] { ProjectFormat.GAME_FILE_NAME }));
        }

        [Test]
        public void SaveAllRefusesAfterAnEditOfADialogsXmlOutside()
        {
            _project.Enter();
            Dialog dialog = _project.Game.Dialogs[0];
            EditOutside(dialog.DataFileName, File.ReadAllText(dialog.DataFileName) + "<!-- -->");

            Assert.That(Error("save_all"), Does.Contain(dialog.DataFileName));
            Assert.That(_frontEnd.Calls, Does.Not.Contain("SaveAll"));
        }

        [Test]
        public void SaveAllRefusesWithAScriptInConflict()
        {
            _project.Enter();
            Script script = _project.Game.RootScriptFolder.AllScriptsFlat.First();
            script.Text = "// memory\n";
            EditOutside(script.FileName, "// edited outside, a longer text\n");

            Assert.That(Error("save_all"), Does.Contain(script.FileName));
            Assert.That(_frontEnd.Calls, Does.Not.Contain("SaveAll"));
            Assert.That(Ok("get_state")["conflicts"].Select(f => (string)f), Is.EqualTo(new[] { script.FileName }));
        }

        // A pane's text not yet in its script goes into it before the refresh (EditorFrontEnd): then an
        // edit of the file outside is a conflict, where without the copy the refresh reads the file and
        // a save would write the pane's text over it
        [Test]
        public void APanesTextCopiedAtTheRefreshConflictsWithAnEditOutside()
        {
            _project.Enter();
            Script script = _project.Game.RootScriptFolder.AllScriptsFlat.First();
            string typed = script.Text + "// typed in the pane\n";
            EditOutside(script.FileName, "// edited outside, a longer text\n");
            _frontEnd.AtRefresh = () => script.Text = typed;

            Assert.That(Ok("get_state")["conflicts"].Select(f => (string)f), Is.EqualTo(new[] { script.FileName }));
            Assert.That(Error("save_all"), Does.Contain(script.FileName));
            Assert.That(_frontEnd.Calls, Does.Not.Contain("SaveAll"));
            Assert.That(script.Text, Is.EqualTo(typed));
        }

        [Test]
        public void WithoutTheCopyTheRefreshReadsTheEditOutside()
        {
            _project.Enter();
            Script script = _project.Game.RootScriptFolder.AllScriptsFlat.First();
            EditOutside(script.FileName, "// edited outside, a longer text\n");

            Assert.That(Ok("get_state")["conflicts"], Is.Empty);
            Assert.That(script.Text, Is.EqualTo("// edited outside, a longer text\n"));
        }

        // --- build ---

        [Test]
        public void BuildRunsTheFrontEndsBuildAndGivesItsMessages()
        {
            _frontEnd.BuildResult.Add(new CompileError("Undefined token 'foo'", "GlobalScript.asc", 12));
            _frontEnd.BuildResult.Add(new CompileWarning("A warning"));

            JObject result = Call("build", "{\"rebuild\":true}");

            Assert.That(result["isError"], Is.Null, "a build that ran and found errors is the tool's result");
            JObject build = (JObject)result["structuredContent"];
            Assert.That((bool)build["succeeded"], Is.False);
            Assert.That((string)build["messages"][0]["kind"], Is.EqualTo("error"));
            Assert.That((string)build["messages"][0]["text"], Is.EqualTo("Undefined token 'foo'"));
            Assert.That((string)build["messages"][0]["file"], Is.EqualTo("GlobalScript.asc"));
            Assert.That((int)build["messages"][0]["line"], Is.EqualTo(12));
            Assert.That((string)build["messages"][1]["kind"], Is.EqualTo("warning"));
            Assert.That(_frontEnd.Calls, Does.Contain("Build True"));

            _frontEnd.BuildResult.Clear();
            Assert.That((bool)Ok("build")["succeeded"], Is.True);
            Assert.That(_frontEnd.Calls, Does.Contain("Build False"));
        }

        [Test]
        public void ABuildThatCouldNotRunIsAnError()
        {
            _frontEnd.BuildException = new InvalidOperationException("the build tool is missing");

            Assert.That(Error("build"), Does.Contain("the build tool is missing"));
        }

        // A build saves first: it refuses what save_all refuses, with the same list (decision 2 of the slice)
        [Test]
        public void BuildRefusesAfterAnEditOfTheGameFileOutside()
        {
            _project.Enter();
            EditOutside(ProjectFormat.GAME_FILE_NAME, File.ReadAllText(ProjectFormat.GAME_FILE_NAME) + "<!-- -->");

            string message = Error("build");

            Assert.That(message, Does.Contain(ProjectFormat.GAME_FILE_NAME).And.Contain("reload").And.Contain("saves the project first"));
            Assert.That(_frontEnd.Calls.Any(c => c.StartsWith("Build")), Is.False);
        }

        [Test]
        public void BuildRefusesAfterAnEditOfADialogsXmlOutside()
        {
            _project.Enter();
            Dialog dialog = _project.Game.Dialogs[0];
            EditOutside(dialog.DataFileName, File.ReadAllText(dialog.DataFileName) + "<!-- -->");

            Assert.That(Error("build"), Does.Contain(dialog.DataFileName));
            Assert.That(_frontEnd.Calls.Any(c => c.StartsWith("Build")), Is.False);
        }

        [Test]
        public void BuildRefusesARoomInConflict()
        {
            Ok("set", "{\"path\":\"Rooms/1\",\"values\":{\"BackgroundAnimationDelay\":9}}");
            _project.EditRoomOutside(1, outside => outside.BackgroundAnimationDelay = 33);

            Assert.That(Error("build"), Does.Contain(_project.Game.FindRoomByID(1).DataFileName));
            Assert.That(_frontEnd.Calls.Any(c => c.StartsWith("Build")), Is.False);
            Assert.That(_project.Room(1).BackgroundAnimationDelay, Is.EqualTo(9));
        }

        [Test]
        public void TheBuildsTextSaysItRefusesWhatSaveAllRefuses()
        {
            string build = (string)ProjectTools.ListTools().Cast<JObject>().Single(t => (string)t["name"] == "build")["description"];
            Assert.That(build, Does.Contain("refuses").And.Contain("save_all"));
        }

        [Test]
        public void BuildIsRefusedWhileTheGameRuns()
        {
            _frontEnd.Running = true;

            Assert.That(Error("build"), Does.Contain("runs"));
            Assert.That(_frontEnd.Calls.Any(c => c.StartsWith("Build")), Is.False);
        }

        // --- compile: the build of Run (F5) without the run ---

        private static JObject Tool(string name)
        {
            return ProjectTools.ListTools().Cast<JObject>().Single(t => (string)t["name"] == name);
        }

        [Test]
        public void CompileIsAToolWithoutArgumentsAnnotatedAsBuild()
        {
            JObject compile = Tool("compile");

            Assert.That(((JObject)compile["inputSchema"]["properties"]).Count, Is.EqualTo(0));
            Assert.That(compile["inputSchema"]["required"], Is.Null);
            Assert.That(JToken.DeepEquals(compile["annotations"]["readOnlyHint"], Tool("build")["annotations"]["readOnlyHint"]), Is.True);
            Assert.That(JToken.DeepEquals(compile["annotations"]["idempotentHint"], Tool("build")["annotations"]["idempotentHint"]), Is.True);
            Assert.That(Error("compile", "{\"rebuild\":true}"), Does.Contain("it takes none"));
            Assert.That(_frontEnd.Calls.Any(c => c.StartsWith("Build")), Is.False);
        }

        [Test]
        public void CompileRunsTheBuildOfRunAndBuildTheBuildExe()
        {
            Ok("compile");
            Assert.That(_frontEnd.Calls.Where(c => c.StartsWith("Build")), Is.EqualTo(new[] { "BuildForRun" }));

            _frontEnd.Calls.Clear();
            Ok("build");
            Assert.That(_frontEnd.Calls.Where(c => c.StartsWith("Build")), Is.EqualTo(new[] { "Build False" }));
        }

        // The same messages give the same result: errors in the result with succeeded false, the editor's
        // messages after the build's own
        [Test]
        public void CompileGivesWhatBuildGivesForTheSameMessages()
        {
            _frontEnd.MessageAtRefresh = "A script could not be read.";
            _frontEnd.BuildResult.Add(new CompileError("Undefined token 'foo'", "GlobalScript.asc", 12));
            _frontEnd.BuildResult.Add(new CompileWarning("A warning"));
            _frontEnd.BuildResult.Add(new CompileInformation("Linked cOne_Look"));

            JObject compile = Call("compile");
            JObject build = Call("build");

            Assert.That(compile["isError"], Is.Null);
            Assert.That(JToken.DeepEquals(compile, build), Is.True, compile + " against " + build);
            Assert.That((bool)compile["structuredContent"]["succeeded"], Is.False);
            Assert.That(compile["structuredContent"]["messages"].Select(m => (string)m["kind"]),
                Is.EqualTo(new[] { "error", "warning", "information", "message" }));

            _frontEnd.BuildResult.Clear();
            Assert.That((bool)Ok("compile")["succeeded"], Is.True);
        }

        [Test]
        public void ACompileThatCouldNotRunIsAnError()
        {
            _frontEnd.BuildException = new InvalidOperationException("the build tool is missing");

            Assert.That(Error("compile"), Does.Contain("the build tool is missing"));
        }

        [Test]
        public void CompileIsRefusedWhileTheGameRuns()
        {
            _frontEnd.Running = true;

            Assert.That(Error("compile"), Does.Contain("runs").And.Contain("a compile can start"));
            Assert.That(_frontEnd.Calls.Any(c => c.StartsWith("Build")), Is.False);
        }

        // A compile saves first: it refuses what save_all refuses, with its own first clause
        [Test]
        public void CompileRefusesAfterAnEditOfTheGameFileOutside()
        {
            _project.Enter();
            EditOutside(ProjectFormat.GAME_FILE_NAME, File.ReadAllText(ProjectFormat.GAME_FILE_NAME) + "<!-- -->");

            string message = Error("compile");

            Assert.That(message, Does.StartWith("Not compiled, since a compile saves the project first: " + ProjectFormat.GAME_FILE_NAME));
            Assert.That(message, Does.Contain("reload"));
            Assert.That(_frontEnd.Calls.Any(c => c.StartsWith("Build") || c == "SaveAll"), Is.False);
        }

        [Test]
        public void CompileRefusesARoomInConflict()
        {
            Ok("set", "{\"path\":\"Rooms/1\",\"values\":{\"BackgroundAnimationDelay\":9}}");
            _project.EditRoomOutside(1, outside => outside.BackgroundAnimationDelay = 33);

            Assert.That(Error("compile"), Does.StartWith("Not compiled").And.Contain(_project.Game.FindRoomByID(1).DataFileName));
            Assert.That(_frontEnd.Calls.Any(c => c.StartsWith("Build")), Is.False);
        }

        // The texts: where a compile writes and what it leaves, the build's first sentence, the instructions
        [Test]
        public void TheToolTextsSayWhatCompileDoes()
        {
            string compile = (string)Tool("compile")["description"];
            Assert.That(compile, Does.Contain("_Debug").And.Contain("the built game in Compiled stays as it is"));
            Assert.That(compile, Does.Contain("refuses what build refuses").And.Contain("links event handlers"));
            Assert.That((string)Tool("build")["description"], Does.StartWith("Saves the project, then builds the game as the editor's " +
                "Build EXE command does (compile is the quick check"));
            Assert.That(ProjectTools.Instructions, Does.Contain("(compile and build save first)"));
            Assert.That(ProjectTools.Instructions, Does.Contain("The next compile or build links"));
            Assert.That(ProjectTools.Instructions, Does.Not.Contain("(build saves first)"));
        }

        // --- events ---

        private static InteractionEvent CursorEvent(string suffix)
        {
            return InteractionSchema.Instance.Events.Single(e => e.FunctionSuffix == suffix);
        }

        private static JToken Entry(JObject description, string name)
        {
            return description["properties"].Single(p => (string)p["name"] == name);
        }

        // Each kind of object with events: every event of the Events tab is described with the kind event, after
        // the properties, with the function the editor would create for it
        [TestCase("Characters/cOne", "OnAnyClick", "cOne_AnyClick", "GlobalScript.asc")]
        [TestCase("InventoryItems/iDummy1", "OnAnyClick", "iDummy1_AnyClick", "GlobalScript.asc")]
        [TestCase("GUIs/gGui2", "OnClick", "gGui2_OnClick", "GlobalScript.asc")]
        [TestCase("GUIs/gGui2/Controls/Button2", "OnClick", "Button2_OnClick", "GlobalScript.asc")]
        [TestCase("GUIs/gGui2/Controls/ListBox1", "OnSelectionChanged", "ListBox1_OnSelectionChanged", "GlobalScript.asc")]
        [TestCase("GUIs/gGui2/Controls/Slider1", "OnChange", "Slider1_OnChange", "GlobalScript.asc")]
        [TestCase("GUIs/gGui2/Controls/TextBox1", "OnActivate", "TextBox1_OnActivate", "GlobalScript.asc")]
        [TestCase("Rooms/1", "OnLoad", "room_Load", @"Rooms\1\room1.asc")]
        [TestCase("Rooms/1/Objects/oDoor", "OnAnyClick", "oDoor_AnyClick", @"Rooms\1\room1.asc")]
        [TestCase("Rooms/1/Hotspots/hWindow", "OnWalkOn", "hWindow_WalkOn", @"Rooms\1\room1.asc")]
        [TestCase("Rooms/1/Regions/1", "OnStanding", "rShadow_Standing", @"Rooms\1\room1.asc")]
        public void DescribeGivesTheEventsOfEachKindOfObject(string path, string eventName, string defaultName, string scriptFile)
        {
            JObject description = Ok("describe", "{\"path\":\"" + path + "\"}");

            JToken[] entries = description["properties"].ToArray();
            JToken evt = Entry(description, eventName);
            Assert.That((string)evt["kind"], Is.EqualTo("event"));
            Assert.That((string)evt["tab"], Is.EqualTo("Events"));
            Assert.That((bool)evt["settable"], Is.True);
            Assert.That((string)evt["defaultName"], Is.EqualTo(defaultName));
            Assert.That((string)evt["signature"], Does.StartWith("function " + defaultName + "(").And.EndWith(")"));
            Assert.That((string)evt["scriptFile"], Is.EqualTo(scriptFile));
            Assert.That(evt["scriptHasDefaultHandler"].Type, Is.EqualTo(JTokenType.Boolean));
            Assert.That(entries.SkipWhile(p => (string)p["tab"] != "Events").All(p => (string)p["tab"] == "Events"), Is.True, "after the properties");
        }

        // Whether the script has the function of the default name, and the function the event holds: the script's
        // functions as the editor knows them, made again from a text changed since (a file read again before the call)
        [Test]
        public void DescribeSaysWhetherTheScriptHasTheFunctions()
        {
            _project.Enter();
            Character("cOne").OnAnyClick = "OneClicked";
            EditOutside(Script.GLOBAL_SCRIPT_FILE_NAME, "function cOne_Look(Character *theCharacter, CursorMode mode)\n{\n}\n");

            JObject description = Ok("describe", "{\"path\":\"Characters/cOne\"}");
            JToken look = Entry(description, CursorEvent("Look").EventName);
            Assert.That((bool)look["scriptHasDefaultHandler"], Is.True);
            Assert.That(look["scriptHasFunction"].Type, Is.EqualTo(JTokenType.Null), "the event holds none");
            JToken anyClick = Entry(description, "OnAnyClick");
            Assert.That((bool)anyClick["scriptHasDefaultHandler"], Is.False);
            Assert.That((bool)anyClick["scriptHasFunction"], Is.False);

            EditOutside(Script.GLOBAL_SCRIPT_FILE_NAME, "function OneClicked(Character *theCharacter, CursorMode mode)\n{\n}\n");
            description = Ok("describe", "{\"path\":\"Characters/cOne\"}");
            Assert.That((bool)Entry(description, "OnAnyClick")["scriptHasFunction"], Is.True);
            Assert.That((bool)Entry(description, CursorEvent("Look").EventName)["scriptHasDefaultHandler"], Is.False, "made again");
        }

        // A room's script that the editor does not hold is read from its file for the question, and kept nowhere;
        // the room stays unmodified
        [Test]
        public void DescribeReadsTheScriptOfARoomThatTheEditorDoesNotHold()
        {
            _project.Enter();
            File.WriteAllText(Path.Combine("Rooms", "1", "room1.asc"), "function oDoor_Look()\n{\n}\nfunction hWindow_WalkOn()\n{\n}\n");

            JObject door = Ok("describe", "{\"path\":\"Rooms/1/Objects/oDoor\"}");
            Assert.That((bool)Entry(door, CursorEvent("Look").EventName)["scriptHasDefaultHandler"], Is.True);
            Assert.That((bool)Entry(door, CursorEvent("Interact").EventName)["scriptHasDefaultHandler"], Is.False);
            Assert.That((bool)Entry(Ok("describe", "{\"path\":\"Rooms/1/Hotspots/hWindow\"}"), "OnWalkOn")["scriptHasDefaultHandler"], Is.True);

            Room room = _project.Room(1);
            Assert.That(room.Script, Is.Null);
            Assert.That(_project.Game.FindRoomByID(1).Script, Is.Null);
            Assert.That(room.Modified, Is.False);
            Assert.That(Ok("get_state")["unsaved"], Is.Empty);
        }

        // An object without a name has no default names: no signature, and its script cannot have the handler
        [Test]
        public void AnEventOfAnObjectWithoutANameHasNoDefaultName()
        {
            JObject hotspot = Ok("describe", "{\"path\":\"Rooms/1/Hotspots/3\"}");
            JToken walkOn = Entry(hotspot, "OnWalkOn");
            Assert.That(walkOn["defaultName"].Type, Is.EqualTo(JTokenType.Null));
            Assert.That(walkOn["signature"].Type, Is.EqualTo(JTokenType.Null));
            Assert.That((string)walkOn["parameters"], Is.EqualTo("Hotspot *theHotspot"));
            Assert.That((bool)walkOn["scriptHasDefaultHandler"], Is.False);
        }

        // A fixed and a cursor event, set together as one step: get gives them, undo takes them back, a cursor
        // event's entry as missing; the game file is as it was
        [Test]
        public void AFixedAndACursorEventOfACharacterAreSetGotAndUndone()
        {
            string look = CursorEvent("Look").EventName;
            Character one = Character("cOne");
            Assert.That(one.OnAnyClick, Is.Null);

            JObject set = Ok("set", "{\"path\":\"Characters/cOne\",\"values\":{\"OnAnyClick\":\"cOne_Clicked\",\"" + look + "\":\"cOne_Look\"}}");

            Assert.That(set["changes"].Select(c => (string)c["property"] + " " + c["old"] + " " + c["new"]),
                Is.EqualTo(new[] { "OnAnyClick  cOne_Clicked", look + "  cOne_Look" }));
            Assert.That(set["unsaved"].Select(d => (string)d), Is.EqualTo(new[] { "Game.agf" }));
            JObject got = Ok("get", "{\"path\":\"Characters/cOne\",\"properties\":[\"OnAnyClick\",\"" + look + "\",\"" +
                CursorEvent("Interact").EventName + "\"]}");
            Assert.That((string)got["values"]["OnAnyClick"], Is.EqualTo("cOne_Clicked"));
            Assert.That((string)got["values"][look], Is.EqualTo("cOne_Look"));
            Assert.That(got["values"][CursorEvent("Interact").EventName].Type, Is.EqualTo(JTokenType.Null), "no function");
            Assert.That(Ok("get", "{\"path\":\"Characters/cOne\"}")["values"][look], Is.Not.Null, "get of all gives the events");

            Ok("undo");
            Assert.That(one.OnAnyClick, Is.Null);
            Assert.That(one.Interactions.ScriptFunctionNames, Is.Empty, "the entry is missing again");
            Assert.That(_project.GameFileIsCurrent(), Is.True);
            Assert.That(Ok("get_state")["unsaved"], Is.Empty);
        }

        // null and the empty text take a link away: a cursor event's entry goes, a fixed event's text is null or
        // empty as given; undo gives back what the event held
        [Test]
        public void NullOrTheEmptyTextTakesALinkAway()
        {
            string look = CursorEvent("Look").EventName;
            Character interactive = Character("cInteractive");
            Assert.That(interactive.OnAnyClick, Is.EqualTo("cInteractive_AnyClick"));

            JObject set = Ok("set", "{\"path\":\"Characters/cInteractive\",\"values\":{\"" + look + "\":\"\",\"OnAnyClick\":null}}");

            Assert.That(set["changes"].Select(c => (string)c["property"]), Is.EqualTo(new[] { look, "OnAnyClick" }));
            Assert.That(set["changes"][0]["new"].Type, Is.EqualTo(JTokenType.Null), "the entry is gone");
            Assert.That(interactive.Interactions.ScriptFunctionNames.ContainsKey(CursorEvent("Look").UID), Is.False);
            Assert.That(interactive.OnAnyClick, Is.Null);
            Ok("undo");
            Assert.That(interactive.Interactions.ScriptFunctionNames[CursorEvent("Look").UID], Is.EqualTo("cInteractive_Look"));
            Assert.That(interactive.OnAnyClick, Is.EqualTo("cInteractive_AnyClick"));
            Assert.That(_project.GameFileIsCurrent(), Is.True);

            Ok("set", "{\"path\":\"Characters/cInteractive\",\"values\":{\"OnAnyClick\":\"\"}}");
            Assert.That(interactive.OnAnyClick, Is.Empty);
            JObject unchanged = Ok("set", "{\"path\":\"Characters/cOne\",\"values\":{\"" + look + "\":\"\"}}");
            Assert.That((bool)unchanged["unchanged"], Is.True, "an event without a function keeps none");
        }

        // An event of a room's hotspot: the room is unsaved, an undo makes its file current again
        [Test]
        public void AnEventOfARoomEntityIsSetAndUndone()
        {
            string interact = CursorEvent("Interact").EventName;
            JObject set = Ok("set", "{\"path\":\"Rooms/1/Hotspots/hWindow\",\"values\":{\"" + interact + "\":\"hWindow_Interact\",\"OnWalkOn\":\"Walked\"}}");

            Assert.That(set["unsaved"].Select(d => (string)d), Is.EqualTo(new[] { "room 1" }));
            Room room = _project.Room(1);
            Assert.That(room.Modified, Is.True);
            Assert.That(GameObjectEvents.GetFunction(room.Hotspots[1], interact), Is.EqualTo("hWindow_Interact"));
            Ok("undo");
            Assert.That(GameObjectEvents.GetFunction(room.Hotspots[1], interact), Is.Null);
            Assert.That(GameObjectEvents.GetFunction(room.Hotspots[1], CursorEvent("Look").EventName), Is.EqualTo("hWindow_Look"), "the sample's");
            Assert.That(_project.RoomIsCurrent(room), Is.True);
            Assert.That(_frontEnd.Changes.UnsavedDocuments, Is.Empty);
        }

        // The Events tab's row of the module of the functions is a list property that set takes
        [Test]
        public void TheModuleOfTheFunctionsIsSetFromItsList()
        {
            JToken module = Entry(Ok("describe", "{\"path\":\"Characters/cOne\"}"), "ScriptModule");
            Assert.That((string)module["kind"], Is.EqualTo("list"));
            Assert.That((string)module["tab"], Is.EqualTo("Events"));
            Assert.That((bool)module["settable"], Is.True);
            string other = module["allowedValues"].Select(v => (string)v).First(v => v != Script.GLOBAL_SCRIPT_FILE_NAME);

            Ok("set", "{\"path\":\"Characters/cOne\",\"values\":{\"ScriptModule\":\"" + other + "\"}}");

            Assert.That(Character("cOne").ScriptModule, Is.EqualTo(other));
            Assert.That((string)Entry(Ok("describe", "{\"path\":\"Characters/cOne\"}"), "OnAnyClick")["scriptFile"], Is.EqualTo(other));
            Ok("undo");
            Assert.That(_project.GameFileIsCurrent(), Is.True);
        }

        // Reading the events of a room's entities writes nothing and marks nothing
        [Test]
        public void ReadingTheEventsOfARoomMarksNothing()
        {
            foreach (string path in new[] { "Rooms/1", "Rooms/1/Objects/oDoor", "Rooms/1/Hotspots/hWindow", "Rooms/1/Regions/1" })
            {
                Ok("describe", "{\"path\":\"" + path + "\"}");
                Ok("get", "{\"path\":\"" + path + "\"}");
            }

            Room room = _project.Room(1);
            Assert.That(room.Modified, Is.False);
            Assert.That(_project.RoomIsCurrent(room), Is.True);
            Assert.That(Ok("get_state")["unsaved"], Is.Empty);
        }

        // --- custom properties ---

        // An object's custom properties are its child Properties: list shows it, describe gives the schema's
        // items with their description and default, the owner's describe and get point to it
        [Test]
        public void TheCustomPropertiesAreAChildToFollow()
        {
            JObject children = Ok("list", "{\"path\":\"Characters/cOne\"}");
            Assert.That(Column(children, "path").Select(p => (string)p), Is.EqualTo(new[] { "Characters/cOne/Properties" }));
            Assert.That((string)children["entryType"], Is.EqualTo("CustomProperties"), "the type of every child, once");

            JObject owner = Ok("describe", "{\"path\":\"Characters/cOne\"}");
            JToken properties = Entry(owner, "Properties");
            Assert.That((string)properties["kind"], Is.EqualTo("child"));
            Assert.That((string)properties["child"], Is.EqualTo("Characters/cOne/Properties"));
            Assert.That((bool)properties["settable"], Is.False);
            Assert.That((string)Ok("get", "{\"path\":\"Characters/cOne\",\"properties\":[\"Properties\"]}")["values"]["Properties"],
                Is.EqualTo("Characters/cOne/Properties"), "not (Properties)");

            JObject description = Ok("describe", "{\"path\":\"Characters/cOne/Properties\"}");
            Assert.That((string)description["type"], Is.EqualTo("CustomProperties"));
            JToken weight = Entry(description, "Weight");
            Assert.That((string)weight["type"], Is.EqualTo("Int32"));
            Assert.That((string)weight["description"], Is.EqualTo("The weight"));
            Assert.That((int)weight["default"], Is.EqualTo(3));
            Assert.That((bool)Entry(description, "Fragile")["default"], Is.False);
            JObject got = Ok("get", "{\"path\":\"Characters/cOne/Properties\"}");
            Assert.That((int)got["values"]["Weight"], Is.EqualTo(70));
            Assert.That((string)got["values"]["Comment"], Is.Empty);
            Assert.That(got["notes"], Is.Null);
        }

        // A set changes the stored entry; a value equal to the default takes it away; undo gives back the entry
        // that was stored, as it was stored (the sample stores True for a Boolean, which reads as false)
        [Test]
        public void ACustomPropertyIsSetAndItsStoredEntryRestoredByUndo()
        {
            CustomProperties properties = Character("cOne").Properties;
            Assert.That(properties.PropertyValues["Fragile"].Value, Is.EqualTo("True"));

            JObject set = Ok("set", "{\"path\":\"Characters/cOne/Properties\",\"values\":{\"Weight\":3,\"Fragile\":true,\"Comment\":\"light\"}}");

            Assert.That(set["changes"].Select(c => (string)c["property"] + " " + c["old"] + " " + c["new"]),
                Is.EqualTo(new[] { "Weight 70 3", "Fragile False True", "Comment  light" }));
            Assert.That(set["unsaved"].Select(d => (string)d), Is.EqualTo(new[] { "Game.agf" }));
            Assert.That(properties.PropertyValues.ContainsKey("Weight"), Is.False, "the default is not stored");
            Assert.That(properties.PropertyValues["Fragile"].Value, Is.EqualTo("1"));
            Ok("undo");
            Assert.That(properties.PropertyValues["Weight"].Value, Is.EqualTo("70"));
            Assert.That(properties.PropertyValues["Fragile"].Value, Is.EqualTo("True"), "the entry as it was stored");
            Assert.That(properties.PropertyValues.ContainsKey("Comment"), Is.False);
            Assert.That(_project.GameFileIsCurrent(), Is.True);
            Ok("redo");
            Assert.That(properties.PropertyValues["Comment"].Value, Is.EqualTo("light"));
        }

        // The owner's document: a dialog's .xml, a room's data.xml (the room is marked modified)
        [Test]
        public void TheCustomPropertiesOfADialogAndOfARoomEntityAreInTheirFiles()
        {
            JObject dialog = Ok("set", "{\"path\":\"Dialogs/dDialog1/Properties\",\"values\":{\"Weight\":9}}");
            Assert.That(dialog["unsaved"].Select(d => (string)d), Is.EqualTo(new[] { "dialog 0" }));
            Assert.That(_project.DialogIsCurrent(_project.Game.Dialogs[0]), Is.False);

            JObject hotspot = Ok("set", "{\"path\":\"Rooms/1/Hotspots/hWindow/Properties\",\"values\":{\"Comment\":\"open\"}}");
            Assert.That(hotspot["unsaved"].Select(d => (string)d), Is.EqualTo(new[] { "dialog 0", "room 1" }));
            Room room = _project.Room(1);
            Assert.That(room.Modified, Is.True);
            Assert.That(room.Hotspots[1].Properties.PropertyValues["Comment"].Value, Is.EqualTo("open"));
            Ok("undo");
            Ok("undo");
            Assert.That(room.Hotspots[1].Properties.PropertyValues["Comment"].Value, Is.EqualTo("the window"));
            Assert.That(_project.RoomIsCurrent(room), Is.True);
            Assert.That(_project.DialogIsCurrent(_project.Game.Dialogs[0]), Is.True);
            Assert.That(_frontEnd.Changes.UnsavedDocuments, Is.Empty);
        }

        // A stored value that does not read under its type is given as stored, with a note; set replaces it and
        // undo gives it back
        [Test]
        public void AStoredValueThatDoesNotReadIsGivenWithANoteAndReplaced()
        {
            CustomProperties properties = Character("cOne").Properties;
            properties.PropertyValues["Weight"].Value = "heavy";
            Assert.That(_project.Save(null), Is.True);

            JObject got = Ok("get", "{\"path\":\"Characters/cOne/Properties\"}");
            Assert.That((string)got["values"]["Weight"], Is.EqualTo("heavy"));
            Assert.That((string)got["notes"]["Weight"], Does.Contain("heavy"));
            Ok("describe", "{\"path\":\"Characters/cOne/Properties\"}");

            JObject set = Ok("set", "{\"path\":\"Characters/cOne/Properties\",\"values\":{\"Weight\":4}}");
            Assert.That((string)set["changes"][0]["old"], Is.EqualTo("heavy"));
            Assert.That((int)set["changes"][0]["new"], Is.EqualTo(4));
            Ok("undo");
            Assert.That(properties.PropertyValues["Weight"].Value, Is.EqualTo("heavy"));
            Assert.That(_project.GameFileIsCurrent(), Is.True);
        }

        // Reading the custom properties of a room and its entities writes nothing and marks nothing
        [Test]
        public void ReadingTheCustomPropertiesOfARoomMarksNothing()
        {
            foreach (string path in new[] { "Rooms/1", "Rooms/1/Objects/oDoor", "Rooms/1/Hotspots/hWindow", "Rooms/1/Regions/1", "Rooms/1/WalkableAreas/1" })
            {
                Ok("list", "{\"path\":\"" + path + "\"}");
                Ok("describe", "{\"path\":\"" + path + "/Properties\"}");
                Ok("get", "{\"path\":\"" + path + "/Properties\"}");
                Ok("get", "{\"path\":\"" + path + "\",\"properties\":[\"Properties\"]}");
            }

            Room room = _project.Room(1);
            Assert.That(room.Modified, Is.False);
            Assert.That(_project.RoomIsCurrent(room), Is.True);
            Assert.That(Ok("get_state")["unsaved"], Is.Empty);
        }

        // Two events of one name, which GameObjectEvents.GetEvents cannot hold (a cursor's event named like a fixed
        // event, or like another cursor's): describe, get and set of the object fail with a message that names the
        // two, and nothing is written; the cursor itself is still in reach
        // (a cursor's name has 9 characters at most: a hotspot's OnWalkOn is a fixed event that a cursor can be named)
        [TestCase("2", "OnWalkOn", "Rooms/1/Hotspots/hWindow", "the fixed event OnWalkOn", "the event of the cursor 2 (Cursors/2)")]
        [TestCase("1", "Interact", "Characters/cOne", "the event of the cursor 1 (Cursors/1)", "the event of the cursor 2 (Cursors/2)")]
        public void AnObjectWithTwoEventsOfOneNameIsRefused(string cursor, string name, string path, string first, string second)
        {
            Ok("set", "{\"path\":\"Cursors/" + cursor + "\",\"values\":{\"Name\":\"" + name + "\"}}");
            object target = EntityPaths.Resolve(_project.Game, path);

            string[] errors =
            {
                Error("describe", "{\"path\":\"" + path + "\"}"),
                Error("get", "{\"path\":\"" + path + "\"}"),
                Error("get", "{\"path\":\"" + path + "\",\"properties\":[\"DisplayName\"]}"),
                Error("set", "{\"path\":\"" + path + "\",\"values\":{\"DisplayName\":\"Changed\"}}"),
            };

            foreach (string error in errors)
            {
                Assert.That(error, Does.Contain("two events named " + name).And.Contain(first + " and " + second));
            }
            Assert.That(PropertyAccess.Get(target, "DisplayName"), Is.Not.EqualTo("Changed"));
            Assert.That(Ok("describe", "{\"path\":\"Cursors/" + cursor + "\"}")["properties"], Is.Not.Empty);
        }

        // A cursor's name is free: a cursor named like a property gives its event the name event:<name>, which
        // describe, get and set use; the plain name is the property
        [Test]
        public void ACursorNamedLikeAPropertyGivesItsEventThePrefix()
        {
            InteractionEvent interact = CursorEvent("Interact");
            Ok("set", "{\"path\":\"Cursors/" + interact.Index +"\",\"values\":{\"Name\":\"Clickable\"}}");

            JObject description = Ok("describe", "{\"path\":\"Characters/cOne\"}");
            Assert.That((string)Entry(description, "event:Clickable")["kind"], Is.EqualTo("event"));
            Assert.That((string)Entry(description, "Clickable")["type"], Is.EqualTo("Boolean"));
            Ok("set", "{\"path\":\"Characters/cOne\",\"values\":{\"event:Clickable\":\"cOne_Interact\",\"Clickable\":false}}");

            Assert.That(Character("cOne").Interactions.ScriptFunctionNames[interact.UID], Is.EqualTo("cOne_Interact"));
            Assert.That(Character("cOne").Clickable, Is.False);
            JObject got = Ok("get", "{\"path\":\"Characters/cOne\",\"properties\":[\"Clickable\",\"event:Clickable\"]}");
            Assert.That((bool)got["values"]["Clickable"], Is.False);
            Assert.That((string)got["values"]["event:Clickable"], Is.EqualTo("cOne_Interact"));
        }

        // --- round 1: what a real client ran into ---

        // Writes the bytes into the file with a time of its own, as another program putting back what it had
        // changed: the stamp differs from the one recorded
        private static void PutBack(string file, byte[] bytes)
        {
            File.WriteAllBytes(file, bytes);
            File.SetLastWriteTimeUtc(file, new DateTime(2022, 3, 4, 5, 6, 7, DateTimeKind.Utc));
        }

        private string RoomDataFile(int number)
        {
            return _project.Game.FindRoomByID(number).DataFileName;
        }

        // The client's first sequence: nothing unsaved, Game.agf edited outside (save_all and build refused, call after
        // call), then its bytes put back: not changed any more, its stamp recorded again, so that the next call
        // compares the stamps alone (a change of memory past the stack is not seen then); save_all goes through
        [Test]
        public void AGameFilePutBackWithNothingUnsavedIsNotChangedOnDisk()
        {
            _project.Enter();
            byte[] saved = File.ReadAllBytes(ProjectFormat.GAME_FILE_NAME);
            EditOutside(ProjectFormat.GAME_FILE_NAME, File.ReadAllText(ProjectFormat.GAME_FILE_NAME) + "<!-- -->");
            Assert.That(Error("save_all"), Does.Contain(ProjectFormat.GAME_FILE_NAME));
            Assert.That(Error("build"), Does.Contain(ProjectFormat.GAME_FILE_NAME));
            Assert.That(Ok("get_state")["changedOnDisk"].Select(f => (string)f), Is.EqualTo(new[] { ProjectFormat.GAME_FILE_NAME }),
                "other content stays changed");

            PutBack(ProjectFormat.GAME_FILE_NAME, saved);

            Assert.That(Ok("get_state")["changedOnDisk"], Is.Empty);
            Assert.That(_project.Game.GameFileStamp, Is.EqualTo(FileStamp.Read(ProjectFormat.GAME_FILE_NAME)), "recorded again");
            string name = _project.Game.Settings.GameName;
            _project.Game.Settings.GameName = "Changed past the stack";
            Assert.That(Ok("get_state")["changedOnDisk"], Is.Empty, "the stamps alone");
            _project.Game.Settings.GameName = name;
            Assert.That((bool)Ok("save_all")["saved"], Is.True);
            Assert.That(File.ReadAllBytes(ProjectFormat.GAME_FILE_NAME), Is.EqualTo(saved));
            Assert.That((bool)Ok("build")["succeeded"], Is.True);
        }

        // The client's second sequence: a set on a hotspot, an edit of the room's data.xml outside (a conflict), the
        // set undone and the file's bytes put back, in either order: the room is neither unsaved nor a conflict, it is
        // not read again (the history stays), and save_all writes nothing new
        [TestCase(false)]
        [TestCase(true)]
        public void ARoomPutBackAfterAConflictAndAnUndoIsNeitherUnsavedNorAConflict(bool putBackFirst)
        {
            _project.Enter();
            string dataFile = RoomDataFile(1);
            byte[] saved = File.ReadAllBytes(dataFile);
            Ok("set", "{\"path\":\"Rooms/1/Hotspots/hWindow\",\"values\":{\"DisplayName\":\"A set window\"}}");
            Room room = _project.Room(1);
            _project.EditRoomOutside(1, outside => outside.BackgroundAnimationDelay = 33);
            Assert.That(Ok("get_state")["conflicts"].Select(f => (string)f), Is.EqualTo(new[] { dataFile }));

            if (putBackFirst)
            {
                PutBack(dataFile, saved);
                Ok("undo");
            }
            else
            {
                Ok("undo");
                PutBack(dataFile, saved);
            }

            JObject state = Ok("get_state");
            Assert.That(state["unsaved"], Is.Empty);
            Assert.That(state["conflicts"], Is.Empty);
            Assert.That(state["changedOnDisk"], Is.Empty);
            Assert.That(state["roomsReadAgain"], Is.Empty);
            Assert.That((bool)state["canRedo"], Is.True, "the history stays");
            Assert.That(_project.Game.HeldRooms[1], Is.SameAs(room));
            Assert.That(room.Modified, Is.False);
            Assert.That((bool)Ok("save_all")["saved"], Is.True);
            Assert.That(File.ReadAllBytes(dataFile), Is.EqualTo(saved));
        }

        // Seen in the window (point 5): a room whose file is in an older form, a set and its undo: not unsaved, nothing
        // written by save_all; the same after an undo past a save and a redo back to it
        [Test]
        public void ARoomInAnOlderFormIsBackAtItsSavedStateAfterAnUndoOrARedo()
        {
            _project.Enter();
            string dataFile = RoomDataFile(1);
            TestProject.WriteInAnotherForm(dataFile);
            byte[] older = File.ReadAllBytes(dataFile);

            Ok("set", "{\"path\":\"Rooms/1/Objects/oDoor\",\"values\":{\"Opacity\":100}}");
            Ok("undo");

            Assert.That(Ok("get_state")["unsaved"], Is.Empty);
            Assert.That(_project.Room(1).Modified, Is.False);
            Assert.That((bool)Ok("save_all")["saved"], Is.True);
            Assert.That(File.ReadAllBytes(dataFile), Is.EqualTo(older), "nothing written");

            Ok("set", "{\"path\":\"Rooms/1/Objects/oDoor\",\"values\":{\"Opacity\":100}}");
            Assert.That((bool)Ok("save_all")["saved"], Is.True);
            byte[] current = File.ReadAllBytes(dataFile);
            Assert.That(current, Is.Not.EqualTo(older), "written in the current form");
            Ok("undo");
            Assert.That(Ok("get_state")["unsaved"].Select(d => (string)d), Is.EqualTo(new[] { "room 1" }));
            Ok("redo");

            Assert.That(Ok("get_state")["unsaved"], Is.Empty);
            Assert.That(_project.Room(1).Modified, Is.False);
            Assert.That((bool)Ok("save_all")["saved"], Is.True);
            Assert.That(File.ReadAllBytes(dataFile), Is.EqualTo(current));
        }

        // A room read again before a call is named in the call's result, as the scripts are (roomsReadAgain); when a
        // change named it, the history is cut, which the result says (historyCut, and a sentence in its text)
        [Test]
        public void ARoomReadAgainIsNamedWithTheCutOfTheHistory()
        {
            string dataFile = RoomDataFile(1);
            Ok("set", "{\"path\":\"Rooms/1\",\"values\":{\"BackgroundAnimationDelay\":9}}");
            Assert.That((bool)Ok("save_all")["saved"], Is.True);
            Ok("set", "{\"path\":\"Characters/cOne\",\"values\":{\"AnimationDelay\":21}}");
            _project.EditRoomOutside(1, outside => outside.BackgroundAnimationDelay = 33);

            JObject result = Call("get", "{\"path\":\"Rooms/1\",\"properties\":[\"BackgroundAnimationDelay\"]}");

            JObject got = (JObject)result["structuredContent"];
            Assert.That((int)got["values"]["BackgroundAnimationDelay"], Is.EqualTo(33));
            Assert.That(got["roomsReadAgain"].Select(f => (string)f), Is.EqualTo(new[] { dataFile }));
            Assert.That((bool)got["historyCut"], Is.True);
            Assert.That(result["content"].Select(c => (string)c["text"]), Has.Some.Contain("can no longer be undone"));
            JObject state = Ok("get_state");
            Assert.That((bool)state["canUndo"], Is.False);
            Assert.That(state["unsaved"].Select(d => (string)d), Is.EqualTo(new[] { "Game.agf" }), "the change made stays");
            Assert.That(state["roomsReadAgain"], Is.Empty, "get_state has the member always");
            Assert.That(state["historyCut"], Is.Null);
        }

        [Test]
        public void GetStateNamesARoomReadAgainAndTheCutOfTheHistory()
        {
            string dataFile = RoomDataFile(1);
            Ok("set", "{\"path\":\"Rooms/1\",\"values\":{\"BackgroundAnimationDelay\":9}}");
            Assert.That((bool)Ok("save_all")["saved"], Is.True);
            _project.EditRoomOutside(1, outside => outside.BackgroundAnimationDelay = 33);

            JObject state = Ok("get_state");

            Assert.That(state["roomsReadAgain"].Select(f => (string)f), Is.EqualTo(new[] { dataFile }));
            Assert.That((bool)state["historyCut"], Is.True);
            Assert.That((bool)state["canUndo"], Is.False);
        }

        // No cut when no change named the room: the result names the room and not a cut; another tool has the member
        // only when a room was read again
        [Test]
        public void ARoomReadAgainThatNoChangeNamedCutsNothing()
        {
            string dataFile = RoomDataFile(1);
            Ok("get", "{\"path\":\"Rooms/1\",\"properties\":[\"BackgroundAnimationDelay\"]}");
            Ok("set", "{\"path\":\"Characters/cOne\",\"values\":{\"AnimationDelay\":21}}");
            Assert.That(Ok("list")["roomsReadAgain"], Is.Null);
            _project.EditRoomOutside(1, outside => outside.BackgroundAnimationDelay = 33);

            JObject result = Call("list", "{\"path\":\"Rooms/1\"}");

            JObject list = (JObject)result["structuredContent"];
            Assert.That(list["roomsReadAgain"].Select(f => (string)f), Is.EqualTo(new[] { dataFile }));
            Assert.That(list["historyCut"], Is.Null);
            Assert.That(result["content"].Count(), Is.EqualTo(1), "no sentence of a cut");
            Assert.That((bool)Ok("get_state")["canUndo"], Is.True);
        }

        // What round 1 changed, the tools' texts and the instructions say
        [Test]
        public void TheToolTextsSayWhatRoundOneChanged()
        {
            JObject[] tools = ProjectTools.ListTools().Cast<JObject>().ToArray();
            Func<string, string> text = name => (string)tools.Single(t => (string)t["name"] == name)["description"];
            Assert.That(text("build"), Does.Contain("whole project").And.Contain("Link N event handlers").And.Contain("at once")
                .And.Contain("information").And.Contain("first time"));
            Assert.That(ProjectTools.Instructions, Does.Contain("whole project"));
            Assert.That(text("get_state"), Does.Not.Contain("brings back to what its data.xml holds"));
            Assert.That(text("get_state"), Does.Contain("not a comparison").And.Contain("roomsReadAgain").And.Contain("historyCut"));
            Assert.That(ProjectTools.Instructions, Does.Contain("roomsReadAgain").And.Contain("historyCut"));
            Assert.That(text("set"), Does.Contain("JSON string").And.Contain("(\"5\", not 5)"));
            Assert.That(text("describe"), Does.Contain("kindNotes"));
            Assert.That(text("describe"), Does.Contain("Edit Schema"));
            Assert.That(text("list"), Does.Contain("properties").And.Contain("[\"Width\",\"Height\"]"));
        }

        // A text property takes a JSON string: a number is refused with a word on it; the command's description shows
        // an empty text as ""
        [Test]
        public void ATextPropertyTakesAStringAndTheEmptyTextIsShownQuoted()
        {
            Assert.That(Error("set", "{\"path\":\"Characters/cOne\",\"values\":{\"DisplayName\":5}}"), Does.Contain("JSON string"));

            JObject set = Ok("set", "{\"path\":\"Rooms/1/Objects/oDoor\",\"values\":{\"DisplayName\":\"\"}}");

            Assert.That((string)set["description"], Is.EqualTo("Set Rooms/1/Objects/oDoor DisplayName to \"\""));
        }

        // A custom property the schema does not have: the refusal says where the schema is changed; an entity to whose
        // kind the schema applies no property has a note in describe and get, not an empty list without a word
        [Test]
        public void TheCustomPropertiesSayWhereTheSchemaIsChanged()
        {
            Assert.That(Error("set", "{\"path\":\"Characters/cOne/Properties\",\"values\":{\"Mood\":1}}"),
                Does.Contain("Mood").And.Contain("Edit Schema"));

            JObject description = Ok("describe", "{\"path\":\"Rooms/1/Regions/1/Properties\"}");
            Assert.That(description["properties"], Is.Empty);
            Assert.That((string)description["note"], Does.Contain("RoomRegion").And.Contain("Edit Schema"));
            JObject got = Ok("get", "{\"path\":\"Rooms/1/Regions/1/Properties\"}");
            Assert.That(got["values"], Is.Empty);
            Assert.That((string)got["note"], Does.Contain("Edit Schema"));
            Assert.That(Ok("describe", "{\"path\":\"Characters/cOne/Properties\"}")["note"], Is.Null);
            Assert.That(Ok("get", "{\"path\":\"Characters/cOne/Properties\"}")["note"], Is.Null);
        }

        // The note of a kind is given once per result, in kindNotes; a row has a note of its own only where it says
        // more than its kind's (a character's normal view)
        [Test]
        public void DescribeGivesTheNoteOfEachKindOnce()
        {
            JObject character = Ok("describe", "{\"path\":\"Characters/cOne\"}");
            JObject kindNotes = (JObject)character["kindNotes"];
            Assert.That(kindNotes.Properties().Select(p => p.Name),
                Is.EquivalentTo(character["properties"].Where(p => p["kind"] != null).Select(p => (string)p["kind"]).Distinct()));
            Assert.That((string)kindNotes["event"], Does.Contain("script function"));
            Assert.That(character["properties"].Where(p => p["kindNote"] != null).Select(p => (string)p["name"]),
                Is.EqualTo(new[] { "NormalView" }));
            Assert.That((string)Entry(character, "NormalView")["kindNote"], Does.Contain("A character needs a normal view"));

            JObject room = Ok("describe", "{\"path\":\"Rooms/1\"}");
            Assert.That((string)room["kindNotes"]["event"], Does.Contain("script function"));
            Assert.That(room["properties"].Where(p => p["kindNote"] != null), Is.Empty);
            Assert.That(Ok("describe", "{\"path\":\"Characters/cOne\",\"properties\":[\"AnimationDelay\"]}")["kindNotes"], Is.Empty);
        }

        // list with properties: each row has the named values as get gives them; a name an element does not have and an
        // event are left out and named once in notes; paging as without; nothing is marked
        [Test]
        public void ListGivesTheValuesOfTheNamedProperties()
        {
            JObject characters = Ok("list", "{\"path\":\"Characters\",\"properties\":[\"ScriptName\",\"DisplayName\",\"Mood\",\"OnAnyClick\"]}");
            Assert.That(Columns(characters).Skip(3), Is.EqualTo(new[] { "ScriptName", "DisplayName" }));
            foreach (JToken row in characters["rows"])
            {
                JObject got = Ok("get", "{\"path\":\"" + (string)row[0] + "\",\"properties\":[\"ScriptName\",\"DisplayName\"]}");
                Assert.That(JToken.DeepEquals(new JArray(row[3], row[4]), new JArray(got["values"]["ScriptName"], got["values"]["DisplayName"])),
                    Is.True, (string)row[0]);
            }
            Assert.That(((JObject)characters["notes"]).Properties().Select(p => p.Name), Is.EquivalentTo(new[] { "Mood", "OnAnyClick" }));

            string[] five = { "ScriptName", "DisplayName", "StartX", "StartY", "Image" };
            JObject objects = Ok("list", "{\"path\":\"Rooms/1/Objects\",\"properties\":[\"ScriptName\",\"DisplayName\",\"StartX\",\"StartY\",\"Image\"]}");
            Assert.That((string)Cell(objects, "Rooms/1/Objects/oDoor", "DisplayName"), Is.EqualTo("A door"));
            Assert.That(five.Select(name => Cell(objects, "Rooms/1/Objects/oDoor", name).Type), Has.None.EqualTo(JTokenType.Null));
            Assert.That(objects["notes"], Is.Null);

            JObject sprites = Ok("list", "{\"path\":\"Sprites\",\"properties\":[\"Width\",\"Height\"],\"offset\":1,\"limit\":2}");
            Assert.That(sprites["rows"].Count(), Is.EqualTo(2));
            Assert.That((bool)sprites["cut"], Is.True);
            Assert.That(Column(sprites, "Width").Select(w => w.Type), Is.All.EqualTo(JTokenType.Integer));
            JObject plain = Ok("list", "{\"path\":\"Sprites\",\"offset\":1,\"limit\":2}");
            Assert.That(Column(sprites, "path").Select(p => (string)p), Is.EqualTo(Column(plain, "path").Select(p => (string)p)));
            Assert.That(Columns(plain), Does.Not.Contain("Width"));

            Assert.That(Columns(Ok("list", "{\"path\":\"Rooms/1\",\"properties\":[\"ScriptName\"]}")), Does.Not.Contain("ScriptName"),
                "a list has no values, and the room's custom properties no script name");
            Assert.That(Ok("get_state")["unsaved"], Is.Empty);
            Assert.That(_project.Room(1).Modified, Is.False);
            Assert.That(_project.RoomIsCurrent(_project.Room(1)), Is.True);
            Assert.That(_frontEnd.Changes.CanUndo, Is.False);
        }

        // --- round 3: the user's client on a real game ---

        // A room read again that cuts the history, before the call
        private void CutTheHistoryAtTheNextCall()
        {
            Ok("set", "{\"path\":\"Rooms/1\",\"values\":{\"BackgroundAnimationDelay\":" + (_project.Room(1).BackgroundAnimationDelay + 1) + "}}");
            Assert.That((bool)Ok("save_all")["saved"], Is.True);
            _project.EditRoomOutside(1, outside => outside.BackgroundAnimationDelay = 33);
        }

        // 1. A client that shows the structured result alone sees the sentence of the cut there (historyCutNote), and the
        // result has one content item, the structured result's text; an error result, which has no structured result,
        // keeps the sentence as text
        [Test]
        public void TheCutOfTheHistoryIsNotedInTheStructuredResult()
        {
            CutTheHistoryAtTheNextCall();

            JObject result = Call("list", "{\"path\":\"Rooms/1\"}");

            JObject list = (JObject)result["structuredContent"];
            Assert.That((bool)list["historyCut"], Is.True);
            Assert.That((string)list["historyCutNote"], Does.Contain("can no longer be undone").And.Contain("one already undone"));
            Assert.That(result["content"].Count(), Is.EqualTo(1), "the structured result's text alone");
            Assert.That(JToken.DeepEquals(JObject.Parse((string)result["content"][0]["text"]), list), Is.True);

            CutTheHistoryAtTheNextCall();
            JObject error = Call("get", "{\"path\":\"Characters/cNobody\"}");
            Assert.That((bool)error["isError"], Is.True);
            Assert.That(error["content"].Select(c => (string)c["text"]), Has.Some.Contain("can no longer be undone"));
        }

        // 2. A set that links an event to a function says, in the change's item, the script file of the event's handlers and
        // whether it has that function, as describe gives them; not for a cleared event, nor for a property
        [Test]
        public void ASetOfAnEventSaysWhetherTheScriptHasTheFunction()
        {
            _project.Enter();
            string look = CursorEvent("Look").EventName;
            EditOutside(Script.GLOBAL_SCRIPT_FILE_NAME, "function cOne_Clicked(Character *theCharacter, CursorMode mode)\n{\n}\n");

            JObject set = Ok("set", "{\"path\":\"Characters/cOne\",\"values\":{\"OnAnyClick\":\"cOne_Clicked\",\"" + look +
                "\":\"NotWritten\",\"AnimationDelay\":9}}");

            JToken anyClick = set["changes"].Single(c => (string)c["property"] == "OnAnyClick");
            Assert.That((string)anyClick["scriptFile"], Is.EqualTo(Script.GLOBAL_SCRIPT_FILE_NAME));
            Assert.That((bool)anyClick["scriptHasFunction"], Is.True);
            JToken lookChange = set["changes"].Single(c => (string)c["property"] == look);
            Assert.That((bool)lookChange["scriptHasFunction"], Is.False, "a link to a function the script does not have");
            JToken delay = set["changes"].Single(c => (string)c["property"] == "AnimationDelay");
            Assert.That(delay["scriptFile"], Is.Null);
            Assert.That(delay["scriptHasFunction"], Is.Null);
            JObject description = Ok("describe", "{\"path\":\"Characters/cOne\",\"properties\":[\"OnAnyClick\",\"" + look + "\"]}");
            foreach (JToken change in new[] { anyClick, lookChange })
            {
                JToken described = Entry(description, (string)change["property"]);
                Assert.That(JToken.DeepEquals(change["scriptFile"], described["scriptFile"]), Is.True);
                Assert.That(JToken.DeepEquals(change["scriptHasFunction"], described["scriptHasFunction"]), Is.True);
            }

            JToken cleared = Ok("set", "{\"path\":\"Characters/cOne\",\"values\":{\"OnAnyClick\":null}}")["changes"].Single();
            Assert.That(cleared["scriptFile"], Is.Null);
            Assert.That(cleared["scriptHasFunction"], Is.Null);
        }

        // 3. A property that the object's state hides after the call is marked in its change's item, as describe marks it;
        // a property shown again after the call is not
        [Test]
        public void AChangeOfAPropertyThatTheCallHidesIsMarkedHiddenNow()
        {
            JObject set = Ok("set", "{\"path\":\"Characters/cOne\",\"values\":{\"MovementSpeed\":5,\"UniformMovementSpeed\":false}}");

            Assert.That((bool)set["changes"].Single(c => (string)c["property"] == "MovementSpeed")["hiddenNow"], Is.True);
            Assert.That(set["changes"].Single(c => (string)c["property"] == "UniformMovementSpeed")["hiddenNow"], Is.Null);
            Assert.That((bool)Ok("describe", "{\"path\":\"Characters/cOne\",\"properties\":[\"MovementSpeed\"]}")["properties"][0]["hiddenNow"],
                Is.True, "as describe marks it");

            JObject back = Ok("set", "{\"path\":\"Characters/cOne\",\"values\":{\"MovementSpeed\":6,\"UniformMovementSpeed\":true}}");
            Assert.That(back["changes"].Select(c => (string)c["property"]), Is.EquivalentTo(new[] { "MovementSpeed", "UniformMovementSpeed" }));
            Assert.That(back["changes"].Select(c => c["hiddenNow"]), Is.All.Null, "shown after the call");
        }

        // 4. A set that changes nothing gives what the properties asked for hold now, as get gives them: 300 asked, 255
        // held; a path or a property that does not resolve is refused as before
        [Test]
        public void AnUnchangedSetGivesWhatThePropertiesHold()
        {
            JObject result = Ok("set", "{\"path\":\"Characters/cOne\",\"values\":{\"Opacity\":300,\"ScriptName\":\"cOne\"}}");

            Assert.That((bool)result["unchanged"], Is.True);
            Assert.That((string)result["message"], Is.EqualTo("Every property kept its value: nothing was changed."));
            Assert.That((int)result["values"]["Opacity"], Is.EqualTo(255));
            Assert.That(JToken.DeepEquals(result["values"], Ok("get", "{\"path\":\"Characters/cOne\",\"properties\":[\"Opacity\",\"ScriptName\"]}")["values"]),
                Is.True, "as get gives them");
            Assert.That((string)Ok("set", "{\"path\":\"Characters/cOne\",\"values\":{\"ScriptName\":\"cOne\"}}")["values"]["ScriptName"],
                Is.EqualTo("cOne"), "values equal to the old ones");
            Assert.That(Error("set", "{\"path\":\"Characters/cNobody\",\"values\":{\"Opacity\":300}}"), Does.Contain("cNobody"));
            Assert.That(Error("set", "{\"path\":\"Characters/cOne\",\"values\":{\"Opacity\":300,\"NoSuch\":1}}"), Does.Contain("NoSuch"));
        }

        // 5. A document in conflict is named in every structured result while there is one, as get_state names it: the
        // client's get of a room in conflict gives the editor's value and the conflict
        [Test]
        public void EveryResultNamesTheDocumentsInConflict()
        {
            Assert.That(Ok("list")["conflicts"], Is.Null, "none, no member");
            Ok("set", "{\"path\":\"Rooms/1\",\"values\":{\"BackgroundAnimationDelay\":9}}");
            _project.EditRoomOutside(1, outside => outside.BackgroundAnimationDelay = 33);

            JObject got = Ok("get", "{\"path\":\"Rooms/1\",\"properties\":[\"BackgroundAnimationDelay\"]}");

            Assert.That((int)got["values"]["BackgroundAnimationDelay"], Is.EqualTo(9), "the editor's value");
            Assert.That(got["conflicts"].Select(f => (string)f), Is.EqualTo(new[] { RoomDataFile(1) }));
            Assert.That(JToken.DeepEquals(got["conflicts"], Ok("get_state")["conflicts"]), Is.True);

            _project.Enter();
            Script script = _project.Game.RootScriptFolder.AllScriptsFlat.First();
            script.Text = "// memory\n";
            EditOutside(script.FileName, "// edited outside, a longer text\n");
            JObject set = Ok("set", "{\"path\":\"Characters/cOne\",\"values\":{\"AnimationDelay\":21}}");
            Assert.That(set["conflicts"].Select(f => (string)f), Is.EqualTo(new[] { script.FileName, RoomDataFile(1) }));
            Assert.That(JToken.DeepEquals(set["conflicts"], Ok("get_state")["conflicts"]), Is.True);
        }

        // 7. An event that runs no function is null wherever a value is given (get, describe's scriptHasFunction, set's old and
        // new), whether the model holds null or the empty text (the sample's cInteractive.OnFrameEvent and hotspots' OnWalkOn);
        // describe does not call an event nullable; set takes null and "" to clear one, and a clear of an empty event
        // changes nothing
        [Test]
        public void AnEventWithoutAFunctionIsNull()
        {
            Character interactive = Character("cInteractive");
            Assert.That(interactive.OnFrameEvent, Is.Empty);
            Assert.That(Character("cOne").OnAnyClick, Is.Null);
            Assert.That(Ok("get", "{\"path\":\"Characters/cInteractive\",\"properties\":[\"OnFrameEvent\"]}")["values"]["OnFrameEvent"].Type,
                Is.EqualTo(JTokenType.Null));
            Assert.That(Ok("get", "{\"path\":\"Characters/cInteractive\"}")["values"]["OnFrameEvent"].Type, Is.EqualTo(JTokenType.Null));
            Assert.That(Ok("get", "{\"path\":\"Rooms/1/Hotspots/3\"}")["values"]["OnWalkOn"].Type, Is.EqualTo(JTokenType.Null));
            JObject described = Ok("describe", "{\"path\":\"Characters/cOne\"}");
            Assert.That(described["properties"].Where(p => (string)p["kind"] == "event" && p["nullable"] != null), Is.Empty);

            foreach (string clear in new[] { "null", "\"\"" })
            {
                JObject unchanged = Ok("set", "{\"path\":\"Characters/cInteractive\",\"values\":{\"OnFrameEvent\":" + clear + "}}");
                Assert.That((bool)unchanged["unchanged"], Is.True, "the empty text cleared by " + clear);
                Assert.That(unchanged["values"]["OnFrameEvent"].Type, Is.EqualTo(JTokenType.Null));
                Assert.That((bool)Ok("set", "{\"path\":\"Characters/cOne\",\"values\":{\"OnAnyClick\":" + clear + "}}")["unchanged"], Is.True,
                    "null cleared by " + clear);
            }
            Assert.That(interactive.OnFrameEvent, Is.Empty, "the model keeps what it held");
            Assert.That(Character("cOne").OnAnyClick, Is.Null);

            foreach (string clear in new[] { "null", "\"\"" })
            {
                JObject set = Ok("set", "{\"path\":\"Characters/cInteractive\",\"values\":{\"OnAnyClick\":" + clear + "}}");
                Assert.That((string)set["changes"][0]["old"], Is.EqualTo("cInteractive_AnyClick"));
                Assert.That(set["changes"][0]["new"].Type, Is.EqualTo(JTokenType.Null), "cleared by " + clear);
                Ok("undo");
            }
        }

        // 7. The files after a set of an event to null, to "" and back are current (the sweep's form), for a fixed event and
        // a cursor event, of the game and of a room
        [Test]
        public void AnEventClearedAndLinkedAgainLeavesTheFilesCurrent()
        {
            string look = CursorEvent("Look").EventName;
            var events = new[]
            {
                new { Path = "Characters/cInteractive", Name = "OnAnyClick", Function = "cInteractive_AnyClick" },
                new { Path = "Characters/cInteractive", Name = look, Function = "cInteractive_Look" },
                new { Path = "Rooms/1/Hotspots/hWindow", Name = "OnWalkOn", Function = "hWindow_WalkOn" },
            };
            foreach (var evt in events)
            {
                foreach (string clear in new[] { "null", "\"\"" })
                {
                    string where = evt.Path + " " + evt.Name + " " + clear;
                    Ok("set", "{\"path\":\"" + evt.Path + "\",\"values\":{\"" + evt.Name + "\":" + clear + "}}");
                    Ok("undo");
                    Assert.That(_project.GameFileIsCurrent() && _project.RoomIsCurrent(_project.Room(1)), Is.True, where + ", undone");
                    Ok("set", "{\"path\":\"" + evt.Path + "\",\"values\":{\"" + evt.Name + "\":" + clear + "}}");
                    Ok("set", "{\"path\":\"" + evt.Path + "\",\"values\":{\"" + evt.Name + "\":\"" + evt.Function + "\"}}");
                    Assert.That(_project.GameFileIsCurrent() && _project.RoomIsCurrent(_project.Room(1)), Is.True, where + ", and back");
                    Ok("undo");
                    Ok("undo");
                }
            }
        }

        // 9. describe takes the names of the properties to describe (properties, as get and list take them): those alone,
        // kindNotes for their kinds; a single name gives the whole list of allowed values. The old argument property is
        // refused with a sentence that names properties, as any argument the schema does not have
        [Test]
        public void DescribeWithPropertiesDescribesThoseAlone()
        {
            string look = CursorEvent("Look").EventName;
            JObject some = Ok("describe", "{\"path\":\"Characters/cOne\",\"properties\":[\"SpeechColor\",\"AnimationDelay\",\"" + look + "\"]}");

            Assert.That(some["properties"].Select(p => (string)p["name"]), Is.EquivalentTo(new[] { "SpeechColor", "AnimationDelay", look }));
            Assert.That(((JObject)some["kindNotes"]).Properties().Select(p => p.Name), Is.EquivalentTo(new[] { "color", "event" }));
            JObject two = Ok("describe", "{\"path\":\"Settings\",\"properties\":[\"GameTextLanguage\",\"GameName\"]}");
            Assert.That((bool)Entry(two, "GameTextLanguage")["allowedValuesCut"], Is.True, "more than one name: cut");
            Assert.That(Error("describe", "{\"path\":\"Characters/cOne\",\"properties\":[\"AnimationDelay\",\"NoSuch\"]}"), Does.Contain("NoSuch"));

            Assert.That(Error("describe", "{\"path\":\"Settings\",\"property\":\"GameName\"}"), Does.Contain("properties"));
            JObject schema = (JObject)ProjectTools.ListTools().Single(t => (string)t["name"] == "describe")["inputSchema"]["properties"];
            Assert.That(schema.Properties().Select(p => p.Name), Is.EquivalentTo(new[] { "path", "properties" }));
        }

        // 10. A kind's note is one short sentence; the long form is in set's description
        [Test]
        public void TheNotesOfTheKindsAreShort()
        {
            foreach (string kind in new[] { "event", "color", "sprite", "view", "list", "function", "text", "file", "fontsize", "resolution",
                "buildtargets", "child" })
            {
                Assert.That(PropertyAccess.KindNote(kind).Length, Is.AtMost(160), kind + ": " + PropertyAccess.KindNote(kind));
            }
        }

        // 11. A list's row has no empty name or folder (null instead), and the type once for the result when every child has
        // it (entryType), else a column; measured on list Sprites with Width and Height
        [Test]
        public void ListRowsCarryNoEmptyCellsAndTheTypeOnce()
        {
            JObject sprites = Ok("list", "{\"path\":\"Sprites\",\"properties\":[\"Width\",\"Height\"],\"limit\":1000}");
            JToken[] rows = sprites["rows"].ToArray();
            TestContext.Progress.WriteLine("list Sprites with Width and Height: " + rows.Length + " rows, " +
                rows.Sum(e => e.ToString(Newtonsoft.Json.Formatting.None).Length) / rows.Length + " characters per row, " +
                sprites.ToString(Newtonsoft.Json.Formatting.None).Length + " in the result");

            Assert.That((string)sprites["entryType"], Is.EqualTo("Sprite"));
            Assert.That(Columns(sprites), Does.Not.Contain("type"));
            Assert.That(rows.Select(row => row.Count()), Is.All.EqualTo(Columns(sprites).Length));
            JObject hotspots = Ok("list", "{\"path\":\"Rooms/1/Hotspots\"}");
            Assert.That((string)hotspots["entryType"], Is.EqualTo("RoomHotspot"));
            Assert.That(Column(hotspots, "name").Select(n => (string)n), Has.Some.Null, "a hotspot without a script name");
            Assert.That(Column(hotspots, "name").Select(n => (string)n).Where(n => n != null), Has.None.Empty);

            JObject roots = Ok("list");
            Assert.That(roots["entryType"], Is.Null, "objects and lists");
            Assert.That(Column(roots, "type").Select(t => (string)t), Has.None.Null);
            JObject room = Ok("list", "{\"path\":\"Rooms/1\"}");
            Assert.That(Column(room, "type").Select(t => (string)t), Does.Contain("Collection").And.Contain("CustomProperties"));
        }

        // A client cuts a text it finds too long: Claude Code showed the instructions' first 4,096 characters (2026-12-06,
        // the last sentence was lost), and a client loads every description at its start (round 5: the cost of the
        // texts). The instructions stay under 2,600 characters, a description under 3,000 and all of them under 12,200 (the
        // texts as decided were 11,453 with undo's 15 more: over the 11,000 asked for, which the supervisor decided; the
        // tenth tool, compile, raised the bound from 11,500; picture's 675 characters raised it from 12,200, import_sprites'
        // 792 and replace_sprites' 689 from there, and the sprite file in get_state's text was paid for by cuts in the same text;
        // describe's three kinds fontsize, resolution and buildtargets raised it by their 36); they say what round 4 made exact (where
        // to clear a file changed on disk, the refusal says: round three's test)
        [Test]
        public void NoTextIsLongerThanAClientShows()
        {
            Assert.That(ProjectTools.Instructions.Length, Is.LessThan(2600), "the instructions");
            int all = 0;
            foreach (JObject tool in ProjectTools.ListTools())
            {
                Assert.That(((string)tool["description"]).Length, Is.LessThan(3000), (string)tool["name"]);
                all += ((string)tool["description"]).Length;
            }
            TestContext.Progress.WriteLine("The texts: the instructions " + ProjectTools.Instructions.Length +
                " characters, the descriptions together " + all);
            Assert.That(all, Is.LessThan(12200 + 675 + 792 + 689 + 36), "the descriptions together");
            Func<string, string> text = name => (string)ProjectTools.ListTools().Single(t => (string)t["name"] == name)["description"];
            foreach (string name in new[] { "picture", "import_sprites", "replace_sprites" })
            {
                Assert.That(text(name).Length, Is.LessThan(900), "a new tool's description: " + name);
                TestContext.Progress.WriteLine(name + ": " + text(name).Length + " characters");
            }
            Assert.That(ProjectTools.Instructions, Does.Contain("import_sprites and replace_sprites change them from picture files"));
            foreach (string name in new[] { "import_sprites", "replace_sprites" })
            {
                Assert.That(text(name), Does.Contain("until save_all").And.Contain("one undo takes the whole call back"), name);
            }
            Assert.That(text("replace_sprites"), Does.Contain("a button with that image keeps its width and height"));
            Assert.That(ProjectTools.Instructions, Does.Contain("get without properties gives every name"));
            Assert.That(ProjectTools.Instructions, Does.Contain("picture shows sprites"));
            Assert.That(text("get_state"), Does.Contain(ProjectFormat.SPRITE_FILE_NAME));
            Assert.That(text("picture"), Does.Contain("changes no file and no undo history"));
            Assert.That(text("set"), Does.Contain("the parameters are not compared"));
            Assert.That(text("describe"), Does.Contain("the parameters are not compared"));
        }

        // The texts of round 3: the order of a file put back (6), describe with properties (9), what set's changes say
        // (2, 3, 4), the list's entries (11), the conflicts in every result (5)
        [Test]
        public void TheToolTextsSayWhatRoundThreeChanged()
        {
            JObject[] tools = ProjectTools.ListTools().Cast<JObject>().ToArray();
            Func<string, string> text = name => (string)tools.Single(t => (string)t["name"] == name)["description"];
            Assert.That(text("save_all"), Does.Not.Contain("undo them, put the bytes back, redo"));
            Assert.That(text("save_all"), Does.Contain("says how to clear it"));
            Assert.That(ProjectTools.Instructions, Does.Contain("put its old bytes back before any undo (the refusal gives the steps)"));
            Assert.That(text("describe"), Does.Contain("properties").And.Not.Contain("describe with property "));
            Assert.That(ProjectTools.Instructions, Does.Contain("describe a type of object once"));
            Assert.That(text("set"), Does.Contain("hiddenNow").And.Contain("scriptHasFunction").And.Contain("values"));
            Assert.That(text("list"), Does.Contain("entryType"));
            Assert.That(ProjectTools.Instructions, Does.Contain("conflicts"));

            _project.Enter();
            EditOutside(ProjectFormat.GAME_FILE_NAME, File.ReadAllText(ProjectFormat.GAME_FILE_NAME) + "<!-- -->");
            string refusal = Error("save_all");
            Assert.That(refusal, Does.Contain("first put the file's old bytes back").And.Contain("never undo while the file still differs")
                .And.Contain("when it still lists the file"));
            Assert.That(refusal, Does.Not.Contain("undo them first"));
        }

        // --- round 5: list gives a table ---

        // The names of a list's columns
        private static string[] Columns(JObject list)
        {
            Assert.That(list["columns"], Is.Not.Null, "a list's result is a table: " + list.ToString(Newtonsoft.Json.Formatting.None));
            return list["columns"].Select(c => (string)c).ToArray();
        }

        // The cells of a list's column, in the rows' order
        private static JToken[] Column(JObject list, string column)
        {
            int index = Array.IndexOf(Columns(list), column);
            Assert.That(index, Is.Not.EqualTo(-1), "no column " + column);
            return list["rows"].Select(row => row[index]).ToArray();
        }

        // The row of a list's child by its path, as its text
        private static string Row(JObject list, string path)
        {
            Assert.That(Columns(list)[0], Is.EqualTo("path"));
            return list["rows"].Single(row => (string)row[0] == path).ToString(Newtonsoft.Json.Formatting.None);
        }

        // The cell of a list's child, by its path, in a column
        private static JToken Cell(JObject list, string path, string column)
        {
            int index = Array.IndexOf(Columns(list), column);
            Assert.That(index, Is.Not.EqualTo(-1), "no column " + column);
            return list["rows"].Single(row => (string)row[0] == path)[index];
        }

        // The roots differ in type: the columns are path and type, without entryType; a row has the cells in the
        // columns' order, and there are no entries
        [Test]
        public void TheListOfTheRootsIsATableWithTheirTypes()
        {
            JObject roots = Ok("list");

            Assert.That(Columns(roots), Is.EqualTo(new[] { "path", "type" }));
            Assert.That(roots["entryType"], Is.Null);
            Assert.That(roots["entries"], Is.Null);
            Assert.That(Row(roots, "Settings"), Is.EqualTo("[\"Settings\",\"Settings\"]"));
            Assert.That(Row(roots, "DefaultSetup"), Is.EqualTo("[\"DefaultSetup\",\"RuntimeSetup\"]"));
            Assert.That(Row(roots, "Characters"), Is.EqualTo("[\"Characters\",\"Collection\"]"));
            Assert.That(roots["rows"].Count(), Is.EqualTo((int)roots["total"]));
        }

        // The children of one type: entryType once and no type column; id, name and folder where a child has one, null
        // where a child has none
        [Test]
        public void AListOfOneTypeGivesItOnceAndTheColumnsItsChildrenHave()
        {
            JObject characters = Ok("list", "{\"path\":\"Characters\"}");
            Assert.That((string)characters["entryType"], Is.EqualTo("Character"));
            Assert.That(Columns(characters), Is.EqualTo(new[] { "path", "id", "name" }), "all in the root: no folder");
            Assert.That(Row(characters, "Characters/cOne"), Is.EqualTo("[\"Characters/cOne\",1,\"cOne\"]"));

            JObject scripts = Ok("list", "{\"path\":\"Scripts\",\"limit\":1000}");
            Assert.That(Columns(scripts), Does.Contain("folder").And.Not.Contain("type"));
            Assert.That(Column(scripts, "folder").Where(f => f.Type == JTokenType.String).Select(f => (string)f), Does.Contain("modules"));
            Assert.That(Column(scripts, "folder").Select(f => f.Type), Does.Contain(JTokenType.Null), "a script in the root");

            JObject hotspots = Ok("list", "{\"path\":\"Rooms/1/Hotspots\"}");
            Assert.That((string)hotspots["entryType"], Is.EqualTo("RoomHotspot"));
            Assert.That(Column(hotspots, "name").Select(n => n.Type), Does.Contain(JTokenType.Null).And.Contain(JTokenType.String),
                "a hotspot without a script name");
            Assert.That(Columns(Ok("list", "{\"path\":\"Cursors\"}")), Does.Not.Contain("folder"), "no folders");
        }

        // With properties: their columns after the child's own, in the order given, each once; a cell is the value that get
        // gives; a name that no child has gets no column and is in notes, as an event
        [Test]
        public void AListWithPropertiesHasTheirColumnsInTheOrderGiven()
        {
            JObject characters = Ok("list", "{\"path\":\"Characters\",\"properties\":[\"DisplayName\",\"Mood\",\"ScriptName\",\"OnAnyClick\",\"DisplayName\"]}");

            Assert.That(Columns(characters), Is.EqualTo(new[] { "path", "id", "name", "DisplayName", "ScriptName" }));
            Assert.That(((JObject)characters["notes"]).Properties().Select(p => p.Name), Is.EquivalentTo(new[] { "Mood", "OnAnyClick" }));
            Assert.That(characters["rows"].Count(), Is.EqualTo(_project.Game.Characters.Count));
            foreach (JToken row in characters["rows"])
            {
                JObject got = Ok("get", "{\"path\":\"" + (string)row[0] + "\",\"properties\":[\"DisplayName\",\"ScriptName\"]}");
                Assert.That(row.ToString(Newtonsoft.Json.Formatting.None), Is.EqualTo(new JArray(row[0], row[1], row[2],
                    got["values"]["DisplayName"], got["values"]["ScriptName"]).ToString(Newtonsoft.Json.Formatting.None)));
            }
            JObject sprites = Ok("list", "{\"path\":\"Sprites\",\"properties\":[\"Width\",\"Height\"]}");
            Assert.That(Columns(sprites).Skip(Columns(sprites).Length - 2), Is.EqualTo(new[] { "Width", "Height" }));
            Assert.That(Column(sprites, "Width").Select(w => w.Type), Is.All.EqualTo(JTokenType.Integer));
        }

        // A cell is null where the child has no such value: a child that is a list, an object without the property
        [Test]
        public void ACellIsNullWhereTheChildHasNoValue()
        {
            JObject roots = Ok("list", "{\"properties\":[\"GameName\",\"NoSuch\"]}");

            Assert.That(Columns(roots), Is.EqualTo(new[] { "path", "type", "GameName" }));
            Assert.That(Row(roots, "Settings"), Is.EqualTo(new JArray("Settings", "Settings", _project.Game.Settings.GameName).ToString(Newtonsoft.Json.Formatting.None)));
            Assert.That(Row(roots, "DefaultSetup"), Is.EqualTo("[\"DefaultSetup\",\"RuntimeSetup\",null]"));
            Assert.That(Row(roots, "Characters"), Is.EqualTo("[\"Characters\",\"Collection\",null]"));
            Assert.That(((JObject)roots["notes"]).Properties().Select(p => p.Name), Is.EquivalentTo(new[] { "GameName", "NoSuch" }));
        }

        // A long list in parts: path, offset, total and cut as before, the rows of the part
        [Test]
        public void ATableComesInParts()
        {
            JObject palette = Ok("list", "{\"path\":\"Palette\",\"offset\":10,\"limit\":5}");
            Assert.That((string)palette["path"], Is.EqualTo("Palette"));
            Assert.That((int)palette["offset"], Is.EqualTo(10));
            Assert.That((int)palette["total"], Is.EqualTo(256));
            Assert.That((bool)palette["cut"], Is.True);
            Assert.That(Column(palette, "path").Select(p => (string)p), Is.EqualTo(Enumerable.Range(10, 5).Select(i => "Palette/" + i)));

            JObject last = Ok("list", "{\"path\":\"Palette\",\"offset\":250,\"limit\":100}");
            Assert.That(last["rows"].Count(), Is.EqualTo(6));
            Assert.That((bool)last["cut"], Is.False);
            Assert.That(last["rows"].Select(row => row.Count()), Is.All.EqualTo(Columns(last).Length));
        }

        // --- picture ---

        // The content of a picture that succeeded: the label, the image, the legend, and no structured content (with
        // it a client drops the text); the image's data is a PNG
        private JArray Picture(string argumentsJson)
        {
            JObject result = Call("picture", argumentsJson);
            Assert.That(result["isError"], Is.Null, (string)result["content"][0]["text"]);
            Assert.That(result["structuredContent"], Is.Null);
            JArray content = (JArray)result["content"];
            Assert.That(content.Count, Is.EqualTo(3), content.ToString());
            Assert.That(((JObject)content[1]).Properties().Select(p => p.Name), Is.EquivalentTo(new[] { "type", "data", "mimeType" }));
            Assert.That((string)content[1]["type"], Is.EqualTo("image"));
            Assert.That((string)content[1]["mimeType"], Is.EqualTo("image/png"));
            byte[] png = Convert.FromBase64String((string)content[1]["data"]);
            Assert.That(png.Take(8), Is.EqualTo(new byte[] { 0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A }));
            Assert.That((string)content[2]["type"], Is.EqualTo("text"));
            return content;
        }

        private static string Label(JArray content)
        {
            return (string)content[0]["text"];
        }

        private static string Legend(JArray content)
        {
            return (string)content[2]["text"];
        }

        private void AddRootSprites(int first, int count, int size)
        {
            for (int n = first; n < first + count; ++n)
            {
                _project.Game.RootSpriteFolder.Sprites.Add(new Sprite(n, size, size));
            }
        }

        [Test]
        public void PictureDrawsSpritesByNumberAndByScriptName()
        {
            JArray content = Picture("{\"sprites\":[3,\"SPR_CIRCLE\",\"3\"]}");

            Assert.That(_frontEnd.SpriteStore.Calls, Is.EqualTo(new[] { "Picture 3,1 0 1" }), "in the order given, once each");
            Assert.That(Label(content), Does.StartWith("Sprites 3 and 1: page 1 of 1"));
            Assert.That(Label(content), Does.Contain("scale 4x").And.Contain("2 columns"));
            Assert.That(Legend(content), Does.Contain("3, 1 SPR_CIRCLE"));
            Assert.That(Legend(content), Does.Not.Contain("smaller"));

            JArray one = Picture("{\"sprites\":[\"SPR_CIRCLE\"],\"scale\":2}");
            Assert.That(_frontEnd.SpriteStore.Calls.Last(), Is.EqualTo("Picture 1 2 1"));
            Assert.That(Label(one), Does.StartWith("Sprite 1: ").And.Contain("scale 2x").And.Contain("no number"));
        }

        // A folder as list Sprites names it: its own sprites in the order of their numbers, not its subfolders'; "" is
        // the root
        [Test]
        public void PictureDrawsTheSpritesOfAFolder()
        {
            JArray content = Picture("{\"folder\":\"DrawingSurfaceTests\"}");
            Assert.That(_frontEnd.SpriteStore.Calls, Is.EqualTo(new[] { "Picture 1,2,3,4 0 1" }));
            Assert.That(Label(content), Does.StartWith("Folder DrawingSurfaceTests, 4 sprites: page 1 of 1"));

            _project.Game.RootSpriteFolder.Sprites.Add(new Sprite(12, 8, 8));
            _project.Game.RootSpriteFolder.Sprites.Add(new Sprite(10, 8, 8));
            Picture("{\"folder\":\"\"}");
            Assert.That(_frontEnd.SpriteStore.Calls.Last(), Is.EqualTo("Picture 10,12 0 1"));
        }

        [Test]
        public void PictureRefusesWhatItCannotDraw()
        {
            Assert.That(Error("picture", "{\"sprites\":[1],\"folder\":\"\"}"), Does.Contain("sprites").And.Contain("folder"));
            Assert.That(Error("picture", "{}"), Does.Contain("sprites").And.Contain("folder"));
            Assert.That(Error("picture", "{\"sprites\":[]}"), Does.Contain("sprites"));
            Assert.That(Error("picture", "{\"sprites\":[1,999]}"), Does.Contain("999"));
            Assert.That(Error("picture", "{\"sprites\":[\"NO_SUCH\"]}"), Does.Contain("NO_SUCH"));
            string folder = Error("picture", "{\"folder\":\"Nope\"}");
            Assert.That(folder, Does.Contain("Nope").And.Contain("DrawingSurfaceTests"));
            Assert.That(Error("picture", "{\"folder\":\"\"}"), Does.Contain("DrawingSurfaceTests"), "the root has no sprites of its own");
            Assert.That(Error("picture", "{\"sprites\":[true]}"), Does.Contain("sprites"));
            Assert.That(Error("picture", "{\"sprites\":[1],\"scale\":9}"), Does.Contain("scale"));
            Assert.That(Error("picture", "{\"sprites\":[1],\"page\":0}"), Does.Contain("page"));
            Assert.That(_frontEnd.SpriteStore.Calls, Is.Empty, "refused before the store draws");
            Assert.That(Error("picture", "{\"sprites\":[1],\"page\":2}"), Does.Contain("page 2"));
        }

        [Test]
        public void PictureGivesTheNextPageWhenAsked()
        {
            AddRootSprites(1000, 250, 8);

            JArray first = Picture("{\"folder\":\"\"}");
            JArray second = Picture("{\"folder\":\"\",\"page\":2}");

            Assert.That(Label(first), Does.StartWith("Folder \"\" (the root), 250 sprites: page 1 of 2, 200 of 250 on this page"));
            Assert.That(Label(first), Does.Contain("page 2 for the next"), "says how to ask for the next");
            Assert.That(Label(second), Does.StartWith("Folder \"\" (the root), 250 sprites: page 2 of 2, 50 of 250 on this page"));
            Assert.That(Label(second), Does.Not.Contain("for the next"));
            string[] rows = Legend(second).Split('\n').Where(line => line.Length > 0 && char.IsDigit(line[0])).ToArray();
            Assert.That(rows.Length, Is.EqualTo(3), "20 columns: 50 in three rows");
            Assert.That(rows[0], Does.StartWith("1200, 1201, "));
            Assert.That(rows[2], Does.EndWith("1249"));
        }

        [Test]
        public void PictureNamesTheSpritesDrawnSmaller()
        {
            _project.Game.RootSpriteFolder.Sprites.Add(new Sprite(20, 600, 30));

            JArray content = Picture("{\"sprites\":[20,1]}");

            Assert.That(Legend(content), Does.Contain("20 at 1/3"));
        }

        // A picture changes no file and no undo history: get_state reads as before it
        [Test]
        public void PictureChangesNothing()
        {
            string before = Ok("get_state").ToString();

            Picture("{\"folder\":\"DrawingSurfaceTests\"}");

            Assert.That(Ok("get_state").ToString(), Is.EqualTo(before));
            Assert.That(_frontEnd.Changes.CanUndo, Is.False);
            Assert.That(_frontEnd.SpriteStore.Modified, Is.False);
        }

        // What the call's refresh read again, and what the editor showed during it, follow the legend: the image stays
        // the second item
        [Test]
        public void APictureKeepsTheRefreshAndTheMessagesAfterItsLegend()
        {
            _project.Enter();
            Script script = _project.Game.RootScriptFolder.AllScriptsFlat.First();
            EditOutside(script.FileName, "// edited outside, a longer text\n");
            _frontEnd.MessageAtRefresh = "A script could not be read.";

            JObject result = Call("picture", "{\"sprites\":[1]}");

            Assert.That(result["isError"], Is.Null);
            Assert.That(result["structuredContent"], Is.Null);
            Assert.That(result["content"].Select(c => (string)c["type"]), Is.EqualTo(new[] { "text", "image", "text", "text", "text" }));
            Assert.That((string)result["content"][3]["text"], Does.Contain(script.FileName));
            Assert.That((string)result["content"][4]["text"], Is.EqualTo("A script could not be read."));
        }

        // --- the sprite file in unsaved ---

        [Test]
        public void TheSpriteFileIsUnsavedWhileTheSpritesAreModified()
        {
            Assert.That(Ok("get_state")["unsaved"], Is.Empty);

            _frontEnd.SpriteStore.Modified = true;
            Assert.That(Ok("get_state")["unsaved"].Select(d => (string)d), Is.EqualTo(new[] { ProjectFormat.SPRITE_FILE_NAME }));
            Assert.That(Ok("set", "{\"path\":\"Characters/cOne\",\"values\":{\"AnimationDelay\":14}}")["unsaved"].Select(d => (string)d),
                Does.Contain(ProjectFormat.SPRITE_FILE_NAME).And.Contain("Game.agf"));

            Ok("save_all");
            Assert.That(Ok("get_state")["unsaved"], Is.Empty, "a save writes it");
        }

        // --- import_sprites ---

        // A picture file of the fake store, in the project's folder: its full path
        private string Sheet(string name, int width, int height)
        {
            string file = Path.Combine(_project.Directory, name);
            _frontEnd.SpriteStore.Images[file] = new System.Drawing.Size(width, height);
            return file;
        }

        private SpriteFolder FolderAt(string path)
        {
            SpriteFolder folder = _project.Game.RootSpriteFolder;
            foreach (string name in path.Split(new[] { '/' }, StringSplitOptions.RemoveEmptyEntries))
            {
                folder = folder.SubFolders.Cast<SpriteFolder>().FirstOrDefault(f => f.Name == name);
                if (folder == null)
                {
                    return null;
                }
            }
            return folder;
        }

        private int[] SpriteNumbers()
        {
            return _project.Game.RootSpriteFolder.GetAllSpritesFromAllSubFolders().Select(s => s.Number).OrderBy(n => n).ToArray();
        }

        // The import dialog's sheet: four cells of a picture, a file relative to the project's folder, names in upper case
        [Test]
        public void ImportSpritesGivesTheSpritesItMade()
        {
            string sheet = Sheet("sheet.png", 40, 40);

            JObject result = Ok("import_sprites", "{\"file\":\"sheet.png\",\"folder\":\"DrawingSurfaceTests/Walk\",\"cells\":" +
                "{\"x\":0,\"y\":0,\"width\":16,\"height\":16,\"count\":4,\"marginX\":2,\"marginY\":4},\"names\":[\"spr_walk1\",null,\"\",\"SPR_WALK4\"]," +
                "\"transparency\":\"TopLeft\"}");

            Assert.That(result["sprites"].ToString(Newtonsoft.Json.Formatting.None), Is.EqualTo(
                "[{\"number\":5,\"name\":\"SPR_WALK1\",\"width\":16,\"height\":16},{\"number\":6,\"name\":null,\"width\":16,\"height\":16}," +
                "{\"number\":7,\"name\":null,\"width\":16,\"height\":16},{\"number\":8,\"name\":\"SPR_WALK4\",\"width\":16,\"height\":16}]"));
            Assert.That((string)result["folder"], Is.EqualTo("DrawingSurfaceTests/Walk"));
            Assert.That((bool)result["folderCreated"], Is.True);
            Assert.That(result["unsaved"].Select(d => (string)d), Is.EqualTo(new[] { "Game.agf", ProjectFormat.SPRITE_FILE_NAME }));
            Assert.That(_frontEnd.SpriteStore.Calls, Is.EqualTo(new[] { "ImageSize " + sheet,
                "Import Walk " + sheet + " 0,0,16,16 18,0,16,16 0,20,16,16 18,20,16,16 TopLeft" }));
            Assert.That(FolderAt("DrawingSurfaceTests/Walk").Sprites.Select(s => s.Number), Is.EqualTo(new[] { 5, 6, 7, 8 }));

            JObject state = Ok("get_state");
            Assert.That(state["lastChanges"].Last().ToString(), Is.EqualTo("Import 4 sprites from sheet.png into sprite folder DrawingSurfaceTests/Walk"));
            Assert.That((bool)state["canUndo"], Is.True);
        }

        // Neither cells nor rects: the whole picture; rects: each as given; a folder that exists is not made
        [Test]
        public void ImportSpritesTakesTheWholePictureOrItsRectangles()
        {
            string hero = Sheet("hero.png", 20, 30);

            JObject whole = Ok("import_sprites", "{\"file\":\"" + hero.Replace("\\", "/") + "\",\"folder\":\"\"}");
            Assert.That(whole["sprites"][0]["width"].ToString() + "x" + whole["sprites"][0]["height"], Is.EqualTo("20x30"));
            Assert.That((bool)whole["folderCreated"], Is.False);
            Assert.That((string)whole["folder"], Is.EqualTo(""));
            Assert.That(_frontEnd.SpriteStore.Calls.Last(), Is.EqualTo("Import Main " + hero + " 0,0,20,30 LeaveAsIs"), "a full path, the default");

            JObject parts = Ok("import_sprites", "{\"file\":\"hero.png\",\"folder\":\"DrawingSurfaceTests\",\"rects\":[{\"x\":1,\"y\":2,\"width\":3,\"height\":4},{\"x\":0,\"y\":0,\"width\":20,\"height\":30}]}");
            Assert.That(parts["sprites"].Select(s => (int)s["number"]), Is.EqualTo(new[] { 6, 7 }));
            Assert.That(_frontEnd.SpriteStore.Calls.Last(), Is.EqualTo("Import DrawingSurfaceTests " + hero + " 1,2,3,4 0,0,20,30 LeaveAsIs"));
        }

        // One undo takes the whole call back, the folder made too; a redo makes the same sprites again
        [Test]
        public void AnImportIsOneStepOfUndoAndRedo()
        {
            Sheet("sheet.png", 32, 16);
            Ok("import_sprites", "{\"file\":\"sheet.png\",\"folder\":\"New/Deeper\",\"cells\":{\"x\":0,\"y\":0,\"width\":16,\"height\":16,\"count\":2}}");
            Sprite[] made = FolderAt("New/Deeper").Sprites.ToArray();

            JObject undone = Ok("undo");
            Assert.That((string)undone["undone"], Is.EqualTo("Import 2 sprites from sheet.png into sprite folder New/Deeper"));
            Assert.That(FolderAt("New"), Is.Null);
            Assert.That(SpriteNumbers(), Is.EqualTo(new[] { 1, 2, 3, 4 }));
            Assert.That(undone["unsaved"].Select(d => (string)d), Does.Contain(ProjectFormat.SPRITE_FILE_NAME), "the sprite set changed");

            Ok("redo");
            Assert.That(FolderAt("New/Deeper").Sprites[0], Is.SameAs(made[0]));
            Assert.That(FolderAt("New/Deeper").Sprites[1], Is.SameAs(made[1]));
            Assert.That(_frontEnd.SpriteStore.PixelsOf(6), Does.EndWith("16,0,16,16"));
            JObject state = Ok("get_state");
            Assert.That(state["unsaved"].Select(d => (string)d), Is.EqualTo(new[] { "Game.agf", ProjectFormat.SPRITE_FILE_NAME }));
            Assert.That((bool)state["canRedo"], Is.False);
        }

        // A set of a new sprite's script name, then undo twice and redo twice: the name is back on the same sprite
        [Test]
        public void ASetAfterAnImportIsUndoneAndRedoneWithIt()
        {
            Sheet("one.png", 8, 8);
            Ok("import_sprites", "{\"file\":\"one.png\",\"folder\":\"\"}");
            Ok("set", "{\"path\":\"Sprites/5\",\"values\":{\"ScriptName\":\"spr_one\"}}");
            Sprite sprite = _project.Game.RootSpriteFolder.FindSpriteByID(5, true);

            Ok("undo");
            Ok("undo");
            Assert.That(_project.Game.RootSpriteFolder.FindSpriteByID(5, true), Is.Null);
            Ok("redo");
            Ok("redo");

            Assert.That(_project.Game.RootSpriteFolder.FindSpriteByID(5, true), Is.SameAs(sprite));
            Assert.That(sprite.ScriptName, Is.EqualTo("SPR_ONE"));
            Assert.That((int)Ok("get", "{\"path\":\"Sprites/SPR_ONE\",\"properties\":[\"Number\"]}")["values"]["Number"], Is.EqualTo(5));
        }

        // The window deleted the character of a set in between: the undo is an error that names the path, writes
        // nothing and cuts the history, the earlier change too; what was changed stays unsaved
        [Test]
        public void AnUndoOfASetCutsTheHistoryAfterTheWindowDeletedItsObject()
        {
            Ok("set", "{\"path\":\"Characters/cOne\",\"values\":{\"AnimationDelay\":21}}");
            Ok("set", "{\"path\":\"Characters/cOne\",\"values\":{\"Clickable\":false,\"Solid\":false}}");
            Character one = _project.Game.Characters.Single(c => c.ScriptName == "cOne");
            _project.Game.Characters.Remove(one);

            string error = Error("undo");

            Assert.That(error, Does.Contain("Characters/cOne is no longer in the game").And.EndWith(CommandStack.HISTORY_CUT));
            Assert.That(one.Clickable, Is.False, "nothing was written");
            JObject state = Ok("get_state");
            Assert.That((bool)state["canUndo"], Is.False);
            Assert.That(state["lastChanges"], Is.Empty);
            Assert.That(state["unsaved"].Select(d => (string)d), Is.EqualTo(new[] { "Game.agf" }));
        }

        // The window deleted a sprite of the import in between: the undo changes nothing and cuts the history
        [Test]
        public void AnUndoOfAnImportCutsTheHistoryAfterTheWindowDeletedOneOfItsSprites()
        {
            Sheet("sheet.png", 32, 16);
            Ok("import_sprites", "{\"file\":\"sheet.png\",\"folder\":\"\",\"rects\":[{\"x\":0,\"y\":0,\"width\":16,\"height\":16},{\"x\":16,\"y\":0,\"width\":16,\"height\":16}]}");
            Sprite six = _project.Game.RootSpriteFolder.FindSpriteByID(6, false);
            _project.Game.RootSpriteFolder.Sprites.Remove(six);
            _frontEnd.SpriteStore.Remove(six);
            _frontEnd.SpriteStore.Calls.Clear();

            Assert.That(Error("undo"), Does.Contain("sprite 6").And.EndWith(CommandStack.HISTORY_CUT));

            Assert.That(_frontEnd.SpriteStore.Calls, Is.Empty);
            Assert.That(_project.Game.RootSpriteFolder.FindSpriteByID(5, false), Is.Not.Null);
            Assert.That((bool)Ok("get_state")["canUndo"], Is.False);
        }

        // Every refusal comes before anything is made: the project, the store and the stack stay as they were
        [Test]
        public void ImportSpritesRefusesBeforeItMakesAnything()
        {
            Sheet("sheet.png", 32, 16);
            _frontEnd.SpriteStore.Max = 7;
            string cells = "\"cells\":{\"x\":0,\"y\":0,\"width\":16,\"height\":16,\"count\":2}";
            Func<string, string> refused = arguments =>
            {
                string message = Error("import_sprites", arguments);
                Assert.That(SpriteNumbers(), Is.EqualTo(new[] { 1, 2, 3, 4 }), arguments);
                Assert.That(FolderAt("New"), Is.Null, arguments);
                Assert.That(_frontEnd.Changes.CanUndo, Is.False, arguments);
                Assert.That(_frontEnd.SpriteStore.Modified, Is.False, arguments);
                // Only the store's failed import may have been called (it takes back what it made)
                Assert.That(_frontEnd.SpriteStore.Calls.Where(c => !c.StartsWith("ImageSize ") && !c.StartsWith("Import ")), Is.Empty, arguments);
                Assert.That(_frontEnd.SpriteStore.Calls.Count(c => c.StartsWith("Import ")), Is.EqualTo(message.Contains("cannot be read") ? 1 : 0), arguments);
                return message;
            };

            Assert.That(refused("{\"file\":\"sheet.png\",\"folder\":\"New\"," + cells + ",\"rects\":[]}"), Does.Contain("cells").And.Contain("rects"));
            Assert.That(refused("{\"file\":\"none.png\",\"folder\":\"New\"}"), Does.Contain("none.png"));
            Assert.That(refused("{\"file\":\"sheet.png\",\"folder\":\"New\",\"cells\":{\"x\":0,\"y\":0,\"width\":16,\"height\":16,\"count\":3}}"),
                Does.Contain("2"));
            Assert.That(refused("{\"file\":\"sheet.png\",\"folder\":\"New\",\"cells\":{\"x\":0,\"y\":0,\"width\":16,\"height\":16}}"), Does.Contain("count"));
            Assert.That(refused("{\"file\":\"sheet.png\",\"folder\":\"New\",\"cells\":{\"x\":0,\"y\":0,\"width\":0,\"height\":16,\"count\":1}}"), Does.Contain("width"));
            Assert.That(refused("{\"file\":\"sheet.png\",\"folder\":\"New\",\"cells\":{\"x\":0,\"y\":0,\"width\":16,\"height\":16,\"count\":1,\"direction\":\"Up\"}}"),
                Does.Contain("direction"));
            Assert.That(refused("{\"file\":\"sheet.png\",\"folder\":\"New\",\"rects\":[{\"x\":20,\"y\":0,\"width\":16,\"height\":16}]}"),
                Does.Contain("x 20, y 0, width 16, height 16").And.Contain("32 x 16"));
            Assert.That(refused("{\"file\":\"sheet.png\",\"folder\":\"New\",\"rects\":[{\"x\":0,\"y\":0,\"width\":0,\"height\":16}]}"), Does.Contain("empty"));
            Assert.That(refused("{\"file\":\"sheet.png\",\"folder\":\"New\",\"rects\":[{\"x\":0,\"y\":0,\"width\":4}]}"), Does.Contain("height"));
            Assert.That(refused("{\"file\":\"sheet.png\",\"folder\":\"New\",\"rects\":[]}"), Does.Contain("rects"));
            Assert.That(refused("{\"file\":\"sheet.png\",\"folder\":\"New\",\"rects\":[3]}"), Does.Contain("rects"));
            Assert.That(refused("{\"file\":\"sheet.png\",\"folder\":\"New\"," + cells + ",\"names\":[\"A\"]}"), Does.Contain("names").And.Contain("2"));
            Assert.That(refused("{\"file\":\"sheet.png\",\"folder\":\"New\"," + cells + ",\"names\":[\"1A\",null]}"), Does.Contain("1A"));
            Assert.That(refused("{\"file\":\"sheet.png\",\"folder\":\"New\"," + cells + ",\"names\":[\"spr_circle\",null]}"),
                Does.Contain("SPR_CIRCLE").And.Contain(EditRules.SCRIPT_NAME_USED));
            Assert.That(refused("{\"file\":\"sheet.png\",\"folder\":\"New\"," + cells + ",\"names\":[\"spr_x\",\"SPR_X\"]}"), Does.Contain("SPR_X").And.Contain("twice"));
            Assert.That(refused("{\"file\":\"sheet.png\",\"folder\":\"New\",\"transparency\":\"Magenta\"}"), Does.Contain("Magenta").And.Contain("LeaveAsIs"));
            Assert.That(refused("{\"file\":\"sheet.png\",\"folder\":\"New//Deeper\"}"), Does.Contain("New//Deeper"));
            _frontEnd.SpriteStore.Max = 6;
            Assert.That(refused("{\"file\":\"sheet.png\",\"folder\":\"New\"," + cells + "}"), Does.Contain("6"));
            _frontEnd.SpriteStore.Max = 90000;
            _frontEnd.SpriteStore.FailNext("Import", "The sprite file cannot be read.");
            Assert.That(refused("{\"file\":\"sheet.png\",\"folder\":\"New\"}"), Does.Contain("cannot be read"));
            Assert.That(Error("import_sprites", "{\"folder\":\"New\"}"), Does.Contain("file"));
            Assert.That(Error("import_sprites", "{\"file\":\"sheet.png\"}"), Does.Contain("folder"));
            Assert.That(Error("import_sprites", "{\"file\":\"sheet.png\",\"folder\":\"New\",\"names\":[3]}"), Does.Contain("names"));
        }

        // --- replace_sprites ---

        private Sprite SpriteNumbered(int number)
        {
            return _project.Game.RootSpriteFolder.FindSpriteByID(number, true);
        }

        // Each sprite, by number or script name, takes a cell in order; the result gives the new and the old sizes
        [Test]
        public void ReplaceSpritesGivesTheNewAndTheOldSizes()
        {
            string hero = Sheet("hero.png", 40, 16);

            JObject result = Ok("replace_sprites", "{\"sprites\":[3,\"SPR_CIRCLE\"],\"file\":\"hero.png\",\"cells\":{\"x\":0,\"y\":0,\"width\":16,\"height\":16,\"count\":2}," +
                "\"transparency\":\"NoTransparency\"}");

            Assert.That(result["sprites"].ToString(Newtonsoft.Json.Formatting.None), Is.EqualTo(
                "[{\"number\":3,\"width\":16,\"height\":16,\"oldWidth\":32,\"oldHeight\":16,\"transparency\":\"NoTransparency\"}," +
                "{\"number\":1,\"width\":16,\"height\":16,\"oldWidth\":32,\"oldHeight\":16,\"transparency\":\"NoTransparency\"}]"));
            Assert.That(result["unsaved"].Select(d => (string)d), Is.EqualTo(new[] { "Game.agf", ProjectFormat.SPRITE_FILE_NAME }));
            Assert.That(_frontEnd.SpriteStore.Calls, Is.EqualTo(new[] { "ImageSize " + hero, "Keep 3", "Keep 1",
                "Replace 3 " + hero + " 0,0,16,16 NoTransparency", "Replace 1 " + hero + " 16,0,16,16 NoTransparency" }));
            Assert.That(Ok("get_state")["lastChanges"].Last().ToString(), Is.EqualTo("Replace sprites 3 and 1 from hero.png"));
            Assert.That(SpriteNumbered(1).ScriptName, Is.EqualTo("SPR_CIRCLE"), "the number, name and folder stay");
            Assert.That(FolderAt("DrawingSurfaceTests").Sprites.Select(s => s.Number), Is.EqualTo(new[] { 1, 2, 3, 4 }));
        }

        // Without transparency each sprite keeps the choice it was imported with, as the editor's replace proposes it
        [Test]
        public void AReplaceWithoutTransparencyTakesEachSpritesOwn()
        {
            string hero = Sheet("hero.png", 40, 16);
            SpriteNumbered(3).TransparentColor = SpriteImportTransparency.TopLeft;
            SpriteNumbered(1).TransparentColor = SpriteImportTransparency.NoTransparency;

            JObject result = Ok("replace_sprites", "{\"sprites\":[3,1],\"file\":\"hero.png\",\"cells\":{\"x\":0,\"y\":0,\"width\":16,\"height\":16,\"count\":2}}");

            Assert.That(result["sprites"].Select(s => (string)s["transparency"]), Is.EqualTo(new[] { "TopLeft", "NoTransparency" }));
            Assert.That(_frontEnd.SpriteStore.Calls.Skip(_frontEnd.SpriteStore.Calls.Count - 2), Is.EqualTo(new[] {
                "Replace 3 " + hero + " 0,0,16,16 TopLeft", "Replace 1 " + hero + " 16,0,16,16 NoTransparency" }));
        }

        // One sprite and neither cells nor rects: the whole picture; one undo takes the call back, redo makes it again
        [Test]
        public void AReplaceIsOneStepOfUndoAndRedo()
        {
            string hero = Sheet("hero.png", 20, 30);
            SpriteImportTransparency own = SpriteNumbered(2).TransparentColor;
            Ok("replace_sprites", "{\"sprites\":[2],\"file\":\"hero.png\"}");
            Assert.That(_frontEnd.SpriteStore.Calls.Last(), Is.EqualTo("Replace 2 " + hero + " 0,0,20,30 " + own));

            Assert.That((string)Ok("undo")["undone"], Is.EqualTo("Replace sprite 2 from hero.png"));
            Assert.That(new[] { SpriteNumbered(2).Width, SpriteNumbered(2).Height }, Is.EqualTo(new[] { 32, 16 }));
            Assert.That(_frontEnd.SpriteStore.PixelsOf(2), Is.EqualTo("sprite 2"));

            Ok("redo");
            Assert.That(new[] { SpriteNumbered(2).Width, SpriteNumbered(2).Height }, Is.EqualTo(new[] { 20, 30 }));
            Assert.That(_frontEnd.SpriteStore.PixelsOf(2), Is.EqualTo(hero + " 0,0,20,30"));
            Assert.That((bool)Ok("get_state")["canRedo"], Is.False);
        }

        // Every refusal comes before anything changes; a replace that fails in the store puts back what it replaced
        [Test]
        public void ReplaceSpritesRefusesBeforeItChangesAnything()
        {
            string hero = Sheet("hero.png", 32, 16);
            Func<string, string> refused = arguments =>
            {
                string message = Error("replace_sprites", arguments);
                Assert.That(_frontEnd.Changes.CanUndo, Is.False, arguments);
                Assert.That(new[] { 1, 2, 3, 4 }.Select(n => _frontEnd.SpriteStore.PixelsOf(n)), Is.EqualTo(new[] { "sprite 1", "sprite 2", "sprite 3", "sprite 4" }), arguments);
                Assert.That(new[] { 1, 2, 3, 4 }.Select(n => SpriteNumbered(n).Width), Is.All.EqualTo(32), arguments);
                return message;
            };
            string two = "\"rects\":[{\"x\":0,\"y\":0,\"width\":16,\"height\":16},{\"x\":16,\"y\":0,\"width\":16,\"height\":16}]";

            Assert.That(refused("{\"sprites\":[99],\"file\":\"hero.png\"}"), Does.Contain("99"));
            Assert.That(refused("{\"sprites\":[\"NO_SUCH\"],\"file\":\"hero.png\"}"), Does.Contain("NO_SUCH"));
            Assert.That(refused("{\"sprites\":[],\"file\":\"hero.png\"}"), Does.Contain("sprites"));
            Assert.That(refused("{\"sprites\":[1,\"SPR_CIRCLE\"],\"file\":\"hero.png\"," + two + "}"), Does.Contain("1").And.Contain("twice"));
            Assert.That(refused("{\"sprites\":[1,2],\"file\":\"hero.png\"}"), Does.Contain("2 sprites").And.Contain("1 rectangle"));
            Assert.That(refused("{\"sprites\":[1,2,3],\"file\":\"hero.png\"," + two + "}"), Does.Contain("3 sprites").And.Contain("2 rectangles"));
            Assert.That(refused("{\"sprites\":[1],\"file\":\"hero.png\",\"cells\":{\"x\":0,\"y\":0,\"width\":16,\"height\":16,\"count\":2}}"),
                Does.Contain("1 sprite").And.Contain("2 rectangles"));
            Assert.That(refused("{\"sprites\":[1],\"file\":\"none.png\"}"), Does.Contain("none.png"));
            Assert.That(refused("{\"sprites\":[1],\"file\":\"hero.png\",\"rects\":[{\"x\":30,\"y\":0,\"width\":16,\"height\":16}]}"), Does.Contain("not inside"));
            Assert.That(refused("{\"sprites\":[1],\"file\":\"hero.png\",\"transparency\":\"Pink\"}"), Does.Contain("Pink"));
            Assert.That(refused("{\"sprites\":[1],\"file\":\"hero.png\",\"cells\":{\"x\":0,\"y\":0,\"width\":16,\"height\":16,\"count\":1},\"rects\":[]}"),
                Does.Contain("not both"));
            Assert.That(_frontEnd.SpriteStore.Calls.Where(c => !c.StartsWith("ImageSize ")), Is.Empty, "refused before the store changes a sprite");

            _frontEnd.SpriteStore.FailNext("Replace", "The sprite file cannot be read.", 1);
            Assert.That(refused("{\"sprites\":[1,2],\"file\":\"hero.png\"," + two + "}"), Does.Contain("cannot be read"));
            Assert.That(_frontEnd.SpriteStore.Calls.Last(), Is.EqualTo("Put 1 sprite 1"), "the first sprite put back");
            Assert.That(Error("replace_sprites", "{\"file\":\"hero.png\"}"), Does.Contain("sprites"));
            Assert.That(Error("replace_sprites", "{\"sprites\":[1]}"), Does.Contain("file"));
        }

        // --- create, delete ---

        // create gives each element's path, ID, name and type, and set's changes where values were given; one undo takes
        // the whole call back
        [Test]
        public void CreateGivesTheElementsItMadeWithTheirChanges()
        {
            int characters = _project.Game.Characters.Count;
            JObject result = Ok("create", "{\"path\":\"Characters\",\"values\":{\"ScriptName\":\"cGuard\",\"AnimationDelay\":7}}");

            JObject created = (JObject)result["created"].Single();
            Assert.That((string)created["path"], Is.EqualTo("Characters/cGuard"));
            Assert.That((int)created["id"], Is.EqualTo(characters));
            Assert.That((string)created["name"], Is.EqualTo("cGuard"));
            Assert.That((string)created["type"], Is.EqualTo("Character"));
            Assert.That(created["changes"].Select(c => (string)c["property"]), Is.EqualTo(new[] { "ScriptName", "AnimationDelay" }));
            Assert.That((int)created["changes"][1]["new"], Is.EqualTo(7));
            Assert.That(result["unsaved"].Select(d => (string)d), Is.EqualTo(new[] { "Game.agf" }));
            Assert.That(Character("cGuard").AnimationDelay, Is.EqualTo(7));

            JObject frames = Ok("create", "{\"path\":\"Views/1/Loops/0/Frames\",\"values\":[{\"Delay\":2},{},{\"Delay\":4}]}");
            int first = _project.Game.FindViewByID(1).Loops[0].Frames.Count - 3;
            Assert.That(frames["created"].Select(c => (string)c["path"]), Is.EqualTo(new[] { first, first + 1, first + 2 }
                .Select(n => "Views/VIEW1/Loops/0/Frames/" + n)));
            Assert.That(frames["created"].Select(c => c["changes"] != null), Is.EqualTo(new[] { true, false, true }));
            Assert.That(frames["created"][0]["name"].Type, Is.EqualTo(JTokenType.Null));

            JObject button = Ok("create", "{\"path\":\"GUIs/gGui2/Controls\",\"type\":\"GUIButton\",\"values\":{\"ScriptName\":\"btnOk\",\"Left\":10}}");
            Assert.That((string)button["created"][0]["path"], Is.EqualTo("GUIs/gGui2/Controls/btnOk"));
            Assert.That((string)button["created"][0]["type"], Is.EqualTo("GUIButton"));

            Assert.That((string)Ok("undo")["undone"], Is.EqualTo("Create GUIs/gGui2/Controls/btnOk"));
            Assert.That((string)Ok("undo")["undone"], Is.EqualTo("Create 3 elements in Views/VIEW1/Loops/0/Frames"));
            Assert.That(_project.Game.FindViewByID(1).Loops[0].Frames.Count, Is.EqualTo(first));
            Ok("undo");
            Assert.That(_project.Game.Characters.Count, Is.EqualTo(characters));
            Assert.That(Ok("get_state")["unsaved"], Is.Empty);
        }

        // What create refuses changes nothing and leaves no step: a list it does not take (the lists it takes are named),
        // a type missing, unknown or not taken, a folder that is not there, a value that set refuses
        [Test]
        public void CreateRefusesBeforeItLeavesAnything()
        {
            int characters = _project.Game.Characters.Count;
            Assert.That(Error("create", "{\"path\":\"Dialogs\"}"), Does.Contain("Characters").And.Contain("Rooms/*/Objects"));
            Assert.That(Error("create", "{\"path\":\"Characters/cOne\"}"), Does.Contain("Characters"));
            Assert.That(Error("create", "{\"path\":\"GUIs\"}"), Does.Contain("NormalGUI").And.Contain("TextWindowGUI"));
            Assert.That(Error("create", "{\"path\":\"GUIs/gGui2/Controls\",\"type\":\"GUIWindow\"}"), Does.Contain("GUIWindow"));
            Assert.That(Error("create", "{\"path\":\"Characters\",\"type\":\"Character\"}"), Does.Contain("type"));
            Assert.That(Error("create", "{\"path\":\"Characters\",\"folder\":\"NPCs\"}"), Does.Contain("NPCs"));
            Assert.That(Error("create", "{\"path\":\"Views/VIEW1/Loops\",\"folder\":\"NPCs\"}"), Does.Contain("folder"));
            Assert.That(Error("create", "{\"path\":\"Characters\",\"values\":[]}"), Does.Contain("values"));
            Assert.That(Error("create", "{\"path\":\"Characters\",\"values\":5}"), Does.Contain("an object or an array"));
            Assert.That(Error("create", "{\"path\":\"Characters\",\"values\":[{},{\"ScriptName\":\"cOne\"}]}"), Does.Contain("ScriptName"));
            Assert.That(Error("create", "{\"path\":\"Characters\",\"values\":{\"NoSuch\":1}}"), Does.Contain("NoSuch"));

            Assert.That(_project.Game.Characters.Count, Is.EqualTo(characters));
            Assert.That(_frontEnd.Changes.CanUndo, Is.False);
            Assert.That(_project.AllFilesCurrent(), Is.True);
        }

        // delete gives the path and how many others got a new ID; undo puts the element back
        [Test]
        public void DeleteGivesThePathAndTheElementsRenumbered()
        {
            Character one = Character("cOne");
            int above = _project.Game.Characters.Count(c => c.ID > one.ID);
            JObject result = Ok("delete", "{\"path\":\"Characters/cOne\"}");

            Assert.That((string)result["deleted"], Is.EqualTo("Characters/cOne"));
            Assert.That((int)result["renumbered"], Is.EqualTo(above));
            Assert.That(result["unsaved"].Select(d => (string)d), Is.EqualTo(new[] { "Game.agf" }));
            Assert.That(_project.Game.Characters, Does.Not.Contain(one));
            Assert.That((int)Ok("delete", "{\"path\":\"Views/VDYNAMIC\"}")["renumbered"], Is.EqualTo(0), "a view keeps the others' IDs");

            Ok("undo");
            Assert.That((string)Ok("undo")["undone"], Is.EqualTo("Delete Characters/cOne"));
            Assert.That(Character("cOne"), Is.SameAs(one));
            Assert.That(_project.AllFilesCurrent(), Is.True);
        }

        // A GUI's delete names the settings that it changed, as get gives them and as set names what else changed
        // (alsoChanged), with their path: a setting that named the GUI deleted is none; one that names a GUI above it
        // follows that GUI's new ID, and still names the same GUI, so it is not listed. A delete that changed none has
        // no alsoChanged
        [Test]
        public void ADeleteOfAGUINamesTheSettingsItChanged()
        {
            GUI textWindow = _project.Game.GUIs.Single(g => g.Name == "gTextWindow1");
            GUI normal = _project.Game.GUIs.Single(g => g.Name == "gGui2");
            Assert.That(normal.ID, Is.LessThan(textWindow.ID));
            int id = textWindow.ID;
            _project.Game.Settings.TextWindowGUI = id;
            _project.Game.Settings.ThoughtGUI = 0;
            _project.Game.Settings.DialogOptionsGUI = 0;

            JObject result = Ok("delete", "{\"path\":\"GUIs/gGui2\"}");
            Assert.That(result["alsoChanged"], Is.Null);
            Assert.That(_project.Game.Settings.TextWindowGUI, Is.EqualTo(id - 1).And.EqualTo(textWindow.ID));

            result = Ok("delete", "{\"path\":\"GUIs/gTextWindow1\"}");
            JObject changed = (JObject)result["alsoChanged"].Single();
            Assert.That((string)changed["path"], Is.EqualTo("Settings"));
            Assert.That((string)changed["property"], Is.EqualTo("TextWindowGUI"));
            Assert.That((string)changed["old"], Is.EqualTo("gTextWindow1"));
            Assert.That((string)changed["new"], Is.EqualTo("(None)"));
            Assert.That(_project.Game.Settings.TextWindowGUI, Is.EqualTo(0));

            Ok("undo");
            Ok("undo");
            Assert.That(_project.Game.Settings.TextWindowGUI, Is.EqualTo(id));
            Assert.That(Ok("delete", "{\"path\":\"Characters/cOne\"}")["alsoChanged"], Is.Null);
        }

        [Test]
        public void DeleteRefusesThePlayerAViewInUseAndWhatItDoesNotTake()
        {
            Assert.That(Error("delete", "{\"path\":\"Characters/" + _project.Game.PlayerCharacter.ScriptName + "\"}"), Does.Contain("player"));
            Assert.That(Error("delete", "{\"path\":\"Views/VIEW1\"}"), Does.Contain("Normal view for character"));
            Assert.That(Error("delete", "{\"path\":\"Dialogs/dDialog1\"}"), Does.Contain("Rooms/*/Objects"));
            Assert.That(Error("delete", "{\"path\":\"Characters\"}"), Does.Contain("Characters"));
            Assert.That(Error("delete", "{\"path\":\"Characters/cNobody\"}"), Does.Contain("cNobody"));
            Assert.That(_frontEnd.Changes.CanUndo, Is.False);
        }

        // The texts of create and delete say what they do to files and to the undo history; the instructions name them
        // and the kinds they do not make
        [Test]
        public void TheToolTextsSayWhatCreateAndDeleteDo()
        {
            Func<string, JObject> tool = name => (JObject)ProjectTools.ListTools().Single(t => (string)t["name"] == name);
            foreach (string name in new[] { "create", "delete" })
            {
                Assert.That((bool)tool(name)["annotations"]["readOnlyHint"], Is.False, name);
                Assert.That((bool)tool(name)["annotations"]["idempotentHint"], Is.False, name);
                Assert.That((string)tool(name)["description"], Does.Contain("undo"), name);
            }
            Assert.That((string)tool("create")["description"], Does.Contain("until save_all"));
            Assert.That((string)tool("create")["inputSchema"]["properties"]["type"]["description"], Does.Contain("40 by 20").And.Contain("TextWindowGUI"));
            Assert.That((string)tool("create")["inputSchema"]["properties"]["path"]["description"], Does.Contain("Rooms/3/Objects"));
            Assert.That(((string)tool("create")["description"]).Length, Is.AtMost(600));
            Assert.That(((string)tool("delete")["description"]).Length, Is.AtMost(350));
            Assert.That(ProjectTools.Instructions, Does.Contain("create and delete").And.Not.Contain("the creation and deletion of objects"));
        }
    }
}
