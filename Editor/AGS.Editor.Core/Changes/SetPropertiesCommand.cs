using AGS.Types;
using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Globalization;
using System.Linq;
using System.Reflection;

namespace AGS.Editor
{
    /// <summary>
    /// Sets properties of one object of the game, all or nothing, as one undo step; an event of the
    /// object is one of its properties (PropertyAccess.Find), whose old function an undo writes back (a
    /// cursor event's missing entry as missing). Create reads and
    /// checks before anything is written: the path, each property (PropertyAccess.Find), its refusal and
    /// its name check (EditRules.CheckName), the conversion of its value and its old value. Do writes the
    /// values in their order, those of the properties that the object's state hid when the command was
    /// made after the others (as the grid can change them only after the switch that shows them), and
    /// runs each follow-up (EditRules.Applied), then reads each property back:
    /// a view's or sprite's number that the game does not have (EditRules.CheckHeld, judged on what the
    /// property holds, as the grid judges it) takes back what was written and is refused; the changes and
    /// the description are the values the properties got (a setter keeps a value in its range, a
    /// follow-up moves it), and when every property has its old value again the command takes back what
    /// it wrote and throws a NothingChangedException. null, a text never set, is refused where the
    /// setter needs a text or the object cannot hold it (a property read from the text fails). Undo
    /// takes the follow-ups back and writes the old values, with those of the other properties that a
    /// setter wrote (EditRules.AlsoWrittenBySetter), in the reverse order; for an object's custom
    /// properties (the path's /Properties) it puts back each entry as it was stored, or none. An undo is
    /// refused, and writes nothing, when a property no longer holds the value read back after Do (a custom
    /// property its stored entry): a write since, in the editor or by another command, would be lost; a redo
    /// likewise when a property no longer holds its old value; either throws an ObjectGoneException when the
    /// game no longer holds the object (deleted in the editor), for which the stack cuts its history. Do and Undo
    /// mark the room of a change in its data.xml modified (Room.Modified), so that a save writes it; the
    /// documents of custom properties are their owner's.
    /// </summary>
    public sealed class SetPropertiesCommand : IProjectCommand
    {
        private sealed class Step
        {
            public PropertyDescriptor Descriptor;
            // The value that Do writes, as the request gave it
            public object Requested;
            // The old value and, after Do, the value read back
            public PropertyChange Change;
            // The values before the write of the other properties that the setter may write
            // (EditRules.AlsoWrittenBySetter)
            public List<KeyValuePair<PropertyDescriptor, object>> AlsoWritten;
            public Action TakeBack;
            // For a custom property, the text stored before the write, null when none was, and after it
            public string StoredBefore;
            public string StoredAfter;
        }

        // Undo ran last: the next Do is a redo, which checks first that nothing was written since
        private bool _undone;

        private readonly Game _game;
        private readonly List<Step> _steps;
        // The room whose data.xml the change is in, which Do and Undo mark modified so that a save writes it
        private readonly Room _room;
        // The target's custom properties, when it is an object's custom properties
        private readonly CustomProperties _customProperties;

        private SetPropertiesCommand(Game game, string path, object target, object owner, List<Step> steps)
        {
            _game = game;
            _steps = steps;
            Path = path;
            Target = target;
            // An object's custom properties are written where the object is, as its property Properties
            Documents = owner != null ? EntityPaths.DocumentsOf(game, owner, new[] { PropertyAccess.CUSTOM_PROPERTIES }) :
                EntityPaths.DocumentsOf(game, target, steps.Select(s => s.Change.Name));
            Room room = ProjectRooms.RoomOf(owner ?? target);
            _room = room != null && Documents.Contains(ProjectDocument.Room(room.Number)) ? room : null;
            _customProperties = target as CustomProperties;
        }

