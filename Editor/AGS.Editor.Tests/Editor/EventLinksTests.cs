using AGS.Types;
using NUnit.Framework;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Xml;

namespace AGS.Editor
{
    /// <summary>
    /// The links a build makes (EventLinks): an empty event of an object gets the function of its default
    /// name (GameObjectEvents) when the object's script has it, fixed and cursor events of every kind of
    /// object that has events, also a cursor event that never had an entry; what is left alone. On the
    /// sample game and its room 1, the scripts made from texts of the test's own (the sample has none).
    /// The room pass of a build on a room read from the sample's data.xml: the links, the data.xml written
    /// with them, a second pass.
    /// </summary>
    [TestFixture]
    public class EventLinksTests
    {
        private const string SampleRoomFile = @"Tools\test\data\Rooms\1\data.xml";

        private Game _game;
        private Room _room;
        private Script _globalScript;
        private string _testDir;

        [SetUp]
        public void SetUp()
        {
            _game = ProjectSamples.LoadGame();
            _room = LoadSampleRoom();
            _globalScript = _game.ScriptsAndHeaders.GetScriptByFilename(Script.GLOBAL_SCRIPT_FILE_NAME);
            Assert.That(_globalScript, Is.Not.Null);
            _testDir = Path.Combine(Path.GetTempPath(), "ags-eventlinks-test-" + Path.GetRandomFileName());
            Directory.CreateDirectory(_testDir);
        }

        [TearDown]
        public void TearDown()
        {
            Directory.Delete(_testDir, true);
            ProjectSamples.ResetSharedState();
        }

        private static Room LoadSampleRoom()
        {
            return new Room(ProjectSamples.LoadDocument(ProjectSamples.FindFile(SampleRoomFile)).SelectSingleNode("Room"));
        }

        // A script text that defines the functions
        private static string Defining(IEnumerable<string> functions)
        {
            var text = new StringBuilder();
            foreach (string function in functions)
            {
                text.Append("function ").Append(function).Append("()\r\n{\r\n}\r\n\r\n");
            }
            return text.ToString();
        }

        private void SetGlobalScript(params string[] functions)
        {
            _globalScript.Text = Defining(functions);
            AutoComplete.ConstructCache(_globalScript, null);
        }

        private void SetRoomScript(params string[] functions)
        {
            _room.Script = new Script(_room.ScriptFileName, Defining(functions), false);
            AutoComplete.ConstructCache(_room.Script, null);
        }

        private IEnumerable<object> AllObjects()
        {
            return EventLinks.GameObjects(_game).Concat(EventLinks.RoomObjects(_room));
        }

        private List<EventLink> Find()
        {
            return EventLinks.Find(AllObjects(), EventLinks.ScriptData(_game, _room));
        }

        private static string[] Names(IEnumerable<EventLink> links)
        {
            return links.Select(l => l.Function + " " + l.EventName).ToArray();
        }

        private Character CharacterNamed(string name)
        {
            return _game.Characters.Single(c => c.ScriptName == name);
        }

        private InventoryItem ItemNamed(string name)
        {
            return _game.InventoryItems.Single(i => i.ScriptName == name);
        }

        private static InteractionEvent CursorEvent(string suffix)
        {
            return InteractionSchema.Instance.Events.Single(e => e.FunctionSuffix == suffix);
        }

        [Test]
        public void TheObjectsAreTheGamesAndTheRoomsThatHaveEvents()
        {
            List<object> game = EventLinks.GameObjects(_game).ToList();
            Assert.That(game.OfType<Character>().Count(), Is.EqualTo(_game.Characters.Count));
            Assert.That(game.OfType<InventoryItem>().Count(), Is.EqualTo(_game.InventoryItems.Count));
            Assert.That(game.OfType<GUI>().Select(g => g.Name), Is.EqualTo(new[] { "gGui2" }), "the normal GUIs, not a text window");
            Assert.That(game.OfType<GUIControl>().Select(c => c.ScriptName),
                Is.EquivalentTo(new[] { "Button2", "TextBox1", "ListBox1", "Slider1" }), "the controls that have events");

            List<object> room = EventLinks.RoomObjects(_room).ToList();
            Assert.That(room[0], Is.SameAs(_room));
            Assert.That(room.OfType<RoomObject>().Count(), Is.EqualTo(_room.Objects.Count));
            Assert.That(room.OfType<RoomHotspot>().Count(), Is.EqualTo(_room.Hotspots.Count));
            Assert.That(room.OfType<RoomRegion>().Count(), Is.EqualTo(_room.Regions.Count));
            Assert.That(room.OfType<RoomWalkableArea>(), Is.Empty);
        }

