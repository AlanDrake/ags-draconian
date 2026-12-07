using AGS.Types;
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// Imports sprites from a picture file into a sprite folder (ISpriteStore.Import), as one undo step:
    /// the folders of the path that are missing are made, and the sprites get their script names. The
    /// caller has checked the rectangles, the names and the count. Undo keeps the sprites' pixels, takes
    /// the sprites out of their folder and their slots, and takes away the folders it made where they are
    /// empty; it is refused, and changes nothing, when a sprite is no longer in its folder, and throws an
    /// ObjectGoneException (the stack cuts its history) when one is no longer the project's sprite of its
    /// number. A redo puts back the same Sprite objects with their kept pixels (the
    /// file is not read again), the folders taken away first; it is refused, and changes nothing, when a
    /// number or a script name was taken since, or the folder is no longer in the project. Do and Undo
    /// raise the root folder's SpritesUpdated (NotifyClientsOfUpdate), which the sprite manager follows.
    /// </summary>
    public sealed class ImportSpritesCommand : IProjectCommand
    {
        private readonly Game _game;
        private readonly ISpriteStore _store;
        private readonly string[] _path;
        private readonly string _file;
        private readonly IList<Rectangle> _rects;
        private readonly IList<string> _names;
        private readonly SpriteImportTransparency _transparency;

        // After the first Do: the sprites made, their folder, and the folders made, each after its parent
        private List<Sprite> _sprites;
        private SpriteFolder _folder;
        private readonly List<KeyValuePair<SpriteFolder, SpriteFolder>> _made = new List<KeyValuePair<SpriteFolder, SpriteFolder>>();
        // While undone: the sprites' pixels, and the folders that Undo took away, each after its parent
        private ISpritePixels[] _kept;
        private List<KeyValuePair<SpriteFolder, SpriteFolder>> _takenAway = new List<KeyValuePair<SpriteFolder, SpriteFolder>>();

        /// <summary>
        /// The import of the rectangles of the file into the folder (its path as list Sprites names it, ""
        /// for the root), each sprite with its name of names (null or empty for none; names may be null).
        /// </summary>
        public ImportSpritesCommand(Game game, ISpriteStore store, string folder, string file, IList<Rectangle> rects,
            IList<string> names, SpriteImportTransparency transparency)
        {
            _game = game;
            _store = store;
            _path = folder.Length == 0 ? new string[0] : folder.Split('/');
            FolderPath = folder;
            _file = file;
            _rects = rects.ToList();
            _names = names != null ? names.ToList() : (IList<string>)new string[_rects.Count];
            _transparency = transparency;
            Documents = new[] { ProjectDocument.Game };
        }

        public string FolderPath { get; }

        /// <summary>
        /// Whether the first Do made a folder of the path.
        /// </summary>
        public bool FolderCreated
        {
            get { return _made.Count > 0; }
        }

        /// <summary>
        /// The sprites made, in the rectangles' order; empty before the first Do.
        /// </summary>
        public IReadOnlyList<Sprite> Sprites
        {
            get { return (_sprites ?? new List<Sprite>()).AsReadOnly(); }
        }

        public string Description
        {
            get
            {
                return "Import " + (_rects.Count == 1 ? "1 sprite" : _rects.Count + " sprites") + " from " +
                    System.IO.Path.GetFileName(_file) + " into " + (FolderPath.Length == 0 ? "the root sprite folder" : "sprite folder " + FolderPath);
            }
        }

        public IReadOnlyList<ProjectDocument> Documents { get; }

        public void Do()
        {
            if (_sprites == null)
            {
                DoFirst();
            }
            else
            {
                Redo();
            }
            _game.RootSpriteFolder.NotifyClientsOfUpdate();
        }

        private void DoFirst()
        {
            SpriteFolder folder = _game.RootSpriteFolder;
            foreach (string name in _path)
            {
                SpriteFolder sub = folder.SubFolders.Cast<SpriteFolder>().FirstOrDefault(f => f.Name == name);
                if (sub == null)
                {
                    sub = new SpriteFolder(name);
                    folder.SubFolders.Add(sub);
                    _made.Add(new KeyValuePair<SpriteFolder, SpriteFolder>(folder, sub));
                }
                folder = sub;
            }
            IList<Sprite> made;
            try
            {
                made = _store.Import(folder, _file, _rects, _transparency);
            }
            catch (Exception)
            {
                TakeAwayEmptyFolders(_made);
                _made.Clear();
                throw;
            }
            for (int i = 0; i < made.Count; ++i)
            {
                if (!string.IsNullOrEmpty(_names[i]))
                {
                    made[i].ScriptName = _names[i];
                }
            }
            _sprites = made.ToList();
            _folder = folder;
        }

        // Puts back the sprites with their kept pixels, the folders taken away first
        private void Redo()
        {
            string refusal = null;
            Sprite taken = _sprites.FirstOrDefault(s => _game.RootSpriteFolder.FindSpriteByID(s.Number, true) != null);
            Sprite named = _sprites.FirstOrDefault(s => s.ScriptName.Length > 0 && _game.IsScriptNameAlreadyUsed(s.ScriptName, s));
            SpriteFolder anchor = _takenAway.Count > 0 ? _takenAway[0].Key : _folder;
            if (taken != null)
            {
                refusal = "the sprite number " + taken.Number + " was taken since the undo";
            }
            else if (named != null)
            {
                refusal = "the script name " + named.ScriptName + " was given to another item since the undo";
            }
            else if (!IsInTree(_game.RootSpriteFolder, anchor))
            {
                refusal = "the sprite folder " + FolderPath + " was taken away since the undo";
            }
            if (refusal != null)
            {
                throw new AGSEditorException("The redo of \"" + Description + "\" is refused, and nothing was changed: " + refusal +
                    " (in the editor or by another command).");
            }

            foreach (KeyValuePair<SpriteFolder, SpriteFolder> folder in _takenAway)
            {
                folder.Key.SubFolders.Add(folder.Value);
            }
            int i = 0;
            try
            {
                for (; i < _sprites.Count; ++i)
                {
                    Sprite sprite = _sprites[i];
                    // Put writes the model's size, depth, alpha and palette room from the pixels: the sprite's own
                    // go back, as the import made them
                    SpriteFields fields = SpriteFields.Of(sprite);
                    try
                    {
                        _store.Put(sprite, _kept[i]);
                    }
                    finally
                    {
                        fields.ApplyTo(sprite);
                    }
                    _folder.Sprites.Add(sprite);
                }
            }
            catch (Exception)
            {
                for (int j = i - 1; j >= 0; --j)
                {
                    RemoveSprite(_sprites[j]);
                    _store.Remove(_sprites[j]);
                }
                TakeAwayEmptyFolders(_takenAway);
                throw;
            }
            foreach (ISpritePixels pixels in _kept)
            {
                pixels.Dispose();
            }
            _kept = null;
            _takenAway = new List<KeyValuePair<SpriteFolder, SpriteFolder>>();
        }

        public void Undo()
        {
            Sprite gone = _sprites.FirstOrDefault(s => !ReferenceEquals(_game.RootSpriteFolder.FindSpriteByID(s.Number, true), s));
            if (gone != null)
            {
                throw new ObjectGoneException("The undo of \"" + Description + "\" cannot run, and nothing was changed: sprite " +
                    gone.Number + " is no longer the project's sprite that this import made (it was deleted or replaced in the editor).");
            }
            Sprite moved = _sprites.FirstOrDefault(s => !_folder.Sprites.Any(f => ReferenceEquals(f, s)));
            if (moved != null)
            {
                throw new AGSEditorException("The undo of \"" + Description + "\" is refused, and nothing was changed: sprite " +
                    moved.Number + " is no longer in " + (FolderPath.Length == 0 ? "the root sprite folder" : "sprite folder " + FolderPath) +
                    " (it was moved in the editor).");
            }
            // As the editor's own delete: a sprite that something uses stays (a use made by a later command is
            // undone before this one; what is found here was set in the editor's window)
            List<string> inUse = _sprites
                .Select(s => new { s.Number, Uses = _store.Uses(s.Number) })
                .Where(u => !string.IsNullOrEmpty(u.Uses))
                .Select(u => "sprite " + u.Number + ": " + string.Join(", ",
                    u.Uses.Split(new[] { '\r', '\n' }, StringSplitOptions.RemoveEmptyEntries).Select(line => line.Trim())))
                .ToList();
            if (inUse.Count > 0)
            {
                const int SHOWN = 5;
                throw new AGSEditorException("The undo of \"" + Description + "\" is refused, and nothing was changed: " +
                    (inUse.Count == 1 ? "a sprite it made is in use" : inUse.Count + " sprites it made are in use") + " (" +
                    string.Join("; ", inUse.Take(SHOWN)) + (inUse.Count > SHOWN ? "; and " + (inUse.Count - SHOWN) + " more" : "") +
                    "). Take them out of use first.");
            }
            var kept = new ISpritePixels[_sprites.Count];
            try
            {
                for (int i = 0; i < _sprites.Count; ++i)
                {
                    kept[i] = _store.Keep(_sprites[i].Number);
                }
            }
            catch (Exception)
            {
                foreach (ISpritePixels pixels in kept.Where(p => p != null))
                {
                    pixels.Dispose();
                }
                throw;
            }
            for (int i = _sprites.Count - 1; i >= 0; --i)
            {
                RemoveSprite(_sprites[i]);
                _store.Remove(_sprites[i]);
            }
            _kept = kept;
            _takenAway = TakeAwayEmptyFolders(_made);
            _game.RootSpriteFolder.NotifyClientsOfUpdate();
        }

        // The sprite object out of its folder (Sprite.Equals compares numbers)
        private void RemoveSprite(Sprite sprite)
        {
            for (int i = _folder.Sprites.Count - 1; i >= 0; --i)
            {
                if (ReferenceEquals(_folder.Sprites[i], sprite))
                {
                    _folder.Sprites.RemoveAt(i);
                }
            }
        }

        // Takes the folders (each after its parent) out of their parents, the last first, where they are empty and still
        // there; returns those taken away, each after its parent
        private static List<KeyValuePair<SpriteFolder, SpriteFolder>> TakeAwayEmptyFolders(List<KeyValuePair<SpriteFolder, SpriteFolder>> folders)
        {
            var takenAway = new List<KeyValuePair<SpriteFolder, SpriteFolder>>();
            for (int i = folders.Count - 1; i >= 0; --i)
            {
                SpriteFolder parent = folders[i].Key;
                SpriteFolder folder = folders[i].Value;
                int index = parent.SubFolders.ToList().FindIndex(f => ReferenceEquals(f, folder));
                if (index >= 0 && folder.Sprites.Count == 0 && folder.SubFolders.Count == 0)
                {
                    parent.SubFolders.RemoveAt(index);
                    takenAway.Insert(0, folders[i]);
                }
            }
            return takenAway;
        }

        private static bool IsInTree(SpriteFolder root, SpriteFolder folder)
        {
            return ReferenceEquals(root, folder) || root.SubFolders.Cast<SpriteFolder>().Any(sub => IsInTree(sub, folder));
        }
    }
}
