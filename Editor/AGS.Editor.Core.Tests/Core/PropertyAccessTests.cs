using AGS.Types;
using Newtonsoft.Json.Linq;
using NUnit.Framework;
using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Drawing;
using System.Globalization;
using System.Linq;
using System.Threading;

namespace AGS.Editor
{
    /// <summary>
    /// The properties of an object as the property grid shows them (PropertyAccess): the description of
    /// each, the values as plain .NET values or invariant text, the conversion of a value through the
    /// property's converter or as a number or bool, and the properties that are not set by name. The
    /// sample's character cOne is the usual target; the current culture is Italian in each test, so that
    /// a conversion that used it would read "0,5" where the invariant text is "0.5".
    /// </summary>
    [TestFixture]
    public class PropertyAccessTests
    {
        private Game _game;
        private Character _character;
        private CultureInfo _oldCulture;

        [SetUp]
        public void SetUp()
        {
            _game = ProjectSamples.LoadGame();
            _character = _game.Characters.Single(c => c.ScriptName == "cOne");
            _oldCulture = Thread.CurrentThread.CurrentCulture;
            Thread.CurrentThread.CurrentCulture = new CultureInfo("it-IT");
            RoomListTypeConverter.SetRoomList(_game.Rooms);
            CustomColorConverter.ColorMode = _game.Settings.ColorDepth;
            AGSColor.ColorMapper = new GameColorMapper(_game);
        }

        [TearDown]
        public void TearDown()
        {
            Thread.CurrentThread.CurrentCulture = _oldCulture;
            ProjectSamples.ResetSharedState();
        }

        private PropertyDescriptor Descriptor(string name)
        {
            return PropertyAccess.Find(_character, name);
        }

        private object Convert(string name, object value)
        {
            return PropertyAccess.Convert(_character, Descriptor(name), value);
        }

        private string ConvertError(string name, object value)
        {
            return Assert.Throws<AGSEditorException>(() => Convert(name, value)).Message;
        }

        // What the grid lists now, in its order, and the properties that the character's state hides from
        // it (a uniform speed hides the speeds on the axes, a baseline not overridden the baseline)
        [Test]
        public void DescribeListsWhatTheGridListsAndWhatTheStateHides()
        {
            string[] grid = TypeDescriptor.GetProperties(_character, new Attribute[] { BrowsableAttribute.Yes })
                .Cast<PropertyDescriptor>().Select(p => p.Name).ToArray();
            Assert.That(_character.UniformMovementSpeed, Is.True);
            Assert.That(_character.BaselineOverridden, Is.False);

            PropertyDescription[] described = PropertyAccess.Describe(_character).ToArray();

            Assert.That(described.Where(p => !p.HiddenNow && !p.InEventsTab).Select(p => p.Name), Is.EqualTo(grid));
            Assert.That(described.Where(p => p.HiddenNow).Select(p => p.Name), Is.EquivalentTo(new[] { "MovementSpeedX", "MovementSpeedY", "Baseline" }));
            Assert.That(described.Select(p => p.Name), Does.Contain("ScriptName").And.Contain("SpeechColor"));
            Assert.That(described.Select(p => p.Name), Does.Not.Contain("Interactions"));
            Assert.That(described.Select(p => p.Name), Does.Not.Contain("EffectiveBaseline"), "not browsable whatever the state");
            // The Events tab's rows follow the main tab's properties
            Assert.That(described.SkipWhile(p => !p.InEventsTab).All(p => p.InEventsTab), Is.True);
            Assert.That(described.Where(p => p.InEventsTab).Select(p => p.Name),
                Is.EqualTo(GameObjectEvents.EventsTabProperties(_character).Cast<PropertyDescriptor>().Select(p => p.Name)));
        }

        private static InteractionEvent LookEvent
        {
            get { return InteractionSchema.Instance.Events.Single(e => e.FunctionSuffix == "Look"); }
        }

