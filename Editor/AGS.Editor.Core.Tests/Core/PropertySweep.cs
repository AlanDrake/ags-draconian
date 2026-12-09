using AGS.Types;
using NUnit.Framework;
using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Linq;
using System.Text;

namespace AGS.Editor
{
    /// <summary>
    /// How the sweep writes a value into a property of the object at the path: it runs one or more commands on the
    /// stack, which leave the property with the value, or none when the value is the property's own; it throws an
    /// AGSEditorException, with nothing left on the stack, when the value is refused.
    /// </summary>
    internal delegate void SweepWrite(TestProject project, CommandStack stack, string path, object target, PropertyDescription property,
        object value);

    /// <summary>
    /// The sweep of ChangesAgainstFilesTests (the stack says "unsaved" for a document whenever its file differs from what a
    /// save would write): on the sample project, every property that Describe calls settable on every object that the paths
    /// reach, the sample's room and its contents included, is written and undone, then written and saved; the properties
    /// that the object's state hides and the Events tab's rows too. One body for each way of writing a value: a
    /// SetPropertiesCommand (the core's test) and a cell of the property grid (the Avalonia front end's test), which must
    /// reach the same objects and properties. Compiled by both test projects (NUnit 3.12 and 4.5).
    /// </summary>
    internal static class PropertySweep
    {
        // Type.Property: why a change of it writes the same files
        private static readonly Dictionary<string, string> NoByteChange = new Dictionary<string, string>
        {
        };

        /// <summary>
        /// What one run of the sweep found.
        /// </summary>
        internal sealed class Result
        {
            public int Objects;
            public int Swept;
            public int Saved;
            public int Events;
            // Path and property of each property written
            public readonly SortedSet<string> SweptPaths = new SortedSet<string>(StringComparer.Ordinal);
            public readonly SortedSet<string> Hidden = new SortedSet<string>(StringComparer.Ordinal);
            public readonly SortedSet<string> EventsTab = new SortedSet<string>(StringComparer.Ordinal);
            public readonly SortedSet<string> Custom = new SortedSet<string>(StringComparer.Ordinal);
            public readonly SortedSet<string> NoByteChange = new SortedSet<string>(StringComparer.Ordinal);
            public readonly SortedDictionary<string, SortedSet<string>> Refused = new SortedDictionary<string, SortedSet<string>>(StringComparer.Ordinal);
            public readonly HashSet<string> SavedTypes = new HashSet<string>();
            public readonly List<string> Failures = new List<string>();
            public string Report;

            /// <summary>
            /// The counts that two ways of writing must share.
            /// </summary>
            public string Counts
            {
                get
                {
                    return "objects " + Objects + ", properties swept " + Swept + ", saved for " + Saved + " types, hidden " + Hidden.Count +
                        ", events " + Events + " (" + EventsTab.Count + " rows of the Events tab), custom " + Custom.Count;
                }
            }
        }

        /// <summary>
        /// A SetPropertiesCommand of the value, run on the stack.
        /// </summary>
        public static readonly SweepWrite ByCommand = (project, stack, path, target, property, value) =>
        {
            SetPropertiesCommand command = SetPropertiesCommand.Create(project.Game, path,
                new[] { new KeyValuePair<string, object>(property.Name, value) });
            if (command != null)
            {
                stack.Execute(command);
            }
        };

        /// <summary>
        /// A Boolean custom property whose default is the empty text, for every kind of owner: the sample's schema applies
        /// to none of the GUIs, controls, regions and walkable areas. Saved, so that the files are current again.
        /// </summary>
        public static void AddACustomPropertyForEveryOwner(TestProject project)
        {
            CustomProperties.Schema.PropertyDefinitions.Add(new CustomPropertySchemaItem
            {
                Name = "Lit", Description = "Lit", Type = CustomPropertyType.Boolean, DefaultValue = string.Empty,
                AppliesTo = CustomPropertyAppliesTo.Everything,
            });
            Assert.That(project.Save(null), Is.True);
        }

        public static void UndoAll(CommandStack stack)
        {
            while (stack.CanUndo)
            {
                stack.Undo();
            }
        }

        private static void RedoAll(CommandStack stack)
        {
            while (stack.CanRedo)
            {
                stack.Redo();
            }
        }

