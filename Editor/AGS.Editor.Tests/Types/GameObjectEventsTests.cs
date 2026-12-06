using AGS.Controls;
using NUnit.Framework;
using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Linq;
using System.Xml;

namespace AGS.Types
{
    /// <summary>
    /// The rule of an event handler's default name (GameObjectEvents): the prefix of each kind of object
    /// that has events, named and unnamed, and the script file its handlers are in; the "..." button of
    /// the Events tab (ScriptFunctionUIEditor) creates the function of that name in that file. Also the
    /// reading and writing of one event's function, a fixed event's property or a cursor event's entry
    /// in Interactions. On the sample game and its room 1, with the sample's interaction schema.
    /// </summary>
    [TestFixture]
    public class GameObjectEventsTests
    {
        private const string SampleRoomFile = @"Tools\test\data\Rooms\1\data.xml";

        private Game _game;
        private Room _room;

        [SetUp]
        public void SetUp()
        {
            _game = ProjectSamples.LoadGame();
            _room = new Room(ProjectSamples.LoadDocument(ProjectSamples.FindFile(SampleRoomFile)).SelectSingleNode("Room"));
        }

        [TearDown]
        public void TearDown()
        {
            ProjectSamples.ResetSharedState();
        }

        private NormalGUI Gui
        {
            get { return (NormalGUI)_game.GUIs.Single(g => g.Name == "gGui2"); }
        }

        private GUIControl Control(string name)
        {
            return Gui.Controls.Single(c => c.ScriptName == name);
        }

        private Character CharacterNamed(string name)
        {
            return _game.Characters.Single(c => c.ScriptName == name);
        }

        private InventoryItem ItemNamed(string name)
        {
            return _game.InventoryItems.Single(i => i.ScriptName == name);
        }

        // Every object of the sample that has events, with the prefix of its handlers' default names
        private IEnumerable<KeyValuePair<object, string>> PrefixCases()
        {
            yield return new KeyValuePair<object, string>(CharacterNamed("cZero"), "cZero");
            yield return new KeyValuePair<object, string>(ItemNamed("iDummy1"), "iDummy1");
            yield return new KeyValuePair<object, string>(Gui, "gGui2");
            yield return new KeyValuePair<object, string>(Control("Button2"), "Button2");
            yield return new KeyValuePair<object, string>(Control("ListBox1"), "ListBox1");
            yield return new KeyValuePair<object, string>(Control("Slider1"), "Slider1");
            yield return new KeyValuePair<object, string>(Control("TextBox1"), "TextBox1");
            yield return new KeyValuePair<object, string>(_room, "room");
            yield return new KeyValuePair<object, string>(_room.Objects[0], "oDoor");
            yield return new KeyValuePair<object, string>(_room.Hotspots[1], "hWindow");
            yield return new KeyValuePair<object, string>(_room.Regions[1], "rShadow");
            // A region without a script name is named by its number
            yield return new KeyValuePair<object, string>(_room.Regions[3], "region3");
        }

        [Test]
        public void ThePrefixOfANamedObjectIsItsName()
        {
            foreach (KeyValuePair<object, string> c in PrefixCases())
            {
                Assert.That(GameObjectEvents.HandlerPrefix(c.Key), Is.EqualTo(c.Value), c.Key.GetType().Name);
            }
        }

        [Test]
        public void AnObjectWithoutANameHasNoPrefix()
        {
            Assert.That(_room.Hotspots[3].ScriptName, Is.Empty, "the sample's hotspot 3 has no name");
            Assert.That(GameObjectEvents.HandlerPrefix(_room.Hotspots[3]), Is.Null);

            RoomObject key = _room.Objects[1];
            key.ScriptName = string.Empty;
            Assert.That(GameObjectEvents.HandlerPrefix(key), Is.Null);

            GUIControl button = Control("Button2");
            button.ScriptName = string.Empty;
            Assert.That(GameObjectEvents.HandlerPrefix(button), Is.Null);

            InventoryItem item = ItemNamed("iDummy1");
            item.ScriptName = string.Empty;
            Assert.That(GameObjectEvents.HandlerPrefix(item), Is.Null);
        }