        // An event is described with the kind "event": its display name, the function the editor would create for
        // it (the default name, the parameters, the script file); the module's row of the Events tab is a list
        [Test]
        public void TheEventsAreDescribedAsTheEditorWouldCreateTheirFunctions()
        {
            PropertyDescription[] described = PropertyAccess.Describe(_character).ToArray();

            PropertyDescription look = described.Single(p => p.Name == LookEvent.EventName);
            Assert.That(look.Kind, Is.EqualTo(PropertyAccess.KIND_EVENT));
            Assert.That(look.KindNote, Does.Contain("script function"));
            Assert.That(look.DisplayName, Is.EqualTo(LookEvent.DisplayName));
            Assert.That(look.Settable, Is.True);
            Assert.That(look.InEventsTab, Is.True);
            Assert.That(look.Event.DefaultName, Is.EqualTo("cOne_Look"));
            Assert.That(look.Event.Parameters, Is.EqualTo("Character *theCharacter, CursorMode mode"));
            Assert.That(look.Event.Signature, Is.EqualTo("function cOne_Look(Character *theCharacter, CursorMode mode)"));
            Assert.That(look.Event.ScriptFile, Is.EqualTo("GlobalScript.asc"));

            PropertyDescription anyClick = described.Single(p => p.Name == "OnAnyClick");
            Assert.That(anyClick.Kind, Is.EqualTo(PropertyAccess.KIND_EVENT));
            Assert.That(anyClick.DisplayName, Is.EqualTo("Any click on"));
            Assert.That(anyClick.Event.Signature, Is.EqualTo("function cOne_AnyClick(Character *theCharacter, CursorMode mode)"));

            PropertyDescription module = described.Single(p => p.Name == "ScriptModule");
            Assert.That(module.Kind, Is.EqualTo(PropertyAccess.KIND_LIST));
            Assert.That(module.InEventsTab, Is.True);
            Assert.That(module.Event, Is.Null);
            Assert.That(described.Where(p => !p.InEventsTab).Select(p => p.Event), Is.All.Null);
        }

        // An object without a name has no default names: no signature, the parameters all the same
        [Test]
        public void AnEventOfAnObjectWithoutANameHasNoDefaultName()
        {
            _character.ScriptName = string.Empty;
            PropertyDescription look = PropertyAccess.Describe(_character).Single(p => p.Name == LookEvent.EventName);
            Assert.That(look.Event.DefaultName, Is.Null);
            Assert.That(look.Event.Signature, Is.Null);
            Assert.That(look.Event.Parameters, Is.EqualTo("Character *theCharacter, CursorMode mode"));
        }

        // An event is found by its name, and a cursor event named like a property of the grid (a cursor's name
        // is free) is found as event:<name>, the name its description gives; the plain name is the property
        [Test]
        public void AnEventNamedLikeAPropertyIsReachedWithThePrefix()
        {
            Assert.That(PropertyAccess.Find(_character, "OnAnyClick").Name, Is.EqualTo("OnAnyClick"));
            Assert.That(PropertyAccess.Find(_character, LookEvent.EventName).Name, Is.EqualTo(LookEvent.EventName));
            Assert.That(PropertyAccess.Find(_character, "event:OnAnyClick").Name, Is.EqualTo("OnAnyClick"));

            MouseCursor interact = _game.Cursors.Single(c => c.Name == "Interact");
            interact.Name = "Clickable";
            EditRules.SyncCursorsWithInteractionSchema(_game.Cursors, InteractionSchema.Instance);

            Assert.That(PropertyAccess.Find(_character, "Clickable").PropertyType, Is.EqualTo(typeof(bool)), "the property");
            Assert.That(PropertyAccess.Find(_character, "event:Clickable"), Is.InstanceOf<InteractionEventPropertyDescriptor>());
            PropertyDescription[] described = PropertyAccess.Describe(_character).ToArray();
            Assert.That(described.Where(p => p.Kind == PropertyAccess.KIND_EVENT).Select(p => p.Name),
                Does.Contain("event:Clickable").And.Contain(LookEvent.EventName).And.Not.Contain("Clickable"));
            Assert.That(described.Count(p => p.Name == "Clickable"), Is.EqualTo(1));
            Assert.That(PropertyAccess.Get(_character, "event:Clickable"), Is.Null);
        }

