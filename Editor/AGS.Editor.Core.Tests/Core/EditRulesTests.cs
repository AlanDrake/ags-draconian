using AGS.Types;
using NUnit.Framework;
using System;
using System.ComponentModel;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// The model part of the editor's property handlers (EditRules) on the sample project: the script
    /// name checks with their per-type cases, the follow-ups after a write and what takes them back, the
    /// properties that a set refuses, and the cursors' interaction schema. A room is read from the sample's
    /// data.xml (ProjectRooms.Open), whose folder is the current directory; nothing is written.
    /// </summary>
    [TestFixture]
    public class EditRulesTests
    {
        private Game _game;
        private string _oldDirectory;

        [SetUp]
        public void SetUp()
        {
            _game = ProjectSamples.LoadGame();
            _oldDirectory = System.IO.Directory.GetCurrentDirectory();
            System.IO.Directory.SetCurrentDirectory(System.IO.Path.GetDirectoryName(ProjectSamples.FindFile(ProjectSamples.GameFile)));
        }

        [TearDown]
        public void TearDown()
        {
            System.IO.Directory.SetCurrentDirectory(_oldDirectory);
            ProjectSamples.ResetSharedState();
        }

        private T Find<T>(string path)
        {
            return (T)EntityPaths.Resolve(_game, path);
        }

        private string Check(string path, string property, object value)
        {
            return EditRules.Check(_game, EntityPaths.Resolve(_game, path), property, value);
        }

        private string Refusal(object target, string property)
        {
            PropertyDescriptor descriptor = TypeDescriptor.GetProperties(target)[property];
            Assert.That(descriptor, Is.Not.Null, property);
            return EditRules.Refusal(target, descriptor);
        }

        // --- the script name checks ---

        [TestCase("Characters/cOne", "cZero")]
        [TestCase("InventoryItems/iDummy1", "iInvItemOne")]
        [TestCase("Dialogs/dDialog1", "dDialogWithParser")]
        [TestCase("AudioClips/aSilence_1sec_01", "aSilence_1sec_02")]
        [TestCase("GUIs/gGui2", "gTextWindow1")]
        [TestCase("GUIs/gGui2/Controls/Button2", "Label1")]
        [TestCase("Views/VIEW1", "VDYNAMIC")]
        [TestCase("Sprites/2", "SPR_CIRCLE")]
        [TestCase("Characters/cOne", "character")]
        public void ANameThatIsUsedIsRefused(string path, string name)
        {
            Assert.That(Check(path, "ScriptName", name), Is.EqualTo(EditRules.SCRIPT_NAME_USED));
        }

        [TestCase("Characters/cOne", "cOne")]
        [TestCase("Characters/cOne", "cNew")]
        [TestCase("GUIs/gGui2/Controls/Button2", "Button3")]
        [TestCase("Sprites/2", "SPR_NEW")]
        [TestCase("Characters/cOne", "")]
        public void ANameThatIsFreeOrTheObjectsOwnIsTaken(string path, string name)
        {
            Assert.That(Check(path, "ScriptName", name), Is.Null);
        }

        // AGS declares a character's name without its c, in upper case (cEgo: EGO); VIEW1 is a view's
        // name, which compares in upper case
        [Test]
        public void ACharactersNameIsAlsoCheckedWithoutItsC()
        {
            Assert.That(Check("Characters/cOne", "ScriptName", "cview1"), Is.EqualTo(EditRules.SCRIPT_NAME_USED));
            Assert.That(Check("InventoryItems/iDummy1", "ScriptName", "cview1"), Is.Null, "no such case for an item");
        }

        // gZero: the constant ZERO, and cZero declares ZERO too
        [Test]
        public void AGUIsNameIsAlsoCheckedWithoutItsGAndThroughItsAlias()
        {
            Assert.That(Check("GUIs/gGui2", "ScriptName", "gZero"), Is.EqualTo(EditRules.SCRIPT_NAME_USED));
            Assert.That(Check("GUIs/gGui2", "Name", "gZero"), Is.EqualTo(EditRules.SCRIPT_NAME_USED), "Name is ScriptName");
            Assert.That(Check("GUIs/gGui2", "Name", "gTextWindow1"), Is.EqualTo(EditRules.SCRIPT_NAME_USED));
            Assert.That(Check("GUIs/gGui2/Controls/Button2", "ScriptName", "gZero"), Is.Null, "no such case for a control");
        }

        // The window run's sequence: cZero renamed cMcpProbe (MCPPROBE), then gGui2 to gMcpProbe
        [Test]
        public void AGUIsNameIsRefusedWhenACharacterDeclaresItWithoutItsG()
        {
            Assert.That(Check("GUIs/gGui2", "ScriptName", "gMcpProbe"), Is.Null);
            Find<Character>("Characters/cZero").ScriptName = "cMcpProbe";
            Assert.That(Check("GUIs/gGui2", "ScriptName", "gMcpProbe"), Is.EqualTo(EditRules.SCRIPT_NAME_USED));
        }

        // A view's and a sprite's names are compared as the script declares them, in upper case
        [Test]
        public void AViewsAndASpritesNamesAreCheckedInUpperCase()
        {
            Assert.That(Check("Views/VIEW1", "ScriptName", "spr_circle"), Is.EqualTo(EditRules.SCRIPT_NAME_USED));
            Assert.That(Check("Sprites/2", "ScriptName", "spr_circle"), Is.EqualTo(EditRules.SCRIPT_NAME_USED));
            Assert.That(Check("InventoryItems/iDummy1", "ScriptName", "spr_circle"), Is.Null);
        }

        // A property that the grid edits with the view or sprite selector takes a number the game has, or
        // 0 for none
        [TestCase("Characters/cOne", "NormalView", 999, "There is no view 999.")]
        [TestCase("Characters/cOne", "SpeechView", -1, "There is no view -1.")]
        [TestCase("Cursors/0", "View", 999, "There is no view 999.")]
        [TestCase("InventoryItems/iInvItemOne", "Image", 4711, "There is no sprite 4711.")]
        [TestCase("Cursors/0", "Image", 4711, "There is no sprite 4711.")]
        [TestCase("Views/VIEW1/Loops/0/Frames/0", "Image", -3, "There is no sprite -3.")]
        [TestCase("Settings", "DialogOptionsBullet", 4711, "There is no sprite 4711.")]
        public void AViewOrASpriteThatTheGameDoesNotHaveIsRefused(string path, string property, int value, string message)
        {
            Assert.That(Check(path, property, value), Is.EqualTo(message));
        }

        [Test]
        public void AViewOrASpriteThatTheGameHasOrNoneIsTaken()
        {
            int view = _game.ViewFlatList.Last().ID;
            int sprite = _game.RootSpriteFolder.GetAllSpritesFromAllSubFolders().Max(s => s.Number);
            Assert.That(Check("Characters/cOne", "NormalView", view), Is.Null);
            Assert.That(Check("Characters/cOne", "NormalView", 0), Is.Null, "none");
            Assert.That(Check("InventoryItems/iInvItemOne", "Image", sprite), Is.Null);
            Assert.That(Check("InventoryItems/iInvItemOne", "Image", 0), Is.Null, "none");
            Assert.That(Check("Characters/cOne", "AnimationDelay", 999), Is.Null, "a number of no kind");
        }

        [Test]
        public void OtherPropertiesHaveNoCheck()
        {
            Assert.That(Check("Characters/cOne", "DisplayName", "cZero"), Is.Null);
            Assert.That(Check("Settings", "GameName", "cZero"), Is.Null);
        }

        // --- the follow-ups ---

        [Test]
        public void ACursorsEventFollowsItsName()
        {
            MouseCursor cursor = Find<MouseCursor>("Cursors/0");
            cursor.CreateEvent = true;
            EditRules.SyncCursorsWithInteractionSchema(_game.Cursors, InteractionSchema.Instance);
            InteractionEvent[] before = InteractionSchema.Instance.Events;
            string oldName = cursor.Name;

            cursor.Name = "Stroll";
            Action takeBack = EditRules.Applied(_game, cursor, "Name", oldName);

            Assert.That(InteractionSchema.Instance.Events.Select(e => e.EventName), Does.Contain("Stroll"));
            Assert.That(takeBack, Is.Not.Null);
            takeBack();
            Assert.That(InteractionSchema.Instance.Events, Is.SameAs(before));
        }

        [TestCase("CreateEvent")]
        [TestCase("EventLabel")]
        [TestCase("EventFunctionName")]
        public void TheCursorsEventPropertiesSyncTheSchema(string property)
        {
            MouseCursor cursor = Find<MouseCursor>("Cursors/1");
            InteractionEvent[] before = InteractionSchema.Instance.Events;

            Action takeBack = EditRules.Applied(_game, cursor, property, null);

            Assert.That(InteractionSchema.Instance.Events, Is.Not.SameAs(before));
            takeBack();
            Assert.That(InteractionSchema.Instance.Events, Is.SameAs(before));
        }

        [Test]
        public void ADialogsReferenceFollowsItsScriptName()
        {
            Dialog dialog = Find<Dialog>("Dialogs/dDialog1");
            DialogRef reference = _game.DialogFlatList.Single(r => r.Dialog == dialog);

            dialog.ScriptName = "dRenamed";
            Action takeBack = EditRules.Applied(_game, dialog, "ScriptName", "dDialog1");

            Assert.That(reference.ScriptName, Is.EqualTo("dRenamed"));
            takeBack();
            Assert.That(reference.ScriptName, Is.EqualTo("dDialog1"));
        }

        // GUIEditor.UpdateControlsZOrder as it was: the control moves, the controls between shift by one
        [Test]
        public void AControlsZOrderShiftsTheControlsBetween()
        {
            GUI gui = Find<GUI>("GUIs/gGui2");
            for (int i = 0; i < gui.Controls.Count; ++i)
            {
                gui.Controls[i].ZOrder = i;
            }
            GUIControl moved = gui.Controls[1];

            moved.ZOrder = 4;
            Action takeBack = EditRules.Applied(_game, moved, "ZOrder", 1);

            Assert.That(gui.Controls.Select(c => c.ZOrder), Is.EqualTo(new[] { 0, 4, 1, 2, 3, 5 }));
            takeBack();
            Assert.That(gui.Controls.Select(c => c.ZOrder), Is.EqualTo(new[] { 0, 4, 2, 3, 4, 5 }), "as before the follow-up");
        }

        [Test]
        public void AZOrderBeyondTheControlsIsClamped()
        {
            GUI gui = Find<GUI>("GUIs/gGui2");
            for (int i = 0; i < gui.Controls.Count; ++i)
            {
                gui.Controls[i].ZOrder = i;
            }
            GUIControl moved = gui.Controls[0];

            moved.ZOrder = 99;
            EditRules.Applied(_game, moved, "ZOrder", 0);
            Assert.That(gui.Controls.Select(c => c.ZOrder), Is.EqualTo(new[] { 5, 0, 1, 2, 3, 4 }));

            moved.ZOrder = -7;
            EditRules.Applied(_game, moved, "ZOrder", 5);
            Assert.That(gui.Controls.Select(c => c.ZOrder), Is.EqualTo(new[] { 0, 1, 2, 3, 4, 5 }));
        }

        [Test]
        public void TheSaveFolderFollowsTheGameTitle()
        {
            _game.Settings.SaveGameFolderName = "Folder";
            string oldTitle = _game.Settings.GameName;

            _game.Settings.GameName = "New title";
            Action takeBack = EditRules.Applied(_game, _game.Settings, "GameName", oldTitle);

            Assert.That(_game.Settings.SaveGameFolderName, Is.EqualTo("New title"));
            takeBack();
            Assert.That(_game.Settings.SaveGameFolderName, Is.EqualTo("Folder"), "not the old title");
        }

        private GUIButton Button()
        {
            return Find<GUIButton>("GUIs/gGui2/Controls/Button2");
        }

        // A sprite of the game whose size is not the button's
        private Sprite SpriteOfAnotherSize(GUIButton button)
        {
            return _game.RootSpriteFolder.GetAllSpritesFromAllSubFolders()
                .First(s => s.Number > 0 && s.Number != button.Image && s.Width > 0 && s.Height > 0 &&
                    (s.Width != button.Width || s.Height != button.Height));
        }

        // The GUI editor's handler as it was: the button takes the size of its new image, from the model's
        // sprite (equal to the sprite file's, LOG.md "6.3: the second slice's inventories and probes")
        [Test]
        public void AButtonTakesTheSizeOfItsNewImage()
        {
            GUIButton button = Button();
            Sprite sprite = SpriteOfAnotherSize(button);
            int oldImage = button.Image;
            int width = button.Width;
            int height = button.Height;

            button.Image = sprite.Number;
            Action takeBack = EditRules.Applied(_game, button, "Image", oldImage);

            Assert.That(button.Width, Is.EqualTo(sprite.Width));
            Assert.That(button.Height, Is.EqualTo(sprite.Height));
            Assert.That(takeBack, Is.Not.Null);
            takeBack();
            Assert.That(button.Width, Is.EqualTo(width));
            Assert.That(button.Height, Is.EqualTo(height));
            Assert.That(button.Image, Is.EqualTo(sprite.Number), "the image is the write's, not the follow-up's");
        }

        // No image, the image it had, a sprite the game does not have (refused after the follow-up), a
        // sprite without a size, and no old value: the grid gives none for several buttons whose images
        // differed, and the handler then resized none (it threw on the null)
        [Test]
        public void AButtonKeepsItsSizeWithoutANewImageOfASize()
        {
            GUIButton button = Button();
            Sprite sprite = SpriteOfAnotherSize(button);
            int width = button.Width;
            int height = button.Height;

            button.Image = 0;
            Assert.That(EditRules.Applied(_game, button, "Image", sprite.Number), Is.Null, "no image");
            button.Image = sprite.Number;
            Assert.That(EditRules.Applied(_game, button, "Image", sprite.Number), Is.Null, "the image it had");
            Assert.That(EditRules.Applied(_game, button, "Image", null), Is.Null, "no old value");
            button.Image = 4711;
            Assert.That(EditRules.Applied(_game, button, "Image", 0), Is.Null, "no such sprite");
            sprite.Width = 0;
            button.Image = sprite.Number;
            Assert.That(EditRules.Applied(_game, button, "Image", 0), Is.Null, "a sprite without a size");

            Assert.That(button.Width, Is.EqualTo(width));
            Assert.That(button.Height, Is.EqualTo(height));
            Assert.That(EditRules.Applied(_game, button, "MouseoverImage", 0), Is.Null, "the other images give no size");
        }

        [Test]
        public void OtherPropertiesHaveNoFollowUp()
        {
            Assert.That(EditRules.Applied(_game, Find<Character>("Characters/cOne"), "ScriptName", "cOne"), Is.Null);
            Assert.That(EditRules.Applied(_game, _game.Settings, "DebugMode", false), Is.Null);
        }

        // --- the refusals ---

        [Test]
        public void WhatAsksAQuestionRenamesFilesOrNeedsNativeCodeIsRefused()
        {
            Assert.That(Refusal(_game.Settings, "ColorDepth"), Is.Null, "set takes the color depth and remaps the colors (Applied)");
            Assert.That(Refusal(_game.Settings, "CustomResolution"), Is.Null, "set takes the resolution; the GUIs' resize is a command of its own");
            Assert.That(Refusal(_game.Settings, "GameTextEncoding"), Is.Not.Null);
            Assert.That(Refusal(Find<Dialog>("Dialogs/dDialog1"), "ScriptName"), Is.Null, "set takes a dialog's name and moves its files");
            Assert.That(Refusal(_game.Fonts[0], "FontFileName"), Is.Not.Null);
            Script script = _game.RootScriptFolder.AllScriptsFlat.First();
            Assert.That(Refusal(script, "Name"), Is.Not.Null);
        }

        // A room's number names its files, which the editor renames; its mask resolution is a question and a
        // rescale of the masks. The rest of a room is taken
        [Test]
        public void ARoomsNumberAndMaskResolutionAreRefused()
        {
            Room room = Find<Room>("Rooms/1");

            Assert.That(Refusal(room, "Number"), Does.StartWith("a room's number").And.Contain("set does not change it").And.Contain("files"));
            Assert.That(Refusal(room, "MaskResolution"), Does.StartWith("the resolution of a room's masks").And.Contain("set does not change it")
                .And.Contain("asks"));
            Assert.That(Refusal(room, "Description"), Is.Null);
            Assert.That(Refusal(room, "DebugOnly"), Is.Null);
            Assert.That(Refusal(room, "BackgroundAnimationDelay"), Is.Null);
            Assert.That(Refusal(room, "Width"), Does.Contain("read-only"));
            Assert.That(Refusal(Find<RoomObject>("Rooms/1/Objects/oDoor"), "ScriptName"), Is.Null);
            Assert.That(Refusal(Find<RoomRegion>("Rooms/1/Regions/1"), "LightLevel"), Is.Null);
        }

        // An object's and a hotspot's script name are checked against the game's names and the room's, as the
        // save of a room checks them; the editor checks no other room entity's
        [TestCase("Rooms/1/Objects/oKey", "oDoor")]
        [TestCase("Rooms/1/Objects/oKey", "hWindow")]
        [TestCase("Rooms/1/Objects/oKey", "cOne")]
        [TestCase("Rooms/1/Objects/oKey", "gGui2")]
        [TestCase("Rooms/1/Hotspots/hFloor", "hWindow")]
        [TestCase("Rooms/1/Hotspots/hFloor", "oKey")]
        [TestCase("Rooms/1/Hotspots/hFloor", "iInvItemOne")]
        public void ARoomObjectsOrHotspotsNameThatIsUsedIsRefused(string path, string name)
        {
            Assert.That(Check(path, "ScriptName", name), Is.EqualTo(EditRules.SCRIPT_NAME_USED));
        }

        [TestCase("Rooms/1/Objects/oKey", "oKey")]
        [TestCase("Rooms/1/Objects/oKey", "oNew")]
        [TestCase("Rooms/1/Objects/oKey", "")]
        [TestCase("Rooms/1/Regions/1", "oDoor")]
        [TestCase("Rooms/1/WalkableAreas/1", "hWindow")]
        [TestCase("Rooms/1/WalkBehinds/1", "cOne")]
        public void ARoomNameThatIsFreeOrNotCheckedIsTaken(string path, string name)
        {
            Assert.That(Check(path, "ScriptName", name), Is.Null);
        }

        // The description and Debug only of a room are also the game's room's (Game.agf), which the room
        // editor copies; the take-back restores them
        [TestCase("Description", "A described room")]
        [TestCase("DebugOnly", true)]
        public void ARoomsDescriptionAndDebugOnlyGoIntoTheGamesRoom(string property, object value)
        {
            Room room = Find<Room>("Rooms/1");
            UnloadedRoom listed = _game.FindRoomByID(1);
            PropertyDescriptor descriptor = TypeDescriptor.GetProperties(room)[property];
            object old = descriptor.GetValue(room);
            Assert.That(descriptor.GetValue(listed), Is.EqualTo(old));

            descriptor.SetValue(room, value);
            Action takeBack = EditRules.Applied(_game, room, property, old);

            Assert.That(descriptor.GetValue(listed), Is.EqualTo(value));
            takeBack();
            Assert.That(descriptor.GetValue(listed), Is.EqualTo(old));
            Assert.That(EditRules.Applied(_game, room, "BackgroundAnimationDelay", 7), Is.Null, "another property");
        }

        // An object's switch of its own baseline writes the baseline
        [Test]
        public void TheBaselineSwitchWritesTheBaseline()
        {
            Assert.That(EditRules.AlsoWrittenBySetter(Find<RoomObject>("Rooms/1/Objects/oDoor"), "BaselineOverridden"), Is.EqualTo(new[] { "Baseline" }));
        }

        [Test]
        public void AReadOnlyOrObjectValuedPropertyIsRefused()
        {
            Character character = Find<Character>("Characters/cOne");
            Assert.That(Refusal(character, "ID"), Does.Contain("read-only"));
            Assert.That(Refusal(character, "Properties"), Is.Not.Null);
            Assert.That(Refusal(character, "GraphicAnchor"), Is.Not.Null, "the grid edits its parts");
        }

        [Test]
        public void AnOrdinaryPropertyIsNotRefused()
        {
            Assert.That(Refusal(_game.Settings, "GameName"), Is.Null);
            Assert.That(Refusal(Find<Character>("Characters/cOne"), "ScriptName"), Is.Null);
            Assert.That(Refusal(Find<Dialog>("Dialogs/dDialog1"), "ShowTextParser"), Is.Null);
            Assert.That(Refusal(Find<GUIControl>("GUIs/gGui2/Controls/Button2"), "MouseoverImage"), Is.Null);
            Assert.That(Refusal(Find<GUIControl>("GUIs/gGui2/Controls/Button2"), "Image"), Is.Null, "the size follows in EditRules.Applied");
            Assert.That(Refusal(Find<GUIControl>("GUIs/gGui2/Controls/Button2"), "ZOrder"), Is.Null);
        }

        // --- the interaction schema ---

        [Test]
        public void TheSchemaHasAnEventPerCursorThatCreatesOne()
        {
            foreach (MouseCursor cursor in _game.Cursors)
            {
                cursor.CreateEvent = cursor.ID != 1;
            }
            _game.Cursors[0].EventLabel = "Go";
            _game.Cursors[0].EventFunctionName = "";
            _game.Cursors[2].EventLabel = "";
            _game.Cursors[2].EventFunctionName = "Use";

            EditRules.SyncCursorsWithInteractionSchema(_game.Cursors, InteractionSchema.Instance);

            InteractionEvent[] events = InteractionSchema.Instance.Events;
            Assert.That(events.Select(e => e.Index), Is.EqualTo(new[] { 0, 2 }));
            Assert.That(events[0].EventName, Is.EqualTo("Walk_to"));
            Assert.That(events[0].DisplayName, Is.EqualTo("Go"));
            Assert.That(events[0].FunctionSuffix, Is.EqualTo("Walk_to"));
            Assert.That(events[1].DisplayName, Is.EqualTo(_game.Cursors[2].Name));
            Assert.That(events[1].FunctionSuffix, Is.EqualTo("Use"));
        }
    }
}