        [Test]
        public void TheScriptFileOfEachKindOfObject()
        {
            Assert.That(GameObjectEvents.HandlerScriptFile(CharacterNamed("cZero")), Is.EqualTo("GlobalScript.asc"));
            Assert.That(GameObjectEvents.HandlerScriptFile(ItemNamed("iDummy1")), Is.EqualTo("GlobalScript.asc"));
            Assert.That(GameObjectEvents.HandlerScriptFile(Gui), Is.EqualTo("GlobalScript.asc"));
            Assert.That(_room.ScriptFileName, Does.EndWith(".asc"));
            foreach (object roomObject in new object[] { _room, _room.Objects[0], _room.Hotspots[1], _room.Regions[3] })
            {
                Assert.That(GameObjectEvents.HandlerScriptFile(roomObject), Is.EqualTo(_room.ScriptFileName), roomObject.GetType().Name);
            }

            // A module without its extension gets it; a control's handlers are in its GUI's module
            CharacterNamed("cZero").ScriptModule = "Characters";
            Assert.That(GameObjectEvents.HandlerScriptFile(CharacterNamed("cZero")), Is.EqualTo("Characters.asc"));
            Gui.ScriptModule = "Menus.asc";
            Assert.That(GameObjectEvents.HandlerScriptFile(Gui), Is.EqualTo("Menus.asc"));
            Assert.That(GameObjectEvents.HandlerScriptFile(Control("Slider1")), Is.EqualTo("Menus.asc"));
            Assert.That(GameObjectEvents.HandlerScriptFile(new GUIButton()), Is.EqualTo(Script.GLOBAL_SCRIPT_FILE_NAME), "a control on no GUI");
        }

        [Test]
        public void TheDefaultNameIsThePrefixAndTheSuffix()
        {
            Assert.That(GameObjectEvents.DefaultHandlerName("cEgo", "Look"), Is.EqualTo("cEgo_Look"));
            Assert.That(GameObjectEvents.DefaultHandlerName(null, "Look"), Is.Null);
            Assert.That(GameObjectEvents.DefaultHandlerName(string.Empty, "Look"), Is.Null);
            Assert.That(GameObjectEvents.DefaultHandlerName("cEgo", string.Empty), Is.Null);
        }

        [Test]
        public void AnObjectWithoutEventsIsRefused()
        {
            Assert.Throws<AGSEditorException>(() => GameObjectEvents.HandlerPrefix(_game.Settings));
            Assert.Throws<AGSEditorException>(() => GameObjectEvents.HandlerScriptFile(_game.Settings));
        }

        // A context of the property grid on one event of one object
        private sealed class EventContext : ITypeDescriptorContext
        {
            public EventContext(object instance, PropertyDescriptor property)
            {
                Instance = instance;
                PropertyDescriptor = property;
            }

            public IContainer Container { get { return null; } }
            public object Instance { get; }
            public PropertyDescriptor PropertyDescriptor { get; }
            public object GetService(Type serviceType) { return null; }
            public bool OnComponentChanging() { return true; }
            public void OnComponentChanged() { }
        }

        // The event's descriptor as the Events tab makes it: a fixed event's property, or a cursor event's
        // InteractionEventPropertyDescriptor (PropertyTabEvents)
        private static PropertyDescriptor EventDescriptor(object obj, string eventName)
        {
            return GameObjectEvents.EventsTabProperties(obj).Find(eventName, false);
        }

        [Test]
        public void TheButtonOfTheEventsTabCreatesTheFunctionOfTheDefaultName()
        {
            var created = new List<CreateScriptFunctionArgs>();
            ScriptFunctionUIEditor.CreateScriptFunctionHandler oldCreate = ScriptFunctionUIEditor.CreateScriptFunction;
            ScriptFunctionUIEditor.OpenScriptFunctionHandler oldOpen = ScriptFunctionUIEditor.OpenScriptFunction;
            ScriptFunctionUIEditor.CreateScriptFunction = args => { created.Add(args); return false; };
            ScriptFunctionUIEditor.OpenScriptFunction = args => Assert.Fail("nothing is opened when nothing was created");
            try
            {
                int checkedEvents = 0;
                foreach (KeyValuePair<object, string> c in PrefixCases())
                {
                    foreach (GameObjectEvent evt in GameObjectEvents.GetEvents(c.Key).Values)
                    {
                        created.Clear();
                        var context = new EventContext(c.Key, EventDescriptor(c.Key, evt.Name));
                        object value = new ScriptFunctionUIEditor().EditValue(context, null, null);

                        string where = c.Key.GetType().Name + " " + evt.Name;
                        Assert.That(value, Is.Null, where + ": nothing was created, the value stays");
                        Assert.That(created.Count, Is.EqualTo(1), where);
                        Assert.That(created[0].FunctionName, Is.EqualTo(GameObjectEvents.DefaultHandlerName(c.Value, evt.Suffix)), where);
                        Assert.That(created[0].ScriptName, Is.EqualTo(GameObjectEvents.HandlerScriptFile(c.Key)), where);
                        checkedEvents++;
                    }
                }
                // Fixed and cursor events of every kind
                Assert.That(checkedEvents, Is.GreaterThan(30));
            }
            finally
            {
                ScriptFunctionUIEditor.CreateScriptFunction = oldCreate;
                ScriptFunctionUIEditor.OpenScriptFunction = oldOpen;
            }
        }