        /// <summary>
        /// The command that sets the named properties of the path's object to the values (text through
        /// the property's converter, or a number or bool: PropertyAccess.Convert). A value equal to the
        /// property's is left out; null when every value is unchanged. Throws an AGSEditorException for
        /// a path or property that does not exist, a property given twice, a refused property, a value
        /// that does not convert, or a value that a check refuses; nothing has been written then.
        /// </summary>
        public static SetPropertiesCommand Create(Game game, string path, IEnumerable<KeyValuePair<string, object>> values)
        {
            string trimmed = (path ?? string.Empty).Trim('/');
            object target = EntityPaths.Resolve(game, trimmed);
            PropertyAccess.CheckEventNames(target);
            var steps = new List<Step>();
            var names = new HashSet<string>();
            foreach (KeyValuePair<string, object> value in values)
            {
                if (!names.Add(value.Key))
                {
                    throw new AGSEditorException(trimmed + " " + value.Key + ": the property is given twice.");
                }
                PropertyDescriptor descriptor = PropertyAccess.Find(target, value.Key);
                string refusal = EditRules.Refusal(target, descriptor);
                if (refusal != null)
                {
                    throw new AGSEditorException(trimmed + " " + value.Key + ": " + refusal + ".");
                }
                object newValue = PropertyAccess.Convert(target, descriptor, value.Value);
                object oldValue = PropertyAccess.ValueOf(target, descriptor);
                if (Equals(newValue, oldValue))
                {
                    continue;
                }
                // A view's or sprite's number is judged after the write (Do), on what the property holds
                string message = EditRules.CheckName(game, target, value.Key, newValue);
                if (message != null)
                {
                    throw new AGSEditorException(trimmed + " " + value.Key + ": " + message);
                }
                steps.Add(new Step { Descriptor = descriptor, Requested = newValue, Change = new PropertyChange(value.Key, oldValue, newValue) });
            }
            // The grid changes a property that the object's state hides only after the switch that shows it:
            // those values are written last (a stable sort keeps the order given in each group). The Events
            // tab's rows are always shown
            ISet<string> shownNow = PropertyAccess.ShownNow(target);
            steps = steps.OrderBy(s => shownNow.Contains(s.Descriptor.Name) || GameObjectEvents.IsEventsTabRow(s.Descriptor) ? 0 : 1).ToList();
            return steps.Count > 0 ? new SetPropertiesCommand(game, trimmed, target, EntityPaths.PropertiesOwner(game, trimmed), steps) : null;
        }

        public string Path { get; }

        public object Target { get; }

        /// <summary>
        /// The properties with their old values and their new ones: as requested before the first Do,
        /// as read back after it.
        /// </summary>
        public IReadOnlyList<PropertyChange> Changes
        {
            get { return _steps.Select(s => s.Change).ToList().AsReadOnly(); }
        }

        public string Description
        {
            get
            {
                // The empty text as "", which would read as nothing
                return "Set " + Path + " " + string.Join(", ", _steps.Select(s => s.Change.NewValue == null ? s.Change.Name + " to null" :
                    s.Change.Name + " to " + (string.Empty.Equals(s.Change.NewValue) ? "\"\"" :
                    System.Convert.ToString(PropertyAccess.Plain(Target, s.Descriptor, s.Change.NewValue), CultureInfo.InvariantCulture))));
            }
        }

        public IReadOnlyList<ProjectDocument> Documents { get; }

        /// <summary>
        /// Writes the values and runs their follow-ups, then reads the properties back. When a setter or
        /// a follow-up throws, or a property holds a view's or sprite's number that the game does not have,
        /// what was written is taken back and the error goes on as an AGSEditorException; when every
        /// property has its old value again, it is taken back too and a NothingChangedException is thrown.
        /// </summary>
        public void Do()
        {
            if (_undone)
            {
                CheckNothingWrittenSince(false);
            }
            var done = new List<Step>();
            Step current = null;
            try
            {
                foreach (Step step in _steps)
                {
                    current = step;
                    step.TakeBack = null;
                    step.AlsoWritten = EditRules.AlsoWrittenBySetter(Target, step.Change.Name)
                        .Select(name => PropertyAccess.Named(Target, name))
                        .Select(written => new KeyValuePair<PropertyDescriptor, object>(written, written.GetValue(Target)))
                        .ToList();
                    step.StoredBefore = _customProperties != null ? _customProperties.StoredValue(step.Descriptor.Name) : null;
                    step.Descriptor.SetValue(Target, step.Requested);
                    done.Add(step);
                    step.TakeBack = EditRules.Applied(_game, Target, step.Change.Name, step.Change.OldValue);
                }
            }
            catch (Exception ex)
            {
                // A setter throws what it likes (ValidateScriptName: InvalidDataException; a range:
                // ArgumentException), through reflection, and may have written part of the value before
                // (a cursor's name): the old value of the step that threw goes back too
                if (current != null && current.AlsoWritten != null && !done.Contains(current))
                {
                    done.Add(current);
                }
                TakeBack(done);
                Exception cause = ex is TargetInvocationException && ex.InnerException != null ? ex.InnerException : ex;
                if (current.Requested == null)
                {
                    // A setter that needs a text (a script name's validation) throws what it likes on null
                    throw new AGSEditorException(Path + " " + current.Change.Name + ": " + NO_NULL, cause);
                }
                throw new AGSEditorException(Path + " " + current.Change.Name + ": " + cause.Message, cause);
            }

            // A null that the object cannot hold: a property read from the text fails (a font's script ID
            // from its name)
            Step nullStep = _steps.FirstOrDefault(s => s.Requested == null);
            if (nullStep != null && !AllPropertiesRead())
            {
                TakeBack(done);
                throw new AGSEditorException(Path + " " + nullStep.Change.Name + ": " + NO_NULL);
            }

            // What the properties got, the follow-ups done
            object[] got = _steps.Select(s => PropertyAccess.ValueOf(Target, s.Descriptor)).ToArray();
            for (int i = 0; i < _steps.Count; ++i)
            {
                string missing = EditRules.CheckHeld(_game, Target, _steps[i].Change.Name, got[i]);
                if (missing != null)
                {
                    TakeBack(done);
                    throw new AGSEditorException(Path + " " + _steps[i].Change.Name + ": " + missing);
                }
            }
            if (_steps.Select((s, i) => Equals(got[i], s.Change.OldValue)).All(same => same))
            {
                TakeBack(done);
                throw new NothingChangedException(Path + ": every property kept its value.");
            }
            for (int i = 0; i < _steps.Count; ++i)
            {
                _steps[i].Change = new PropertyChange(_steps[i].Change.Name, _steps[i].Change.OldValue, got[i]);
                _steps[i].StoredAfter = _customProperties != null ? _customProperties.StoredValue(_steps[i].Descriptor.Name) : null;
            }
            MarkRoomModified();
            _undone = false;
        }