        // The seven types that hide properties by their state (their GetProperties(Attribute[])): each such
        // property is described, marked while the state hides it, found and read; the mark follows the state
        [Test]
        public void APropertyThatTheTypeHidesByStateIsDescribedAndMarked()
        {
            AGS.Types.Font font = _game.Fonts[0];
            font.OutlineStyle = FontOutlineStyle.None;
            GUIButton button = new GUIButton(0, 0, 10, 10);
            MouseCursor cursor = _game.Cursors.First(c => !c.CreateEvent);
            Sprite sprite = _game.RootSpriteFolder.GetAllSpritesFromAllSubFolders().First();
            sprite.ImportAsTile = false;
            Assert.That(_game.Settings.UseGlobalSpeechAnimationDelay, Is.False);
            Assert.That(_game.DefaultSetup.UseCustomSavePath, Is.False);
            var hidden = new[]
            {
                new KeyValuePair<object, string>(_character, "MovementSpeedX"),
                new KeyValuePair<object, string>(button, "MouseOverBackgroundColor"),
                new KeyValuePair<object, string>(font, "AutoOutlineThickness"),
                new KeyValuePair<object, string>(cursor, "EventLabel"),
                new KeyValuePair<object, string>(_game.Settings, "GlobalSpeechAnimationDelay"),
                new KeyValuePair<object, string>(_game.DefaultSetup, "CustomSavePath"),
                new KeyValuePair<object, string>(sprite, "ImportWidth"),
            };
            foreach (KeyValuePair<object, string> entry in hidden)
            {
                string where = entry.Key.GetType().Name + "." + entry.Value;
                PropertyDescription description = PropertyAccess.Describe(entry.Key).SingleOrDefault(p => p.Name == entry.Value);
                Assert.That(description, Is.Not.Null, where);
                Assert.That(description.HiddenNow, Is.True, where);
                Assert.That(PropertyAccess.Find(entry.Key, entry.Value).Name, Is.EqualTo(entry.Value), where);
                Assert.DoesNotThrow(() => PropertyAccess.Get(entry.Key, entry.Value), where);
            }

            font.OutlineStyle = FontOutlineStyle.Automatic;
            Assert.That(PropertyAccess.Describe(font).Single(p => p.Name == "AutoOutlineThickness").HiddenNow, Is.False);
            _character.UniformMovementSpeed = false;
            Assert.That(PropertyAccess.Describe(_character).Single(p => p.Name == "MovementSpeedX").HiddenNow, Is.False);
            Assert.That(PropertyAccess.Describe(_character).Single(p => p.Name == "MovementSpeed").HiddenNow, Is.True);
        }

        // The one lookup by name, whatever the object's state shows: what the grid's check, the rules and
        // the command read (PropertyAccess.Named), and what Find takes when the grid can show it
        [Test]
        public void ThePropertyNamedIsFoundWhateverTheStateShows()
        {
            Assert.That(PropertyAccess.Named(_character, "MovementSpeedX"), Is.Not.Null, "hidden by the state");
            Assert.That(PropertyAccess.Named(_character, "EffectiveBaseline"), Is.Not.Null, "not browsable, still a property");
            Assert.That(PropertyAccess.Named(_character, "NoSuchProperty"), Is.Null);
        }

        [Test]
        public void ADescriptionGivesWhatTheGridShows()
        {
            PropertyDescription[] all = PropertyAccess.Describe(_character).ToArray();

            PropertyDescription id = all.Single(p => p.Name == "ID");
            Assert.That(id.ReadOnly, Is.True);
            Assert.That(id.Settable, Is.False);
            Assert.That(id.Refusal, Is.Not.Empty);
            Assert.That(id.TypeName, Is.EqualTo("Int32"));
            Assert.That(id.Category, Is.EqualTo(TypeDescriptor.GetProperties(_character)["ID"].Category), "as the grid shows it, translated");
            Assert.That(id.Description, Is.EqualTo("The ID number of the character"));

            PropertyDescription blendMode = all.Single(p => p.Name == "BlendMode");
            Assert.That(blendMode.Settable, Is.True);
            Assert.That(blendMode.Refusal, Is.Null);
            Assert.That(blendMode.StandardValues, Does.Contain(PropertyAccess.Get(_character, "BlendMode")));
            Assert.That(blendMode.StandardValues.Count, Is.EqualTo(Enum.GetValues(typeof(BlendMode)).Length));

            PropertyDescription room = all.Single(p => p.Name == "StartingRoom");
            Assert.That(room.StandardValues, Is.EqualTo(new[] { "(None)", "1: run test stage 1", "2: run test stage 2" }));

            PropertyDescription speechColor = all.Single(p => p.Name == "SpeechColor");
            Assert.That(speechColor.StandardValues, Is.Null);
            Assert.That(speechColor.DisplayName, Is.EqualTo("SpeechColor"));

            AGS.Types.Font font = _game.Fonts[0];
            PropertyDescription size = PropertyAccess.Describe(font).Single(p => p.Name == "PointSize");
            Assert.That(size.DisplayName, Is.EqualTo("Font Size"));
        }