        [Test]
        public void EveryEmptyEventOfEveryKindGetsItsFunction()
        {
            // Every event of every object emptied, and every default name a function of its script
            var gameFunctions = new List<string>();
            var roomFunctions = new List<string>();
            var expected = new List<string>();
            foreach (object obj in AllObjects())
            {
                string prefix = GameObjectEvents.HandlerPrefix(obj);
                foreach (GameObjectEvent evt in GameObjectEvents.GetEvents(obj).Values)
                {
                    GameObjectEvents.SetFunction(obj, evt.Name, null);
                    string name = GameObjectEvents.DefaultHandlerName(prefix, evt.Suffix);
                    if (name == null)
                    {
                        continue;
                    }
                    (ProjectRooms.RoomOf(obj) != null ? roomFunctions : gameFunctions).Add(name);
                    expected.Add(name + " " + evt.Name);
                }
            }
            SetGlobalScript(gameFunctions.ToArray());
            SetRoomScript(roomFunctions.ToArray());

            List<EventLink> links = Find();

            Assert.That(Names(links), Is.EquivalentTo(expected));
            foreach (EventLink link in links)
            {
                link.Apply();
            }
            // A fixed and a cursor event of each kind that has cursor events, a fixed one of the others
            Assert.That(CharacterNamed("cZero").OnAnyClick, Is.EqualTo("cZero_AnyClick"));
            Assert.That(CharacterNamed("cZero").Interactions.ScriptFunctionNames[CursorEvent("Look").UID], Is.EqualTo("cZero_Look"));
            Assert.That(ItemNamed("iDummy1").OnAnyClick, Is.EqualTo("iDummy1_AnyClick"));
            Assert.That(ItemNamed("iDummy1").Interactions.ScriptFunctionNames[CursorEvent("Interact").UID], Is.EqualTo("iDummy1_Interact"));
            NormalGUI gui = _game.GUIs.OfType<NormalGUI>().Single();
            Assert.That(gui.OnClick, Is.EqualTo("gGui2_OnClick"));
            Assert.That(((GUIButton)gui.Controls.Single(c => c.ScriptName == "Button2")).OnFrameEvent, Is.EqualTo("Button2_OnFrameEvent"));
            Assert.That(((GUIListBox)gui.Controls.Single(c => c.ScriptName == "ListBox1")).OnSelectionChanged, Is.EqualTo("ListBox1_OnSelectionChanged"));
            Assert.That(((GUISlider)gui.Controls.Single(c => c.ScriptName == "Slider1")).OnChange, Is.EqualTo("Slider1_OnChange"));
            Assert.That(((GUITextBox)gui.Controls.Single(c => c.ScriptName == "TextBox1")).OnActivate, Is.EqualTo("TextBox1_OnActivate"));
            Assert.That(_room.OnLoad, Is.EqualTo("room_Load"));
            Assert.That(_room.Objects[1].OnAnyClick, Is.EqualTo("oKey_AnyClick"));
            Assert.That(_room.Objects[1].Interactions.ScriptFunctionNames[CursorEvent("Look").UID], Is.EqualTo("oKey_Look"));
            Assert.That(_room.Hotspots[2].OnWalkOn, Is.EqualTo("hFloor_WalkOn"));
            Assert.That(_room.Hotspots[2].Interactions.ScriptFunctionNames[CursorEvent("Interact").UID], Is.EqualTo("hFloor_Interact"));
            Assert.That(_room.Regions[2].OnStanding, Is.EqualTo("rLight_Standing"));
            Assert.That(_room.Regions[3].OnStanding, Is.EqualTo("region3_Standing"), "a region without a name has a default name");
            Assert.That(_room.Hotspots[3].OnWalkOn, Is.Null, "a hotspot without a name has none");

            Assert.That(Find(), Is.Empty, "a second run");
        }

