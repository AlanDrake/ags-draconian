using AGS.Types;
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// Replaces the pixels of sprites with rectangles of a picture file (ISpriteStore.Replace), one
    /// rectangle a sprite, as one undo step; the caller has checked the sprites and the rectangles. The first
    /// Do keeps each sprite's pixels and the fields that a replace writes (SpriteFields), then replaces;
    /// when one replace fails, the sprites already replaced get their pixels and fields back and the error
    /// goes on. Undo and a redo put the pixels and fields of the other state into the sprites
    /// (ISpriteStore.Put; the file is not read again) and keep the ones they take out; each is refused, and
    /// changes nothing, when a sprite no longer holds the fields that the command left in it, and throws an
    /// ObjectGoneException (the stack cuts its history) when one is no longer the project's sprite of its number. Do and Undo raise the root folder's SpritesUpdated
    /// (NotifyClientsOfUpdate), which the sprite manager follows.
    /// </summary>
    public sealed class ReplaceSpritesCommand : IProjectCommand
    {
        private readonly Game _game;
        private readonly ISpriteStore _store;
        private readonly List<Sprite> _sprites;
        private readonly string _file;
        private readonly IList<Rectangle> _rects;
        // The transparency of the call, or null: each sprite's own
        private readonly SpriteImportTransparency? _transparency;
        private SpriteImportTransparency[] _applied;

        // The fields before and after the replace, after the first Do
        private SpriteFields[] _old;
        private SpriteFields[] _new;
        // The pixels that are not in the sprite set: the old ones while done, the new ones while undone
        private ISpritePixels[] _held;

        public ReplaceSpritesCommand(Game game, ISpriteStore store, IList<Sprite> sprites, string file, IList<Rectangle> rects,
            SpriteImportTransparency? transparency)
        {
            _game = game;
            _store = store;
            _sprites = sprites.ToList();
            _file = file;
            _rects = rects.ToList();
            _transparency = transparency;
            Documents = new[] { ProjectDocument.Game };
        }

        public IReadOnlyList<Sprite> Sprites
        {
            get { return _sprites.AsReadOnly(); }
        }

        /// <summary>
        /// The transparency each sprite was replaced with, after the first Do: the call's, or without one the
        /// choice the sprite was imported with (Sprite.TransparentColor), as the editor's replace proposes it.
        /// </summary>
        public IReadOnlyList<SpriteImportTransparency> Transparencies
        {
            get { return Array.AsReadOnly(_applied); }
        }

        /// <summary>
        /// The size of each sprite before the replace, after the first Do.
        /// </summary>
        public IReadOnlyList<Size> OldSizes
        {
            get { return _old.Select(f => new Size(f.Width, f.Height)).ToList().AsReadOnly(); }
        }

        public string Description
        {
            get
            {
                string numbers = _sprites.Count == 1 ? "sprite " + _sprites[0].Number :
                    "sprites " + string.Join(", ", _sprites.Take(_sprites.Count - 1).Select(s => s.Number)) + " and " + _sprites.Last().Number;
                return "Replace " + numbers + " from " + System.IO.Path.GetFileName(_file);
            }
        }

        public IReadOnlyList<ProjectDocument> Documents { get; }

        public void Do()
        {
            if (_new == null)
            {
                DoFirst();
            }
            else
            {
                CheckHeld(_old, "redo");
                _held = Swap(_held, _new, _old);
            }
            _game.RootSpriteFolder.NotifyClientsOfUpdate();
        }

        private void DoFirst()
        {
            SpriteFields[] old = _sprites.Select(SpriteFields.Of).ToArray();
            ISpritePixels[] kept = KeepAll();
            _applied = _sprites.Select(s => _transparency ?? s.TransparentColor).ToArray();
            int i = 0;
            try
            {
                for (; i < _sprites.Count; ++i)
                {
                    _store.Replace(_sprites[i], _file, _rects[i], _applied[i]);
                }
            }
            catch (Exception)
            {
                old[i].ApplyTo(_sprites[i]);
                for (int j = i - 1; j >= 0; --j)
                {
                    _store.Put(_sprites[j], kept[j]);
                    old[j].ApplyTo(_sprites[j]);
                }
                Dispose(kept);
                throw;
            }
            _old = old;
            _new = _sprites.Select(SpriteFields.Of).ToArray();
            _held = kept;
        }

        public void Undo()
        {
            CheckHeld(_new, "undo");
            _held = Swap(_held, _old, _new);
            _game.RootSpriteFolder.NotifyClientsOfUpdate();
        }

        // Before anything changes: an ObjectGoneException when a sprite is no longer the project's sprite of its number,
        // a refusal when one no longer holds the fields the command left in it
        private void CheckHeld(SpriteFields[] fields, string what)
        {
            for (int i = 0; i < _sprites.Count; ++i)
            {
                Sprite sprite = _sprites[i];
                if (!ReferenceEquals(_game.RootSpriteFolder.FindSpriteByID(sprite.Number, true), sprite))
                {
                    throw new ObjectGoneException("The " + what + " of \"" + Description + "\" cannot run, and nothing was changed: sprite " +
                        sprite.Number + " is no longer the project's sprite that was replaced (it was deleted or replaced in the editor).");
                }
                if (!fields[i].Equals(SpriteFields.Of(sprite)))
                {
                    throw new AGSEditorException("The " + what + " of \"" + Description + "\" is refused, and nothing was changed: sprite " +
                        sprite.Number + " was changed since (in the editor or by another command).");
                }
            }
        }

        // Puts the pixels and the fields into the sprites, and returns the pixels taken out; when a Put fails, what was
        // put is taken back and the error goes on
        private ISpritePixels[] Swap(ISpritePixels[] put, SpriteFields[] putFields, SpriteFields[] nowFields)
        {
            ISpritePixels[] now = KeepAll();
            int i = 0;
            try
            {
                for (; i < _sprites.Count; ++i)
                {
                    _store.Put(_sprites[i], put[i]);
                    putFields[i].ApplyTo(_sprites[i]);
                }
            }
            catch (Exception)
            {
                nowFields[i].ApplyTo(_sprites[i]);
                for (int j = i - 1; j >= 0; --j)
                {
                    _store.Put(_sprites[j], now[j]);
                    nowFields[j].ApplyTo(_sprites[j]);
                }
                Dispose(now);
                throw;
            }
            Dispose(put);
            return now;
        }

        // The sprites' pixels; when one cannot be kept, those kept are let go and the error goes on
        private ISpritePixels[] KeepAll()
        {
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
                Dispose(kept);
                throw;
            }
            return kept;
        }

        private static void Dispose(ISpritePixels[] pixels)
        {
            foreach (ISpritePixels kept in pixels.Where(p => p != null))
            {
                kept.Dispose();
            }
        }
    }
}