        [Test]
        public void AValueIsItselfOrItsInvariantText()
        {
            _character.GraphicOffset = new Point(-3, 4);

            Assert.That(PropertyAccess.Get(_character, "AnimationDelay"), Is.EqualTo(_character.AnimationDelay).And.TypeOf<int>());
            Assert.That(PropertyAccess.Get(_character, "Clickable"), Is.EqualTo(_character.Clickable).And.TypeOf<bool>());
            Assert.That(PropertyAccess.Get(_character, "ScriptName"), Is.EqualTo("cOne"));
            Assert.That(PropertyAccess.Get(_character, "BlendMode"), Is.TypeOf<string>());
            Assert.That(PropertyAccess.Get(_character, "GraphicOffset"), Is.EqualTo("-3, 4"), "invariant, not the Italian \"-3; 4\"");
        }

        // The window run of cut 5: a get gave -240556 for the color the grid shows as 252; 84; 84, and
        // 1 for the starting room the grid shows as 1: run test stage 1
        [Test]
        public void AnIntWithItsOwnConverterIsTheTextTheGridShows()
        {
            _character.SpeechColor = -240556;
            _character.StartingRoom = 1;

            Assert.That(PropertyAccess.Get(_character, "SpeechColor"), Is.EqualTo("252; 84; 84"));
            Assert.That(PropertyAccess.Get(_character, "StartingRoom"), Is.EqualTo("1: run test stage 1"));
        }

        // The window run of cut 5: set SpeechColor 12345 stored 12345, which the grid shows as 0; the
        // digits typed into the grid's cell give 0xFF012345, shown as 1; 35; 69
        [Test]
        public void ANumberForAPropertyWithItsOwnConverterIsReadAsItsDigitsAre()
        {
            Assert.That(Convert("SpeechColor", 12345), Is.EqualTo(unchecked((int)0xFF012345)));
            _character.SpeechColor = unchecked((int)0xFF012345);
            Assert.That(PropertyAccess.Get(_character, "SpeechColor"), Is.EqualTo("1; 35; 69"));

            Assert.That(Convert("StartingRoom", 2), Is.EqualTo(2), "a list's key, whose digits the list does not read, as it is");
        }

        // A value whose text the converter does not read back as the same value (a color whose alpha
        // is 0 shows 0; a list without its entries) is given as it is, and taken back as it is
        [Test]
        public void AValueWhoseTextDoesNotReadBackIsPlain()
        {
            _character.SpeechColor = 14;
            Assert.That(PropertyAccess.Get(_character, "SpeechColor"), Is.EqualTo(14));
            Assert.That(Convert("SpeechColor", 14), Is.EqualTo(14), "the property's own value");

            _character.StartingRoom = 2;
            RoomListTypeConverter.SetRoomList(new System.Collections.Generic.List<IRoom>());
            Assert.That(PropertyAccess.Get(_character, "StartingRoom"), Is.EqualTo(2), "the list is not filled");
        }

        [Test]
        public void TextGoesThroughTheConverterWithTheInvariantCulture()
        {
            Assert.That(Convert("GraphicOffset", "5, -6"), Is.EqualTo(new Point(5, -6)));
            Assert.That(Convert("Opacity", "12"), Is.EqualTo(12));
            Assert.That(Convert("Clickable", "False"), Is.EqualTo(false));
            Assert.That(Convert("DisplayName", "Hello"), Is.EqualTo("Hello"));
            Assert.That(PropertyAccess.Convert(_game.DefaultSetup, PropertyAccess.Find(_game.DefaultSetup, "MouseSpeed"), "1.5"), Is.EqualTo(1.5f));
            string blendText = PropertyAccess.Describe(_character).Single(p => p.Name == "BlendMode").StandardValues.Last();
            Assert.That(Convert("BlendMode", blendText), Is.EqualTo(Enum.GetValues(typeof(BlendMode)).Cast<BlendMode>().Last()));
        }