        [Test]
        public void ACursorEventThatNeverHadAnEntryIsLinked()
        {
            Character character = CharacterNamed("cZero");
            Assert.That(character.Interactions.ScriptFunctionNames, Is.Empty);
            SetGlobalScript("cZero_Look");

            List<EventLink> links = Find();

            Assert.That(Names(links), Is.EqualTo(new[] { "cZero_Look " + CursorEvent("Look").EventName }));
            Assert.That(links[0].Target, Is.SameAs(character));
            Assert.That(links[0].OldFunction, Is.Null);
            links[0].Apply();
            Assert.That(character.Interactions.ScriptFunctionNames[CursorEvent("Look").UID], Is.EqualTo("cZero_Look"));
            links[0].TakeBack();
            Assert.That(character.Interactions.ScriptFunctionNames, Is.Empty, "taken back, the entry is gone");
        }

        [Test]
        public void AnEventWithAnotherNameIsLeft()
        {
            Character character = CharacterNamed("cInteractive");
            character.OnAnyClick = "AnyClickOfMine";
            SetGlobalScript("cInteractive_AnyClick", "cInteractive_Look", "AnyClickOfMine");

            Assert.That(Find(), Is.Empty, "OnAnyClick has another name, Look_at its own");
            Assert.That(character.OnAnyClick, Is.EqualTo("AnyClickOfMine"));
        }

        [Test]
        public void AFunctionThatIsTheHandlerOfAnotherEventIsLeft()
        {
            // One function for two events, set by hand: the user's decision
            Character character = CharacterNamed("cOne");
            GameObjectEvents.SetFunction(character, CursorEvent("Look").EventName, "cOne_Interact");
            SetGlobalScript("cOne_Interact");

            Assert.That(Find(), Is.Empty);
        }

        [Test]
        public void TwoEmptyEventsOfOneDefaultNameGetItOnce()
        {
            // A cursor whose event function name is that of a fixed event
            Character character = CharacterNamed("cZero");
            InteractionEvent look = CursorEvent("Look");
            InteractionSchema.Instance.Events = InteractionSchema.Instance.Events
                .Select(e => e == look ? new InteractionEvent(e.Index, e.UID, e.EventName, e.DisplayName, "AnyClick") : e).ToArray();
            SetGlobalScript("cZero_AnyClick");

            Assert.That(Names(Find()), Is.EqualTo(new[] { "cZero_AnyClick OnAnyClick" }));
        }

        [Test]
        public void NoPrefixAnotherScriptOrAnotherCaseLinksNothing()
        {
            // An object without a name: neither the button's name nor the scan's former Hotspot<ID>
            Assert.That(_room.Hotspots[3].ScriptName, Is.Empty);
            SetRoomScript("_WalkOn", "Hotspot3_WalkOn", "hotspot3_WalkOn");
            // The item's handlers are in another module
            ItemNamed("iDummy1").ScriptModule = "Other.asc";
            // Another case
            SetGlobalScript("iDummy1_AnyClick", "czero_Look", "CZERO_Look", "cZero_look", "cZero_anyclick");

            Assert.That(Find(), Is.Empty);
        }

        [Test]
        public void AScriptWithoutAutocompleteDataLinksNothing()
        {
            _globalScript.Text = Defining(new[] { "cZero_Look" });
            Assert.That(_globalScript.AutoCompleteData.Populated, Is.False);

            Assert.That(Find(), Is.Empty);
        }

