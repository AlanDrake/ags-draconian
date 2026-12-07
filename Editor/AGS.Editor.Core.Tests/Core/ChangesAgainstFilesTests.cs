using AGS.Types;
using NUnit.Framework;
using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.IO;
using System.Linq;
using System.Text;

namespace AGS.Editor
{
    /// <summary>
    /// The stack of commands says "unsaved" for a document whenever its file differs from what a save
    /// would write (PLAN.md 6.3, the MCP server's first slice): on the sample project loaded with
    /// ProjectFile.Load and saved once, every property that Describe calls settable on every object that
    /// the paths reach, the sample's room and its contents included, is set through a SetPropertiesCommand
    /// and undone, then set and saved (the sweep); seeded walks of set, undo, redo and save follow, with a
    /// room dropped without a save and a room's file written by another program; a save that fails and a
    /// write into the model past the stack are pinned.
    ///
    /// A property whose change alters no byte of any file is listed in NoByteChange with its reason; a
    /// property that the sweep finds wrong gets a rule or a refusal (EditRules), it is never skipped here.
    /// </summary>
    [TestFixture]
    public class ChangesAgainstFilesTests
    {
        private string _oldDirectory;
        private string _testDir;
        private TestProject _project;

        // Type.Property: why a change of it writes the same files
        private static readonly Dictionary<string, string> NoByteChange = new Dictionary<string, string>
        {
        };