        // BaseListSelectTypeConverter compared the text with its entries by reference: a text that was
        // not the converter's own instance was "not found"
        [Test]
        public void AListEntryIsFoundByItsText()
        {
            string text = new string("2: run test stage 2".ToCharArray());

            Assert.That(Convert("StartingRoom", text), Is.EqualTo(2));
            Assert.That(ConvertError("StartingRoom", "3: no such room"), Does.Contain("StartingRoom").And.Contain("1: run test stage 1"));
        }

        // A list's key given as text, as a number would be: one of the list's keys, or refused
        [Test]
        public void AListKeyGivenAsTextIsTakenAsTheKey()
        {
            Assert.That(Convert("StartingRoom", "2"), Is.EqualTo(2));
            Assert.That(ConvertError("StartingRoom", "3"), Does.Contain("StartingRoom").And.Contain("1: run test stage 1"));
            Assert.That(ConvertError("StartingRoom", "two"), Does.Contain("StartingRoom"));
            Assert.That(ConvertError("BlendMode", "1"), Does.Contain("BlendMode"), "an enum's number is no key, as before");
        }

        // A color's forms are named in set's description and in a refusal, get's names the text it gives (the note of
        // the kind is one short sentence, round 3); a view's note says that 0 is none only where the property allows
        // it, and the normal view's that a build needs one
        [Test]
        public void TheNotesOfAColorAndOfAViewSayWhatIsTrue()
        {
            var character = PropertyAccess.Describe(_character).ToDictionary(p => p.Name);
            Assert.That(character["SpeechColor"].KindNote.Length, Is.AtMost(160));
            Func<string, string> text = name => (string)ProjectTools.ListTools().Single(t => (string)t["name"] == name)["description"];
            Assert.That(text("set"), Does.Contain("\"R; G; B\" or \"R; G; B; A\"").And.Contain("\"#RRGGBB\", \"0xAARRGGBB\" or \"0\" for transparent")
                .And.Contain("hexadecimal RRGGBB"));
            Assert.That(text("get"), Does.Contain("a color as \"R; G; B\""));
            Assert.That(ConvertError("SpeechColor", "red"), Does.Contain(CustomColorConverter.TEXT_FORMS));
            Assert.That(character["SpeechView"].KindNote, Does.Contain("0 is none where the property allows none"));
            Assert.That(character["NormalView"].KindNote, Does.Contain("A character needs a normal view"));
        }

        // A list of texts (GraphicsFilterTypeConverter) has keys and shown texts: Get gives the shown
        // text, as the grid, and a set takes both
        [Test]
        public void AListTextThatGetGivesIsTakenBackAsItsKey()
        {
            RuntimeSetup setup = _game.DefaultSetup;
            PropertyDescriptor filter = PropertyAccess.Find(setup, "GraphicsFilter");
            string key = setup.GraphicsFilter;
            object shown = PropertyAccess.Get(setup, "GraphicsFilter");

            Assert.That(shown, Is.TypeOf<string>().And.Not.EqualTo(key));
            Assert.That(PropertyAccess.Convert(setup, filter, shown), Is.EqualTo(key));
            Assert.That(PropertyAccess.Convert(setup, filter, key), Is.EqualTo(key));
            foreach (string text in PropertyAccess.Describe(setup).Single(p => p.Name == "GraphicsFilter").StandardValues)
            {
                Assert.That(PropertyAccess.Convert(setup, filter, text), Is.TypeOf<string>(), text);
            }
        }

        // CustomColorConverter.ConvertFrom reads the property's type from the context
        [Test]
        public void TheConverterHasTheInstanceAndThePropertyInItsContext()
        {
            Assert.That(Convert("SpeechColor", "255; 0; 0"), Is.EqualTo(GameColors.ColorToAgsColorNumberDirect(Color.FromArgb(255, 0, 0))));

            ITypeDescriptorContext context = PropertyAccess.ContextOf(_character, Descriptor("SpeechColor"));
            Assert.That(context.Instance, Is.SameAs(_character));
            Assert.That(context.PropertyDescriptor.Name, Is.EqualTo("SpeechColor"));
        }