        // --- one event's function ---

        [Test]
        public void AFixedEventIsItsProperty()
        {
            Character character = CharacterNamed("cInteractive");
            Assert.That(GameObjectEvents.GetFunction(character, "OnAnyClick"), Is.EqualTo("cInteractive_AnyClick"));
            GameObjectEvents.SetFunction(character, "OnAnyClick", "Other");
            Assert.That(character.OnAnyClick, Is.EqualTo("Other"));
            GameObjectEvents.SetFunction(character, "OnAnyClick", null);
            Assert.That(character.OnAnyClick, Is.Null, "null stays null");
            GameObjectEvents.SetFunction(character, "OnAnyClick", string.Empty);
            Assert.That(character.OnAnyClick, Is.Empty, "the empty text stays empty");
        }

        [Test]
        public void ACursorEventIsItsEntryAndEmptyRemovesIt()
        {
            Character character = CharacterNamed("cZero");
            InteractionEvent look = InteractionSchema.Instance.Events.Single(e => e.FunctionSuffix == "Look");
            Assert.That(character.Interactions.ScriptFunctionNames, Is.Empty);
            Assert.That(GameObjectEvents.GetFunction(character, look.EventName), Is.Null, "no entry");

            GameObjectEvents.SetFunction(character, look.EventName, "cZero_Look");
            Assert.That(character.Interactions.ScriptFunctionNames[look.UID], Is.EqualTo("cZero_Look"));
            Assert.That(GameObjectEvents.GetFunction(character, look.EventName), Is.EqualTo("cZero_Look"));

            GameObjectEvents.SetFunction(character, look.EventName, string.Empty);
            Assert.That(character.Interactions.ScriptFunctionNames, Is.Empty, "the empty text removes the entry");
            GameObjectEvents.SetFunction(character, look.EventName, "cZero_Look");
            GameObjectEvents.SetFunction(character, look.EventName, null);
            Assert.That(character.Interactions.ScriptFunctionNames, Is.Empty, "null removes the entry");
        }

        // Every object of the sample with an Events tab, and some without one
        private IEnumerable<object> ObjectsOfEveryKind()
        {
            yield return CharacterNamed("cZero");
            yield return ItemNamed("iDummy1");
            foreach (GUI gui in _game.GUIs)
            {
                yield return gui;
                foreach (GUIControl control in gui.Controls)
                {
                    yield return control;
                }
            }
            yield return _room;
            yield return _room.Objects[0];
            yield return _room.Hotspots[1];
            yield return _room.Regions[1];
            yield return _room.WalkableAreas[1];
            yield return _room.WalkBehinds[1];
            yield return _room.Properties;
            yield return _game.Settings;
            yield return _game.Cursors[1];
        }

