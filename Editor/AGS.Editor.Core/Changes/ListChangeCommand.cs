using AGS.Types;
using System;
using System.Collections.Generic;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// Makes elements of a list or takes one out, as one undo step (EntityPaths.New, Insert, Remove: the IDs of the
    /// others move with it, a view keeps its own). A create's first Do makes each element as the editor's New does,
    /// puts it at the end of the folder (or the list), then writes its values through a SetPropertiesCommand on the
    /// element's path: a refusal takes every element of the call out again and goes on as the error. Its undo takes
    /// the elements out, the last first, each keeping the values it has (taking it out also closes the gap its z-order
    /// left among a GUI's controls, the one follow-up of a value on another object); a redo puts the same objects back.
    /// An insert (Insert) is a create of elements that its caller made: its Do puts them at the end as they are.
    /// A delete's Do takes the element out (refused for the player character and a view in use); its undo puts the
    /// same object back at its place and ID. Before anything is written, an element or the object holding its list
    /// that the game no longer holds is an ObjectGoneException (EntityPaths.Holds), for which the stack cuts its
    /// history; a put-back that is refused (the script name taken since, the folder gone, a view's ID taken, the list
    /// full) changes nothing. Do and Undo mark the room of a room's objects modified (Room.Modified).
    /// </summary>
    public sealed class ListChangeCommand : IProjectCommand
    {
        private sealed class Element
        {
            public object Item;
            // Where the element is (after an insert: the place it took) or was (after a remove)
            public ListPlace Place;
            public SetPropertiesCommand Values;
        }

        private readonly Game _game;
        private readonly string _type;
        private string _folder;
        private readonly IList<IList<KeyValuePair<string, object>>> _values;
        private readonly List<Element> _elements = new List<Element>();
        // The path of the object that holds the list, empty for a root list
        private readonly string _holderPath;
        // The room whose objects the list is, which Do and Undo mark modified
        private readonly Room _room;
        private string _description;

        private ListChangeCommand(Game game, string listPath, object holder, bool removes)
        {
            _game = game;
            ListPath = listPath;
            Holder = holder;
            Removes = removes;
            _holderPath = listPath.Contains('/') ? listPath.Substring(0, listPath.LastIndexOf('/')) : string.Empty;
            _room = holder as Room;
        }

        private ListChangeCommand(Game game, string listPath, object holder, string type, string folder,
            IList<IList<KeyValuePair<string, object>>> values)
            : this(game, listPath, holder, false)
        {
            _type = type;
            _folder = folder;
            _values = values;
            _description = values.Count == 1 ? "Create an element in " + listPath : "Create " + values.Count + " elements in " + listPath;
        }

        /// <summary>
        /// The command that makes one element of the list for each entry of values (the properties to set on it, as a
        /// set takes them; empty for none), of the type (for a list of several types, else null), in the folder (for a
        /// list kept in folders, null or empty for the root). Throws an AGSEditorException, before anything is made, for
        /// a list that create does not take, a type or a folder that it refuses, and no values.
        /// </summary>
        public static ListChangeCommand Create(Game game, string listPath, string type, string folder,
            IList<IList<KeyValuePair<string, object>>> values)
        {
            string canonical;
            object holder = EntityPaths.ChangeableList(game, listPath, out canonical);
            if (values == null || values.Count == 0)
            {
                throw new AGSEditorException("No element to make: give the values of each element, an empty set of values for one with its defaults.");
            }
            // The type and the folder are refused before anything is made: the element made here is never put into the list
            object probe = EntityPaths.New(game, canonical, type);
            EntityPaths.PlaceAtEnd(game, canonical, probe, folder);
            return new ListChangeCommand(game, canonical, holder, type, folder, values.ToList());
        }

        /// <summary>
        /// The command that puts elements that the caller made (a paste, an import, a parser word's synonym: NewSynonym)
        /// into the list, in their order, at the end of the folder (for a list kept in folders, null or empty for the
        /// root) or of the list, as a create puts what it makes: each with its own values, the ID the list gives at the
        /// end. Its undo takes them out, the last first; its redo puts the same objects back. Throws an
        /// AGSEditorException, before anything is put in, for a list that create does not take, a folder that it
        /// refuses and no elements; an element that the list refuses (its script name used: InsertRefusal) is refused
        /// by Do, which then puts none in.
        /// </summary>
        public static ListChangeCommand Insert(Game game, string listPath, IList<object> elements, string folder)
        {
            string canonical;
            object holder = EntityPaths.ChangeableList(game, listPath, out canonical);
            if (elements == null || elements.Count == 0)
            {
                throw new AGSEditorException("No element to put into " + canonical + ".");
            }
            EntityPaths.PlaceAtEnd(game, canonical, elements[0], folder);
            var command = new ListChangeCommand(game, canonical, holder, false);
            command._folder = folder;
            foreach (object element in elements)
            {
                command._elements.Add(new Element { Item = element });
            }
            command._description = elements.Count == 1 ? "Add an element to " + canonical : "Add " + elements.Count + " elements to " + canonical;
            return command;
        }

        /// <summary>
        /// The command that takes the element at the path out of its list. Throws an AGSEditorException for a path that
        /// is no element of a list that delete takes; a refused delete is refused by Do.
        /// </summary>
        public static ListChangeCommand Delete(Game game, string path)
        {
            string listPath;
            object holder;
            object item = EntityPaths.ChangeableElement(game, path, out listPath, out holder);
            var command = new ListChangeCommand(game, listPath, holder, true);
            command._elements.Add(new Element { Item = item });
            command._description = "Delete " + EntityPaths.Entry(game, listPath, item).Path;
            return command;
        }

        /// <summary>
        /// The canonical path of the list when the command was made.
        /// </summary>
        public string ListPath { get; }

        /// <summary>
        /// The object that holds the list: the game for a root list.
        /// </summary>
        public object Holder { get; }

        /// <summary>
        /// Whether Do takes the elements out (a delete) rather than putting them in (a create).
        /// </summary>
        public bool Removes { get; }

        /// <summary>
        /// The elements, in the order made; empty before a create's first Do.
        /// </summary>
        public IReadOnlyList<object> Items
        {
            get { return _elements.Select(e => e.Item).ToList().AsReadOnly(); }
        }

        /// <summary>
        /// The command that wrote each element's values at the first Do, in the order of Items; null where nothing was
        /// written.
        /// </summary>
        public IReadOnlyList<SetPropertiesCommand> Values
        {
            get { return _elements.Select(e => e.Values).ToList().AsReadOnly(); }
        }

        /// <summary>
        /// For a delete, after Do: how many other elements got a new ID.
        /// </summary>
        public int Renumbered { get; private set; }

        /// <summary>
        /// For a room's delete, after Do: the characters that started in it, which have no starting room now (-1).
        /// </summary>
        public IReadOnlyList<Character> CharactersWithoutRoom
        {
            get { return _elements.Where(e => e.Place != null).SelectMany(e => e.Place.CharactersWithoutRoom).ToList().AsReadOnly(); }
        }

        public string Description
        {
            get { return _description; }
        }

        public IReadOnlyList<ProjectDocument> Documents
        {
            get
            {
                var documents = new List<ProjectDocument>();
                foreach (Element element in _elements)
                {
                    // A dialog's options are in the dialog's files, whose list holds no deleted option
                    IEnumerable<ProjectDocument> named = Holder is Dialog ? new[] { ProjectDocument.Dialog(((Dialog)Holder).ID) } :
                        EntityPaths.DocumentsOf(_game, element.Item, new string[0]);
                    if (element.Values != null)
                    {
                        named = named.Concat(element.Values.Documents);
                    }
                    documents.AddRange(named.Where(d => !documents.Contains(d)));
                }
                return documents.AsReadOnly();
            }
        }

        public void Do()
        {
            if (Removes)
            {
                TakeOut(false);
            }
            else if (_elements.Count == 0)
            {
                Make();
            }
            else
            {
                PutBack(false);
            }
            MarkRoomModified();
        }

        public void Undo()
        {
            if (Removes)
            {
                PutBack(true);
            }
            else
            {
                TakeOut(true);
            }
            MarkRoomModified();
        }

        // The first Do of a create: each element made, put at the end of its folder and given its values; a refusal
        // takes back everything made so far
        private void Make()
        {
            try
            {
                foreach (IList<KeyValuePair<string, object>> values in _values)
                {
                    var element = new Element { Item = EntityPaths.New(_game, ListPath, _type) };
                    ListPlace end = EntityPaths.PlaceAtEnd(_game, ListPath, element.Item, _folder);
                    EntityPaths.TakeFolderDefaults(_game, ListPath, element.Item, end);
                    element.Place = EntityPaths.Insert(_game, ListPath, Holder, element.Item, end);
                    _elements.Add(element);
                    string path = EntityPaths.Entry(_game, ListPath, element.Item).Path;
                    SetPropertiesCommand command = values.Count > 0 ? SetPropertiesCommand.Create(_game, path, values) : null;
                    if (command != null)
                    {
                        try
                        {
                            command.Do();
                            element.Values = command;
                        }
                        catch (NothingChangedException)
                        {
                            // A setter kept every value it had: the element as New made it
                        }
                    }
                }
            }
            catch (Exception)
            {
                for (int i = _elements.Count - 1; i >= 0; --i)
                {
                    if (_elements[i].Values != null)
                    {
                        _elements[i].Values.Undo();
                    }
                    EntityPaths.Remove(_game, ListPath, Holder, _elements[i].Item, _elements[i].Place);
                }
                _elements.Clear();
                throw;
            }
            _description = _elements.Count == 1 ? "Create " + EntityPaths.Entry(_game, ListPath, _elements[0].Item).Path :
                "Create " + _elements.Count + " elements in " + ListPath;
        }

        private string Run(bool undo)
        {
            return (undo ? "undo" : "redo") + " of \"" + Description + "\"";
        }

        // A delete's Do, a create's undo: every element is checked to be in the game, then each taken out, the last first
        private void TakeOut(bool undo)
        {
            bool first = Removes && !undo && _elements[0].Place == null;
            foreach (Element element in _elements)
            {
                if (!EntityPaths.Holds(_game, ListPath + "/*", element.Item))
                {
                    throw new ObjectGoneException("An element of " + ListPath + " that this change " + (Removes ? "deleted" : "made") +
                        " is no longer in the game (deleted or replaced in the editor since this change was " + (undo ? "made" : "undone") +
                        "): the " + Run(undo) + " cannot run, and nothing was changed.");
                }
                string refusal = EntityPaths.RemoveRefusal(_game, element.Item, Removes ? null : element.Place);
                if (refusal != null)
                {
                    throw new AGSEditorException(first ? refusal : "The " + Run(undo) + " is refused, and nothing was changed: " + refusal);
                }
            }
            int renumbered = 0;
            for (int i = _elements.Count - 1; i >= 0; --i)
            {
                Element element = _elements[i];
                try
                {
                    element.Place = EntityPaths.Remove(_game, ListPath, Holder, element.Item, Removes ? null : element.Place);
                }
                catch (Exception)
                {
                    // Those taken out are put back, the last taken out first
                    for (int j = i + 1; j < _elements.Count; ++j)
                    {
                        _elements[j].Place = EntityPaths.Insert(_game, ListPath, Holder, _elements[j].Item, _elements[j].Place);
                    }
                    throw;
                }
                renumbered += element.Place.Renumbered;
            }
            Renumbered = renumbered;
        }

        // A delete's undo, a create's redo, an insert's Do: the object holding the list is checked to be in the game, then
        // each element put back, the first first (an insert's first Do puts each at the end); a refusal takes back those
        // put back
        private void PutBack(bool undo)
        {
            if (_holderPath.Length > 0 && !EntityPaths.Holds(_game, _holderPath, Holder))
            {
                throw new ObjectGoneException("The object of " + _holderPath + " is no longer in the game (deleted or replaced in the editor since " +
                    "this change was " + (undo ? "made" : "undone") + "): the " + Run(undo) + " cannot run, and nothing was changed.");
            }
            bool first = _elements[0].Place == null;
            for (int i = 0; i < _elements.Count; ++i)
            {
                try
                {
                    ListPlace place = _elements[i].Place ?? EntityPaths.PlaceAtEnd(_game, ListPath, _elements[i].Item, _folder);
                    string refusal = EntityPaths.InsertRefusal(_game, ListPath, Holder, _elements[i].Item, place);
                    if (refusal != null)
                    {
                        throw new AGSEditorException(refusal);
                    }
                    _elements[i].Place = EntityPaths.Insert(_game, ListPath, Holder, _elements[i].Item, place);
                }
                catch (Exception ex)
                {
                    for (int j = i - 1; j >= 0; --j)
                    {
                        ListPlace had = EntityPaths.Remove(_game, ListPath, Holder, _elements[j].Item, _elements[j].Place);
                        _elements[j].Place = first ? null : had;
                    }
                    if (ex is AGSEditorException)
                    {
                        throw new AGSEditorException((first ? "Nothing was added to " + ListPath + ": " : "The " + Run(undo) +
                            " is refused, and nothing was changed: ") + ex.Message.TrimEnd('.') +
                            (first ? "." : " (in the editor or by another command)."), ex);
                    }
                    throw;
                }
            }
            if (first)
            {
                _description = _elements.Count == 1 ? "Add " + EntityPaths.Entry(_game, ListPath, _elements[0].Item).Path :
                    "Add " + _elements.Count + " elements to " + ListPath;
            }
        }

        private void MarkRoomModified()
        {
            if (_room != null)
            {
                _room.Modified = true;
            }
        }
    }
}