        [Test]
        public void TheInformationLineNamesTheFunctionTheObjectAndTheEvent()
        {
            SetGlobalScript("cZero_Look", "TextBox1_OnActivate");
            SetRoomScript("oKey_AnyClick", "rLight_WalksOff");
            _room.OnLoad = null;
            SetRoomScript("oKey_AnyClick", "rLight_WalksOff", "room_Load");
            string look = CursorEvent("Look").EventName;

            Assert.That(Find().Select(l => l.Description), Is.EquivalentTo(new[]
            {
                "Character (0) cZero's event " + look + " linked to function \"cZero_Look\" in script GlobalScript.asc.",
                "GUI (1) gGui2: TextBox (2) TextBox1's event OnActivate linked to function \"TextBox1_OnActivate\" in script GlobalScript.asc.",
                "Room 1's event OnLoad linked to function \"room_Load\" in script " + _room.ScriptFileName + ".",
                "Room 1: Object (1) oKey's event OnAnyClick linked to function \"oKey_AnyClick\" in script " + _room.ScriptFileName + ".",
                "Room 1: Region (2) rLight's event OnWalksOff linked to function \"rLight_WalksOff\" in script " + _room.ScriptFileName + ".",
            }));
        }

        // --- the scripts as the build gives them ---

        [Test]
        public void AScriptChangedOnDiskAndReadAgainHasItsNewFunctionFound()
        {
            string file = Path.Combine(_testDir, "GlobalScript.asc");
            File.WriteAllText(file, Defining(new[] { "cZero_AnyClick" }));
            _globalScript.FileName = file;
            _globalScript.LoadFromDisk();
            AutoComplete.ConstructCache(_globalScript, null);
            Func<string, ScriptAutoCompleteData> scripts = name => name == Script.GLOBAL_SCRIPT_FILE_NAME ? _globalScript.AutoCompleteData : null;

            // Another program adds a function: the file gets another length
            File.WriteAllText(file, Defining(new[] { "cZero_AnyClick", "cZero_Look" }));
            ScriptRefresh refresh = ProjectScripts.RefreshFromDisk(_game);
            Assert.That(refresh.ReadAgain, Does.Contain(_globalScript));
            AutoComplete.ConstructCacheIfStale(_globalScript, null);

            Assert.That(Names(EventLinks.Find(EventLinks.GameObjects(_game), scripts)),
                Is.EquivalentTo(new[] { "cZero_AnyClick OnAnyClick", "cZero_Look " + CursorEvent("Look").EventName }));
        }

        [Test]
        public void AScriptWhoseTextChangedInMemoryHasItsNewFunctionFound()
        {
            // A pane's text copied into its script (CopyScriptPanesIntoScripts)
            SetGlobalScript("cZero_AnyClick");
            _globalScript.Text += Defining(new[] { "cZero_Look" });
            AutoComplete.ConstructCacheIfStale(_globalScript, null);

            Assert.That(_globalScript.AutoCompleteData.FindFunction("cZero_Look"), Is.Not.Null);
        }

        [Test]
        public void ACurrentCacheIsKept()
        {
            SetGlobalScript("cZero_AnyClick");
            ScriptAutoCompleteData before = _globalScript.AutoCompleteData;
            List<AGS.Types.AutoComplete.ScriptFunction> functions = before.Functions;

            AutoComplete.ConstructCacheIfStale(_globalScript, null);

            Assert.That(_globalScript.AutoCompleteData.Functions, Is.SameAs(functions), "not made again");
        }

        // --- the room pass of a build ---