        // One enumeration of an object's events (GameObjectEvents.EventsTabProperties): the Events tab shows its
        // rows, GetEvents gives its events, and the MCP server's description gives each row after the
        // properties of the grid's main tab, an event with the kind "event"
        [Test]
        public void TheEventsTabTheEventsAndTheDescriptionAreOneEnumeration()
        {
            var kinds = new HashSet<string>();
            foreach (object obj in ObjectsOfEveryKind())
            {
                string where = obj.GetType().Name;
                string[] rows = GameObjectEvents.EventsTabProperties(obj).Cast<PropertyDescriptor>().Select(p => p.Name).ToArray();
                string[] tab = new PropertyTabEvents().GetProperties(obj, null).Cast<PropertyDescriptor>().Select(p => p.Name).ToArray();
                string[] events = GameObjectEvents.EventsTabProperties(obj).Cast<PropertyDescriptor>()
                    .Where(GameObjectEvents.IsEvent).Select(p => p.Name).ToArray();

                Assert.That(tab, Is.EqualTo(rows), where);
                Assert.That(GameObjectEvents.GetEvents(obj).Keys, Is.EqualTo(events), where);
                Assert.That(AGS.Editor.PropertyAccess.Describe(obj).Where(p => p.Kind == AGS.Editor.PropertyAccess.KIND_EVENT).Select(p => p.Name),
                    Is.EqualTo(events), where);
                Assert.That(AGS.Editor.PropertyAccess.Describe(obj).Where(p => p.InEventsTab).Select(p => p.Name), Is.EqualTo(rows), where);
                if (events.Length > 0)
                {
                    kinds.Add(where);
                }
            }
            Assert.That(kinds, Is.EquivalentTo(new[] { "Character", "InventoryItem", "NormalGUI", "GUIButton", "GUIListBox", "GUISlider",
                "GUITextBox", "Room", "RoomObject", "RoomHotspot", "RoomRegion" }));
            Assert.That(GameObjectEvents.EventsTabProperties(CharacterNamed("cZero")).Cast<PropertyDescriptor>().Select(p => p.Name),
                Does.Contain("ScriptModule").And.Contain("OnAnyClick").And.Contain(LookEvent.EventName), "the row of the module, a fixed and a cursor event");
            Assert.That(GameObjectEvents.EventsTabProperties(_room.Properties), Is.Empty, "custom properties give every property whatever the filter");
        }

        private static InteractionEvent LookEvent
        {
            get { return InteractionSchema.Instance.Events.Single(e => e.FunctionSuffix == "Look"); }
        }

        // The Events tab's cell of a cursor event that is cleared takes the entry away, as set does (a project
        // that is loaded has no empty entry: FromXml drops one); null, which the grid never gives, too
        [Test]
        public void AClearedCursorEventCellLeavesNoEntry()
        {
            Character character = CharacterNamed("cZero");
            PropertyDescriptor look = new PropertyTabEvents().GetProperties(character, null).Find(LookEvent.EventName, false);
            look.SetValue(character, "cZero_Look");
            Assert.That(character.Interactions.ScriptFunctionNames[LookEvent.UID], Is.EqualTo("cZero_Look"));

            look.SetValue(character, string.Empty);
            Assert.That(character.Interactions.ScriptFunctionNames, Is.Empty);
            Assert.That(look.GetValue(character), Is.Null);
            look.SetValue(character, "cZero_Look");
            Assert.DoesNotThrow(() => look.SetValue(character, null));
            Assert.That(character.Interactions.ScriptFunctionNames, Is.Empty);
        }

        // A cursor event's row writes its entry by the event's UID: a cursor renamed after the row was made
        // (an undo of a set made before the rename) still finds the entry
        [Test]
        public void ACursorEventsRowWritesItsEntryAfterTheCursorIsRenamed()
        {
            Character character = CharacterNamed("cZero");
            PropertyDescriptor look = GameObjectEvents.EventsTabProperties(character).Find(LookEvent.EventName, false);
            _game.Cursors.Single(c => c.EventUID == LookEvent.UID).Name = "Watch";
            AGS.Editor.EditRules.SyncCursorsWithInteractionSchema(_game.Cursors, InteractionSchema.Instance);

            look.SetValue(character, "cZero_Look");

            Assert.That(character.Interactions.ScriptFunctionNames[LookEvent.UID], Is.EqualTo("cZero_Look"));
            Assert.That(GameObjectEvents.GetFunction(character, "Watch"), Is.EqualTo("cZero_Look"));
        }

        [Test]
        public void AnUnknownEventIsRefused()
        {
            Assert.Throws<ArgumentException>(() => GameObjectEvents.GetFunction(CharacterNamed("cZero"), "OnNothing"));
            Assert.Throws<ArgumentException>(() => GameObjectEvents.SetFunction(CharacterNamed("cZero"), "OnNothing", "f"));
            // A region's cursor events are not shown (its Interactions is obsolete)
            string look = InteractionSchema.Instance.Events[0].EventName;
            Assert.Throws<ArgumentException>(() => GameObjectEvents.GetFunction(_room.Regions[1], look));
        }
    }
}
