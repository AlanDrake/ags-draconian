using AGS.Types;
using NUnit.Framework;
using System.Collections.Generic;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// The command that sets properties of one object (SetPropertiesCommand) on the sample project: what
    /// it reads and checks before it writes anything, the values left out because they are unchanged,
    /// all or nothing when a setter throws, the follow-ups, undo and the documents it names.
    /// </summary>
    [TestFixture]
    public class SetPropertiesCommandTests
    {
        private Game _game;
        private Character _character;

        [SetUp]
        public void SetUp()
        {
            _game = ProjectSamples.LoadGame();
            _character = _game.Characters.Single(c => c.ScriptName == "cOne");
            CustomColorConverter.ColorMode = _game.Settings.ColorDepth;
            AGSColor.ColorMapper = new GameColorMapper(_game);
        }

        [TearDown]
        public void TearDown()
        {
            ProjectSamples.ResetSharedState();
        }

        private static KeyValuePair<string, object>[] Values(params object[] nameValuePairs)
        {
            var values = new List<KeyValuePair<string, object>>();
            for (int i = 0; i < nameValuePairs.Length; i += 2)
            {
                values.Add(new KeyValuePair<string, object>((string)nameValuePairs[i], nameValuePairs[i + 1]));
            }
            return values.ToArray();
        }

        private SetPropertiesCommand Create(string path, params object[] nameValuePairs)
        {
            return SetPropertiesCommand.Create(_game, path, Values(nameValuePairs));
        }

        private string Refused(string path, params object[] nameValuePairs)
        {
            return Assert.Throws<AGSEditorException>(() => Create(path, nameValuePairs)).Message;
        }

        // A setter that keeps the value in its range (Opacity: 0 to 255) changes nothing: no command
        // stays on the stack
        [Test]
        public void ADoThatChangesNothingThrowsAndTheStackStaysAsItWas()
        {
            var stack = new CommandStack();
            Assert.That(_character.Opacity, Is.EqualTo(255));
            SetPropertiesCommand command = Create("Characters/cOne", "Opacity", 300);

            Assert.Throws<NothingChangedException>(() => stack.Execute(command));

            Assert.That(stack.CanUndo, Is.False);
            Assert.That(stack.UnsavedDocuments, Is.Empty);
            Assert.That(_character.Opacity, Is.EqualTo(255));
        }

        // The changes and the description are what the properties got
        [Test]
        public void TheChangesAreTheValuesThePropertiesGot()
        {
            _character.Opacity = 100;
            int delay = _character.AnimationDelay;
            Assert.That(delay, Is.Not.EqualTo(7));
            SetPropertiesCommand command = Create("Characters/cOne", "Opacity", 300, "AnimationDelay", 7);

            command.Do();

            Assert.That(command.Changes.Select(c => c.NewValue), Is.EqualTo(new object[] { 255, 7 }));
            Assert.That(command.Changes.Select(c => c.OldValue), Is.EqualTo(new object[] { 100, delay }));
            Assert.That(command.Description, Is.EqualTo("Set Characters/cOne Opacity to 255, AnimationDelay to 7"));
            command.Undo();
            Assert.That(_character.Opacity, Is.EqualTo(100));
            command.Do();
            Assert.That(_character.Opacity, Is.EqualTo(255));
        }

        // null is a text never set: a set of null puts it back, where the setter takes it; the empty text
        // is another value
        [Test]
        public void NullOnATextWritesNullAndUndoBringsTheTextBack()
        {
            string name = _character.DisplayName;
            Assert.That(name, Is.Not.Null.And.Not.Empty);
            var stack = new CommandStack();
            SetPropertiesCommand command = Create("Characters/cOne", "DisplayName", null);

            stack.Execute(command);

            Assert.That(_character.DisplayName, Is.Null);
            Assert.That(command.Changes[0].NewValue, Is.Null);
            Assert.That(command.Description, Is.EqualTo("Set Characters/cOne DisplayName to null"));
            stack.Undo();
            Assert.That(_character.DisplayName, Is.EqualTo(name));
        }

        [Test]
        public void NullOnATextNeverSetIsUnchangedAndTheEmptyTextIsAChange()
        {
            Assert.That(_game.Settings.DialogScriptSayFunction, Is.Null);

            Assert.That(Create("Settings", "DialogScriptSayFunction", null), Is.Null);
            Assert.That(Create("Settings", "DialogScriptSayFunction", ""), Is.Not.Null);
        }

        // A setter that needs a text (a script name's validation) refuses null: the command says so
        // plainly and leaves everything as it was; one that makes null the empty text is read back
        [Test]
        public void NullWhereTheSetterNeedsATextIsRefusedOrReadBack()
        {
            var stack = new CommandStack();
            string message = Assert.Throws<AGSEditorException>(() => stack.Execute(Create("Characters/cOne", "ScriptName", null))).Message;

            Assert.That(message, Is.EqualTo("Characters/cOne ScriptName: the property does not take null, only a text (the empty text too)."));
            Assert.That(_character.ScriptName, Is.EqualTo("cOne"));
            Assert.That(stack.CanUndo, Is.False);

            // A cursor's name setter writes null before it throws: the old name comes back
            MouseCursor walk = _game.Cursors[0];
            string walkName = walk.Name;
            Assert.Throws<AGSEditorException>(() => stack.Execute(Create("Cursors/0", "Name", null)));
            Assert.That(walk.Name, Is.EqualTo(walkName));

            Font font = _game.Fonts[0];
            string fontName = font.Name;
            Assert.That(Assert.Throws<AGSEditorException>(() => stack.Execute(Create("Fonts/0", "Name", null))).Message,
                Does.EndWith("the property does not take null, only a text (the empty text too)."), "a font's script ID is made from its name");
            Assert.That(font.Name, Is.EqualTo(fontName));

            SetPropertiesCommand sprite = Create("Sprites/SPR_CIRCLE", "ScriptName", null);
            stack.Execute(sprite);
            Assert.That(sprite.Changes[0].NewValue, Is.EqualTo(string.Empty), "the sprite's setter makes it empty");
        }

        // null is a text's only: a number, a bool, a color or a list refuses it with the property's name
        [TestCase("Characters/cOne", "AnimationDelay")]
        [TestCase("Characters/cOne", "Clickable")]
        [TestCase("Characters/cOne", "SpeechColor")]
        [TestCase("Characters/cOne", "StartingRoom")]
        [TestCase("DefaultSetup", "GraphicsFilter")]
        public void NullForAnythingButATextIsRefused(string path, string property)
        {
            Assert.That(Refused(path, property, null), Does.Contain(property).And.Contain("null"));
        }

        [Test]
        public void ACommandReadsTheOldValuesAndWritesNothingBeforeDo()
        {
            int oldDelay = _character.AnimationDelay;
            bool oldClickable = _character.Clickable;

            SetPropertiesCommand command = Create("Characters/cOne", "AnimationDelay", oldDelay + 1, "Clickable", (!oldClickable).ToString());

            Assert.That(_character.AnimationDelay, Is.EqualTo(oldDelay));
            Assert.That(command.Target, Is.SameAs(_character));
            Assert.That(command.Changes.Select(c => c.Name), Is.EqualTo(new[] { "AnimationDelay", "Clickable" }));
            Assert.That(command.Changes.Select(c => c.OldValue), Is.EqualTo(new object[] { oldDelay, oldClickable }));
            Assert.That(command.Changes.Select(c => c.NewValue), Is.EqualTo(new object[] { oldDelay + 1, !oldClickable }));
            Assert.That(command.Description, Is.EqualTo("Set Characters/cOne AnimationDelay to " + (oldDelay + 1) + ", Clickable to " + !oldClickable));
            Assert.That(command.Documents, Is.EqualTo(new[] { ProjectDocument.Game }));
        }

        // A view or sprite number is judged on what the property holds after the write, as the grid judges
        // it: a missing sprite takes back the whole command, the first value too
        [Test]
        public void AMissingSpriteAfterTheWriteTakesBackTheWholeCommand()
        {
            var item = (InventoryItem)EntityPaths.Resolve(_game, "InventoryItems/iInvItemOne");
            int hotspotX = item.HotspotX;
            int image = item.Image;
            var stack = new CommandStack();
            SetPropertiesCommand command = Create("InventoryItems/iInvItemOne", "HotspotX", hotspotX + 3, "Image", 4711);

            string message = Assert.Throws<AGSEditorException>(() => stack.Execute(command)).Message;

            Assert.That(message, Is.EqualTo("InventoryItems/iInvItemOne Image: There is no sprite 4711."));
            Assert.That(item.HotspotX, Is.EqualTo(hotspotX));
            Assert.That(item.Image, Is.EqualTo(image));
            Assert.That(stack.CanUndo, Is.False);
        }

        [Test]
        public void DoWritesAndUndoWritesTheOldValuesBack()
        {
            int oldDelay = _character.AnimationDelay;
            string oldName = _character.DisplayName;
            SetPropertiesCommand command = Create("Characters/1", "AnimationDelay", 14, "DisplayName", "Someone");

            command.Do();
            Assert.That(_character.AnimationDelay, Is.EqualTo(14));
            Assert.That(_character.DisplayName, Is.EqualTo("Someone"));

            command.Undo();
            Assert.That(_character.AnimationDelay, Is.EqualTo(oldDelay));
            Assert.That(_character.DisplayName, Is.EqualTo(oldName));
        }

        [Test]
        public void AnUnchangedValueIsLeftOutAndNothingChangedIsNoCommand()
        {
            SetPropertiesCommand command = Create("Characters/cOne", "AnimationDelay", _character.AnimationDelay, "DisplayName", "Someone");
            Assert.That(command.Changes.Select(c => c.Name), Is.EqualTo(new[] { "DisplayName" }));

            Assert.That(Create("Characters/cOne", "AnimationDelay", _character.AnimationDelay, "ScriptName", "cOne"), Is.Null);
        }

        [Test]
        public void ARefusalACheckOrAConversionStopsTheCommandBeforeAnyWrite()
        {
            int oldDelay = _character.AnimationDelay;

            Assert.That(Refused("Characters/cOne", "AnimationDelay", 3, "ID", 9), Does.Contain("ID").And.Contain("read-only"));
            Assert.That(Refused("Characters/cOne", "AnimationDelay", 3, "ScriptName", "cZero"), Does.Contain(EditRules.SCRIPT_NAME_USED));
            Assert.That(Refused("Characters/cOne", "AnimationDelay", 3, "Opacity", "opaque"), Does.Contain("Opacity"));
            Assert.That(Refused("Characters/cOne", "AnimationDelay", 3, "NoSuchProperty", 1), Does.Contain("NoSuchProperty"));
            Assert.That(Refused("Characters/cOne", "AnimationDelay", 3, "AnimationDelay", 4), Does.Contain("AnimationDelay"), "a property given twice");
            Assert.That(Refused("Characters/cNobody", "AnimationDelay", 3), Does.Contain("cNobody"));
            Assert.That(Refused("Settings", "GameTextEncoding", "UTF-8"), Does.Contain("GameTextEncoding"));

            Assert.That(_character.AnimationDelay, Is.EqualTo(oldDelay));
        }

        // ValidateScriptName in the setter throws for a name that starts with a digit; the color was
        // written first and is taken back
        [Test]
        public void ASetterThatThrowsTakesBackWhatWasWritten()
        {
            int oldDelay = _character.AnimationDelay;
            SetPropertiesCommand command = Create("Characters/cOne", "AnimationDelay", oldDelay + 1, "ScriptName", "1cOne");
            var stack = new CommandStack();

            string message = Assert.Throws<AGSEditorException>(() => stack.Execute(command)).Message;

            Assert.That(message, Does.Contain("ScriptName"));
            Assert.That(_character.AnimationDelay, Is.EqualTo(oldDelay));
            Assert.That(_character.ScriptName, Is.EqualTo("cOne"));
            Assert.That(stack.CanUndo, Is.False);
        }

        // The follow-up of the second value moves the other controls; undo takes it back before it
        // writes the old values, so that every control is where it was
        [Test]
        public void UndoTakesBackTheFollowUps()
        {
            GUI gui = _game.GUIs.Single(g => g.ScriptName == "gGui2");
            for (int i = 0; i < gui.Controls.Count; ++i)
            {
                gui.Controls[i].ZOrder = (i + 2) % gui.Controls.Count;
            }
            int[] before = gui.Controls.Select(c => c.ZOrder).ToArray();
            string oldFolder = _game.Settings.SaveGameFolderName;

            SetPropertiesCommand zOrder = Create("GUIs/gGui2/Controls/Button2", "Width", 77, "ZOrder", 99);
            zOrder.Do();
            Assert.That(gui.Controls.Select(c => c.ZOrder).OrderBy(z => z), Is.EqualTo(Enumerable.Range(0, gui.Controls.Count)));
            Assert.That(gui.Controls[0].ZOrder, Is.EqualTo(gui.Controls.Count - 1));
            zOrder.Undo();
            Assert.That(gui.Controls.Select(c => c.ZOrder), Is.EqualTo(before));

            SetPropertiesCommand title = Create("Settings", "GameName", "Another title");
            title.Do();
            Assert.That(_game.Settings.SaveGameFolderName, Is.EqualTo("Another title"));
            title.Undo();
            Assert.That(_game.Settings.SaveGameFolderName, Is.EqualTo(oldFolder));
        }

        // The setter of UniformMovementSpeed gives the axes the uniform speed when the X speed is 0
        [Test]
        public void UndoWritesBackWhatTheSetterAlsoWrote()
        {
            _character.UniformMovementSpeed = true;
            _character.MovementSpeed = 5;
            _character.MovementSpeedX = 0;
            _character.MovementSpeedY = 0;
            SetPropertiesCommand command = Create("Characters/cOne", "UniformMovementSpeed", false);

            command.Do();
            Assert.That(_character.MovementSpeedX, Is.EqualTo(5));
            Assert.That(_character.MovementSpeedY, Is.EqualTo(5));
            command.Undo();

            Assert.That(_character.UniformMovementSpeed, Is.True);
            Assert.That(_character.MovementSpeedX, Is.EqualTo(0));
            Assert.That(_character.MovementSpeedY, Is.EqualTo(0));
        }

        // The values of the properties that the object's state hides when the command is made are written
        // after the others; each group keeps the order given
        [Test]
        public void TheValuesOfHiddenPropertiesAreWrittenAfterTheOthers()
        {
            Assert.That(_character.UniformMovementSpeed, Is.True);
            SetPropertiesCommand command = Create("Characters/cOne", "MovementSpeedY", 4, "AnimationDelay", 9, "MovementSpeedX", 7,
                "UniformMovementSpeed", false, "Clickable", !_character.Clickable);

            Assert.That(command.Changes.Select(c => c.Name),
                Is.EqualTo(new[] { "AnimationDelay", "UniformMovementSpeed", "Clickable", "MovementSpeedY", "MovementSpeedX" }));
            command.Do();
            Assert.That(new[] { _character.MovementSpeedX, _character.MovementSpeedY }, Is.EqualTo(new[] { 7, 4 }));
            Assert.That(command.Changes.Select(c => c.Name).Last(), Is.EqualTo("MovementSpeedX"), "after Do too");
        }

        [Test]
        public void ADialogsOwnPropertyNamesTheDialogOnly()
        {
            Dialog dialog = _game.Dialogs[1];
            SetPropertiesCommand command = Create("Dialogs/dDialogWithParser", "ShowTextParser", !dialog.ShowTextParser);

            Assert.That(command.Documents, Is.EqualTo(new[] { ProjectDocument.Dialog(1) }));
            Assert.That(command.Description, Is.EqualTo("Set Dialogs/dDialogWithParser ShowTextParser to " + !dialog.ShowTextParser));
        }

        [Test]
        public void AnExecutedCommandMakesItsDocumentsUnsaved()
        {
            var stack = new CommandStack();

            stack.Execute(Create("Characters/cOne", "AnimationDelay", 21));

            Assert.That(stack.UnsavedDocuments, Is.EqualTo(new[] { ProjectDocument.Game }));
            stack.Undo();
            Assert.That(stack.UnsavedDocuments, Is.Empty);
        }

        // --- an undo or a redo after a later write that is not the command's (the grid, a pane) ---

        // The property no longer holds what the command wrote: the undo is refused with the property's name and writes
        // nothing; the stack keeps its position and what it calls unsaved
        [Test]
        public void AnUndoAfterAWriteOfTheSamePropertyIsRefused()
        {
            var stack = new CommandStack();
            int clickable = _character.Clickable ? 1 : 0;
            stack.Execute(Create("Characters/cOne", "AnimationDelay", 21, "Clickable", clickable == 0));
            _character.AnimationDelay = 30;

            AGSEditorException error = Assert.Throws<AGSEditorException>(() => stack.Undo());

            Assert.That(error.Message, Does.Contain("AnimationDelay").And.Contain("changed since"));
            Assert.That(_character.AnimationDelay, Is.EqualTo(30));
            Assert.That(_character.Clickable, Is.EqualTo(clickable == 0), "nothing was written");
            Assert.That(stack.CanUndo, Is.True);
            Assert.That(stack.Done.Count, Is.EqualTo(1));
            Assert.That(stack.IsUnsaved(ProjectDocument.Game), Is.True);

            _character.AnimationDelay = 21;
            stack.Undo();
            Assert.That(_character.Clickable, Is.EqualTo(clickable == 1), "with the value back, the undo goes through");
        }

        // A write of another property of the object does not stop the undo
        [Test]
        public void AnUndoAfterAWriteOfAnotherPropertyGoesThrough()
        {
            var stack = new CommandStack();
            int delay = _character.AnimationDelay;
            stack.Execute(Create("Characters/cOne", "AnimationDelay", delay + 5));
            _character.SpeechColor++;

            stack.Undo();

            Assert.That(_character.AnimationDelay, Is.EqualTo(delay));
        }

        // The redo is refused when the property no longer holds the value the undo wrote back
        [Test]
        public void ARedoAfterAWriteOfTheSamePropertyIsRefused()
        {
            var stack = new CommandStack();
            int delay = _character.AnimationDelay;
            stack.Execute(Create("Characters/cOne", "AnimationDelay", delay + 5));
            stack.Undo();
            _character.AnimationDelay = delay + 9;

            AGSEditorException error = Assert.Throws<AGSEditorException>(() => stack.Redo());

            Assert.That(error.Message, Does.Contain("AnimationDelay").And.Contain("changed since"));
            Assert.That(_character.AnimationDelay, Is.EqualTo(delay + 9));
            Assert.That(stack.CanRedo, Is.True);
            Assert.That(stack.CanUndo, Is.False);
        }

        // The character was deleted in the editor: the undo writes nothing into the object that is no longer the
        // game's, and the stack cuts its history, the earlier command of another object too; what was unsaved stays so
        [Test]
        public void AnUndoAfterTheObjectWasDeletedCutsTheHistory()
        {
            var stack = new CommandStack();
            stack.Execute(Create("Settings", "GameName", "Another name"));
            int delay = _character.AnimationDelay;
            stack.Execute(Create("Characters/cOne", "AnimationDelay", delay + 5));
            _game.Characters.Remove(_character);

            AGSEditorException error = Assert.Throws<AGSEditorException>(() => stack.Undo());

            Assert.That(error.Message, Does.Contain("Characters/cOne is no longer in the game").And.Contain("the undo of").And.EndWith(CommandStack.HISTORY_CUT));
            Assert.That(_character.AnimationDelay, Is.EqualTo(delay + 5), "nothing was written");
            Assert.That(stack.CanUndo, Is.False);
            Assert.That(_game.Settings.GameName, Is.EqualTo("Another name"), "the changes made stay");
            Assert.That(stack.IsUnsaved(ProjectDocument.Game), Is.True);
        }

        [Test]
        public void ARedoAfterTheObjectWasDeletedCutsTheHistory()
        {
            var stack = new CommandStack();
            int delay = _character.AnimationDelay;
            stack.Execute(Create("Characters/cOne", "AnimationDelay", delay + 5));
            stack.Undo();
            _game.Characters.Remove(_character);

            AGSEditorException error = Assert.Throws<AGSEditorException>(() => stack.Redo());

            Assert.That(error.Message, Does.Contain("Characters/cOne is no longer in the game").And.Contain("the redo of"));
            Assert.That(_character.AnimationDelay, Is.EqualTo(delay));
            Assert.That(stack.CanRedo, Is.False);
        }

        // The object is looked for by reference: a rename in the editor, or the command's own, leaves the path's name
        // behind and the undo goes through
        [Test]
        public void AnUndoAfterARenameOfTheObjectGoesThrough()
        {
            var stack = new CommandStack();
            int delay = _character.AnimationDelay;
            stack.Execute(Create("Characters/cOne", "AnimationDelay", delay + 5));
            stack.Execute(Create("Characters/cOne", "ScriptName", "cRenamed"));
            stack.Execute(Create("Characters/cRenamed", "Clickable", !_character.Clickable));
            _character.ScriptName = "cRenamedInTheEditor";
            stack.Undo();
            _character.ScriptName = "cRenamed";

            stack.Undo();
            stack.Undo();

            Assert.That(_character.ScriptName, Is.EqualTo("cOne"));
            Assert.That(_character.AnimationDelay, Is.EqualTo(delay));
            stack.Redo();
            Assert.That(_character.AnimationDelay, Is.EqualTo(delay + 5));
        }
    }
}
