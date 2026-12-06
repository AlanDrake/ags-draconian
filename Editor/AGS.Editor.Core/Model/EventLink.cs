using AGS.Types;
using System.ComponentModel;

namespace AGS.Editor
{
    /// <summary>
    /// A function written into an empty event of an object at a build (EventLinks.Find), with what the
    /// event held before, to take it back. The link holds the event's row of the Events tab
    /// (GameObjectEvents.EventsTabProperties), the one writer of the event: a cursor event's row writes by
    /// the event's UID, so the link reaches its event after the cursor was renamed.
    /// </summary>
    public sealed class EventLink
    {
        private readonly PropertyDescriptor _row;

        public EventLink(object target, PropertyDescriptor row, string function, string oldFunction)
        {
            Target = target;
            _row = row;
            EventName = row.Name;
            Function = function;
            OldFunction = oldFunction;
        }

        public object Target { get; }

        /// <summary>
        /// The event's name when the link was made (GameObjectEvents.GetEvents): a fixed event's property or
        /// a cursor event's name, which follows the cursor's.
        /// </summary>
        public string EventName { get; }

        public string Function { get; }

        /// <summary>
        /// What the event held: null or the empty text.
        /// </summary>
        public string OldFunction { get; }

        /// <summary>
        /// What the event holds now: a fixed event's property, a cursor event's entry (null when none).
        /// </summary>
        public string Held
        {
            get { return (string)_row.GetValue(Target); }
        }

        public void Apply()
        {
            _row.SetValue(Target, Function);
        }

        /// <summary>
        /// Writes the old function back; a cursor event's entry is removed (InteractionEventPropertyDescriptor).
        /// </summary>
        public void TakeBack()
        {
            _row.SetValue(Target, OldFunction);
        }

        /// <summary>
        /// The line of the build's messages, in the words of the build's other event handler messages:
        /// "Room 1: Hotspot (2) hDoor's event Look_at linked to function "hDoor_Look" in script ...".
        /// </summary>
        public string Description
        {
            get
            {
                return $"{EventLinks.Label(Target)}'s event {EventName} linked to function \"{Function}\" in script " +
                    $"{GameObjectEvents.HandlerScriptFile(Target)}.";
            }
        }
    }
}