        // Throws an AGSEditorException, before anything is written, when a property no longer holds what the command
        // left in it (a write since, in the editor or by another command): for an undo the value read back after Do,
        // for a redo the old value that Undo wrote back; for a custom property its stored entry. Before that, an
        // ObjectGoneException when the game no longer holds the object (EntityPaths.Holds), whose values nobody reads
        private void CheckNothingWrittenSince(bool undo)
        {
            if (!EntityPaths.Holds(_game, Path, Target))
            {
                throw new ObjectGoneException("The object of " + Path + " is no longer in the game (deleted or replaced in the editor since " +
                    "this change was " + (undo ? "made" : "undone") + "): the " + (undo ? "undo" : "redo") + " of \"" + Description +
                    "\" cannot run, and nothing was written.");
            }
            foreach (Step step in _steps)
            {
                bool holds = _customProperties != null ?
                    _customProperties.StoredValue(step.Descriptor.Name) == (undo ? step.StoredAfter : step.StoredBefore) :
                    Equals(PropertyAccess.ValueOf(Target, step.Descriptor), undo ? step.Change.NewValue : step.Change.OldValue);
                if (!holds)
                {
                    throw new AGSEditorException(Path + " " + step.Change.Name + " was changed since this change was " + (undo ? "made" : "undone") +
                        " (in the editor or by another command): the " + (undo ? "undo" : "redo") + " of \"" + Description +
                        "\" is refused, and nothing was written.");
                }
            }
        }

        private void MarkRoomModified()
        {
            if (_room != null)
            {
                _room.Modified = true;
            }
        }

        private const string NO_NULL = "the property does not take null, only a text (the empty text too).";

        // Every property of the object can be read
        private bool AllPropertiesRead()
        {
            foreach (PropertyDescriptor descriptor in TypeDescriptor.GetProperties(Target))
            {
                try
                {
                    descriptor.GetValue(Target);
                }
                catch (Exception)
                {
                    return false;
                }
            }
            return true;
        }

        public void Undo()
        {
            CheckNothingWrittenSince(true);
            TakeBack(_steps);
            MarkRoomModified();
            _undone = true;
        }

        private void TakeBack(List<Step> steps)
        {
            for (int i = steps.Count - 1; i >= 0; --i)
            {
                Step step = steps[i];
                if (step.TakeBack != null)
                {
                    step.TakeBack();
                    step.TakeBack = null;
                }
                if (_customProperties != null)
                {
                    // The stored entry itself: a value equal to the default is not stored, and a stored text that
                    // does not read under the property's type cannot be written through the property
                    _customProperties.StoreValue(step.Descriptor.Name, step.StoredBefore);
                    continue;
                }
                step.Descriptor.SetValue(Target, step.Change.OldValue);
                foreach (KeyValuePair<PropertyDescriptor, object> written in step.AlsoWritten)
                {
                    written.Key.SetValue(Target, written.Value);
                }
            }
        }
    }
}