        [Test]
        public void ANumberOrABoolThatFitsIsTakenAsItIs()
        {
            Assert.That(Convert("Opacity", 14), Is.EqualTo(14).And.TypeOf<int>());
            Assert.That(Convert("Opacity", 14L), Is.EqualTo(14).And.TypeOf<int>());
            Assert.That(Convert("Opacity", 14.0), Is.EqualTo(14).And.TypeOf<int>());
            Assert.That(Convert("Clickable", false), Is.EqualTo(false));
            Assert.That(PropertyAccess.Convert(_game.DefaultSetup, PropertyAccess.Find(_game.DefaultSetup, "MouseSpeed"), 2), Is.EqualTo(2f).And.TypeOf<float>());
            Assert.That(Convert("StartingRoom", 2), Is.EqualTo(2));
        }

        [Test]
        public void AValueThatDoesNotFitIsRefusedWithWhatIsAccepted()
        {
            Assert.That(ConvertError("Opacity", 14.5), Does.Contain("Opacity"));
            Assert.That(ConvertError("Opacity", (long)int.MaxValue + 1), Does.Contain("Opacity"));
            Assert.That(ConvertError("Opacity", true), Does.Contain("Opacity"));
            Assert.That(ConvertError("Opacity", "many"), Does.Contain("Opacity").And.Contain("many"));
            Assert.That(ConvertError("Clickable", 1), Does.Contain("Clickable"));
            Assert.That(ConvertError("BlendMode", "NoSuchMode"), Does.Contain("BlendMode"));
            Assert.That(ConvertError("BlendMode", "99"), Does.Contain("BlendMode"), "a number that the enum does not list");
            Assert.That(ConvertError("StartingRoom", 3), Does.Contain("StartingRoom"), "a key that the list does not have");
            Assert.That(ConvertError("GraphicOffset", new object()), Does.Contain("GraphicOffset"));
        }

        // The refusal says what the property takes; the converter's own exception text is left out
        [Test]
        public void ARefusalSaysWhatThePropertyTakesWithoutTheConvertersText()
        {
            Assert.That(ConvertError("Opacity", "abc"), Is.EqualTo("Character.Opacity does not take \"abc\"; it takes a whole number."));
            Assert.That(Assert.Throws<AGSEditorException>(() => PropertyAccess.Find(_character, "NoSuchProperty")).Message,
                Does.EndWith("describe gives the object's properties and events."));
        }

        // A date is ISO 8601 (round-trip), which a set takes back as unchanged
        [Test]
        public void ADateIsItsRoundTripText()
        {
            Settings settings = _game.Settings;
            settings.ReleaseDate = new DateTime(2026, 3, 4, 5, 6, 7);
            object got = PropertyAccess.Get(settings, "ReleaseDate");

            Assert.That(got, Is.EqualTo("2026-03-04T05:06:07.0000000"));
            Assert.That(PropertyAccess.Convert(settings, PropertyAccess.Find(settings, "ReleaseDate"), got), Is.EqualTo(settings.ReleaseDate));
            Assert.That(SetPropertiesCommand.Create(_game, "Settings", new[] { new System.Collections.Generic.KeyValuePair<string, object>("ReleaseDate", got) }),
                Is.Null, "unchanged");
            Assert.That(PropertyAccess.Convert(settings, PropertyAccess.Find(settings, "ReleaseDate"), "2027-01-02"), Is.EqualTo(new DateTime(2027, 1, 2)));
        }

        // What a number means where the model says it: the property's editor, or a list converter
        [Test]
        public void TheKindOfAPropertyComesFromItsEditorOrItsList()
        {
            var character = PropertyAccess.Describe(_character).ToDictionary(p => p.Name);
            Assert.That(character["SpeechColor"].Kind, Is.EqualTo("color"));
            Assert.That(character["SpeechColor"].KindNote, Does.Contain("R; G; B").And.Contain("not an AGS color number"));
            Assert.That(character["NormalView"].Kind, Is.EqualTo("view"));
            Assert.That(character["StartingRoom"].Kind, Is.EqualTo("list"));
            Assert.That(character["DisplayName"].Kind, Is.EqualTo("text"));
            Assert.That(character["AnimationDelay"].Kind, Is.Null);
            Assert.That(character["AnimationDelay"].KindNote, Is.Null);
            Assert.That(character["BlendMode"].Kind, Is.Null, "an enum: its allowed values say what it takes");

            var item = PropertyAccess.Describe(EntityPaths.Resolve(_game, "InventoryItems/iInvItemOne")).ToDictionary(p => p.Name);
            Assert.That(item["Image"].Kind, Is.EqualTo("sprite"));
            var clip = PropertyAccess.Describe(EntityPaths.Resolve(_game, "AudioClips/aSilence_1sec_01")).ToDictionary(p => p.Name);
            Assert.That(clip["SourceFileName"].Kind, Is.EqualTo("file"));
            Assert.That(clip["Type"].Kind, Is.EqualTo("list"));
            // The three editors that open a window of the WinForms editor
            Assert.That(PropertyAccess.Describe(_game.Fonts[0]).Single(p => p.Name == "PointSize").Kind, Is.EqualTo("fontsize"));
            var settings = PropertyAccess.Describe(_game.Settings).ToDictionary(p => p.Name);
            Assert.That(settings["CustomResolution"].Kind, Is.EqualTo("resolution"));
            Assert.That(settings["BuildTargets"].Kind, Is.EqualTo("buildtargets"));
            Assert.That(settings["BuildTargets"].KindNote, Does.Contain("separated by commas"));

            CustomColorConverter.ColorMode = GameColorDepth.Palette;
            Assert.That(PropertyAccess.Describe(_character).Single(p => p.Name == "SpeechColor").KindNote, Does.Contain("palette index"));
        }