        // Writes the first candidate value that the write takes and that the setter does not turn into the old value (a
        // clamp); false when there is none (the errors in rejected)
        private static bool WriteAnother(TestProject project, CommandStack stack, string path, object target, PropertyDescription property,
            SweepWrite write, List<string> rejected)
        {
            PropertyDescriptor descriptor = PropertyAccess.Find(target, property.Name);
            object old = PropertyAccess.ValueOf(target, descriptor);
            foreach (object value in SweepValues.Candidates(target, property))
            {
                try
                {
                    write(project, stack, path, target, property, value);
                    if (!stack.CanUndo)
                    {
                        continue;
                    }
                    if (Equals(descriptor.GetValue(target), old))
                    {
                        UndoAll(stack);
                        rejected.Add(value + ": the setter kept the old value");
                        continue;
                    }
                    return true;
                }
                catch (AGSEditorException ex)
                {
                    rejected.Add(value + ": " + ex.Message);
                }
            }
            return false;
        }

        // The type of the object whose custom properties the path's object is, or null
        private static string OwnerOfProperties(TestProject project, string path)
        {
            return path.EndsWith("/Properties") ?
                EntityPaths.Resolve(project.Game, path.Substring(0, path.Length - "/Properties".Length)).GetType().Name : null;
        }

        /// <summary>
        /// Adds the Boolean custom property for every owner (AddACustomPropertyForEveryOwner), then sweeps the project with
        /// the write.
        /// </summary>
        public static Result Run(TestProject project, SweepWrite write)
        {
            AddACustomPropertyForEveryOwner(project);
            var result = new Result();
            var stack = new CommandStack();
            foreach (KeyValuePair<string, object> entry in project.AllObjects())
            {
                string path = entry.Key;
                object target = entry.Value;
                result.Objects++;
                foreach (PropertyDescription property in PropertyAccess.Describe(target))
                {
                    // The properties that the object's state hides from the grid are swept too, and so are the
                    // Events tab's rows: every event of every object, and the module of their functions
                    if (property.HiddenNow && property.Settable)
                    {
                        result.Hidden.Add(target.GetType().Name + "." + property.Name);
                    }
                    if (property.InEventsTab && property.Settable)
                    {
                        bool cursorEvent = PropertyAccess.Find(target, property.Name) is InteractionEventPropertyDescriptor;
                        result.EventsTab.Add(target.GetType().Name + "." + (cursorEvent ? "cursor event" : property.Name));
                        result.Events += property.Kind == PropertyAccess.KIND_EVENT ? 1 : 0;
                    }
                    string name = target.GetType().Name + "." + property.Name;
                    if (!property.Settable)
                    {
                        if (!result.Refused.ContainsKey(property.Refusal))
                        {
                            result.Refused[property.Refusal] = new SortedSet<string>(StringComparer.Ordinal);
                        }
                        result.Refused[property.Refusal].Add(name);
                        continue;
                    }

                    var rejected = new List<string>();
                    if (!WriteAnother(project, stack, path, target, property, write, rejected))
                    {
                        if (!SweepValues.NoOtherValue.ContainsKey(name))
                        {
                            result.Failures.Add(path + " " + property.Name + ": no other value was taken: " + string.Join(" | ", rejected));
                        }
                        continue;
                    }
                    result.Swept++;
                    result.SweptPaths.Add(path + " " + property.Name);
                    if (target is CustomProperties)
                    {
                        result.Custom.Add(OwnerOfProperties(project, path) + "." + property.Name);
                    }
                    string step = path + " " + stack.Done[stack.Done.Count - 1].Description;

                    // Each file is compared once: what differs must be unsaved
                    List<string> changed = project.ChangedDocuments();
                    List<string> notSaid = changed.Where(document => !stack.UnsavedDocuments.Any(d => d.ToString() == document)).ToList();
                    if (notSaid.Count > 0)
                    {
                        result.Failures.Add(step + ": changed and not unsaved: " + string.Join(", ", notSaid));
                    }
                    if (changed.Count == 0)
                    {
                        result.NoByteChange.Add(name);
                    }

                    UndoAll(stack);
                    List<string> changedAfterUndo = project.ChangedDocuments();
                    if (stack.UnsavedDocuments.Any() || changedAfterUndo.Count > 0)
                    {
                        result.Failures.Add(step + ": after undo, unsaved " + string.Join(", ", stack.UnsavedDocuments) +
                            "; changed " + string.Join(", ", changedAfterUndo));
                    }

                    // The save mark does not depend on the property: one property per type is saved
                    if (result.SavedTypes.Add(target.GetType().Name))
                    {
                        RedoAll(stack);
                        if (!project.Save(stack) || stack.UnsavedDocuments.Any() || !project.AllFilesCurrent())
                        {
                            result.Failures.Add(step + ": after the save, unsaved " + string.Join(", ", stack.UnsavedDocuments) +
                                "; files current " + project.AllFilesCurrent());
                        }

                        // Back to the files of the start for the next property
                        UndoAll(stack);
                        Assert.That(project.Save(stack), Is.True);
                        result.Saved++;
                    }
                    stack.Clear();
                }
            }

            var report = new StringBuilder();
            report.AppendLine(result.Counts);
            foreach (KeyValuePair<string, SortedSet<string>> reason in result.Refused)
            {
                report.AppendLine("refused (" + reason.Value.Count + "): " + reason.Key + ": " + string.Join(", ", reason.Value));
            }
            report.AppendLine("no byte changed: " + string.Join(", ", result.NoByteChange));
            report.AppendLine("hidden by the state, swept: " + string.Join(", ", result.Hidden));
            report.AppendLine("the Events tab's rows, swept (" + result.Events + " events): " + string.Join(", ", result.EventsTab));
            result.Report = report.ToString();
            TestContext.Progress.WriteLine(result.Report);
            return result;
        }

