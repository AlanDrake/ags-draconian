using AGS.Types;
using System;
using System.Collections.Generic;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// Writes the functions of a build's links (EventLinks.Find) into their events, as one undo step. Undo
    /// writes back what each event held, so that the files a save writes are those of before: a cursor
    /// event that had no entry has none again. An undo is refused, and writes nothing, when an event no
    /// longer holds its linked function; a redo when an event no longer holds what it held before. Do and
    /// Undo mark each room of the links modified, so that a save writes its data.xml.
    /// </summary>
    public sealed class LinkHandlersCommand : IProjectCommand
    {
        private readonly List<EventLink> _links;
        private readonly List<Room> _rooms;

        /// <summary>
        /// Throws an ArgumentException when there is no link.
        /// </summary>
        public LinkHandlersCommand(IEnumerable<EventLink> links)
        {
            _links = links.ToList();
            if (_links.Count == 0)
            {
                throw new ArgumentException("There is no event handler to link.", nameof(links));
            }
            _rooms = _links.Select(l => ProjectRooms.RoomOf(l.Target)).Where(r => r != null).Distinct().ToList();
            var documents = new List<ProjectDocument>();
            if (_links.Any(l => ProjectRooms.RoomOf(l.Target) == null))
            {
                documents.Add(ProjectDocument.Game);
            }
            documents.AddRange(_rooms.Select(r => ProjectDocument.Room(r.Number)));
            Documents = documents.AsReadOnly();
        }

        public IReadOnlyList<EventLink> Links
        {
            get { return _links.AsReadOnly(); }
        }

        public string Description
        {
            get { return _links.Count == 1 ? "Link 1 event handler" : "Link " + _links.Count + " event handlers"; }
        }

        public IReadOnlyList<ProjectDocument> Documents { get; }

        public void Do()
        {
            if (_undone)
            {
                CheckNothingWrittenSince(false);
            }
            foreach (EventLink link in _links)
            {
                link.Apply();
            }
            MarkRoomsModified();
            _undone = false;
        }

        public void Undo()
        {
            CheckNothingWrittenSince(true);
            for (int i = _links.Count - 1; i >= 0; --i)
            {
                _links[i].TakeBack();
            }
            MarkRoomsModified();
            _undone = true;
        }

        // Undo ran last: the next Do is a redo
        private bool _undone;

        // Throws an AGSEditorException, before anything is written, when an event no longer holds what the command
        // left in it (written since in the Events tab or by another command): for an undo the linked function, for a
        // redo what the event held before
        private void CheckNothingWrittenSince(bool undo)
        {
            foreach (EventLink link in _links)
            {
                if (link.Held != (undo ? link.Function : link.OldFunction))
                {
                    throw new AGSEditorException(EventLinks.Label(link.Target) + "'s event " + link.EventName + " was changed since the " +
                        "links were " + (undo ? "made" : "undone") + " (in the editor or by another command): the " + (undo ? "undo" : "redo") +
                        " of \"" + Description + "\" is refused, and nothing was written.");
                }
            }
        }

        private void MarkRoomsModified()
        {
            foreach (Room room in _rooms)
            {
                room.Modified = true;
            }
        }
    }
}