        private object ConvertColorText(string text)
        {
            PropertyDescriptor descriptor = Descriptor("SpeechColor");
            return descriptor.Converter.ConvertFrom(PropertyAccess.ContextOf(_character, descriptor), CultureInfo.InvariantCulture, text);
        }

        [TestCase("255; 0; 0", 255, 255, 0, 0)]
        [TestCase("255, 0, 0", 255, 255, 0, 0)]
        [TestCase("1; 2; 3; 128", 128, 1, 2, 3)]
        [TestCase("#FF0000", 255, 255, 0, 0)]
        [TestCase("FF0000", 255, 255, 0, 0)]
        [TestCase("0x80FF0000", 128, 255, 0, 0)]
        [TestCase("0", 0, 0, 0, 0)]
        public void AColorTextIsReadInEachOfItsForms(string text, int a, int r, int g, int b)
        {
            Assert.That(ConvertColorText(text), Is.EqualTo(GameColors.ColorToAgsColorNumberDirect(Color.FromArgb(a, r, g, b))));
        }

        [TestCase("red")]
        [TestCase("300; 0; 0")]
        [TestCase("1; 2")]
        [TestCase("1; 2; 3; 4; 5")]
        [TestCase("#GG0000")]
        [TestCase("-1; 0; 0")]
        public void AColorTextThatIsNoneOfItsFormsIsRefused(string text)
        {
            Assert.Throws<FormatException>(() => ConvertColorText(text));
            Assert.That(ConvertError("SpeechColor", text), Does.Contain("SpeechColor").And.Contain("R; G; B"));
        }

        // Digits that are no color (too many for a hexadecimal RGB) are refused as the grid refuses them,
        // not taken as a color number
        [Test]
        public void DigitsThatAreNoColorAreRefused()
        {
            Assert.That(ConvertError("SpeechColor", 123456789), Does.Contain("SpeechColor"));
        }

        [Test]
        public void AnEmptyColorTextGivesWhatItGave()
        {
            Assert.That(ConvertColorText(""), Is.EqualTo(ConvertColorText("0")), "transparent, as the text 0");
        }

        // --- custom properties ---

        // The custom properties are the descriptors of the CustomProperties object, the schema's items that apply
        // to the owner: name, type, the schema's description and default; the owner's Properties is a child
        [Test]
        public void TheCustomPropertiesAreDescribedFromTheSchema()
        {
            PropertyDescription[] described = PropertyAccess.Describe(_character.Properties).ToArray();

            Assert.That(described.Select(p => p.Name), Is.EqualTo(new[] { "Weight", "Fragile", "Comment" }));
            Assert.That(described.Select(p => p.TypeName), Is.EqualTo(new[] { "Int32", "Boolean", "String" }));
            Assert.That(described.Select(p => p.Description), Is.EqualTo(new[] { "The weight", "The fragile", "The comment" }));
            Assert.That(described.Select(p => p.DefaultValue), Is.EqualTo(new object[] { 3, false, "" }));
            Assert.That(described.All(p => p.Settable && !p.HiddenNow && !p.InEventsTab), Is.True);
            Assert.That(described[2].Kind, Is.EqualTo(PropertyAccess.KIND_TEXT));
            Assert.That(PropertyAccess.Describe(_character).Where(p => p.Name != "Properties").Select(p => p.DefaultValue), Is.All.Null,
                "a default only for a custom property");

            PropertyDescription child = PropertyAccess.Describe(_character).Single(p => p.Name == "Properties");
            Assert.That(child.Kind, Is.EqualTo(PropertyAccess.KIND_CHILD));
            Assert.That(child.Settable, Is.False);
            Assert.That(child.Refusal, Does.Contain("/Properties"));
        }

