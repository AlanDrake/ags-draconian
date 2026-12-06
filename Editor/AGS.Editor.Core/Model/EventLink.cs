using AGS.Types;

namespace AGS.Editor
{
    /// <summary>
    /// A function written into an empty event of an object at a build (EventLinks.Find), with what the
    /// event held before, to take it back.
    /// </summary>
    public sealed class EventLink
    {
        public EventLink(object target, string eventName, string function, string oldFunction)
        {
            Target = target;
            EventName = eventName;
            Function = function;
            OldFunction = oldFunction;
        }

        public object Target { get; }

        /// <summary>
        /// A name of GameObjectEvents.GetEvents: a fixed event's property or a cursor event's name.
        /// </summary>
        public string EventName { get; }

        public string Function { get; }

        /// <summary>
        /// What the event held: null or the empty text.
        /// </summary>
        public string OldFunction { get; }

        public void Apply()
        {
            GameObjectEvents.SetFunction(Target, EventName, Function);
        }

        /// <summary>
        /// Writes the old function back; a cursor event's entry is removed (GameObjectEvents.SetFunction).
        /// </summary>
        public void TakeBack()
        {
            GameObjectEvents.SetFunction(Target, EventName, OldFunction);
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