        [SetUp]
        public void SetUp()
        {
            _oldDirectory = Directory.GetCurrentDirectory();
            _testDir = Path.Combine(Path.GetTempPath(), "ags-changes-test-" + Path.GetRandomFileName());
            _project = TestProject.Load(Path.Combine(_testDir, "Project"));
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

        private static KeyValuePair<string, object>[] One(string name, object value)
        {
            return new[] { new KeyValuePair<string, object>(name, value) };
        }

        // Executes a change of the property with the first candidate value that the command takes and
        // that the setter does not turn into the old value (a clamp); null when there is none (the
        // errors in rejected)
        private static SetPropertiesCommand ExecuteAnother(Game game, CommandStack stack, string path, object target,
            PropertyDescription property, List<string> rejected)
        {
            foreach (object value in SweepValues.Candidates(target, property))
            {
                try
                {
                    SetPropertiesCommand command = SetPropertiesCommand.Create(game, path, One(property.Name, value));
                    if (command == null)
                    {
                        continue;
                    }
                    stack.Execute(command);
                    PropertyDescriptor descriptor = PropertyAccess.Find(target, property.Name);
                    if (Equals(descriptor.GetValue(target), command.Changes[0].OldValue))
                    {
                        stack.Undo();
                        rejected.Add(value + ": the setter kept the old value");
                        continue;
                    }
                    return command;
                }
                catch (AGSEditorException ex)
                {
                    rejected.Add(value + ": " + ex.Message);
                }
            }
            return null;
        }

        // A Boolean custom property whose default is the empty text, for every kind of owner: the sample's
        // schema applies to none of the GUIs, controls, regions and walkable areas. Saved, so that the files are
        // current again
        private void AddACustomPropertyForEveryOwner()
        {
            CustomProperties.Schema.PropertyDefinitions.Add(new CustomPropertySchemaItem
            {
                Name = "Lit", Description = "Lit", Type = CustomPropertyType.Boolean, DefaultValue = string.Empty,
                AppliesTo = CustomPropertyAppliesTo.Everything,
            });
            Assert.That(_project.Save(null), Is.True);
        }

        // The type of the object whose custom properties the path's object is, or null
        private string OwnerOfProperties(string path)
        {
            return path.EndsWith("/Properties") ? EntityPaths.Resolve(_project.Game, path.Substring(0, path.Length - "/Properties".Length)).GetType().Name : null;
        }

        [Test]
        public void EverySettablePropertyIsUnsavedUntilSavedAndCleanAfterUndo()
        {
            AddACustomPropertyForEveryOwner();
            var sweptCustom = new SortedSet<string>();
            var failures = new List<string>();
            var noByteChange = new SortedSet<string>();
            var refused = new SortedDictionary<string, SortedSet<string>>();
            var stack = new CommandStack();
            var savedTypes = new HashSet<string>();
            int objects = 0;
            int swept = 0;
            int saved = 0;
            var sweptHidden = new SortedSet<string>();
            var sweptEventsTab = new SortedSet<string>();
            int events = 0;
            foreach (KeyValuePair<string, object> entry in _project.AllObjects())
            {
                string path = entry.Key;
                object target = entry.Value;
                objects++;
                foreach (PropertyDescription property in PropertyAccess.Describe(target))
                {
                    // The properties that the object's state hides from the grid are swept too, and so are the
                    // Events tab's rows: every event of every object, and the module of their functions
                    if (property.HiddenNow && property.Settable)
                    {
                        sweptHidden.Add(target.GetType().Name + "." + property.Name);
                    }
                    if (property.InEventsTab && property.Settable)
                    {
                        bool cursorEvent = PropertyAccess.Find(target, property.Name) is InteractionEventPropertyDescriptor;
                        sweptEventsTab.Add(target.GetType().Name + "." + (cursorEvent ? "cursor event" : property.Name));
                        events += property.Kind == PropertyAccess.KIND_EVENT ? 1 : 0;
                    }
                    string name = target.GetType().Name + "." + property.Name;
                    if (!property.Settable)
                    {
                        if (!refused.ContainsKey(property.Refusal))
                        {
                            refused[property.Refusal] = new SortedSet<string>();
                        }
                        refused[property.Refusal].Add(name);
                        continue;
                    }

                    var rejected = new List<string>();
                    SetPropertiesCommand command = ExecuteAnother(_project.Game, stack, path, target, property, rejected);
                    if (command == null)
                    {
                        if (!SweepValues.NoOtherValue.ContainsKey(name))
                        {
                            failures.Add(path + " " + property.Name + ": no other value was taken: " + string.Join(" | ", rejected));
                        }
                        continue;
                    }
                    swept++;
                    if (target is CustomProperties)
                    {
                        sweptCustom.Add(OwnerOfProperties(path) + "." + property.Name);
                    }
                    string step = path + " " + command.Description;

                    // Each file is compared once: what differs must be unsaved
                    List<string> changed = _project.ChangedDocuments();
                    List<string> notSaid = changed.Where(document => !stack.UnsavedDocuments.Any(d => d.ToString() == document)).ToList();
                    if (notSaid.Count > 0)
                    {
                        failures.Add(step + ": changed and not unsaved: " + string.Join(", ", notSaid));
                    }
                    if (changed.Count == 0)
                    {
                        noByteChange.Add(name);
                    }

                    stack.Undo();
                    List<string> changedAfterUndo = _project.ChangedDocuments();
                    if (stack.UnsavedDocuments.Any() || changedAfterUndo.Count > 0)
                    {
                        failures.Add(step + ": after undo, unsaved " + string.Join(", ", stack.UnsavedDocuments) +
                            "; changed " + string.Join(", ", changedAfterUndo));
                    }

                    // The save mark does not depend on the property: one property per type is saved
                    if (savedTypes.Add(target.GetType().Name))
                    {
                        stack.Redo();
                        if (!_project.Save(stack) || stack.UnsavedDocuments.Any() || !_project.AllFilesCurrent())
                        {
                            failures.Add(step + ": after the save, unsaved " + string.Join(", ", stack.UnsavedDocuments) +
                                "; files current " + _project.AllFilesCurrent());
                        }

                        // Back to the files of the start for the next property
                        stack.Undo();
                        Assert.That(_project.Save(stack), Is.True);
                        saved++;
                    }
                    stack.Clear();
                }
            }

            var report = new StringBuilder();
            report.AppendLine("objects " + objects + ", properties swept " + swept + ", saved for " + saved + " types");
            foreach (KeyValuePair<string, SortedSet<string>> reason in refused)
            {
                report.AppendLine("refused (" + reason.Value.Count + "): " + reason.Key + ": " + string.Join(", ", reason.Value));
            }
            report.AppendLine("no byte changed: " + string.Join(", ", noByteChange));
            report.AppendLine("hidden by the state, swept: " + string.Join(", ", sweptHidden));
            report.AppendLine("the Events tab's rows, swept (" + events + " events): " + string.Join(", ", sweptEventsTab));
            TestContext.Progress.WriteLine(report.ToString());

            Assert.That(failures.Count, Is.EqualTo(0), report + string.Join(Environment.NewLine, failures));
            Assert.That(noByteChange, Is.EquivalentTo(NoByteChange.Keys), "a property whose change writes the same files is listed with its reason");
            Assert.That(swept, Is.GreaterThan(300));
            Assert.That(sweptHidden, Does.Contain("Character.MovementSpeedX").And.Contain("GUIButton.MouseOverBackgroundColor")
                .And.Contain("Settings.GlobalSpeechAnimationDelay").And.Contain("RuntimeSetup.CustomSavePath")
                .And.Contain("RoomObject.Baseline").And.Contain("RoomRegion.RedTint").And.Contain("RoomWalkableArea.MinScalingLevel"), report.ToString());
            // The room of the sample and its contents (the sample has no data.xml of room 2)
            Assert.That(savedTypes, Does.Contain("Room").And.Contain("RoomObject").And.Contain("RoomHotspot").And.Contain("RoomRegion")
                .And.Contain("RoomWalkableArea").And.Contain("RoomWalkBehind"), report.ToString());
            // A fixed and a cursor event of each kind of object that has them, and the module's row
            Assert.That(sweptEventsTab, Is.SupersetOf(new[]
            {
                "Character.OnAnyClick", "Character.cursor event", "Character.ScriptModule", "InventoryItem.OnAnyClick",
                "InventoryItem.cursor event", "InventoryItem.ScriptModule", "NormalGUI.OnClick", "NormalGUI.ScriptModule",
                "GUIButton.OnClick", "GUIListBox.OnSelectionChanged", "GUISlider.OnChange", "GUITextBox.OnActivate",
                "Room.OnLoad", "RoomObject.OnAnyClick", "RoomObject.cursor event", "RoomHotspot.OnWalkOn", "RoomHotspot.cursor event",
                "RoomRegion.OnStanding",
            }), report.ToString());
            Assert.That(events, Is.GreaterThan(100), report.ToString());
            // The custom properties of every kind of owner
            Assert.That(sweptCustom, Is.SupersetOf(new[]
            {
                "Character.Weight", "Character.Fragile", "Character.Comment", "Character.Lit", "InventoryItem.Weight", "Dialog.Weight",
                "AudioClip.Weight", "NormalGUI.Lit", "TextWindowGUI.Lit", "GUIButton.Lit", "GUILabel.Lit", "Room.Weight", "RoomObject.Comment",
                "RoomHotspot.Fragile", "RoomRegion.Lit", "RoomWalkableArea.Lit",
            }), string.Join(", ", sweptCustom));
        }

        // Every custom property of every owner set to the schema's default: the entry is gone (a Boolean whose
        // default is the empty text too, set to false), and undo gives back the stored entry, so that the files
        // are current and nothing is unsaved
        [Test]
        public void EveryCustomPropertySetToItsDefaultIsNotStoredAndUndoRestoresTheEntry()
        {
            AddACustomPropertyForEveryOwner();
            var stack = new CommandStack();
            var failures = new List<string>();
            int removed = 0;
            foreach (KeyValuePair<string, object> entry in _project.AllObjects().Where(e => e.Value is CustomProperties))
            {
                var properties = (CustomProperties)entry.Value;
                // A stored Boolean that is not the default, so that its default is a change too; a room's file is
                // written when the room is modified
                properties.PropertyValues["Lit"] = new CustomProperty("Lit", "1");
                Room room = ProjectRooms.RoomOf(EntityPaths.Resolve(_project.Game, entry.Key.Substring(0, entry.Key.Length - "/Properties".Length)));
                if (room != null)
                {
                    room.Modified = true;
                }
                Assert.That(_project.Save(null), Is.True);
                foreach (PropertyDescription property in PropertyAccess.Describe(properties))
                {
                    if (!properties.PropertyValues.ContainsKey(property.Name))
                    {
                        continue;
                    }
                    string stored = properties.PropertyValues[property.Name].Value;
                    string where = entry.Key + " " + property.Name;
                    SetPropertiesCommand command = SetPropertiesCommand.Create(_project.Game, entry.Key, One(property.Name, property.DefaultValue));
                    if (command == null)
                    {
                        // A stored text that reads as the default (the sample's True for a Boolean, which reads as
                        // false): the value does not change, and the entry stays as stored
                        continue;
                    }
                    stack.Execute(command);
                    if (properties.PropertyValues.ContainsKey(property.Name))
                    {
                        failures.Add(where + ": the default is stored as " + properties.PropertyValues[property.Name].Value);
                    }
                    removed++;
                    stack.Undo();
                    if (!properties.PropertyValues.ContainsKey(property.Name) || properties.PropertyValues[property.Name].Value != stored ||
                        stack.UnsavedDocuments.Any() || !_project.AllFilesCurrent())
                    {
                        failures.Add(where + ": after undo, unsaved " + string.Join(", ", stack.UnsavedDocuments) + "; changed " +
                            string.Join(", ", _project.ChangedDocuments()));
                    }
                    stack.Clear();
                }
            }
            Assert.That(failures, Is.Empty);
            Assert.That(removed, Is.GreaterThan(15));
        }

        // A cursor event linked and then cleared in the Events tab leaves no entry, so the game file is the same
        // after a save, a load and another save (an empty entry was written and dropped by the load)
        [Test]
        public void AClearedCursorEventLeavesTheGameFileStableAcrossASaveALoadAndASave()
        {
            Character character = _project.Game.Characters.Single(c => c.ScriptName == "cZero");
            InteractionEvent look = InteractionSchema.Instance.Events.Single(e => e.FunctionSuffix == "Look");
            PropertyDescriptor cell = GameObjectEvents.EventsTabProperties(character).Find(look.EventName, false);
            cell.SetValue(character, "cZero_Look");
            Assert.That(_project.Save(null), Is.True);

            cell.SetValue(character, string.Empty);
            Assert.That(_project.Save(null), Is.True);
            string gameFile = Path.Combine(_project.Directory, ProjectFormat.GAME_FILE_NAME);
            string first = File.ReadAllText(gameFile);
            TestProject again = TestProject.LoadFolder(_project.Directory);
            Assert.That(again.Save(null), Is.True);

            // A load in the test process keeps only the build targets that are available, and none is: that
            // element is left out of the comparison
            Func<string, string> withoutTargets = text => System.Text.RegularExpressions.Regex.Replace(text, "<BuildTargets>[^<]*</BuildTargets>|<BuildTargets />", "");
            Assert.That(withoutTargets(File.ReadAllText(gameFile)), Is.EqualTo(withoutTargets(first)));
            Assert.That(first, Does.Not.Contain("UID=\"" + look.UID + "\"></Event>"));
        }

        // The follow-up of a button's image, its size, is in Game.agf and taken back by the undo
        [Test]
        public void AButtonsImageAndItsSizeAreUnsavedUntilSavedAndCleanAfterUndo()
        {
            GUIButton button = _project.Game.GUIs.SelectMany(g => g.Controls).OfType<GUIButton>().First();
            Sprite sprite = _project.Game.RootSpriteFolder.GetAllSpritesFromAllSubFolders()
                .First(s => s.Number > 0 && s.Number != button.Image && (s.Width != button.Width || s.Height != button.Height));
            var stack = new CommandStack();

            stack.Execute(SetPropertiesCommand.Create(_project.Game, "GUIs/" + button.Parent.ID + "/Controls/" + button.ID, One("Image", sprite.Number)));

            Assert.That(new[] { button.Width, button.Height }, Is.EqualTo(new[] { sprite.Width, sprite.Height }));
            Assert.That(_project.UnsavedButNotSaid(stack), Is.Empty);
            Assert.That(_project.GameFileIsCurrent(), Is.False);
            stack.Undo();
            Assert.That(stack.UnsavedDocuments, Is.Empty);
            Assert.That(_project.AllFilesCurrent(), Is.True, "the size is taken back with the image");
            stack.Redo();
            Assert.That(_project.Save(stack), Is.True);
            Assert.That(_project.AllFilesCurrent(), Is.True);
        }

        // The sample's room 1 is in the project (TestProject); the sample has no data.xml of room 2
        [Test]
        public void TheProjectHasTheSamplesRoom()
        {
            string file = Path.Combine(_project.Directory, "Rooms", "1", "data.xml");
            Assert.That(File.Exists(file), Is.True);
            Assert.That(File.Exists(Path.Combine(_project.Directory, "Rooms", "2", "data.xml")), Is.False);

            var document = new System.Xml.XmlDocument();
            document.Load(file);
            Room room = new Room(document.SelectSingleNode("Room"));

            Assert.That(room.Number, Is.EqualTo(1));
            Assert.That(room.Description, Is.EqualTo(_project.Game.Rooms.Single(r => r.Number == 1).Description));
            Assert.That(room.Objects.Select(o => o.ScriptName), Does.Contain("oDoor"));
        }

        // The subset of the walks: properties of the game file and of both dialogs' files, a dialog's name (which
        // moves its files), a follow-up that moves other controls, and one that changes another property; the dialogs
        // by ID, since a walk renames one
        private static readonly string[][] WalkProperties =
        {
            new[] { "Characters/cOne", "SpeechColor" },
            new[] { "Characters/cZero", "DisplayName" },
            new[] { "Dialogs/0", "ShowTextParser" },
            new[] { "Dialogs/1", "ShowTextParser" },
            new[] { "Dialogs/0", "ScriptName" },
            new[] { "GUIs/gGui2/Controls/Button2", "ZOrder" },
            new[] { "GUIs/gGui2/Controls/Label1", "ZOrder" },
            new[] { "Settings", "GameName" },
            new[] { "Cursors/1", "Name" },
            new[] { "Sprites/2", "ScriptName" },
            new[] { "Rooms/1", "Description" },
            new[] { "Rooms/1", "ShowPlayerCharacter" },
            new[] { "Rooms/1/Objects/oDoor", "Opacity" },
            new[] { "Rooms/1/Objects/1", "BaselineOverridden" },
            new[] { "Rooms/1/Hotspots/hWindow", "DisplayName" },
            new[] { "Rooms/1/Regions/1", "LightLevel" },
            new[] { "Rooms/1/WalkableAreas/1", "ScalingLevel" },
        };

        // A walk of sets, undos, redos and saves, with a room abandoned (dropped from memory without a save,
        // as the room pane's "No" does) and a room's file written by another program, in the current form or an
        // older one, then read again or left in conflict (ProjectRooms.RefreshFromDisk, before each call of the
        // MCP server). After every step, a document that is not unsaved has the file a save would write, and a
        // room that is not unsaved would be written as it would have been right after it was read or written
        // (TestProject.RoomIsCurrent); a save is refused, as save_all refuses it, while a file changed on disk is
        // listed
        [TestCase(1)]
        [TestCase(2)]
        [TestCase(3)]
        [TestCase(4)]
        [TestCase(5)]
        [TestCase(6)]
        public void ARandomWalkNeverLeavesAChangedFileThatIsNotUnsaved(int seed)
        {
            _project.Enter();
            var random = new Random(seed);
            var stack = new CommandStack();
            var log = new List<string>();
            int conflicts = 0;
            for (int step = 0; step < 150; ++step)
            {
                // The room read again when it was dropped, through the project, which records what it would be
                // written as right after the read (a room in an older form is not modified by its read)
                _project.Room(1);
                int action = random.Next(12);
                if (action == 10)
                {
                    if (_project.Game.HeldRooms.ContainsKey(1))
                    {
                        ProjectRooms.Drop(_project.Game, 1);
                        stack.ForgetHistory(ProjectDocument.Room(1));
                        log.Add("abandon room 1");
                    }
                }
                else if (action == 11)
                {
                    int delay = random.Next(1, 200);
                    bool anotherForm = random.Next(2) == 0;
                    _project.EditRoomOutside(1, room => room.BackgroundAnimationDelay = delay, anotherForm);
                    bool modified = _project.Game.HeldRooms.ContainsKey(1) && _project.Game.HeldRooms[1].Modified;
                    bool historyCut;
                    IReadOnlyList<int> dropped = ProjectRooms.RefreshFromDisk(_project.Game, stack, out historyCut);
                    log.Add("outside " + delay + (anotherForm ? " in an older form" : "") +
                        (modified ? ", a conflict" : ", dropped " + string.Join(",", dropped)));
                    // A file that holds what memory would write is no conflict (its stamp is recorded again)
                    if (modified && !ProjectRooms.DataFileIsCurrent(_project.Game.HeldRooms[1]))
                    {
                        Assert.That(ProjectFile.ChangedOnDisk(_project.Game, new ProjectFileSection[0]), Does.Contain(_project.Game.FindRoomByID(1).DataFileName),
                            "step " + step + ":\n" + string.Join("\n", log));
                        conflicts++;
                    }
                }
                else if (action < 5)
                {
                    string[] chosen = WalkProperties[random.Next(WalkProperties.Length)];
                    object target = EntityPaths.Resolve(_project.Game, chosen[0]);
                    PropertyDescription property = PropertyAccess.Describe(target).Single(p => p.Name == chosen[1]);
                    object[] values = SweepValues.Candidates(target, property).ToArray();
                    if (target is MouseCursor && chosen[1] == "Name")
                    {
                        // A cursor's name without a script character gives its event an empty name, which every object's
                        // Events tab then throws on (GameObjectEvents.EventsTabProperties; reported, not this walk's matter)
                        values = values.Where(v => AGS.Types.Utilities.RemoveInvalidCharactersFromScriptName((string)v).Length > 0).ToArray();
                    }
                    object value = values[random.Next(values.Length)];
                    try
                    {
                        SetPropertiesCommand command = SetPropertiesCommand.Create(_project.Game, chosen[0], One(chosen[1], value));
                        if (command != null)
                        {
                            stack.Execute(command);
                            log.Add(command.Description);
                        }
                    }
                    catch (AGSEditorException ex)
                    {
                        log.Add("refused: " + ex.Message);
                    }
                }
                else if (action < 7 && stack.CanUndo)
                {
                    stack.Undo();
                    log.Add("undo");
                }
                else if (action < 9 && stack.CanRedo)
                {
                    stack.Redo();
                    log.Add("redo");
                }
                else if (action == 9)
                {
                    if (ProjectFile.ChangedOnDisk(_project.Game, new ProjectFileSection[0]).Count > 0)
                    {
                        log.Add("save refused");
                    }
                    else
                    {
                        Assert.That(_project.Save(stack), Is.True);
                        log.Add("save");
                    }
                }

                List<string> notSaid = _project.UnsavedButNotSaid(stack);
                Assert.That(notSaid, Is.Empty, "step " + step + ":\n" + string.Join("\n", log));
            }
            Assert.That(log.Count(l => l == "save"), Is.GreaterThan(2));
            Assert.That(log.Count(l => l == "save" || l == "save refused"), Is.GreaterThan(3));
            Assert.That(log.Count(l => l == "undo"), Is.GreaterThan(10));
            Assert.That(log.Count(l => l.StartsWith("abandon")), Is.GreaterThan(2));
            Assert.That(log.Count(l => l.StartsWith("outside")), Is.GreaterThan(2));
            TestContext.Progress.WriteLine("seed " + seed + ": " + conflicts + " conflicts, " + log.Count(l => l == "save refused") + " saves refused");
        }

        [Test]
        public void ASaveThatFailsLeavesTheDocumentsUnsaved()
        {
            var stack = new CommandStack();
            stack.Execute(SetPropertiesCommand.Create(_project.Game, "Characters/cOne", One("AnimationDelay", 21)));
            stack.Execute(SetPropertiesCommand.Create(_project.Game, "Dialogs/dDialog1", One("ShowTextParser", !_project.Game.Dialogs[0].ShowTextParser)));
            File.SetAttributes(Path.Combine(_project.Directory, ProjectFormat.GAME_FILE_NAME), FileAttributes.ReadOnly);

            _project.Enter();
            var host = new TestProject.SaveHost();
            Assert.That(ProjectFile.Save(_project.Game, host, stack), Is.False);

            Assert.That(host.Messages.Count, Is.EqualTo(1), "the read-only game file");
            Assert.That(stack.UnsavedDocuments, Is.EquivalentTo(new[] { ProjectDocument.Game, ProjectDocument.Dialog(0) }));
            Assert.That(_project.GameFileIsCurrent(), Is.False);
        }

        // What the stack cannot see: a write into the model that is not a command
        [Test]
        public void AWriteIntoTheModelPastTheStackIsNotSeen()
        {
            var stack = new CommandStack();

            _project.Game.Characters[0].SpeechColor++;

            Assert.That(stack.UnsavedDocuments, Is.Empty);
            Assert.That(_project.GameFileIsCurrent(), Is.False);
        }

        // The same for a held room: a write into it that is not a command and does not mark it modified (the
        // room pane marks it) is neither unsaved nor written by a save
        [Test]
        public void AWriteIntoAHeldRoomPastTheStackAndItsFlagIsNotSeen()
        {
            var stack = new CommandStack();
            Room room = _project.Room(1);

            room.Hotspots[1].DisplayName = "Not seen";

            Assert.That(stack.UnsavedDocuments, Is.Empty);
            Assert.That(_project.UnsavedButNotSaid(stack), Is.EqualTo(new[] { ProjectDocument.Room(1).ToString() }));
            Assert.That(_project.Save(stack), Is.True);
            Assert.That(_project.RoomIsCurrent(room), Is.False, "the save did not write it");
        }

        // A room changed through a command, then abandoned: what else was unsaved stays unsaved, the room is
        // read again from its file, and nothing can be undone
        [Test]
        public void AnAbandonedRoomIsItsFileAgainAndTheRestStaysUnsaved()
        {
            var stack = new CommandStack();
            stack.Execute(SetPropertiesCommand.Create(_project.Game, "Rooms/1", One("Description", "Changed and abandoned")));
            stack.Execute(SetPropertiesCommand.Create(_project.Game, "Rooms/1/Objects/oDoor", One("Opacity", 10)));
            Assert.That(stack.UnsavedDocuments, Is.EquivalentTo(new[] { ProjectDocument.Game, ProjectDocument.Room(1) }));

            ProjectRooms.Drop(_project.Game, 1);
            stack.ForgetHistory(ProjectDocument.Room(1));

            Assert.That(stack.CanUndo, Is.False);
            Assert.That(stack.UnsavedDocuments, Is.EqualTo(new[] { ProjectDocument.Game }), "the game's room keeps the description");
            Assert.That(_project.Room(1).Objects[0].Opacity, Is.EqualTo(200), "the file's");
            Assert.That(_project.UnsavedButNotSaid(stack), Is.Empty);
            Assert.That(_project.Save(stack), Is.True);
            Assert.That(_project.AllFilesCurrent(), Is.True);
        }

        // The project's files but the backup that each save makes of Game.agf
        private SortedDictionary<string, byte[]> SavedFiles()
        {
            SortedDictionary<string, byte[]> files = _project.Files();
            foreach (string backup in files.Keys.Where(f => f.EndsWith("." + ProjectFormat.BACKUP_EXTENSION)).ToList())
            {
                files.Remove(backup);
            }
            return files;
        }

        // Every list that create and delete change, each type of a list of several: a create is unsaved where its
        // file differs, and its undo leaves the files current; a create saved, then deleted and undone, leaves every
        // file of the project the saved one, byte for byte; so does an undone delete of an element that was there
        [TestCase("Characters", null)]
        [TestCase("InventoryItems", null)]
        [TestCase("GUIs", "NormalGUI")]
        [TestCase("GUIs", "TextWindowGUI")]
        [TestCase("GUIs/gGui2/Controls", "GUIButton")]
        [TestCase("GUIs/gGui2/Controls", "GUILabel")]
        [TestCase("GUIs/gGui2/Controls", "GUITextBox")]
        [TestCase("GUIs/gGui2/Controls", "GUIListBox")]
        [TestCase("GUIs/gGui2/Controls", "GUISlider")]
        [TestCase("GUIs/gGui2/Controls", "GUIInventory")]
        [TestCase("Views", null)]
        [TestCase("Views/VIEW1/Loops", null)]
        [TestCase("Views/VIEW1/Loops/0/Frames", null)]
        [TestCase("Rooms/1/Objects", null)]
        public void ACreateAndADeleteAreUnsavedUntilSavedAndTheirUndoGivesTheFilesBack(string listPath, string type)
        {
            var stack = new CommandStack();
            _project.Room(1);
            var one = new List<IList<KeyValuePair<string, object>>> { new List<KeyValuePair<string, object>>() };

            ListChangeCommand create = ListChangeCommand.Create(_project.Game, listPath, type, null, one);
            stack.Execute(create);
            Assert.That(_project.ChangedDocuments(), Is.Not.Empty, "the create changes a file");
            Assert.That(_project.UnsavedButNotSaid(stack), Is.Empty);
            stack.Undo();
            Assert.That(stack.UnsavedDocuments, Is.Empty);
            Assert.That(_project.ChangedDocuments(), Is.Empty, "after the undo of the create");

            stack.Redo();
            if (listPath == "GUIs")
            {
                // The settings that name a GUI: the GUI made, which is deleted below, and the first GUI, deleted last
                _project.Game.Settings.ThoughtGUI = ((GUI)create.Items[0]).ID;
                _project.Game.Settings.TextWindowGUI = _project.Game.GUIs.Min(g => g.ID);
                _project.Game.Settings.DialogOptionsGUI = _project.Game.GUIs.Min(g => g.ID) + 1;
            }
            int[] guiSettings = { _project.Game.Settings.TextWindowGUI, _project.Game.Settings.DialogOptionsGUI, _project.Game.Settings.ThoughtGUI };
            Assert.That(_project.Save(stack), Is.True);
            SortedDictionary<string, byte[]> saved = SavedFiles();
            string path = EntityPaths.Entry(_project.Game, create.ListPath, create.Items[0]).Path;
            stack.Execute(ListChangeCommand.Delete(_project.Game, path));
            Assert.That(_project.ChangedDocuments(), Is.Not.Empty, "the delete changes a file");
            Assert.That(_project.UnsavedButNotSaid(stack), Is.Empty);
            stack.Undo();
            Assert.That(stack.UnsavedDocuments, Is.Empty);
            Assert.That(_project.ChangedDocuments(), Is.Empty, "after the undo of the delete");
            Assert.That(_project.Save(stack), Is.True);
            Assert.That(TestProject.DifferentFiles(saved, SavedFiles()), Is.Empty);

            // An element that was there before, the first that the editor deletes
            string listed = EntityPaths.Children(_project.Game, create.ListPath, 0, int.MaxValue).Entries
                .Select(e => e.Path).First(p => p != path && EntityPaths.RemoveRefusal(_project.Game, EntityPaths.Resolve(_project.Game, p)) == null);
            stack.Execute(ListChangeCommand.Delete(_project.Game, listed));
            Assert.That(_project.UnsavedButNotSaid(stack), Is.Empty);
            if (listPath == "GUIs")
            {
                Assert.That(_project.Game.Settings.DialogOptionsGUI, Is.EqualTo(guiSettings[1] - 1), "a setting above the GUI deleted");
            }
            stack.Undo();
            Assert.That(new[] { _project.Game.Settings.TextWindowGUI, _project.Game.Settings.DialogOptionsGUI, _project.Game.Settings.ThoughtGUI },
                Is.EqualTo(guiSettings));
            Assert.That(_project.Save(stack), Is.True);
            Assert.That(TestProject.DifferentFiles(saved, SavedFiles()), Is.Empty, "after the undo of the delete of " + listed);
        }
    }
}