        [Test]
        public void TheRoomPassWritesTheLinksIntoDataXml()
        {
            SetRoomScript("oKey_AnyClick", "oKey_Interact", "hFloor_Look", "rLight_Standing", "Hotspot3_WalkOn");
            List<EventLink> links = EventLinks.Find(EventLinks.RoomObjects(_room), EventLinks.ScriptData(null, _room));
            string look = CursorEvent("Look").EventName;
            string interact = CursorEvent("Interact").EventName;
            Assert.That(Names(links), Is.EquivalentTo(new[]
            {
                "oKey_AnyClick OnAnyClick", "oKey_Interact " + interact, "hFloor_Look " + look, "rLight_Standing OnStanding",
            }));

            foreach (EventLink link in links)
            {
                link.Apply();
            }
            string file = Path.Combine(_testDir, "data.xml");
            ProjectRooms.WriteDataXml(file, _room.ToXmlDocument().Save);

            Room written = new Room(ProjectSamples.LoadDocument(file).SelectSingleNode("Room"));
            Assert.That(written.Objects[1].OnAnyClick, Is.EqualTo("oKey_AnyClick"));
            Assert.That(written.Objects[1].Interactions.ScriptFunctionNames[CursorEvent("Interact").UID], Is.EqualTo("oKey_Interact"));
            Assert.That(written.Hotspots[2].Interactions.ScriptFunctionNames[CursorEvent("Look").UID], Is.EqualTo("hFloor_Look"));
            Assert.That(written.Regions[2].OnStanding, Is.EqualTo("rLight_Standing"));
            Assert.That(written.Hotspots[3].OnWalkOn, Is.Empty);

            written.Script = _room.Script;
            Assert.That(EventLinks.Find(EventLinks.RoomObjects(written), EventLinks.ScriptData(null, written)), Is.Empty, "a second pass");
        }

        [Test]
        public void TheDataXmlWriterWritesTheSampleAsItIs()
        {
            // The writer of every data.xml (a save, the room pass, a renumbering, the upgrade of a room)
            string file = Path.Combine(_testDir, "data.xml");
            ProjectRooms.WriteDataXml(file, _room.ToXmlDocument().Save);

            string expected = File.ReadAllText(ProjectSamples.FindFile(SampleRoomFile), Encoding.UTF8).Replace("\r\n", "\n");
            Assert.That(File.ReadAllText(file, Encoding.UTF8).Replace("\r\n", "\n"), Is.EqualTo(expected));
        }
    }

    /// <summary>
    /// The command of a build's links (LinkHandlersCommand) on the sample project loaded with
    /// ProjectFile.Load and saved once: Do and Undo, the game file after an undo, the documents, the
    /// stack and a save.
    /// </summary>
    [TestFixture]
    public class LinkHandlersCommandTests
    {
        private string _oldDirectory;
        private string _testDir;
        private TestProject _project;

        [SetUp]
        public void SetUp()
        {
            _oldDirectory = Directory.GetCurrentDirectory();
            _testDir = Path.Combine(Path.GetTempPath(), "ags-linkhandlers-test-" + Path.GetRandomFileName());
            _project = TestProject.Load(Path.Combine(_testDir, "Project"));
        }

        [TearDown]
        public void TearDown()
        {
            Directory.SetCurrentDirectory(_oldDirectory);
            Directory.Delete(_testDir, true);
            ProjectSamples.ResetSharedState();
        }

        private Character CharacterNamed(string name)
        {
            return _project.Game.Characters.Single(c => c.ScriptName == name);
        }

        // cZero's OnAnyClick (null), its Look_at (no entry) and iDummy1's OnAnyClick (the empty text)
        private List<EventLink> SampleLinks()
        {
            Script global = _project.Game.ScriptsAndHeaders.GetScriptByFilename(Script.GLOBAL_SCRIPT_FILE_NAME);
            global.Text = "function cZero_AnyClick()\r\n{\r\n}\r\nfunction cZero_Look()\r\n{\r\n}\r\nfunction iDummy1_AnyClick()\r\n{\r\n}\r\n";
            AutoComplete.ConstructCache(global, null);
            List<EventLink> links = EventLinks.Find(EventLinks.GameObjects(_project.Game), EventLinks.ScriptData(_project.Game, null));
            Assert.That(links.Count, Is.EqualTo(3));
            Assert.That(links.Select(l => l.OldFunction), Is.EquivalentTo(new[] { null, null, string.Empty }));
            // The script is saved with the game: the comparisons are of Game.agf
            Assert.That(_project.Save(null), Is.True);
            return links;
        }