        /// <summary>
        /// What every sweep must find: no failure, and the objects and properties that the sample has.
        /// </summary>
        public static void AssertComplete(Result result)
        {
            string report = result.Report;
            Assert.That(result.Failures.Count, Is.EqualTo(0), report + string.Join(Environment.NewLine, result.Failures));
            Assert.That(result.NoByteChange, Is.EquivalentTo(NoByteChange.Keys), "a property whose change writes the same files is listed with its reason");
            Assert.That(result.Swept, Is.GreaterThan(300));
            Assert.That(result.Hidden, Does.Contain("Character.MovementSpeedX").And.Contain("GUIButton.MouseOverBackgroundColor")
                .And.Contain("Settings.GlobalSpeechAnimationDelay").And.Contain("RuntimeSetup.CustomSavePath")
                .And.Contain("RoomObject.Baseline").And.Contain("RoomRegion.RedTint").And.Contain("RoomWalkableArea.MinScalingLevel"), report);
            // The room of the sample and its contents (the sample has no data.xml of room 2)
            Assert.That(result.SavedTypes, Does.Contain("Room").And.Contain("RoomObject").And.Contain("RoomHotspot").And.Contain("RoomRegion")
                .And.Contain("RoomWalkableArea").And.Contain("RoomWalkBehind"), report);
            // A fixed and a cursor event of each kind of object that has them, and the module's row
            Assert.That(result.EventsTab, Is.SupersetOf(new[]
            {
                "Character.OnAnyClick", "Character.cursor event", "Character.ScriptModule", "InventoryItem.OnAnyClick",
                "InventoryItem.cursor event", "InventoryItem.ScriptModule", "NormalGUI.OnClick", "NormalGUI.ScriptModule",
                "GUIButton.OnClick", "GUIListBox.OnSelectionChanged", "GUISlider.OnChange", "GUITextBox.OnActivate",
                "Room.OnLoad", "RoomObject.OnAnyClick", "RoomObject.cursor event", "RoomHotspot.OnWalkOn", "RoomHotspot.cursor event",
                "RoomRegion.OnStanding",
            }), report);
            Assert.That(result.Events, Is.GreaterThan(100), report);
            // The custom properties of every kind of owner
            Assert.That(result.Custom, Is.SupersetOf(new[]
            {
                "Character.Weight", "Character.Fragile", "Character.Comment", "Character.Lit", "InventoryItem.Weight", "Dialog.Weight",
                "AudioClip.Weight", "NormalGUI.Lit", "TextWindowGUI.Lit", "GUIButton.Lit", "GUILabel.Lit", "Room.Weight", "RoomObject.Comment",
                "RoomHotspot.Fragile", "RoomRegion.Lit", "RoomWalkableArea.Lit",
            }), string.Join(", ", result.Custom));
        }
    }
}
