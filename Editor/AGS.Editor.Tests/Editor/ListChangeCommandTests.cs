using AGS.Types;
using NUnit.Framework;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// The lists that create and delete change (EntityPaths.New, Insert, Remove) and their command
    /// (ListChangeCommand) on the sample project loaded and saved once: a new element as the editor's New makes
    /// it, the IDs of the others when one comes or goes, a delete and its undo at the same place and ID, the
    /// refusals, all or nothing, and the history cut when the window deleted an element a command holds.
    /// </summary>
    [TestFixture]
    public class ListChangeCommandTests
    {
        private string _oldDirectory;
        private string _testDir;
        private TestProject _project;
        private Game _game;
        private CommandStack _stack;

        [SetUp]
        public void SetUp()
        {
            _oldDirectory = Directory.GetCurrentDirectory();
            _testDir = Path.Combine(Path.GetTempPath(), "ags-lists-test-" + Path.GetRandomFileName());
            _project = TestProject.Load(Path.Combine(_testDir, "Project"));
            _game = _project.Game;
            _stack = new CommandStack();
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

        private static IList<IList<KeyValuePair<string, object>>> Values(params object[][] elements)
        {
            var values = new List<IList<KeyValuePair<string, object>>>();
            foreach (object[] pairs in elements)
            {
                var element = new List<KeyValuePair<string, object>>();
                for (int i = 0; i < pairs.Length; i += 2)
                {
                    element.Add(new KeyValuePair<string, object>((string)pairs[i], pairs[i + 1]));
                }
                values.Add(element);
            }
            return values;
        }

        private ListChangeCommand Create(string listPath, string type = null, string folder = null, params object[][] values)
        {
            ListChangeCommand command = ListChangeCommand.Create(_game, listPath, type, folder, Values(values.Length == 0 ? new[] { new object[0] } : values));
            _stack.Execute(command);
            return command;
        }

        private ListChangeCommand Delete(string path)
        {
            ListChangeCommand command = ListChangeCommand.Delete(_game, path);
            _stack.Execute(command);
            return command;
        }

        private int[] CharacterIDs(params string[] names)
        {
            return names.Select(n => _game.Characters.Single(c => c.ScriptName == n).ID).ToArray();
        }

        // A new element of each kind is the window's: its defaults, the next ID, the first free script name; New does
        // not put it into the list
        [Test]
        public void NewMakesTheElementAsTheWindowsNewDoes()
        {
            int characters = _game.Characters.Count;
            var character = (Character)EntityPaths.New(_game, "Characters", null);
            Assert.That(character.ID, Is.EqualTo(characters));
            Assert.That(character.ScriptName, Is.EqualTo(ScriptNames.GetFirstAvailableScriptName(_game, "cChar")));
            Assert.That(character.DisplayName, Is.EqualTo("New character"));
            Assert.That(character.StartingRoom, Is.EqualTo(-1));
            Assert.That(character.SpeechColor, Is.EqualTo(GameColors.RemapColorNumberToDepth(new Character().SpeechColor, _game.Palette,
                _game.Settings.ColorDepth, GameColorDepth.Palette)), "the default color, a palette index, in the game's depth");
            Assert.That(_game.Characters.Count, Is.EqualTo(characters), "not in the list");

            var item = (InventoryItem)EntityPaths.New(_game, "InventoryItems", null);
            Assert.That(item.ID, Is.EqualTo(_game.InventoryItems.Count));
            Assert.That(item.ScriptName, Is.EqualTo(ScriptNames.GetFirstAvailableScriptName(_game, "iInvItem")));
            Assert.That(item.DisplayName, Is.EqualTo("New inventory item"));

            var gui = (NormalGUI)EntityPaths.New(_game, "GUIs", "NormalGUI");
            System.Drawing.Size size = NormalGUI.DefaultSize(_game.Settings.CustomResolution);
            Assert.That(new[] { gui.ID, gui.Width, gui.Height }, Is.EqualTo(new[] { _game.GUIs.Count, size.Width, size.Height }));
            Assert.That(gui.Name, Is.EqualTo(ScriptNames.GetFirstAvailableScriptName(_game, "gGui")));
            Assert.That(EntityPaths.New(_game, "GUIs", "TextWindowGUI"), Is.TypeOf<TextWindowGUI>());

            GUI gGui2 = _game.GUIs.Single(g => g.Name == "gGui2");
            var label = (GUILabel)EntityPaths.New(_game, "GUIs/gGui2/Controls", "GUILabel");
            Assert.That(new[] { label.Left, label.Top, label.Width, label.Height }, Is.EqualTo(new[] { 0, 0, 40, 20 }));
            Assert.That(new[] { label.ID, label.ZOrder }, Is.EqualTo(new[] { gGui2.Controls.Count, gGui2.Controls.Count }));
            Assert.That(label.Clickable, Is.False, "a label is not clickable");
            Assert.That(label.Parent, Is.SameAs(gGui2));
            Assert.That(label.ScriptName, Is.EqualTo(ScriptNames.GetFirstAvailableScriptName(_game, label.ControlType)));
            Assert.That(EntityPaths.New(_game, "GUIs/gGui2/Controls", "GUIInventory"), Is.TypeOf<GUIInventory>());
            Assert.That(gGui2.Controls, Does.Not.Contain(label));

            var view = (View)EntityPaths.New(_game, "Views", null);
            Assert.That(view.ID, Is.EqualTo(_game.FindAvailableViewID()));
            Assert.That(view.ScriptName, Is.EqualTo("View" + view.ID));
            Assert.That(_game.FindViewByID(view.ID), Is.Null);
            View view1 = _game.FindViewByID(1);
            Assert.That(((ViewLoop)EntityPaths.New(_game, "Views/VIEW1/Loops", null)).ID, Is.EqualTo(view1.Loops.Count));
            Assert.That(((ViewFrame)EntityPaths.New(_game, "Views/VIEW1/Loops/0/Frames", null)).ID, Is.EqualTo(view1.Loops[0].Frames.Count));

            Room room = _project.Room(1);
            var obj = (RoomObject)EntityPaths.New(_game, "Rooms/1/Objects", null);
            Assert.That(obj.ID, Is.EqualTo(room.Objects.Count));
            Assert.That(obj.ScriptName, Is.EqualTo(ScriptNames.GetFirstAvailableScriptName(_game, "oObject", 0, room)));
            Assert.That(new[] { obj.StartX, obj.StartY }, Is.EqualTo(new[] { 0, 0 }));
            Assert.That(obj.Room, Is.SameAs(room));
            Assert.That(room.Modified, Is.False, "New reads");
        }

        // A new frame takes the sprite after the previous frame's in its folder, as the view editor gives it
        [Test]
        public void ANewFrameTakesTheSpriteAfterThePreviousFramesInItsFolder()
        {
            ViewLoop loop = _game.FindViewByID(1).Loops[0];
            SpriteFolder folder = _game.RootSpriteFolder.SubFolders.Cast<SpriteFolder>().First(f => f.Sprites.Count >= 2);
            loop.Frames.Last().Image = folder.Sprites[0].Number;

            Assert.That(EntityPaths.NewFrameImage(_game, loop, loop.Frames.Count), Is.EqualTo(folder.Sprites[1].Number));
            Assert.That(((ViewFrame)EntityPaths.New(_game, "Views/VIEW1/Loops/0/Frames", null)).Image, Is.EqualTo(folder.Sprites[1].Number));
            Assert.That(EntityPaths.NewFrameImage(_game, loop, 0), Is.EqualTo(0), "the first frame");
            loop.Frames.Last().Image = folder.Sprites.Last().Number;
            Assert.That(EntityPaths.NewFrameImage(_game, loop, loop.Frames.Count), Is.EqualTo(0), "the last sprite of its folder");
        }

        [Test]
        public void NewRefusesAWrongTypeAFullRoomAndATextWindowsControls()
        {
            Assert.That(Assert.Throws<AGSEditorException>(() => EntityPaths.New(_game, "GUIs", null)).Message,
                Does.Contain("NormalGUI").And.Contain("TextWindowGUI"));
            Assert.That(Assert.Throws<AGSEditorException>(() => EntityPaths.New(_game, "GUIs/gGui2/Controls", "GUIWindow")).Message,
                Does.Contain("GUIWindow").And.Contain("GUIButton"));
            Assert.That(Assert.Throws<AGSEditorException>(() => EntityPaths.New(_game, "Characters", "Character")).Message,
                Does.Contain("type"));
            GUI textWindow = _game.GUIs.OfType<TextWindowGUI>().First();
            Assert.That(Assert.Throws<AGSEditorException>(() => EntityPaths.New(_game, "GUIs/" + textWindow.ID + "/Controls", "GUIButton")).Message,
                Does.Contain("text window"));

            Room room = _project.Room(1);
            while (room.Objects.Count < Room.MAX_OBJECTS)
            {
                room.Objects.Add(new RoomObject(room) { ID = room.Objects.Count });
            }
            Assert.That(Assert.Throws<AGSEditorException>(() => EntityPaths.New(_game, "Rooms/1/Objects", null)).Message,
                Is.EqualTo("This room already has the maximum " + Room.MAX_OBJECTS + " objects."));
        }

        [Test]
        public void TheListsThatCreateAndDeleteTake()
        {
            Assert.That(EntityPaths.ChangeableLists, Is.EqualTo(new[] { "Characters", "InventoryItems", "GUIs", "GUIs/*/Controls", "Views",
                "Views/*/Loops", "Views/*/Loops/*/Frames", "Dialogs", "Dialogs/*/Options", "Cursors", "AudioClips", "AudioClipTypes", "TextParser",
                "GlobalVariables", "PropertySchema", "Translations", "Rooms", "Rooms/*/Objects", "ScriptModules" }));
            string canonical;
            Assert.That(EntityPaths.ChangeableList(_game, "Views/1/Loops/0/Frames", out canonical), Is.SameAs(_game.FindViewByID(1).Loops[0]));
            Assert.That(canonical, Is.EqualTo("Views/VIEW1/Loops/0/Frames"));
            Assert.That(Assert.Throws<AGSEditorException>(() => EntityPaths.ChangeableList(_game, "Fonts", out canonical)).Message,
                Does.Contain("Rooms/*/Objects"));
            Assert.That(Assert.Throws<AGSEditorException>(() => EntityPaths.ChangeableList(_game, "Characters/cOne", out canonical)).Message,
                Does.Contain("Characters"));
        }

        // A create puts the element at the end with the next ID; its undo takes the same object out, its redo puts it back
        [Test]
        public void ACreateIsUndoneAndRedoneWithTheSameObject()
        {
            int count = _game.Characters.Count;
            ListChangeCommand command = Create("Characters", null, null, new object[] { "ScriptName", "cGuard", "SpeechColor", "#FF0000" });
            var guard = (Character)command.Items.Single();

            Assert.That(guard.ScriptName, Is.EqualTo("cGuard"));
            Assert.That(guard.ID, Is.EqualTo(count));
            Assert.That(_game.RootCharacterFolder.Items.Last(), Is.SameAs(guard));
            Assert.That(command.Description, Is.EqualTo("Create Characters/cGuard"));
            Assert.That(command.Values.Single().Changes.Select(c => c.Name), Is.EqualTo(new[] { "ScriptName", "SpeechColor" }));
            Assert.That(_stack.UnsavedDocuments, Is.EqualTo(new[] { ProjectDocument.Game }));

            _stack.Undo();
            Assert.That(_game.Characters, Does.Not.Contain(guard));
            Assert.That(_project.AllFilesCurrent(), Is.True);
            Assert.That(_stack.UnsavedDocuments, Is.Empty);

            _stack.Redo();
            Assert.That(EntityPaths.Resolve(_game, "Characters/cGuard"), Is.SameAs(guard));
            Assert.That(guard.ID, Is.EqualTo(count));
        }

        // A delete in the middle moves the IDs above it down; the undo puts the same object back at its place and ID
        [Test]
        public void ADeleteInTheMiddleMovesTheIDsAboveAndTheUndoPutsThemBack()
        {
            Character one = _game.Characters.Single(c => c.ScriptName == "cOne");
            int[] before = CharacterIDs("cZero", "cOne", "cInteractive");
            int index = _game.RootCharacterFolder.Items.IndexOf(one);
            Assert.That(before[1], Is.LessThan(before[2]));

            ListChangeCommand command = Delete("Characters/cOne");
            Assert.That(_game.Characters, Does.Not.Contain(one));
            Assert.That(CharacterIDs("cZero", "cInteractive"), Is.EqualTo(new[] { before[0], before[2] - 1 }));
            Assert.That(command.Renumbered, Is.EqualTo(_game.Characters.Count(c => c.ID >= before[1])));
            Assert.That(command.Description, Is.EqualTo("Delete Characters/cOne"));

            _stack.Undo();
            Assert.That(CharacterIDs("cZero", "cOne", "cInteractive"), Is.EqualTo(before));
            Assert.That(_game.RootCharacterFolder.Items.IndexOf(one), Is.EqualTo(index));
            Assert.That(_project.AllFilesCurrent(), Is.True);

            _stack.Redo();
            Assert.That(CharacterIDs("cZero", "cInteractive"), Is.EqualTo(new[] { before[0], before[2] - 1 }));
        }

        // The window deleted a neighbor while the delete was done: the undo puts the element back with an ID in the
        // sequence, with no gap and no ID twice
        [Test]
        public void AnUndoAfterAWindowDeleteOfANeighborKeepsTheIDsInSequence()
        {
            Character interactive = _game.Characters.Single(c => c.ScriptName == "cInteractive");
            Delete("Characters/cInteractive");
            // The window's delete of another character
            EntityPaths.Remove(_game, "Characters", _game.Characters.Single(c => c.ScriptName == "cOne"));

            _stack.Undo();

            Assert.That(_game.Characters, Does.Contain(interactive));
            Assert.That(_game.Characters.Select(c => c.ID).OrderBy(id => id), Is.EqualTo(Enumerable.Range(0, _game.Characters.Count)));
        }

        // A value that set refuses takes back every element of the call, the free view IDs too
        [Test]
        public void ACreateWithARefusedValueLeavesNothing()
        {
            int views = _game.ViewFlatList.Count;
            int next = _game.FindAvailableViewID();

            Assert.Throws<AGSEditorException>(() => Create("Views", null, null, new object[] { "ScriptName", "VGOOD" },
                new object[] { "ScriptName", "VIEW1" }));

            Assert.That(_game.ViewFlatList.Count, Is.EqualTo(views));
            Assert.That(_game.FindAvailableViewID(), Is.EqualTo(next));
            Assert.That(_stack.CanUndo, Is.False);
            Assert.That(_project.AllFilesCurrent(), Is.True, "nothing of the call is left");

            Room room = _project.Room(1);
            int objects = room.Objects.Count;
            Assert.Throws<AGSEditorException>(() => Create("Rooms/1/Objects", null, null, new object[] { "Image", 99999 }));
            Assert.That(room.Objects.Count, Is.EqualTo(objects));
            Assert.That(room.Modified, Is.False);
        }

        // Several elements are one step of undo and redo
        [Test]
        public void AnArrayIsOneStep()
        {
            ViewLoop loop = _game.FindViewByID(1).Loops[0];
            int frames = loop.Frames.Count;
            ListChangeCommand command = Create("Views/VIEW1/Loops/0/Frames", null, null, new object[0], new object[] { "Delay", 3 }, new object[0]);

            Assert.That(loop.Frames.Select(f => f.ID), Is.EqualTo(Enumerable.Range(0, frames + 3)));
            Assert.That(command.Description, Is.EqualTo("Create 3 elements in Views/VIEW1/Loops/0/Frames"));
            Assert.That(command.Values.Select(v => v != null), Is.EqualTo(new[] { false, true, false }));
            Assert.That(_stack.Done.Count, Is.EqualTo(1));

            _stack.Undo();
            Assert.That(loop.Frames.Count, Is.EqualTo(frames));
            Assert.That(_project.AllFilesCurrent(), Is.True);
            _stack.Redo();
            Assert.That(loop.Frames.Skip(frames), Is.EqualTo(command.Items));
        }

        // A view keeps its ID: the next free one at a create, its own at the undo of a delete; the free IDs are as before
        // after either undo
        [Test]
        public void AViewKeepsItsIDAndTheFreeIDsComeBack()
        {
            View dynamicView = _game.ViewFlatList.Single(v => v.ScriptName == "VDYNAMIC");
            int id = dynamicView.ID;
            Delete("Views/VDYNAMIC");
            Assert.That(_game.IsViewIDFree(id), Is.True);
            Assert.That(_game.FindViewByID(id), Is.Null);
            _stack.Undo();
            Assert.That(_game.FindViewByID(id), Is.SameAs(dynamicView));
            Assert.That(_game.IsViewIDFree(id), Is.False);
            Assert.That(_project.AllFilesCurrent(), Is.True);

            int next = _game.FindAvailableViewID();
            ListChangeCommand create = Create("Views");
            Assert.That(((View)create.Items[0]).ID, Is.EqualTo(next));
            _stack.Undo();
            Assert.That(_game.IsViewIDFree(next), Is.False, "the free IDs as before the create");
            Assert.That(_project.AllFilesCurrent(), Is.True);

            // An ID that the window's delete left free is taken by the create, and free again after its undo
            Delete("Views/VDYNAMIC");
            _stack.Clear();
            Create("Views");
            Assert.That(_game.IsViewIDFree(id), Is.False);
            _stack.Undo();
            Assert.That(_game.IsViewIDFree(id), Is.True);
        }

        // A control's delete brings it to the front first (GUI.DeleteControl): the undo gives every control its z-order back
        [Test]
        public void AControlsUndoneDeleteGivesTheZOrdersBack()
        {
            GUI gui = _game.GUIs.Single(g => g.Name == "gGui2");
            GUIControl first = gui.Controls.OrderBy(c => c.ZOrder).First();
            int[] zOrders = gui.Controls.Select(c => c.ZOrder).ToArray();
            int[] ids = gui.Controls.Select(c => c.ID).ToArray();

            Delete("GUIs/gGui2/Controls/" + first.ScriptName);
            Assert.That(gui.Controls.Select(c => c.ZOrder).OrderBy(z => z), Is.EqualTo(Enumerable.Range(0, gui.Controls.Count)));
            _stack.Undo();

            Assert.That(gui.Controls.Select(c => c.ZOrder), Is.EqualTo(zOrders));
            Assert.That(gui.Controls.Select(c => c.ID), Is.EqualTo(ids));
            Assert.That(_project.AllFilesCurrent(), Is.True);
        }

        // A room's objects are its data.xml, which Do and Undo mark modified
        [Test]
        public void ARoomsObjectIsInItsFileAndMarksTheRoom()
        {
            Room room = _project.Room(1);
            ListChangeCommand command = Create("Rooms/1/Objects", null, null, new object[] { "ScriptName", "oChest", "StartX", 120 });
            Assert.That(command.Documents, Is.EqualTo(new[] { ProjectDocument.Room(1) }));
            Assert.That(room.Modified, Is.True);
            Assert.That(room.Objects.Last().ScriptName, Is.EqualTo("oChest"));

            room.Modified = false;
            _stack.Undo();
            Assert.That(room.Modified, Is.True);
            Assert.That(room.Objects.Select(o => o.ScriptName), Does.Not.Contain("oChest"));
            Assert.That(_project.RoomIsCurrent(room), Is.True);
        }

        // The player character, and a view that a character uses, are not deleted: the window's refusal too
        [Test]
        public void ThePlayerAndAViewInUseAreNotDeleted()
        {
            string player = _game.PlayerCharacter.ScriptName;
            Assert.That(Assert.Throws<AGSEditorException>(() => Delete("Characters/" + player)).Message, Does.Contain(player).And.Contain("player"));
            Assert.That(EntityPaths.RemoveRefusal(_game, _game.PlayerCharacter), Does.Contain("player"));

            View used = _game.FindViewByID(_game.Characters.First(c => c.NormalView > 0).NormalView);
            string refusal = Assert.Throws<AGSEditorException>(() => Delete("Views/" + used.ID)).Message;
            Assert.That(refusal, Is.EqualTo(EntityPaths.ViewUsageReport(_game, used.ID)));
            Assert.That(refusal, Does.StartWith("View " + used.ID + " is used in the following places.").And.Contain("Normal view for character"));
            Assert.That(_stack.CanUndo, Is.False);
            Assert.That(_game.FindViewByID(used.ID), Is.SameAs(used));
        }

        // An element that the window deleted since cuts the history at the undo of its create; a put-back whose name
        // or folder was taken or taken away since is refused and changes nothing
        [Test]
        public void TheWindowsDeleteCutsTheHistoryAndAPutBackIsRefusedWhenItsNameOrFolderWentAway()
        {
            ListChangeCommand create = Create("InventoryItems", null, null, new object[] { "ScriptName", "iRope" });
            EntityPaths.Remove(_game, "InventoryItems", create.Items[0]);
            Assert.That(Assert.Throws<AGSEditorException>(() => _stack.Undo()).Message, Does.Contain(CommandStack.HISTORY_CUT));
            Assert.That(_stack.CanUndo, Is.False);

            // The window makes an item with the name of the one deleted
            string name = _game.InventoryItems.First().ScriptName;
            Delete("InventoryItems/" + name);
            var taken = (InventoryItem)EntityPaths.New(_game, "InventoryItems", null);
            taken.ScriptName = name;
            EntityPaths.Insert(_game, "InventoryItems", taken, EntityPaths.PlaceAtEnd(_game, "InventoryItems", taken, null));
            int[] ids = _game.InventoryItems.Select(i => i.ID).ToArray();
            Assert.That(Assert.Throws<AGSEditorException>(() => _stack.Undo()).Message, Does.Contain(name).And.Contain("refused"));
            Assert.That(_game.InventoryItems.Select(i => i.ID), Is.EqualTo(ids), "nothing changed");
            Assert.That(_stack.CanUndo, Is.True, "the history stays");

            // A folder taken away since
            CharacterFolder npcs = _game.RootCharacterFolder.CreateChildFolder("NPCs");
            _game.RootCharacterFolder.SubFolders.Add(npcs);
            ListChangeCommand inFolder = Create("Characters", null, "NPCs");
            Assert.That(npcs.Items, Is.EqualTo(inFolder.Items));
            _stack.Undo();
            _game.RootCharacterFolder.SubFolders.Remove(npcs);
            Assert.That(Assert.Throws<AGSEditorException>(() => _stack.Redo()).Message, Does.Contain("refused"));
            Assert.That(_game.Characters, Does.Not.Contain(inFolder.Items[0]));
        }

        // The GUI of a deleted control, deleted in the window since: the undo cannot put the control back, and the history
        // is cut
        [Test]
        public void TheUndoOfAControlsDeleteCutsTheHistoryWhenTheWindowDeletedItsGUI()
        {
            GUI gui = _game.GUIs.Single(g => g.Name == "gGui2");
            GUIControl control = gui.Controls[0];
            Delete("GUIs/gGui2/Controls/" + control.ScriptName);
            EntityPaths.Remove(_game, "GUIs", gui);

            Assert.That(Assert.Throws<AGSEditorException>(() => _stack.Undo()).Message, Does.Contain("GUIs/gGui2").And.Contain(CommandStack.HISTORY_CUT));
            Assert.That(gui.Controls, Does.Not.Contain(control));
            Assert.That(_stack.CanUndo, Is.False);
        }

        // The three settings that name a GUI by its ID, 0 for none
        private int[] GUISettings()
        {
            return new[] { _game.Settings.TextWindowGUI, _game.Settings.DialogOptionsGUI, _game.Settings.ThoughtGUI };
        }

        private void SetGUISettings(int[] values)
        {
            _game.Settings.TextWindowGUI = values[0];
            _game.Settings.DialogOptionsGUI = values[1];
            _game.Settings.ThoughtGUI = values[2];
        }

        // What the window's handler did with a setting when a GUI was deleted (SettingsComponent.UpdatePropertyOnGuiMove
        // with wasRemoved, the new ID 0): the setting that named it is none, one above it moves down
        private static int OldRule(int setting, int removedID)
        {
            return setting == removedID ? 0 : setting > removedID ? setting - 1 : setting;
        }

        // A GUI's delete moves the settings that name a GUI, below, at and above it, as the window's handler did; the
        // undo gives them back, the redo again; the window's own delete goes through the same row
        [Test]
        public void AGUIsDeleteMovesTheSettingsThatNameAGUIAndItsUndoGivesThemBack()
        {
            // Five GUIs at least, made as the window's New makes them
            while (_game.GUIs.Count < 5)
            {
                object gui = EntityPaths.New(_game, "GUIs", "NormalGUI");
                EntityPaths.Insert(_game, "GUIs", gui, EntityPaths.PlaceAtEnd(_game, "GUIs", gui, null));
            }
            var settings = new[] { 1, 2, 3 };
            for (int id = 0; id < 5; ++id)
            {
                SetGUISettings(settings);
                GUI gui = _game.GUIs.Single(g => g.ID == id);
                int[] expected = settings.Select(s => OldRule(s, id)).ToArray();

                ListChangeCommand command = Delete("GUIs/" + id);
                Assert.That(GUISettings(), Is.EqualTo(expected), "the delete of GUI " + id);
                Assert.That(command.Documents, Is.EqualTo(new[] { ProjectDocument.Game }));
                _stack.Undo();
                Assert.That(GUISettings(), Is.EqualTo(settings), "the undo of the delete of GUI " + id);
                Assert.That(gui.ID, Is.EqualTo(id));
                _stack.Redo();
                Assert.That(GUISettings(), Is.EqualTo(expected), "the redo of the delete of GUI " + id);
                _stack.Undo();
                _stack.Clear();

                // The window's delete
                ListPlace place = EntityPaths.Remove(_game, "GUIs", gui);
                Assert.That(GUISettings(), Is.EqualTo(expected), "the window's delete of GUI " + id);
                EntityPaths.Insert(_game, "GUIs", gui, place);
                Assert.That(GUISettings(), Is.EqualTo(settings), "GUI " + id + " put back at its place");
            }

            // A new GUI at the end changes none; the undo of its create neither
            SetGUISettings(settings);
            Create("GUIs", "NormalGUI");
            Assert.That(GUISettings(), Is.EqualTo(settings));
            _stack.Undo();
            Assert.That(GUISettings(), Is.EqualTo(settings));
        }

        // The room pane's characters layer (a window part) makes its table again after a command's delete of a character of
        // its room and after the undo, whatever the order of the characters' ID events (CharactersComponent raises them):
        // each key names the character of that ID in the room
        [TestCase(true)]
        [TestCase(false)]
        public void TheCharactersLayerFollowsACommand(bool idEventsFirst)
        {
            Room room = _project.Room(1);
            while (_game.Characters.Count < 5)
            {
                object character = EntityPaths.New(_game, "Characters", null);
                EntityPaths.Insert(_game, "Characters", character, EntityPaths.PlaceAtEnd(_game, "Characters", character, null));
            }
            foreach (Character character in _game.Characters)
            {
                character.StartingRoom = 1;
            }
            var layer = new CharactersEditorFilter(new System.Windows.Forms.Panel(), null, room, _game);
            layer.OnItemsChanged += (sender, e) => { };
            System.Reflection.MethodInfo idChanged = typeof(CharactersEditorFilter).GetMethod("OnCharacterIDChanged",
                System.Reflection.BindingFlags.NonPublic | System.Reflection.BindingFlags.Instance);
            Character deleted = _game.Characters.Single(c => c.ID == 1);
            Action<bool> idEvents = removed =>
            {
                foreach (Character character in _game.Characters.Where(c => c != deleted && c.ID >= deleted.ID).OrderBy(c => c.ID))
                {
                    idChanged.Invoke(layer, new object[] { null, new CharacterIDChangedEventArgs(character, character.ID + (removed ? 1 : -1)) });
                }
            };
            Action table = () =>
            {
                List<Character> inRoom = _game.Characters.Where(c => c.StartingRoom == 1).OrderBy(c => c.ID).ToList();
                Assert.That(layer.DesignItems.Keys, Is.EqualTo(inRoom.Select(c => c.ID.ToString("D4"))));
                foreach (Character character in inRoom)
                {
                    Assert.That(layer.GetItemName(character.ID.ToString("D4")), Does.Contain(character.ScriptName));
                }
            };

            Delete("Characters/" + deleted.ScriptName);
            if (idEventsFirst)
            {
                idEvents(true);
            }
            layer.CharacterListChangedByCommand(deleted, true);
            if (!idEventsFirst)
            {
                idEvents(true);
            }
            table();

            _stack.Undo();
            if (idEventsFirst)
            {
                idEvents(false);
            }
            layer.CharacterListChangedByCommand(deleted, false);
            if (!idEventsFirst)
            {
                idEvents(false);
            }
            table();
            Assert.That(deleted.StartingRoom, Is.EqualTo(1), "no model write");
        }

        // A folder that does not exist is refused with the folders there are
        [Test]
        public void AFolderThatDoesNotExistIsRefusedWithTheFolders()
        {
            CharacterFolder npcs = _game.RootCharacterFolder.CreateChildFolder("NPCs");
            _game.RootCharacterFolder.SubFolders.Add(npcs);
            npcs.SubFolders.Add(npcs.CreateChildFolder("Guards"));

            string refusal = Assert.Throws<AGSEditorException>(() => Create("Characters", null, "Shops")).Message;
            Assert.That(refusal, Does.Contain("Shops").And.Contain("NPCs/Guards"));
            Assert.That(Assert.Throws<AGSEditorException>(() => Create("Views/VIEW1/Loops", null, "NPCs")).Message, Does.Contain("folder"));
            Assert.That(_stack.CanUndo, Is.False);
            ListChangeCommand guard = Create("Characters", null, "NPCs/Guards");
            Assert.That(npcs.SubFolders[0].Items, Is.EqualTo(guard.Items));
        }
    }
}