        private bool NoEmptyEntry()
        {
            return _project.Game.Characters.Cast<object>().Concat(_project.Game.InventoryItems)
                .Select(o => o is Character ? ((Character)o).Interactions : ((InventoryItem)o).Interactions)
                .All(i => i.ScriptFunctionNames.Values.All(v => !string.IsNullOrEmpty(v)));
        }

        [Test]
        public void UndoLeavesTheGameFileAsItWas()
        {
            var command = new LinkHandlersCommand(SampleLinks());
            Assert.That(_project.GameFileIsCurrent(), Is.True);

            command.Do();
            Assert.That(CharacterNamed("cZero").OnAnyClick, Is.EqualTo("cZero_AnyClick"));
            Assert.That(_project.GameFileIsCurrent(), Is.False);

            command.Undo();
            Assert.That(CharacterNamed("cZero").OnAnyClick, Is.Null);
            Assert.That(CharacterNamed("cZero").Interactions.ScriptFunctionNames, Is.Empty);
            Assert.That(NoEmptyEntry(), Is.True);
            Assert.That(_project.GameFileIsCurrent(), Is.True);

            command.Do();
            Assert.That(CharacterNamed("cZero").Interactions.ScriptFunctionNames.Values, Is.EqualTo(new[] { "cZero_Look" }));
            Assert.That(_project.Game.InventoryItems.Single(i => i.ScriptName == "iDummy1").OnAnyClick, Is.EqualTo("iDummy1_AnyClick"));
        }

        [Test]
        public void TheDocumentsAndTheDescription()
        {
            List<EventLink> links = SampleLinks();
            var command = new LinkHandlersCommand(links);
            Assert.That(command.Documents, Is.EqualTo(new[] { ProjectDocument.Game }));
            Assert.That(command.Description, Is.EqualTo("Link 3 event handlers"));
            Assert.That(new LinkHandlersCommand(links.Take(1)).Description, Is.EqualTo("Link 1 event handler"));
            Assert.Throws<ArgumentException>(() => new LinkHandlersCommand(new EventLink[0]));
        }

        [Test]
        public void ARoomsLinksNameTheRoomAndMarkItModified()
        {
            Room room = new Room(ProjectSamples.LoadDocument(ProjectSamples.FindFile(@"Tools\test\data\Rooms\1\data.xml")).SelectSingleNode("Room"));
            room.Script = new Script(room.ScriptFileName, "function oKey_AnyClick()\r\n{\r\n}\r\n", false);
            AutoComplete.ConstructCache(room.Script, null);
            List<EventLink> roomLinks = EventLinks.Find(EventLinks.RoomObjects(room), EventLinks.ScriptData(null, room));
            Assert.That(roomLinks.Count, Is.EqualTo(1));
            room.Modified = false;

            var command = new LinkHandlersCommand(roomLinks.Concat(SampleLinks()));
            Assert.That(command.Documents, Is.EquivalentTo(new[] { ProjectDocument.Game, ProjectDocument.Room(1) }));

            command.Do();
            Assert.That(room.Modified, Is.True, "a save writes the room");
            room.Modified = false;
            command.Undo();
            Assert.That(room.Modified, Is.True, "a save writes the room");
            Assert.That(room.Objects[1].OnAnyClick, Is.Empty);
        }

        [Test]
        public void OnTheStackTheGameIsUnsavedUntilASave()
        {
            var stack = new CommandStack();
            var command = new LinkHandlersCommand(SampleLinks());

            stack.Execute(command);
            Assert.That(stack.UnsavedDocuments, Is.EqualTo(new[] { ProjectDocument.Game }));
            Assert.That(_project.UnsavedButNotSaid(stack), Is.Empty);

            Assert.That(_project.Save(stack), Is.True);
            Assert.That(stack.UnsavedDocuments, Is.Empty);
            Assert.That(_project.GameFileIsCurrent(), Is.True);

            stack.Undo();
            Assert.That(stack.UnsavedDocuments, Is.EqualTo(new[] { ProjectDocument.Game }));
            Assert.That(_project.GameFileIsCurrent(), Is.False);
            Assert.That(NoEmptyEntry(), Is.True);
        }