        // A value is converted as the grid's cell of the property converts it (bool, int, text); a value equal to
        // the default is not stored, a Boolean whose default is the empty text too
        [Test]
        public void ACustomPropertyTakesWhatItsCellTakes()
        {
            CustomProperties properties = _character.Properties;
            Assert.That(PropertyAccess.Get(properties, "Weight"), Is.EqualTo(70));
            Assert.That(PropertyAccess.Convert(properties, PropertyAccess.Find(properties, "Weight"), "12"), Is.EqualTo(12));
            Assert.That(PropertyAccess.Convert(properties, PropertyAccess.Find(properties, "Fragile"), "true"), Is.EqualTo(true));
            Assert.That(Assert.Throws<AGSEditorException>(() => PropertyAccess.Convert(properties, PropertyAccess.Find(properties, "Weight"), "heavy"))
                .Message, Does.Contain("whole number"));

            var boolean = new CustomPropertySchemaItem { Name = "Lit", Type = CustomPropertyType.Boolean, DefaultValue = string.Empty };
            CustomProperties.Schema.PropertyDefinitions.Add(boolean);
            PropertyDescriptor lit = PropertyAccess.Find(properties, "Lit");
            lit.SetValue(properties, true);
            Assert.That(properties.PropertyValues["Lit"].Value, Is.EqualTo("1"));
            lit.SetValue(properties, false);
            Assert.That(properties.PropertyValues.ContainsKey("Lit"), Is.False, "false is the default of a Boolean whose default is empty");
            PropertyAccess.Find(properties, "Weight").SetValue(properties, 3);
            Assert.That(properties.PropertyValues.ContainsKey("Weight"), Is.False, "the default");
        }

        // A stored text that does not read under the property's type (a text under a Number, as after a change of
        // the schema's type) is the text as it is stored, with a note, and a value can replace it
        [Test]
        public void AStoredValueThatDoesNotReadUnderItsTypeIsItsText()
        {
            CustomProperties properties = _character.Properties;
            properties.PropertyValues["Weight"].Value = "heavy";
            PropertyDescriptor weight = PropertyAccess.Find(properties, "Weight");

            Assert.That(PropertyAccess.Get(properties, "Weight"), Is.EqualTo("heavy"));
            Assert.That(PropertyAccess.Unreadable(properties, weight), Does.Contain("heavy").And.Contain("Number"));
            Assert.That(PropertyAccess.Unreadable(properties, PropertyAccess.Find(properties, "Comment")), Is.Null);
            Assert.That(PropertyAccess.Convert(properties, weight, 5), Is.EqualTo(5));
            Assert.That(PropertyAccess.Convert(properties, weight, "heavy"), Is.EqualTo("heavy"), "the value it has");
            Assert.DoesNotThrow(() => PropertyAccess.Describe(properties));
        }

        [Test]
        public void APropertyThatIsNotInTheGridIsNotFound()
        {
            string unknown = Assert.Throws<AGSEditorException>(() => PropertyAccess.Find(_character, "NoSuchProperty")).Message;
            Assert.That(unknown, Does.Contain("NoSuchProperty"));

            string hidden = Assert.Throws<AGSEditorException>(() => PropertyAccess.Find(_character, "EffectiveBaseline")).Message;
            Assert.That(hidden, Does.Contain("EffectiveBaseline"));

            Assert.Throws<AGSEditorException>(() => PropertyAccess.Get(_character, "Interactions"));
            Assert.That(Assert.Throws<AGSEditorException>(() => PropertyAccess.Find(_character, "event:SpeechColor")).Message,
                Does.Contain("event:SpeechColor"), "a property is no event");
            Assert.That(Assert.Throws<AGSEditorException>(() => PropertyAccess.Find(_character, "event:ScriptModule")).Message,
                Does.Contain("ScriptModule"), "the module's row is no event");
        }
    }
}
