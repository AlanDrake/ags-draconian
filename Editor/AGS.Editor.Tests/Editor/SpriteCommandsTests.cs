using AGS.Types;
using NUnit.Framework;
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// The commands of the sprite tools (ImportSpritesCommand, ReplaceSpritesCommand) on a CommandStack over a
    /// game in memory and the tests' sprite store: do, undo and redo with the same Sprite objects and pixels,
    /// what each takes back when the store fails, and the undo and redo that are refused after a change made
    /// outside the command, each without a change.
    /// </summary>
    [TestFixture]
    public class SpriteCommandsTests
    {
        private const string SHEET = @"C:\pictures\sheet.png";

        private Game _game;
        private FakeSpriteStore _store;
        private CommandStack _changes;
        private int _updates;

        [SetUp]
        public void SetUp()
        {
            _game = new Game();
            _game.RootSpriteFolder.Sprites.Add(new Sprite(1, 8, 8, 32, false));
            _game.RootSpriteFolder.Sprites.Add(new Sprite(2, 10, 12, 32, false) { ScriptName = "SPR_TWO" });
            _store = new FakeSpriteStore(() => _game);
            _store.Images[SHEET] = new Size(64, 32);
            _changes = new CommandStack();
            _updates = 0;
            _game.RootSpriteFolder.SpritesUpdated += () => _updates++;
        }

        private static Rectangle[] Cells(int count)
        {
            return Enumerable.Range(0, count).Select(i => new Rectangle(i * 16, 0, 16, 16)).ToArray();
        }

        private ImportSpritesCommand Import(string folder, int count, IList<string> names = null)
        {
            var command = new ImportSpritesCommand(_game, _store, folder, SHEET, Cells(count), names, SpriteImportTransparency.LeaveAsIs);
            _changes.Execute(command);
            return command;
        }

        private SpriteFolder Folder(string path)
        {
            SpriteFolder folder = _game.RootSpriteFolder;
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

        // The numbers of the game's sprites, as the model holds them
        private int[] Numbers()
        {
            return _game.RootSpriteFolder.GetAllSpritesFromAllSubFolders().Select(s => s.Number).OrderBy(n => n).ToArray();
        }

        // --- import ---

        [Test]
        public void AnImportMakesTheFoldersAndNamesItsSprites()
        {
            ImportSpritesCommand command = Import("Hero/Walk", 2, new[] { "spr_a", null });

            SpriteFolder walk = Folder("Hero/Walk");
            Assert.That(walk, Is.Not.Null);
            Assert.That(command.FolderCreated, Is.True);
            Assert.That(command.Sprites.Select(s => s.Number), Is.EqualTo(new[] { 3, 4 }));
            Assert.That(walk.Sprites, Is.EqualTo(command.Sprites));
            Assert.That(command.Sprites.Select(s => s.ScriptName), Is.EqualTo(new[] { "SPR_A", "" }));
            Assert.That(_store.PixelsOf(3), Is.EqualTo(SHEET + " 0,0,16,16"));
            Assert.That(_store.PixelsOf(4), Is.EqualTo(SHEET + " 16,0,16,16"));
            Assert.That(command.Description, Is.EqualTo("Import 2 sprites from sheet.png into sprite folder Hero/Walk"));
            Assert.That(command.Documents, Is.EqualTo(new[] { ProjectDocument.Game }));
            Assert.That(_updates, Is.EqualTo(1));
        }

        [Test]
        public void AnImportIntoAFolderThatExistsMakesNone()
        {
            ImportSpritesCommand command = Import("", 1);

            Assert.That(command.FolderCreated, Is.False);
            Assert.That(_game.RootSpriteFolder.Sprites.Last(), Is.SameAs(command.Sprites[0]));
            Assert.That(command.Description, Is.EqualTo("Import 1 sprite from sheet.png into the root sprite folder"));
        }

        // Undo keeps every sprite's pixels before it removes any, then removes them the last first; the folders it
        // made go. A redo puts the same objects back, with the pixels kept, and lets the kept pixels go
        [Test]
        public void AnUndoneImportIsMadeAgainWithTheSameSprites()
        {
            ImportSpritesCommand command = Import("Hero/Walk", 2, new[] { "SPR_A", null });
            Sprite[] made = command.Sprites.ToArray();
            SpriteFolder hero = Folder("Hero");
            SpriteFolder walk = Folder("Hero/Walk");
            made[0].ColorsLockedToRoom = 3; // what Put overwrites
            made[0].ColorDepth = 8;
            _store.Calls.Clear();

            _changes.Undo();

            Assert.That(_store.Calls, Is.EqualTo(new[] { "Keep 3", "Keep 4", "Remove 4", "Remove 3" }));
            Assert.That(Folder("Hero"), Is.Null, "the folders made are gone");
            Assert.That(Numbers(), Is.EqualTo(new[] { 1, 2 }));
            Assert.That(_store.PixelsOf(3), Is.Null);
            Assert.That(_updates, Is.EqualTo(2));
            _store.Calls.Clear();

            _changes.Redo();

            Assert.That(_store.Calls, Is.EqualTo(new[] { "Put 3 " + SHEET + " 0,0,16,16", "Put 4 " + SHEET + " 16,0,16,16" }));
            Assert.That(Folder("Hero"), Is.SameAs(hero));
            Assert.That(Folder("Hero/Walk"), Is.SameAs(walk));
            Assert.That(walk.Sprites[0], Is.SameAs(made[0]));
            Assert.That(walk.Sprites[1], Is.SameAs(made[1]));
            Assert.That(made[0].ScriptName, Is.EqualTo("SPR_A"));
            Assert.That(made[0].ColorsLockedToRoom, Is.EqualTo(3), "the sprite's own fields");
            Assert.That(made[0].ColorDepth, Is.EqualTo(8), "the sprite's own fields");
            Assert.That(_store.PixelsOf(4), Is.EqualTo(SHEET + " 16,0,16,16"));
            Assert.That(_updates, Is.EqualTo(3));

            _changes.Undo();
            _changes.Redo();
            Assert.That(Folder("Hero/Walk").Sprites, Is.EqualTo(made));
        }

        // A folder made by the import that holds something else at the undo stays
        [Test]
        public void AnUndoLeavesAFolderItMadeThatIsNotEmpty()
        {
            Import("Hero/Walk", 1);
            Folder("Hero").Sprites.Add(new Sprite(9, 4, 4));

            _changes.Undo();

            Assert.That(Folder("Hero"), Is.Not.Null);
            Assert.That(Folder("Hero/Walk"), Is.Null);
            _changes.Redo();
            Assert.That(Folder("Hero/Walk").Sprites.Count, Is.EqualTo(1));
        }

        [Test]
        public void AnUndoIsRefusedWhenASpriteLeftItsFolder()
        {
            ImportSpritesCommand command = Import("Hero", 2);
            Sprite moved = command.Sprites[1];
            Folder("Hero").Sprites.Remove(moved);
            _game.RootSpriteFolder.Sprites.Add(moved); // as a drag in the sprite manager
            _store.Calls.Clear();

            string message = Assert.Throws<AGSEditorException>(() => _changes.Undo()).Message;

            Assert.That(message, Does.Contain("sprite 4").And.Contain("refused").And.Contain(command.Description));
            Assert.That(_store.Calls, Is.Empty);
            Assert.That(Numbers(), Is.EqualTo(new[] { 1, 2, 3, 4 }));
            Assert.That(_changes.CanUndo, Is.True);
        }

        [Test]
        public void AnUndoIsRefusedWhileASpriteOfTheImportIsInUse()
        {
            ImportSpritesCommand command = Import("Hero", 3);
            // As the editor's delete would find it: set in the window, by no command of the stack
            _store.UsedBy[4] = "View 2, loop 0, frame 1";
            _store.UsedBy[5] = "GUI gMain, button btnOk";
            _store.Calls.Clear();

            string message = Assert.Throws<AGSEditorException>(() => _changes.Undo()).Message;

            Assert.That(message, Does.Contain("refused").And.Contain(command.Description));
            Assert.That(message, Does.Contain("sprite 4").And.Contain("View 2, loop 0, frame 1"));
            Assert.That(message, Does.Contain("sprite 5").And.Contain("GUI gMain, button btnOk"));
            Assert.That(_store.Calls.Where(c => !c.StartsWith("Uses")), Is.Empty, "nothing was changed");
            Assert.That(Numbers(), Is.EqualTo(new[] { 1, 2, 3, 4, 5 }));
            Assert.That(_changes.CanUndo, Is.True);

            _store.UsedBy.Clear();
            _changes.Undo();
            Assert.That(Numbers(), Is.EqualTo(new[] { 1, 2 }));
        }

        // A sprite of the import that is no longer the project's can never be taken out again: nothing changes and
        // the stack cuts its history
        [Test]
        public void AnUndoCutsTheHistoryWhenAnotherSpriteHasTheNumber()
        {
            ImportSpritesCommand command = Import("Hero", 1);
            // The sprite of the import deleted in the editor, and another one made with its number
            Folder("Hero").Sprites.Clear();
            Folder("Hero").Sprites.Add(new Sprite(3, 4, 4));
            _store.Calls.Clear();

            string message = Assert.Throws<AGSEditorException>(() => _changes.Undo()).Message;

            Assert.That(message, Does.Contain("sprite 3").And.Contain(command.Description).And.EndWith(CommandStack.HISTORY_CUT));
            Assert.That(Folder("Hero").Sprites.Count, Is.EqualTo(1));
            Assert.That(_store.Calls, Is.Empty);
            Assert.That(_changes.CanUndo, Is.False);
            Assert.That(_changes.IsUnsaved(ProjectDocument.Game), Is.True);
        }

        [Test]
        public void AnUndoOfAReplaceCutsTheHistoryWhenASpriteWasDeleted()
        {
            Replace(2);
            Sprite two = _game.RootSpriteFolder.FindSpriteByID(2, true);
            RemoveFromItsFolder(_game.RootSpriteFolder, two);
            _store.Calls.Clear();

            string message = Assert.Throws<AGSEditorException>(() => _changes.Undo()).Message;

            Assert.That(message, Does.Contain("sprite 2").And.Contain("undo").And.EndWith(CommandStack.HISTORY_CUT));
            Assert.That(_store.Calls, Is.Empty);
            Assert.That(_changes.CanUndo, Is.False);
        }

        private static void RemoveFromItsFolder(ISpriteFolder folder, Sprite sprite)
        {
            folder.Sprites.Remove(sprite);
            foreach (ISpriteFolder subFolder in folder.SubFolders)
            {
                RemoveFromItsFolder(subFolder, sprite);
            }
        }

        // A redo after the number or the name was taken, or after the folder went, is refused and changes nothing
        [Test]
        public void ARedoIsRefusedWhenANumberANameOrTheFolderWasTaken()
        {
            ImportSpritesCommand command = Import("Hero", 2, new[] { "SPR_A", "SPR_B" });
            _changes.Undo();
            _game.RootSpriteFolder.Sprites.Add(new Sprite(4, 4, 4));
            _store.Calls.Clear();

            Assert.That(Assert.Throws<AGSEditorException>(() => _changes.Redo()).Message, Does.Contain("4").And.Contain("redo"));
            Assert.That(_store.Calls, Is.Empty);
            Assert.That(Folder("Hero"), Is.Null);
            Assert.That(_changes.CanRedo, Is.True);

            _game.RootSpriteFolder.Sprites.RemoveAt(_game.RootSpriteFolder.Sprites.Count - 1);
            _game.RootSpriteFolder.Sprites[0].ScriptName = "SPR_B";
            Assert.That(Assert.Throws<AGSEditorException>(() => _changes.Redo()).Message, Does.Contain("SPR_B"));
            Assert.That(Folder("Hero"), Is.Null);

            _game.RootSpriteFolder.Sprites[0].ScriptName = "";
            _changes.Redo();
            Assert.That(Folder("Hero").Sprites, Is.EqualTo(command.Sprites));
        }

        [Test]
        public void ARedoIsRefusedWhenTheFolderLeftTheProject()
        {
            SpriteFolder parent = new SpriteFolder("Parent");
            _game.RootSpriteFolder.SubFolders.Add(parent);
            ImportSpritesCommand inner = new ImportSpritesCommand(_game, _store, "Parent", SHEET, Cells(1), null, SpriteImportTransparency.LeaveAsIs);
            _changes.Execute(inner);
            _changes.Undo();
            _game.RootSpriteFolder.SubFolders.Remove(parent);

            Assert.That(Assert.Throws<AGSEditorException>(() => _changes.Redo()).Message, Does.Contain("Parent"));
            Assert.That(_store.PixelsOf(inner.Sprites[0].Number), Is.Null);
        }

        // A Put that fails in a redo takes back the sprites put before it and the folders; the redo can run later
        [Test]
        public void ARedoThatFailsTakesBackWhatItPut()
        {
            ImportSpritesCommand command = Import("Hero", 2);
            _changes.Undo();
            _store.Calls.Clear();
            _store.FailNext("Put", "The sprite file is gone.", 1);

            Assert.That(Assert.Throws<AGSEditorException>(() => _changes.Redo()).Message, Is.EqualTo("The sprite file is gone."));

            Assert.That(_store.Calls, Is.EqualTo(new[] { "Put 3 " + SHEET + " 0,0,16,16", "Put 4 " + SHEET + " 16,0,16,16", "Remove 3" }));
            Assert.That(Folder("Hero"), Is.Null);
            Assert.That(Numbers(), Is.EqualTo(new[] { 1, 2 }));
            Assert.That(_store.PixelsOf(3), Is.Null);
            Assert.That(_changes.CanRedo, Is.True);

            _changes.Redo();
            Assert.That(Folder("Hero").Sprites, Is.EqualTo(command.Sprites));
            Assert.That(_store.PixelsOf(4), Is.EqualTo(SHEET + " 16,0,16,16"));
        }

        // The store takes back what it made; the command the folders it made
        [Test]
        public void AnImportThatFailsLeavesNoFolder()
        {
            _store.FailNext("Import", "No free sprite numbers are left.");
            var command = new ImportSpritesCommand(_game, _store, "Hero/Walk", SHEET, Cells(2), null, SpriteImportTransparency.LeaveAsIs);

            Assert.That(Assert.Throws<AGSEditorException>(() => _changes.Execute(command)).Message, Does.Contain("No free"));

            Assert.That(Folder("Hero"), Is.Null);
            Assert.That(_changes.CanUndo, Is.False);
            Assert.That(_updates, Is.EqualTo(0));
        }

        // A later change of a sprite made by the import (set on its script name) is undone and made again around the
        // import's own undo and redo: the redo needs the same object
        [Test]
        public void ASetOfAnImportedSpriteIsUndoneAndRedoneAroundTheImport()
        {
            ImportSpritesCommand import = Import("Hero", 1);
            SetPropertiesCommand set = SetPropertiesCommand.Create(_game, "Sprites/3", new[] { new KeyValuePair<string, object>("ScriptName", "spr_new") });
            _changes.Execute(set);

            _changes.Undo();
            _changes.Undo();
            Assert.That(Numbers(), Is.EqualTo(new[] { 1, 2 }));
            _changes.Redo();
            _changes.Redo();

            Assert.That(import.Sprites[0].ScriptName, Is.EqualTo("SPR_NEW"));
            Assert.That(Folder("Hero").Sprites[0], Is.SameAs(import.Sprites[0]));
        }

        // --- replace ---

        private ReplaceSpritesCommand Replace(params int[] numbers)
        {
            Sprite[] sprites = numbers.Select(n => _game.RootSpriteFolder.FindSpriteByID(n, true)).ToArray();
            var command = new ReplaceSpritesCommand(_game, _store, sprites, SHEET, Cells(numbers.Length), SpriteImportTransparency.TopLeft);
            _changes.Execute(command);
            return command;
        }

        [Test]
        public void AReplaceIsUndoneAndMadeAgain()
        {
            Sprite two = _game.RootSpriteFolder.FindSpriteByID(2, false);
            two.SourceFile = "old.png";
            ReplaceSpritesCommand command = Replace(2, 1);

            Assert.That(_store.Calls, Is.EqualTo(new[] { "Keep 2", "Keep 1", "Replace 2 " + SHEET + " 0,0,16,16 TopLeft", "Replace 1 " + SHEET + " 16,0,16,16 TopLeft" }));
            Assert.That(command.OldSizes, Is.EqualTo(new[] { new Size(10, 12), new Size(8, 8) }));
            Assert.That(two.Width, Is.EqualTo(16));
            Assert.That(command.Description, Is.EqualTo("Replace sprites 2 and 1 from sheet.png"));
            Assert.That(_updates, Is.EqualTo(1));
            two.SourceFile = "sheet.png"; // a change in the editor since; the fake's replace writes only the size
            _store.Calls.Clear();

            // The command checks what it left: the fields after the replace
            Assert.That(Assert.Throws<AGSEditorException>(() => _changes.Undo()).Message, Does.Contain("sprite 2").And.Contain("undo"));
            Assert.That(_store.Calls, Is.Empty);
            two.SourceFile = "old.png";

            _changes.Undo();
            Assert.That(_store.Calls, Is.EqualTo(new[] { "Keep 2", "Keep 1", "Put 2 sprite 2", "Put 1 sprite 1" }));
            Assert.That(new[] { two.Width, two.Height }, Is.EqualTo(new[] { 10, 12 }));
            Assert.That(two.SourceFile, Is.EqualTo("old.png"));
            Assert.That(_store.PixelsOf(2), Is.EqualTo("sprite 2"));
            _store.Calls.Clear();

            _changes.Redo();
            Assert.That(_store.Calls, Is.EqualTo(new[] { "Keep 2", "Keep 1", "Put 2 " + SHEET + " 0,0,16,16", "Put 1 " + SHEET + " 16,0,16,16" }));
            Assert.That(two.Width, Is.EqualTo(16));
            Assert.That(_store.PixelsOf(1), Is.EqualTo(SHEET + " 16,0,16,16"));
            Assert.That(_updates, Is.EqualTo(3));
        }

        [Test]
        public void ARedoOfAReplaceIsRefusedWhenASpriteChangedSinceTheUndo()
        {
            Replace(2);
            _changes.Undo();
            _game.RootSpriteFolder.FindSpriteByID(2, false).Width = 99;

            Assert.That(Assert.Throws<AGSEditorException>(() => _changes.Redo()).Message, Does.Contain("redo"));
            Assert.That(_store.PixelsOf(2), Is.EqualTo("sprite 2"));
        }

        // When the second replace fails, the first sprite gets its pixels and fields back, and nothing is on the stack
        [Test]
        public void AReplaceThatFailsPutsBackTheSpritesReplacedBeforeIt()
        {
            Sprite one = _game.RootSpriteFolder.FindSpriteByID(1, false);
            Sprite[] sprites = { one, new Sprite(7, 3, 3) };
            _game.RootSpriteFolder.Sprites.Add(sprites[1]);
            var command = new ReplaceSpritesCommand(_game, _store, sprites, SHEET, new[] { new Rectangle(0, 0, 16, 16), new Rectangle(60, 0, 16, 16) },
                SpriteImportTransparency.LeaveAsIs);

            Assert.That(Assert.Throws<AGSEditorException>(() => _changes.Execute(command)).Message, Does.Contain("not inside"));

            Assert.That(_store.PixelsOf(1), Is.EqualTo("sprite 1"));
            Assert.That(new[] { one.Width, one.Height }, Is.EqualTo(new[] { 8, 8 }));
            Assert.That(_changes.CanUndo, Is.False);
            Assert.That(_store.Calls.Last(), Is.EqualTo("Put 1 sprite 1"));
        }
    }
}
