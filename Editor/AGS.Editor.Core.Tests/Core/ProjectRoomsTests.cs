using AGS.Types;
using NUnit.Framework;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// The rooms held in memory (ProjectRooms) on the sample project loaded with ProjectFile.Load and saved
    /// once: one instance per room number, read from its data.xml with the load's fix-ups; the save of its
    /// data.xml, its checks and its stamp; a room's file against what a save would write; the refresh of a
    /// room whose file changed on disk and the conflict of a modified one; the rooms that ProjectFile.Save
    /// writes; and what is not seen, a write into a held room that does not mark it modified.
    /// </summary>
    [TestFixture]
    public class ProjectRoomsTests
    {
        private string _oldDirectory;
        private string _testDir;
        private TestProject _project;
        private Game _game;

        [SetUp]
        public void SetUp()
        {
            _oldDirectory = Directory.GetCurrentDirectory();
            _testDir = Path.Combine(Path.GetTempPath(), "ags-rooms-test-" + Path.GetRandomFileName());
            _project = TestProject.Load(Path.Combine(_testDir, "Project"));
            _game = _project.Game;
            _project.Enter();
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

        private string DataFile(int number)
        {
            return Path.Combine(_project.Directory, "Rooms", number.ToString(), "data.xml");
        }

        private static KeyValuePair<string, object>[] One(string name, object value)
        {
            return new[] { new KeyValuePair<string, object>(name, value) };
        }

        // --- Open ---

        [Test]
        public void OpenGivesOneInstancePerRoomNumberReadFromItsFile()
        {
            UnloadedRoom listed = _game.FindRoomByID(1);
            listed.DebugOnly = true;

            Room room = ProjectRooms.Open(_game, 1);

            Assert.That(ProjectRooms.Open(_game, 1), Is.SameAs(room));
            Assert.That(_game.HeldRooms.Values, Is.EqualTo(new[] { room }));
            Assert.That(room.Number, Is.EqualTo(1));
            Assert.That(room.Objects.Select(o => o.ScriptName), Does.Contain("oDoor").And.Contain("oKey"));
            Assert.That(room.DebugOnly, Is.True, "the game's, which data.xml does not hold");
            Assert.That(room.Script, Is.SameAs(listed.Script), "the script of the game's room");
            Assert.That(room.Modified, Is.False);
            Assert.That(room.DataFileStamp, Is.EqualTo(FileStamp.Read(room.DataFileName)));
            Assert.That(ProjectRooms.DataFileIsCurrent(room), Is.True, "the sample's room is in the editor's format");
        }

        [Test]
        public void ARoomDroppedIsReadAgainAtItsNextOpen()
        {
            Room first = ProjectRooms.Open(_game, 1);
            first.BackgroundAnimationDelay = 42;

            ProjectRooms.Drop(_game, 1);
            Room again = ProjectRooms.Open(_game, 1);

            Assert.That(again, Is.Not.SameAs(first));
            Assert.That(again.BackgroundAnimationDelay, Is.EqualTo(7), "the file's");
        }

        [Test]
        public void ARoomWithoutItsDataFileCannotBeOpened()
        {
            UnloadedRoom second = _game.FindRoomByID(2);

            string message = Assert.Throws<AGSEditorException>(() => ProjectRooms.Open(_game, 2)).Message;

            Assert.That(message, Does.Contain(second.DataFileName).And.Contain("2"));
            Assert.That(_game.HeldRooms, Is.Empty);
            Assert.That(Assert.Throws<AGSEditorException>(() => ProjectRooms.Open(_game, 9)).Message, Does.Contain("9"), "a room the game does not have");
        }

        [Test]
        public void AnUnreadableDataFileCannotBeOpened()
        {
            File.WriteAllText(DataFile(1), "<Room");

            Assert.That(Assert.Throws<AGSEditorException>(() => ProjectRooms.Open(_game, 1)).Message, Does.Contain(_game.FindRoomByID(1).DataFileName));
            Assert.That(_game.HeldRooms, Is.Empty);
        }

        [Test]
        public void TheSecondRoomIsMadeFromTheFirst()
        {
            _project.AddRoomFromTheFirst(2);

            Room room = ProjectRooms.Open(_game, 2);

            Assert.That(room.Number, Is.EqualTo(2));
            Assert.That(ProjectRooms.DataFileIsCurrent(room), Is.True);
        }

        // The fix-ups of the editor's load of a room: the value ranges of a room older than 4.0.0.34, and the
        // custom properties that the schema does not have. A read never makes a room unsaved: the fix-ups reach
        // the file when the room is saved for another reason
        [Test]
        public void OpenUpgradesAnOlderRoomAndLeavesItUnmodified()
        {
            _project.EditRoomOutside(1, room => room.Regions[1].LightLevel = 150);
            File.WriteAllText(DataFile(1), File.ReadAllText(DataFile(1)).Replace("Version=\"" + Room.LATEST_XML_VERSION + "\"", "Version=\"4.0.0.27\""));

            Room opened = ProjectRooms.Open(_game, 1);

            Assert.That(opened.Regions[1].LightLevel, Is.EqualTo((150 - 100) * 255 / 100));
            Assert.That(opened.Modified, Is.False);
            ProjectRooms.Drop(_game, 1);
            Assert.That(ProjectRooms.Open(_game, 1).Regions[1].LightLevel, Is.EqualTo((150 - 100) * 255 / 100), "the same at each read");
        }

        [Test]
        public void OpenDropsTheCustomPropertiesThatTheSchemaDoesNotHave()
        {
            File.WriteAllText(DataFile(1), File.ReadAllText(DataFile(1)).Replace("<Name>Comment</Name>", "<Name>Gone</Name>"));

            Room opened = ProjectRooms.Open(_game, 1);

            Assert.That(opened.Properties.PropertyValues.Keys, Does.Not.Contain("Gone"));
            Assert.That(opened.Modified, Is.False);
        }

        // A file that a save would not write as it is (here another indentation) opens unmodified
        [Test]
        public void ARoomFileInAnotherFormOpensUnmodified()
        {
            File.WriteAllText(DataFile(1), File.ReadAllText(DataFile(1)).Replace("\n  <Objects>", "\n      <Objects>"));

            Room room = ProjectRooms.Open(_game, 1);

            Assert.That(room.Modified, Is.False);
            Assert.That(room.Objects.Count, Is.EqualTo(2));
            Assert.That(ProjectRooms.DataFileIsCurrent(room), Is.False);
        }

        // A room in an older form (an older version with its region ranges, a stale cursor event name, an event
        // entry without a function): the project's save leaves its file after a read; a change of the room
        // writes it in the current form
        [Test]
        public void ARoomInAnOlderFormIsWrittenOnlyWhenChanged()
        {
            TestProject.WriteInAnotherForm(DataFile(1));
            byte[] before = File.ReadAllBytes(DataFile(1));
            var stack = new CommandStack();

            Room room = ProjectRooms.Open(_game, 1);
            Assert.That(room.Modified, Is.False);
            Assert.That(_project.Save(stack), Is.True);
            Assert.That(File.ReadAllBytes(DataFile(1)), Is.EqualTo(before), "a read writes nothing");

            stack.Execute(SetPropertiesCommand.Create(_game, "Rooms/1", One("BackgroundAnimationDelay", 9)));
            Assert.That(_project.Save(stack), Is.True);
            string text = File.ReadAllText(DataFile(1));
            Assert.That(text, Does.Contain("Version=\"" + Room.LATEST_XML_VERSION + "\"").And.Contain("Name=\"Look_at\"")
                .And.Not.Contain("Look_old").And.Not.Contain("Curs0099"));
            Assert.That(ProjectRooms.DataFileIsCurrent(room), Is.True);
        }

        // The room's reader takes no element that it does not know, a comment neither
        [Test]
        public void ARoomFileThatTheReaderRefusesCannotBeOpened()
        {
            File.WriteAllText(DataFile(1), File.ReadAllText(DataFile(1)).Replace("  <Objects>", "  <!-- another program's -->\r\n  <Objects>"));

            Assert.That(Assert.Throws<AGSEditorException>(() => ProjectRooms.Open(_game, 1)).Message, Does.Contain(_game.FindRoomByID(1).DataFileName));
        }

        // A cursor's event is written into a room's file with its name (the interaction schema): a change of
        // the cursor makes every held room differ from its file, after its undo too, and names them
        [Test]
        public void ACursorsEventChangesTheHeldRooms()
        {
            var stack = new CommandStack();
            Room room = ProjectRooms.Open(_game, 1);
            MouseCursor look = _game.Cursors.First(c => c.CreateEvent && room.Objects[0].Interactions.ScriptFunctionNames.ContainsKey(c.EventUID));

            stack.Execute(SetPropertiesCommand.Create(_game, "Cursors/" + look.ID, One("Name", look.Name + "Z")));

            Assert.That(room.Modified, Is.True);
            Assert.That(ProjectRooms.DataFileIsCurrent(room), Is.False);
            Assert.That(stack.UnsavedDocuments, Is.EquivalentTo(new[] { ProjectDocument.Game, ProjectDocument.Room(1) }));
            Assert.That(_project.Save(stack), Is.True);
            Assert.That(ProjectRooms.DataFileIsCurrent(room), Is.True);
            stack.Undo();
            Assert.That(room.Modified, Is.True, "the undo");
            Assert.That(ProjectRooms.DataFileIsCurrent(room), Is.False);
        }

        // --- SaveData and the file ---

        [Test]
        public void SaveDataWritesTheFileRecordsItsStampAndClearsModified()
        {
            Room room = ProjectRooms.Open(_game, 1);
            room.Objects[0].DisplayName = "A saved door";
            room.Modified = true;
            Assert.That(ProjectRooms.DataFileIsCurrent(room), Is.False);
            var errors = new CompileMessages();

            Assert.That(ProjectRooms.SaveData(_game, room, errors), Is.True);

            Assert.That(errors, Is.Empty);
            Assert.That(room.Modified, Is.False);
            Assert.That(File.ReadAllText(DataFile(1)), Does.Contain("A saved door"));
            Assert.That(ProjectRooms.DataFileIsCurrent(room), Is.True);
            Assert.That(room.DataFileStamp, Is.EqualTo(FileStamp.Read(room.DataFileName)));
        }

        // What the editor's save of a room refuses: an object's or a hotspot's script name that the room or the
        // game uses; nothing is written and the room stays modified
        [TestCase("oKey", "oDoor")]
        [TestCase("oKey", "hWindow")]
        [TestCase("hFloor", "cOne")]
        public void SaveDataRefusesAScriptNameUsedElsewhere(string name, string used)
        {
            Room room = ProjectRooms.Open(_game, 1);
            RoomObject obj = room.Objects.SingleOrDefault(o => o.ScriptName == name);
            if (obj != null)
            {
                obj.ScriptName = used;
            }
            else
            {
                room.Hotspots.Single(h => h.ScriptName == name).ScriptName = used;
            }
            room.Modified = true;
            byte[] before = File.ReadAllBytes(DataFile(1));
            var errors = new CompileMessages();

            Assert.That(ProjectRooms.SaveData(_game, room, errors), Is.False);

            Assert.That(errors.HasErrors, Is.True);
            Assert.That(errors.FirstError.Message, Does.Contain(used));
            Assert.That(File.ReadAllBytes(DataFile(1)), Is.EqualTo(before));
            Assert.That(room.Modified, Is.True);
        }

        // The fix-ups of the editor's save of a room: the continuous scaling in its order, the game's ID
        [Test]
        public void SaveDataDoesTheFixUpsOfASave()
        {
            Room room = ProjectRooms.Open(_game, 1);
            RoomWalkableArea area = room.WalkableAreas.First(a => a.UseContinuousScaling);
            area.MinScalingLevel = 130;
            area.MaxScalingLevel = 60;
            room.GameID = 12;
            room.Modified = true;

            Assert.That(ProjectRooms.SaveData(_game, room, new CompileMessages()), Is.True);

            Assert.That(new[] { area.MinScalingLevel, area.MaxScalingLevel }, Is.EqualTo(new[] { 60, 130 }));
            Assert.That(room.GameID, Is.EqualTo(_game.Settings.UniqueID));
            Assert.That(ProjectRooms.DataFileIsCurrent(room), Is.True);
        }

        [Test]
        public void ARoomWhoseFileIsGoneIsNotCurrent()
        {
            Room room = ProjectRooms.Open(_game, 1);
            File.Delete(DataFile(1));

            Assert.That(ProjectRooms.DataFileIsCurrent(room), Is.False);
        }

        // --- changed on disk ---

        private IReadOnlyList<int> Refresh(CommandStack stack)
        {
            bool historyCut;
            return ProjectRooms.RefreshFromDisk(_game, stack, out historyCut);
        }

        // Writes the bytes into the file with a time of its own, as another program putting back what it had
        // changed: the stamp differs from the one recorded
        private static void PutBack(string file, byte[] bytes)
        {
            File.WriteAllBytes(file, bytes);
            File.SetLastWriteTimeUtc(file, new DateTime(2022, 3, 4, 5, 6, 7, DateTimeKind.Utc));
        }

        [Test]
        public void TheRefreshDropsAnUnmodifiedRoomWhoseFileChanged()
        {
            Room room = ProjectRooms.Open(_game, 1);
            var stack = new CommandStack();
            Assert.That(Refresh(stack), Is.Empty, "nothing changed");
            _project.EditRoomOutside(1, outside => outside.BackgroundAnimationDelay = 33);

            Assert.That(Refresh(stack), Is.EqualTo(new[] { 1 }));

            Assert.That(_game.HeldRooms, Is.Empty);
            Assert.That(ProjectRooms.Open(_game, 1).BackgroundAnimationDelay, Is.EqualTo(33));
            Assert.That(ProjectRooms.Conflicts(_game), Is.Empty);
            Assert.That(ProjectFile.ChangedOnDisk(_game, new ProjectFileSection[0]), Is.Empty);
        }

        [Test]
        public void AModifiedRoomWhoseFileChangedIsAConflict()
        {
            Room room = ProjectRooms.Open(_game, 1);
            room.BackgroundAnimationDelay = 42;
            room.Modified = true;
            _project.EditRoomOutside(1, outside => outside.BackgroundAnimationDelay = 33);

            Assert.That(Refresh(new CommandStack()), Is.Empty);

            Assert.That(ProjectRooms.Open(_game, 1), Is.SameAs(room));
            Assert.That(room.BackgroundAnimationDelay, Is.EqualTo(42), "the memory's change stays");
            Assert.That(ProjectRooms.Conflicts(_game), Is.EqualTo(new[] { room.DataFileName }));
            Assert.That(ProjectFile.ChangedOnDisk(_game, new ProjectFileSection[0]), Is.EqualTo(new[] { room.DataFileName }));
            ProjectRooms.SaveData(_game, room, new CompileMessages());
            Assert.That(ProjectRooms.Conflicts(_game), Is.Empty, "its own write");
        }

        // The commands of a room that is read again hold objects that are gone: the history is cut, and
        // what else was unsaved stays unsaved
        [Test]
        public void TheRefreshCutsTheHistoryWhenACommandNamesTheRoom()
        {
            var stack = new CommandStack();
            stack.Execute(SetPropertiesCommand.Create(_game, "Rooms/1", One("BackgroundAnimationDelay", 9)));
            Assert.That(_project.Save(stack), Is.True);
            stack.Execute(SetPropertiesCommand.Create(_game, "Characters/cOne", One("AnimationDelay", 21)));
            Assert.That(ProjectRooms.Open(_game, 1).Modified, Is.False, "saved");
            _project.EditRoomOutside(1, outside => outside.BackgroundAnimationDelay = 33);

            bool historyCut;
            Assert.That(ProjectRooms.RefreshFromDisk(_game, stack, out historyCut), Is.EqualTo(new[] { 1 }));

            Assert.That(historyCut, Is.True);
            Assert.That(stack.CanUndo, Is.False);
            Assert.That(stack.UnsavedDocuments, Is.EqualTo(new[] { ProjectDocument.Game }));
        }

        [Test]
        public void TheRefreshLeavesTheHistoryWhenNoCommandNamesTheRoom()
        {
            var stack = new CommandStack();
            ProjectRooms.Open(_game, 1);
            stack.Execute(SetPropertiesCommand.Create(_game, "Characters/cOne", One("AnimationDelay", 21)));
            _project.EditRoomOutside(1, outside => outside.BackgroundAnimationDelay = 33);

            bool historyCut;
            Assert.That(ProjectRooms.RefreshFromDisk(_game, stack, out historyCut), Is.EqualTo(new[] { 1 }));

            Assert.That(historyCut, Is.False);
            Assert.That(stack.Done.Count, Is.EqualTo(1));
        }

        // A file put back with the bytes the room would write is not changed: an unmodified room is not read again
        // (the history stays), its stamp is recorded again, and the next refresh compares the stamps alone (a
        // write into memory past the flag is not compared with the file then)
        [Test]
        public void AnUnmodifiedRoomWhoseFileIsPutBackIsNotReadAgain()
        {
            var stack = new CommandStack();
            Room room = ProjectRooms.Open(_game, 1);
            stack.Execute(SetPropertiesCommand.Create(_game, "Rooms/1", One("BackgroundAnimationDelay", 9)));
            stack.Undo();
            ProjectRooms.ClearModifiedWhereCurrent(_game, stack, r => false);
            Assert.That(room.Modified, Is.False);
            PutBack(DataFile(1), File.ReadAllBytes(DataFile(1)));
            Assert.That(room.DataFileStamp, Is.Not.EqualTo(FileStamp.Read(DataFile(1))));

            bool historyCut;
            Assert.That(ProjectRooms.RefreshFromDisk(_game, stack, out historyCut), Is.Empty);

            Assert.That(historyCut, Is.False);
            Assert.That(stack.CanRedo, Is.True);
            Assert.That(_game.HeldRooms[1], Is.SameAs(room));
            Assert.That(room.DataFileStamp, Is.EqualTo(FileStamp.Read(DataFile(1))), "recorded again");
            room.Objects[0].DisplayName = "Past the flag";
            Assert.That(Refresh(stack), Is.Empty, "the stamps alone");
            Assert.That(ProjectRooms.Conflicts(_game), Is.Empty);
        }

        // A modified room whose file is written outside with what memory holds is no conflict: its stamp is recorded
        // again, and it stays modified while the stack calls it unsaved
        [Test]
        public void AModifiedRoomWhoseFileHoldsWhatMemoryHoldsIsNoConflict()
        {
            var stack = new CommandStack();
            Room room = ProjectRooms.Open(_game, 1);
            stack.Execute(SetPropertiesCommand.Create(_game, "Rooms/1", One("BackgroundAnimationDelay", 9)));
            byte[] memory = ProjectRooms.DataBytes(room);
            _project.EditRoomOutside(1, outside => outside.BackgroundAnimationDelay = 33);
            Assert.That(ProjectRooms.Conflicts(_game), Is.EqualTo(new[] { room.DataFileName }));

            PutBack(DataFile(1), memory);

            Assert.That(ProjectRooms.Conflicts(_game), Is.Empty);
            Assert.That(ProjectFile.ChangedOnDisk(_game, new ProjectFileSection[0]), Is.Empty);
            Assert.That(room.DataFileStamp, Is.EqualTo(FileStamp.Read(DataFile(1))));
            Assert.That(room.Modified, Is.True, "the stack calls it unsaved");
        }

        // --- the project's save ---

        [Test]
        public void TheProjectsSaveWritesTheModifiedRoomsItHolds()
        {
            var stack = new CommandStack();
            stack.Execute(SetPropertiesCommand.Create(_game, "Rooms/1/Objects/oDoor", One("DisplayName", "A door through set")));
            Room room = ProjectRooms.Open(_game, 1);
            Assert.That(room.Modified, Is.True, "the command marks it");
            Assert.That(stack.UnsavedDocuments, Is.EqualTo(new[] { ProjectDocument.Room(1) }));

            Assert.That(_project.Save(stack), Is.True);

            Assert.That(room.Modified, Is.False);
            Assert.That(stack.UnsavedDocuments, Is.Empty);
            Assert.That(File.ReadAllText(DataFile(1)), Does.Contain("A door through set"));
            Assert.That(_project.AllFilesCurrent(), Is.True);
        }

        [Test]
        public void TheProjectsSaveLeavesTheRoomThatTheHostWrites()
        {
            Room room = ProjectRooms.Open(_game, 1);
            room.BackgroundAnimationDelay = 42;
            room.Modified = true;
            byte[] before = File.ReadAllBytes(DataFile(1));
            var host = new TestProject.SaveHost { RoomOfBeforeSave = room };

            Assert.That(ProjectFile.Save(_game, host, null), Is.True);

            Assert.That(File.ReadAllBytes(DataFile(1)), Is.EqualTo(before));
            Assert.That(room.Modified, Is.True);
        }

        [Test]
        public void ARoomThatCannotBeSavedFailsTheSaveAndStaysUnsaved()
        {
            var stack = new CommandStack();
            stack.Execute(SetPropertiesCommand.Create(_game, "Rooms/1/Objects/oDoor", One("DisplayName", "A door through set")));
            File.SetAttributes(DataFile(1), FileAttributes.ReadOnly);
            var host = new TestProject.SaveHost();

            Assert.That(ProjectFile.Save(_game, host, stack), Is.False);

            Assert.That(host.Messages, Has.Count.EqualTo(1));
            Assert.That(host.Messages[0], Does.Contain(_game.FindRoomByID(1).DataFileName));
            Assert.That(stack.UnsavedDocuments, Is.EqualTo(new[] { ProjectDocument.Room(1) }));
            Assert.That(ProjectRooms.Open(_game, 1).Modified, Is.True);
            Assert.That(_project.GameFileIsCurrent(), Is.True, "the rest is written");
        }

        [Test]
        public void ARoomWithADuplicateNameFailsTheSave()
        {
            Room room = ProjectRooms.Open(_game, 1);
            room.Objects[1].ScriptName = "oDoor";
            room.Modified = true;
            var host = new TestProject.SaveHost();

            Assert.That(ProjectFile.Save(_game, host, null), Is.False);

            Assert.That(host.Messages, Has.Count.EqualTo(1));
            Assert.That(host.Messages[0], Does.Contain("oDoor"));
            Assert.That(room.Modified, Is.True);
        }

        [Test]
        public void AModifiedRoomIsAnUnsavedChange()
        {
            Assert.That(ProjectRooms.FindUnsavedChange(_game), Is.Null);
            Room room = ProjectRooms.Open(_game, 1);
            Assert.That(ProjectRooms.FindUnsavedChange(_game), Is.Null, "held and unmodified");

            room.Modified = true;

            Assert.That(ProjectRooms.FindUnsavedChange(_game), Does.Contain("1"));
        }

        // What cannot be seen: a write into a held room that does not mark it modified (as a command or the
        // room's pane does) is neither unsaved nor written by a save
        [Test]
        public void AWriteIntoAHeldRoomPastItsModifiedFlagIsNotSeen()
        {
            var stack = new CommandStack();
            Room room = ProjectRooms.Open(_game, 1);

            room.Objects[0].DisplayName = "Not seen";

            Assert.That(stack.UnsavedDocuments, Is.Empty);
            Assert.That(ProjectRooms.FindUnsavedChange(_game), Is.Null);
            Assert.That(_project.Save(stack), Is.True);
            Assert.That(ProjectRooms.DataFileIsCurrent(room), Is.False, "the save left it");
            Assert.That(File.ReadAllText(DataFile(1)), Does.Not.Contain("Not seen"));
        }

        // --- the flag after a command (ClearModifiedWhereCurrent) ---

        private static IReadOnlyList<int> ClearModified(Game game, CommandStack stack)
        {
            return ProjectRooms.ClearModifiedWhereCurrent(game, stack, room => false);
        }

        // An undo back to the saved state: the stack is clean and the file current, the room is not modified any more
        [Test]
        public void AnUndoBackToTheSavedStateClearsTheRoomsFlag()
        {
            var stack = new CommandStack();
            Room room = ProjectRooms.Open(_game, 1);
            stack.Execute(SetPropertiesCommand.Create(_game, "Rooms/1", One("ShowPlayerCharacter", !room.ShowPlayerCharacter)));
            Assert.That(ClearModified(_game, stack), Is.Empty, "the stack calls it unsaved");
            Assert.That(room.Modified, Is.True);

            stack.Undo();
            Assert.That(room.Modified, Is.True, "the undo marks it, as a save must write the undo of a saved change");

            Assert.That(ClearModified(_game, stack), Is.EqualTo(new[] { 1 }));
            Assert.That(room.Modified, Is.False);
            Assert.That(ProjectRooms.FindUnsavedChange(_game), Is.Null);
            Assert.That(ProjectRooms.DataFileIsCurrent(room), Is.True);
        }

        // An undo past a save: the stack calls the room unsaved, its file holds the change
        [Test]
        public void AnUndoPastASaveKeepsTheFlag()
        {
            var stack = new CommandStack();
            Room room = ProjectRooms.Open(_game, 1);
            stack.Execute(SetPropertiesCommand.Create(_game, "Rooms/1", One("ShowPlayerCharacter", !room.ShowPlayerCharacter)));
            Assert.That(_project.Save(stack), Is.True);
            stack.Undo();

            Assert.That(ClearModified(_game, stack), Is.Empty);
            Assert.That(room.Modified, Is.True);
        }

        // A change that no command made (a write past the stack, as the room pane makes them, which mark the room
        // modified): the file is not current, and the flag stays after another command's undo
        [Test]
        public void AChangeOutsideTheStackKeepsTheFlag()
        {
            var stack = new CommandStack();
            Room room = ProjectRooms.Open(_game, 1);
            room.Objects[0].DisplayName = "Moved in the pane";
            room.Modified = true;
            stack.Execute(SetPropertiesCommand.Create(_game, "Rooms/1", One("ShowPlayerCharacter", !room.ShowPlayerCharacter)));
            stack.Undo();

            Assert.That(ClearModified(_game, stack), Is.Empty);
            Assert.That(room.Modified, Is.True);
        }

        // The caller's exception (the room of the pane) keeps its flag; another room is cleared
        [Test]
        public void TheCallersExceptionKeepsItsFlag()
        {
            _project.AddRoomFromTheFirst(2);
            var stack = new CommandStack();
            Room first = ProjectRooms.Open(_game, 1);
            Room second = ProjectRooms.Open(_game, 2);
            stack.Execute(SetPropertiesCommand.Create(_game, "Rooms/1", One("ShowPlayerCharacter", !first.ShowPlayerCharacter)));
            stack.Execute(SetPropertiesCommand.Create(_game, "Rooms/2", One("ShowPlayerCharacter", !second.ShowPlayerCharacter)));
            stack.Undo();
            stack.Undo();

            Assert.That(ProjectRooms.ClearModifiedWhereCurrent(_game, stack, room => room == first), Is.EqualTo(new[] { 2 }));
            Assert.That(first.Modified, Is.True);
            Assert.That(second.Modified, Is.False);
        }

        // A room whose file is in an older form (round 1, point 5): its file is never what a save would write, but
        // an undo brings the room back to what it would have been written as right after its read (Room.DataHash),
        // so its flag goes, and a save leaves the file
        [Test]
        public void ARoomInAnOlderFormIsBackAtItsSavedStateAfterAnUndo()
        {
            TestProject.WriteInAnotherForm(DataFile(1));
            byte[] before = File.ReadAllBytes(DataFile(1));
            var stack = new CommandStack();
            Room room = ProjectRooms.Open(_game, 1);
            stack.Execute(SetPropertiesCommand.Create(_game, "Rooms/1", One("ShowPlayerCharacter", !room.ShowPlayerCharacter)));
            stack.Undo();

            Assert.That(ClearModified(_game, stack), Is.EqualTo(new[] { 1 }));
            Assert.That(room.Modified, Is.False);
            Assert.That(ProjectRooms.DataFileIsCurrent(room), Is.False, "the file keeps its form");
            Assert.That(_project.Save(stack), Is.True);
            Assert.That(File.ReadAllBytes(DataFile(1)), Is.EqualTo(before));
        }

        // A cursor's rename changes what a held room would write (its events' names): the room is not back at its
        // saved state until it is saved, also when the stack calls nothing unsaved
        [Test]
        public void ACursorsRenameKeepsAHeldRoomFromItsSavedState()
        {
            var stack = new CommandStack();
            Room room = ProjectRooms.Open(_game, 1);
            stack.Execute(SetPropertiesCommand.Create(_game, "Cursors/1", One("Name", "Poke")));
            Assert.That(room.Modified, Is.True);
            stack.MarkSaved();

            Assert.That(ClearModified(_game, stack), Is.Empty);
            Assert.That(room.Modified, Is.True);
        }
    }
}