        // A link's event written since (in the Events tab): the undo is refused with the event's name and writes
        // nothing, the stack keeps its position; the redo likewise after an undo
        [Test]
        public void AnUndoOrARedoAfterAWriteOfALinkedEventIsRefused()
        {
            var stack = new CommandStack();
            stack.Execute(new LinkHandlersCommand(SampleLinks()));
            Character zero = CharacterNamed("cZero");
            zero.OnAnyClick = "Mine";

            AGSEditorException error = Assert.Throws<AGSEditorException>(() => stack.Undo());

            Assert.That(error.Message, Does.Contain("OnAnyClick").And.Contain("changed since"));
            Assert.That(zero.Interactions.ScriptFunctionNames.Values, Is.EqualTo(new[] { "cZero_Look" }), "nothing was written");
            Assert.That(stack.CanUndo, Is.True);
            zero.OnAnyClick = "cZero_AnyClick";
            stack.Undo();

            zero.OnAnyClick = "Mine";
            Assert.That(Assert.Throws<AGSEditorException>(() => stack.Redo()).Message, Does.Contain("OnAnyClick"));
            Assert.That(zero.Interactions.ScriptFunctionNames, Is.Empty);
            Assert.That(stack.CanRedo, Is.True);
        }

        // The look cursor renamed through set: its event, which cZero's link wrote, is named after the cursor
        private SetPropertiesCommand RenameTheLookCursor()
        {
            InteractionEvent look = InteractionSchema.Instance.Events.Single(e => e.FunctionSuffix == "Look");
            SetPropertiesCommand rename = SetPropertiesCommand.Create(_project.Game, "Cursors/" + look.Index,
                new[] { new KeyValuePair<string, object>("Name", "Peek") });
            Assert.That(rename, Is.Not.Null);
            return rename;
        }

        // A link holds its event's row, which writes a cursor event by its UID: after a rename of the cursor,
        // whose event then has another name, the undo of the rename and then of the links leaves the game file
        // as it was
        [Test]
        public void TheLinksAreUndoneAfterTheUndoOfACursorsRename()
        {
            var stack = new CommandStack();
            List<EventLink> links = SampleLinks();
            string lookName = links.Single(l => l.Function == "cZero_Look").EventName;
            stack.Execute(new LinkHandlersCommand(links));
            stack.Execute(RenameTheLookCursor());
            Assert.That(InteractionSchema.Instance.Events.Any(e => e.EventName == lookName), Is.False, "the event has the cursor's new name");

            stack.Undo();
            stack.Undo();

            Assert.That(CharacterNamed("cZero").OnAnyClick, Is.Null);
            Assert.That(CharacterNamed("cZero").Interactions.ScriptFunctionNames, Is.Empty);
            Assert.That(_project.GameFileIsCurrent(), Is.True);
        }

        // The links alone undone while the cursor keeps its new name, and done again: the event found by its UID
        [Test]
        public void TheLinksAloneAreUndoneAndDoneAgainAfterACursorsRename()
        {
            var stack = new CommandStack();
            List<EventLink> links = SampleLinks();
            var command = new LinkHandlersCommand(links);
            command.Do();
            stack.Execute(RenameTheLookCursor());
            InteractionEvent look = InteractionSchema.Instance.Events.Single(e => e.FunctionSuffix == "Look");
            Assert.That(look.EventName, Is.EqualTo("Peek"));

            command.Undo();
            Assert.That(CharacterNamed("cZero").Interactions.ScriptFunctionNames, Is.Empty, "the entry is gone");
            Assert.That(CharacterNamed("cZero").OnAnyClick, Is.Null);

            command.Do();
            Assert.That(CharacterNamed("cZero").Interactions.ScriptFunctionNames[look.UID], Is.EqualTo("cZero_Look"));
            Assert.That(GameObjectEvents.GetFunction(CharacterNamed("cZero"), "Peek"), Is.EqualTo("cZero_Look"));
        }
    }
}
